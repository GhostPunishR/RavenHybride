#include "cpu/cpu.hpp"

#include <bit>
#include <stdexcept>

namespace ravenhybride::cgb {

namespace {
constexpr std::uint8_t zero_flag = 0x80;
constexpr std::uint8_t subtract_flag = 0x40;
constexpr std::uint8_t half_carry_flag = 0x20;
constexpr std::uint8_t carry_flag = 0x10;
}

bool Cpu::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = state_.a;
    bytes[2] = state_.f;
    bytes[3] = state_.b;
    bytes[4] = state_.c;
    bytes[5] = state_.d;
    bytes[6] = state_.e;
    bytes[7] = state_.h;
    bytes[8] = state_.l;
    bytes[9] = static_cast<std::uint8_t>(state_.sp);
    bytes[10] = static_cast<std::uint8_t>(state_.sp >> 8);
    bytes[11] = static_cast<std::uint8_t>(state_.pc);
    bytes[12] = static_cast<std::uint8_t>(state_.pc >> 8);
    bytes[13] = static_cast<std::uint8_t>(
        (state_.ime ? 1u : 0u) | (state_.ei_pending ? 2u : 0u) |
        (state_.halted ? 4u : 0u) | (state_.halt_bug ? 8u : 0u) |
        (state_.stopped ? 16u : 0u));
    return true;
}

bool Cpu::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1 || (bytes[2] & 0x0f) != 0)
        return false;
    const auto flags = bytes[13];
    const bool halted = (flags & 4) != 0;
    const bool halt_bug = (flags & 8) != 0;
    const bool stopped = (flags & 16) != 0;
    // HALT, HALT bug et STOP sont mutuellement exclusifs en frontière d'instruction.
    if ((flags & 0xe0) != 0 || (halted && (halt_bug || stopped)) || (halt_bug && stopped))
        return false;
    state_ = {
        .a = bytes[1], .f = bytes[2], .b = bytes[3], .c = bytes[4],
        .d = bytes[5], .e = bytes[6], .h = bytes[7], .l = bytes[8],
        .sp = static_cast<std::uint16_t>(bytes[9] | (bytes[10] << 8)),
        .pc = static_cast<std::uint16_t>(bytes[11] | (bytes[12] << 8)),
        .ime = (flags & 1) != 0, .ei_pending = (flags & 2) != 0,
        .halted = halted, .halt_bug = halt_bug, .stopped = stopped
    };
    return true;
}

std::uint8_t Cpu::fetch_opcode() {
    if (state_.halt_bug) {
        state_.halt_bug = false;
        return bus_.read_mcycle(state_.pc);
    }
    return fetch8();
}

std::uint8_t Cpu::fetch8() {
    const auto value = bus_.read_mcycle(state_.pc);
    ++state_.pc;
    return value;
}

std::uint16_t Cpu::fetch16() {
    const auto low = fetch8();
    const auto high = fetch8();
    return static_cast<std::uint16_t>(low | (high << 8));
}

std::uint16_t Cpu::hl() const noexcept {
    return static_cast<std::uint16_t>((state_.h << 8) | state_.l);
}

std::uint16_t Cpu::read_r16(unsigned index) const noexcept {
    switch (index) {
    case 0: return static_cast<std::uint16_t>((state_.b << 8) | state_.c);
    case 1: return static_cast<std::uint16_t>((state_.d << 8) | state_.e);
    case 2: return hl();
    default: return state_.sp;
    }
}

void Cpu::write_r16(unsigned index, std::uint16_t value) noexcept {
    const auto high = static_cast<std::uint8_t>(value >> 8);
    const auto low = static_cast<std::uint8_t>(value);
    switch (index) {
    case 0: state_.b = high; state_.c = low; return;
    case 1: state_.d = high; state_.e = low; return;
    case 2: state_.h = high; state_.l = low; return;
    default: state_.sp = value; return;
    }
}

bool Cpu::condition(unsigned index) const noexcept {
    const auto flag = (index & 2u) != 0 ? carry_flag : zero_flag;
    return ((state_.f & flag) != 0) == ((index & 1u) != 0);
}

