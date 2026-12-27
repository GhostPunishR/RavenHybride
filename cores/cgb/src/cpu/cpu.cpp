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

std::uint64_t Cpu::step() {
    const auto before = bus_.mcycles();
    const auto pending = interrupts_.pending();
    if (state_.ime && pending != 0) {
        service_interrupt(pending);
    } else {
        const bool enable_after = state_.ei_pending;
        state_.ei_pending = false;
        const auto opcode = fetch8();
        execute(opcode);
        // EI ne prend effet qu'après l'instruction suivante, sauf DI.
        if (enable_after && opcode != 0xf3) state_.ime = true;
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
    if (opcode >= 0x40 && opcode < 0x80 && opcode != 0x76) {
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
    switch (opcode) {
    case 0x00: return; // NOP
    case 0x20: { // JR NZ,e8
        const auto offset = static_cast<std::int8_t>(fetch8());
        if ((state_.f & zero_flag) == 0) {
            bus_.idle_mcycle();
            state_.pc = static_cast<std::uint16_t>(static_cast<int>(state_.pc) + offset);
        }
        return;
    }
    case 0x21: {
        const auto value = fetch16();
        state_.h = static_cast<std::uint8_t>(value >> 8);
        state_.l = static_cast<std::uint8_t>(value);
        return;
    }
    case 0x31: state_.sp = fetch16(); return;
    case 0x07: case 0x0f: case 0x17: case 0x1f:
        state_.a = rotate_shift((opcode >> 3) & 3u, state_.a);
        state_.f &= carry_flag; // Les rotations sans préfixe CB effacent Z.
        return;
    case 0x2f: state_.a = static_cast<std::uint8_t>(~state_.a); state_.f |= subtract_flag | half_carry_flag; return;
    case 0x37: state_.f = static_cast<std::uint8_t>((state_.f & zero_flag) | carry_flag); return;
    case 0x3f: state_.f = static_cast<std::uint8_t>((state_.f & zero_flag) | ((state_.f ^ carry_flag) & carry_flag)); return;
    case 0xcb: execute_cb(); return;
    case 0xd9: { // RETI
        const auto low = bus_.read_mcycle(state_.sp++);
        const auto high = bus_.read_mcycle(state_.sp++);
        bus_.idle_mcycle();
        state_.pc = static_cast<std::uint16_t>(low | (high << 8));
        state_.ime = true;
        state_.ei_pending = false;
        return;
    }
    case 0xea: {
        const auto address = fetch16();
        bus_.write_mcycle(address, state_.a);
        return;
    }
    case 0xf3: state_.ime = false; state_.ei_pending = false; return;
    case 0xfa: {
        const auto address = fetch16();
        state_.a = bus_.read_mcycle(address);
        return;
    }
    case 0xfb: state_.ei_pending = true; return;
    default: throw std::runtime_error("Opcode SM83 non implémenté");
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

void Cpu::service_interrupt(std::uint8_t pending) {
    // Requête déjà présente à la frontière d'instruction. Les courses avec
    // les périphériques pendant les cinq M-cycles restent à modéliser.
    const auto index = std::countr_zero(static_cast<unsigned>(pending));
    const auto mask = static_cast<std::uint8_t>(1u << index);
    state_.ime = false;
    state_.ei_pending = false;
    interrupts_.acknowledge(mask);
    bus_.idle_mcycle();
    bus_.idle_mcycle();
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(state_.pc >> 8));
    bus_.write_mcycle(--state_.sp, static_cast<std::uint8_t>(state_.pc));
    bus_.idle_mcycle();
    state_.pc = static_cast<std::uint16_t>(0x40 + index * 8);
}

} // namespace ravenhybride::cgb
