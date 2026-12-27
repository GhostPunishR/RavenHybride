#include "cpu/cpu.hpp"

#include <bit>
#include <stdexcept>

namespace ravenhybride::cgb {

namespace {
constexpr std::uint8_t zero_flag = 0x80;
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

void Cpu::execute(std::uint8_t opcode) {
    switch (opcode) {
    case 0x00: return; // NOP
    case 0x06: state_.b = fetch8(); return;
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
    case 0x3e: state_.a = fetch8(); return;
    case 0x77: bus_.write_mcycle(hl(), state_.a); return;
    case 0x7e: state_.a = bus_.read_mcycle(hl()); return;
    case 0x80: { // ADD A,B
        const auto sum = static_cast<unsigned>(state_.a) + state_.b;
        const bool half_carry = ((state_.a & 0x0f) + (state_.b & 0x0f)) > 0x0f;
        state_.a = static_cast<std::uint8_t>(sum);
        state_.f = static_cast<std::uint8_t>(
            (state_.a == 0 ? zero_flag : 0) |
            (half_carry ? half_carry_flag : 0) |
            (sum > 0xff ? carry_flag : 0));
        return;
    }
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
    if (opcode != 0x07) throw std::runtime_error("Opcode CB SM83 non implémenté");

    // RLC A : Z est déterminé par le résultat, contrairement à RLCA.
    const bool carry = (state_.a & 0x80) != 0;
    state_.a = std::rotl(state_.a, 1);
    state_.f = static_cast<std::uint8_t>(
        (state_.a == 0 ? zero_flag : 0) | (carry ? carry_flag : 0));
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