std::uint16_t Cpu::sp_plus_offset() {
    const auto offset = fetch8();
    const auto sp = state_.sp;
    state_.f = static_cast<std::uint8_t>(
        ((sp & 15) + (offset & 15) > 15 ? half_carry_flag : 0) |
        ((sp & 255) + offset > 255 ? carry_flag : 0));
    return static_cast<std::uint16_t>(static_cast<int>(sp) + static_cast<std::int8_t>(offset));
}

void Cpu::push(std::uint16_t value) {
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(value >> 8));
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(value));
}

std::uint16_t Cpu::pop() {
    const auto low = bus_.read_mcycle(state_.sp++);
    const auto high = bus_.read_mcycle(state_.sp++);
    return static_cast<std::uint16_t>(low | (high << 8));
}

void Cpu::call(std::uint16_t address) {
    bus_.cpu_idle_mcycle();
    push(state_.pc);
    state_.pc = address;
}

void Cpu::ret() {
    const auto target = pop();
    bus_.cpu_idle_mcycle();
    state_.pc = target;
}

void Cpu::daa() noexcept {
    const bool subtract = (state_.f & subtract_flag) != 0;
    const bool half = (state_.f & half_carry_flag) != 0;
    bool carry = (state_.f & carry_flag) != 0;
    int adjustment = half || (!subtract && (state_.a & 15) > 9) ? 6 : 0;
    if (carry || (!subtract && state_.a > 0x99)) {
        adjustment += 0x60;
        carry = true;
    }
    state_.a = static_cast<std::uint8_t>(state_.a + (subtract ? -adjustment : adjustment));
    state_.f = static_cast<std::uint8_t>((state_.a == 0 ? zero_flag : 0) |
        (subtract ? subtract_flag : 0) | (carry ? carry_flag : 0));
}

std::uint64_t Cpu::step(std::optional<std::uint8_t>* executed_opcode) {
    if (executed_opcode) executed_opcode->reset();
    const auto before = bus_.mcycles();
    if (bus_.speed_switching()) {
        bus_.advance_speed_switch();
        return 0; // L'horloge CPU est suspendue ; les dots de base avancent.
    }
    if (state_.stopped) {
        if (!bus_.take_stop_wake()) return 0;
        state_.stopped = false;
    }
    if (bus_.general_dma_blocked()) {
        bus_.idle_mcycle();
        return bus_.mcycles() - before;
    }
    const auto pending = interrupts_.pending();
    if (state_.halted) {
        if (pending == 0) {
            bus_.idle_halted_mcycle();
            return bus_.mcycles() - before;
        }
        state_.halted = false;
    }
    if (bus_.dma_blocked()) {
        bus_.idle_mcycle();
        return bus_.mcycles() - before;
    }
    if (state_.ime && pending != 0) {
        service_interrupt();
    } else {
        const bool enable_after = state_.ei_pending;
        state_.ei_pending = false;
        const auto opcode_address = state_.pc;
        const auto opcode = fetch_opcode();
        // Sur CGB, une IRQ apparue durant le fetch annule même DI.
        // Le fetch consommé précède les cinq cycles du dispatch.
        if (state_.ime && interrupts_.pending() != 0) {
            state_.pc = opcode_address;
            service_interrupt();
            return bus_.mcycles() - before;
        }
        // La course EI/STOP/KEY1 peut provoquer un glitch matériel.
        if (enable_after && opcode == 0x10 && interrupts_.pending() != 0 &&
            !bus_.joypad_active() && (bus_.peek(0xff4d) & 1) != 0)
            throw std::runtime_error("STOP SM83 KEY1 avec EI différé et IRQ non implémenté");
        execute(opcode);
        // EI ne prend effet qu'après l'instruction suivante, sauf DI.
        if (enable_after && opcode != 0xf3) state_.ime = true;
        if (executed_opcode) *executed_opcode = opcode;
    }
    return bus_.mcycles() - before;
}

std::uint8_t Cpu::read_r8(unsigned index) {
    switch (index) {
    case 0: return state_.b;
    case 1: return state_.c;
    case 2: return state_.d;
    case 3: return state_.e;
    case 4: return state_.h;
    case 5: return state_.l;
    case 6: return bus_.read_mcycle(hl());
    default: return state_.a;
    }
}

void Cpu::write_r8(unsigned index, std::uint8_t value) {
    switch (index) {
    case 0: state_.b = value; return;
    case 1: state_.c = value; return;
    case 2: state_.d = value; return;
    case 3: state_.e = value; return;
    case 4: state_.h = value; return;
    case 5: state_.l = value; return;
    case 6: bus_.write_mcycle(hl(), value); return;
    default: state_.a = value; return;
    }
}

void Cpu::alu(unsigned operation, std::uint8_t value) noexcept {
    const int a = state_.a;
    const int carry = (state_.f & carry_flag) != 0 ? 1 : 0;
    int result = 0;
    bool half = false;
    bool full = false;
    const bool subtract = operation == 2 || operation == 3 || operation == 7;
    switch (operation) {
    case 0: case 1: {
        const int in = operation == 1 ? carry : 0;
        result = a + value + in;
        half = (a & 15) + (value & 15) + in > 15;
        full = result > 255;
        break;
    }
    case 2: case 3: case 7: {
        const int in = operation == 3 ? carry : 0;
        result = a - value - in;
        half = (a & 15) < (value & 15) + in;
        full = result < 0;
        break;
    }
    case 4: result = a & value; half = true; break;
    case 5: result = a ^ value; break;
    case 6: result = a | value; break;
    }
    const auto byte = static_cast<std::uint8_t>(result);
    if (operation != 7) state_.a = byte;
    state_.f = static_cast<std::uint8_t>(
        (byte == 0 ? zero_flag : 0) | (subtract ? subtract_flag : 0) |
        (half ? half_carry_flag : 0) | (full ? carry_flag : 0));
}

std::uint8_t Cpu::rotate_shift(unsigned operation, std::uint8_t value) noexcept {
    const unsigned in = (state_.f & carry_flag) != 0 ? 1u : 0u;
    const unsigned v = value;
    unsigned result = 0;
    bool carry = false;
    switch (operation) {
    case 0: result = std::rotl(value, 1); carry = (v & 128) != 0; break;
    case 1: result = std::rotr(value, 1); carry = (v & 1) != 0; break;
    case 2: result = (v << 1) | in; carry = (v & 128) != 0; break;
    case 3: result = (v >> 1) | (in << 7); carry = (v & 1) != 0; break;
    case 4: result = v << 1; carry = (v & 128) != 0; break;
    case 5: result = (v >> 1) | (v & 128); carry = (v & 1) != 0; break;
    case 6: result = std::rotl(value, 4); break;
    case 7: result = v >> 1; carry = (v & 1) != 0; break;
    }
    const auto byte = static_cast<std::uint8_t>(result);
    state_.f = static_cast<std::uint8_t>((byte == 0 ? zero_flag : 0) |
                                         (carry ? carry_flag : 0));
    return byte;
}

void Cpu::execute(std::uint8_t opcode) {
    // Les champs de trois bits encodent aussi [HL], dont les accès sont cadencés.
    if (opcode == 0x76) { halt(); return; }
    if (opcode >= 0x40 && opcode < 0x80) {
        write_r8((opcode >> 3) & 7u, read_r8(opcode & 7u));
        return;
    }
    if (opcode >= 0x80 && opcode < 0xc0) {
        alu((opcode >> 3) & 7u, read_r8(opcode & 7u));
        return;
    }
    if ((opcode & 0xc7) == 0x06) {
        write_r8((opcode >> 3) & 7u, fetch8());
        return;
    }
    if ((opcode & 0xc7) == 0xc6) {
        alu((opcode >> 3) & 7u, fetch8());
        return;
    }
    if ((opcode & 0xc6) == 0x04) {
        const auto index = (opcode >> 3) & 7u;
        const auto value = read_r8(index);
        const bool dec = (opcode & 1) != 0;
        const auto result = static_cast<std::uint8_t>(value + (dec ? -1 : 1));
        const bool half = (value & 15) == (dec ? 0 : 15);
        state_.f = static_cast<std::uint8_t>((state_.f & carry_flag) |
            (result == 0 ? zero_flag : 0) | (dec ? subtract_flag : 0) |
            (half ? half_carry_flag : 0));
        write_r8(index, result);
        return;
    }
    if (opcode < 0x40) execute_low(opcode);
    else execute_high(opcode);
}

void Cpu::halt() noexcept {
    if (!state_.ime && interrupts_.pending() != 0) state_.halt_bug = true;
    else state_.halted = true;
}

void Cpu::stop() {
    const bool pending = interrupts_.pending() != 0;
    // JOYP bas empêche STOP et le changement de vitesse, sans reset DIV.
    if (bus_.joypad_active()) {
        if (!pending) {
            ++state_.pc;
            state_.halted = true;
        }
        return;
    }
    // Avec IRQ en attente, STOP devient un opcode d'un octet.
    if (!pending) ++state_.pc;
    state_.stopped = !bus_.begin_stop(pending);
}

void Cpu::execute_low(std::uint8_t opcode) {
    const auto index = (opcode >> 4) & 3u;
    if ((opcode & 0x0f) == 1) {
        write_r16(index, fetch16());
        return;
    }
    if ((opcode & 7) == 3) {
        const auto value = read_r16(index);
        bus_.cpu_idle_mcycle();
        write_r16(index, static_cast<std::uint16_t>(value + ((opcode & 8) != 0 ? -1 : 1)));
        return;
    }
    if ((opcode & 15) == 9) {
        const unsigned lhs = hl();
        const unsigned rhs = read_r16(index);
        const auto sum = lhs + rhs;
        bus_.cpu_idle_mcycle();
        state_.f = static_cast<std::uint8_t>((state_.f & zero_flag) |
            ((lhs & 0xfff) + (rhs & 0xfff) > 0xfff ? half_carry_flag : 0) |
            (sum > 0xffff ? carry_flag : 0));
        write_r16(2, static_cast<std::uint16_t>(sum));
        return;
    }
    if ((opcode & 7) == 2) {
        const auto address = read_r16(index == 3 ? 2 : index);
        if ((opcode & 8) != 0) state_.a = bus_.read_mcycle(address);
        else bus_.write_mcycle(address, state_.a);
        if (index >= 2) write_r16(2, static_cast<std::uint16_t>(address + (index == 2 ? 1 : -1)));
        return;
    }
    if (opcode == 0x18 || (opcode & 0xe7) == 0x20) {
        const auto offset = static_cast<std::int8_t>(fetch8());
        if (opcode == 0x18 || condition((opcode >> 3) & 3u)) {
            bus_.cpu_idle_mcycle();
            state_.pc = static_cast<std::uint16_t>(static_cast<int>(state_.pc) + offset);
        }
        return;
    }
    switch (opcode) {
    case 0x00: return;
    case 0x07: case 0x0f: case 0x17: case 0x1f:
        state_.a = rotate_shift((opcode >> 3) & 3u, state_.a);
        state_.f &= carry_flag;
        return;
    case 0x08: {
        const auto address = fetch16();
        bus_.write_mcycle(address, static_cast<std::uint8_t>(state_.sp));
        bus_.write_mcycle(static_cast<std::uint16_t>(address + 1), static_cast<std::uint8_t>(state_.sp >> 8));
        return;
    }
    case 0x10: stop(); return;
    case 0x27: daa(); return;
    case 0x2f: state_.a = static_cast<std::uint8_t>(~state_.a); state_.f |= subtract_flag | half_carry_flag; return;
    case 0x37: state_.f = static_cast<std::uint8_t>((state_.f & zero_flag) | carry_flag); return;
    case 0x3f: state_.f = static_cast<std::uint8_t>((state_.f & zero_flag) | ((state_.f ^ carry_flag) & carry_flag)); return;
    default: throw std::runtime_error("Opcode SM83 invalide");
    }
}

void Cpu::execute_high(std::uint8_t opcode) {
    const auto index = (opcode >> 4) & 3u;
    if ((opcode & 0xcf) == 0xc1) {
        const auto value = pop();
        if (index == 3) {
            state_.a = static_cast<std::uint8_t>(value >> 8);
            state_.f = static_cast<std::uint8_t>(value & 0xf0);
        } else write_r16(index, value);
        return;
    }
    if ((opcode & 0xcf) == 0xc5) {
        bus_.cpu_idle_mcycle();
        push(index == 3 ? static_cast<std::uint16_t>((state_.a << 8) | state_.f) : read_r16(index));
        return;
    }
    if ((opcode & 0xc7) == 0xc7) {
        call(static_cast<std::uint16_t>(opcode & 0x38));
        return;
    }
    if ((opcode & 0xe7) == 0xc0) {
        bus_.cpu_idle_mcycle();
        if (condition((opcode >> 3) & 3u)) ret();
        return;
    }
    if (opcode == 0xc3 || (opcode & 0xe7) == 0xc2) {
        const auto address = fetch16();
        if (opcode == 0xc3 || condition((opcode >> 3) & 3u)) {
            bus_.cpu_idle_mcycle();
            state_.pc = address;
        }
        return;
    }
    if (opcode == 0xcd || (opcode & 0xe7) == 0xc4) {
        const auto address = fetch16();
        if (opcode == 0xcd || condition((opcode >> 3) & 3u)) call(address);
        return;
    }
    switch (opcode) {
    case 0xc9: ret(); return;
    case 0xcb: execute_cb(); return;
    case 0xd9: ret(); state_.ime = true; state_.ei_pending = false; return;
    case 0xe0: bus_.write_mcycle(static_cast<std::uint16_t>(0xff00u + fetch8()), state_.a); return;
    case 0xe2: bus_.write_mcycle(static_cast<std::uint16_t>(0xff00u + state_.c), state_.a); return;
    case 0xe8: {
        const auto value = sp_plus_offset();
        bus_.cpu_idle_mcycle();
        bus_.cpu_idle_mcycle();
        state_.sp = value;
        return;
    }
    case 0xe9: state_.pc = hl(); return;
    case 0xea: bus_.write_mcycle(fetch16(), state_.a); return;
    case 0xf0: state_.a = bus_.read_mcycle(static_cast<std::uint16_t>(0xff00u + fetch8())); return;
    case 0xf2: state_.a = bus_.read_mcycle(static_cast<std::uint16_t>(0xff00u + state_.c)); return;
    case 0xf3: state_.ime = false; state_.ei_pending = false; return;
    case 0xf8: {
        const auto value = sp_plus_offset();
        bus_.cpu_idle_mcycle();
        write_r16(2, value);
        return;
    }
    case 0xf9: bus_.cpu_idle_mcycle(); state_.sp = hl(); return;
    case 0xfa: state_.a = bus_.read_mcycle(fetch16()); return;
    case 0xfb: state_.ei_pending = true; return;
    default: throw std::runtime_error("Opcode SM83 invalide");
    }
}

void Cpu::execute_cb() {
    const auto opcode = fetch8();
    const auto index = opcode & 7u;
    const auto operation = (opcode >> 3) & 7u;
    const auto value = read_r8(index);
    const auto mask = static_cast<std::uint8_t>(1u << operation);
    switch (opcode >> 6) {
    case 0: write_r8(index, rotate_shift(operation, value)); return;
    case 1:
        state_.f = static_cast<std::uint8_t>((state_.f & carry_flag) | half_carry_flag |
                                             ((value & mask) == 0 ? zero_flag : 0));
        return; // BIT [HL] ne réécrit pas la mémoire.
    case 2: write_r8(index, static_cast<std::uint8_t>(value & ~mask)); return;
    case 3: write_r8(index, static_cast<std::uint8_t>(value | mask)); return;
    }
}

void Cpu::service_interrupt() {
    state_.ime = false;
    state_.ei_pending = false;
    if (state_.halt_bug) {
        // EI suivi de HALT avec IRQ en attente revient sur HALT après RETI.
        --state_.pc;
        state_.halt_bug = false;
    }
    bus_.cpu_idle_mcycle();
    bus_.cpu_idle_mcycle();
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(state_.pc >> 8));
    // L'écriture du PC haut peut modifier IE. Le choix reste ensuite fixé,
    // même si une requête change pendant l'écriture basse ou le dernier cycle.
    const auto pending = interrupts_.pending();
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(state_.pc));
    bus_.cpu_idle_mcycle();
    if (pending == 0) {
        state_.pc = 0;
        return;
    }
    const auto index = std::countr_zero(static_cast<unsigned>(pending));
    interrupts_.acknowledge(static_cast<std::uint8_t>(1u << index));
    state_.pc = static_cast<std::uint16_t>(0x40 + index * 8);
}

} // namespace ravenhybride::cgb
