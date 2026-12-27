#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

using Rom = std::array<std::uint8_t, Bus::rom_size>;

Rom rom_with(std::span<const std::uint8_t> program) {
    Rom rom{};
    std::copy(program.begin(), program.end(), rom.begin() + 0x100);
    return rom;
}

CpuState run_program(const Rom& rom) {
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    constexpr std::array expected_cycles{3, 2, 2, 1, 2, 2, 2, 3, 2, 2, 4, 4, 3, 1};
    for (std::size_t i = 0; i < expected_cycles.size(); ++i) {
        check(cpu.step() == static_cast<std::uint64_t>(expected_cycles[i]), "M-cycles instruction");
        if (i == 3) check(cpu.state().f == 0xb0, "ADD: Z H C");
        if (i == 4) check(cpu.state().pc == 0x10a, "JR non pris");
    }
    check(cpu.state().a == 3 && cpu.state().b == 1, "Registres A et B");
    check(cpu.state().f == 0x10, "RLC: C");
    check(cpu.state().pc == 0x11d && cpu.state().sp == 0xfffe, "PC et SP");
    check(cpu.state().h == 0xc0 && cpu.state().l == 0, "HL");
    check(bus.peek(0xc000) == 3 && bus.peek(0xc001) == 3, "WRAM");
    check(bus.peek(0xe001) == 3, "Miroir WRAM");
    check(bus.mcycles() == 33, "Temps total et observation sans cycles");
    return cpu.state();
}

void synthetic_program() {
    constexpr std::array<std::uint8_t, 29> program{
        0x31, 0xfe, 0xff,       // LD SP,$fffe
        0x3e, 0xff, 0x06, 0x01, // LD A,$ff ; LD B,1
        0x80, 0x20, 0x01,       // ADD A,B ; JR NZ non pris
        0x3e, 0x81, 0xcb, 0x07, // LD A,$81 ; RLC A
        0x21, 0x00, 0xc0,       // LD HL,$c000
        0x77, 0x7e,             // LD [HL],A ; LD A,[HL]
        0xea, 0x01, 0xc0,       // LD [$c001],A
        0xfa, 0x01, 0xc0,       // LD A,[$c001]
        0x20, 0x01, 0xd3, 0x00  // JR NZ pris : saute l'opcode non géré
    };
    const auto rom = rom_with(program);
    const auto first = run_program(rom);
    check(first == run_program(rom), "Réexécution déterministe");
}

void interrupt_sequence() {
    constexpr std::array<std::uint8_t, 6> program{0x31, 0xfe, 0xff, 0xfb, 0x00, 0x00};
    auto rom = rom_with(program);
    rom[0x0040] = 0xd9;
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    bus.write_mcycle(0xffff, 0x1f);
    bus.write_mcycle(0xff0f, 0x05);
    check(cpu.step() == 3, "LD SP");
    check(cpu.step() == 1 && !cpu.state().ime, "EI différé");
    check(cpu.step() == 1 && cpu.state().ime && cpu.state().pc == 0x105, "NOP avant IRQ");
    check(cpu.step() == 5 && cpu.state().pc == 0x40 && !cpu.state().ime, "IRQ prioritaire");
    check(cpu.state().sp == 0xfffc && bus.peek(0xfffc) == 5 && bus.peek(0xfffd) == 1, "Pile IRQ");
    check(bus.peek(0xff0f) == 0xe4, "Acquittement sélectif");
    check(cpu.step() == 4 && cpu.state().pc == 0x105 && cpu.state().ime, "RETI");
    check(cpu.step() == 5 && cpu.state().pc == 0x50, "IRQ restante");
}

void interrupt_cancel() {
    constexpr std::array<std::uint8_t, 3> program{0xfb, 0xf3, 0x00};
    const auto rom = rom_with(program);
    InterruptController interrupts;
    interrupts.set_enable(1);
    interrupts.request(1);
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    check(cpu.step() == 1, "EI");
    check(cpu.step() == 1 && !cpu.state().ime, "DI annule EI");
    check(cpu.step() == 1 && cpu.state().pc == 0x103, "IRQ non servie");
}

void arithmetic_edges() {
    constexpr std::array<std::uint8_t, 9> program{
        0x3e, 0x00, 0xcb, 0x07, // RLC A à zéro
        0x06, 0x0f, 0x3e, 0x01, 0x80 // ADD A,B sans retenue haute
    };
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    check(cpu.step() == 2, "LD A");
    check(cpu.step() == 2 && cpu.state().a == 0 && cpu.state().f == 0x80, "RLC zéro");
    check(cpu.step() == 2 && cpu.step() == 2, "LD B et A");
    check(cpu.step() == 1 && cpu.state().a == 0x10 && cpu.state().f == 0x20, "ADD demi-retenue seule");
}

void backward_branch() {
    constexpr std::array<std::uint8_t, 2> program{0x20, 0xfe};
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    check(cpu.step() == 3 && cpu.state().pc == 0x100, "JR négatif");
}

std::uint8_t operand(const CpuState& state, const Bus& bus, unsigned index) {
    switch (index) {
    case 0: return state.b;
    case 1: return state.c;
    case 2: return state.d;
    case 3: return state.e;
    case 4: return state.h;
    case 5: return state.l;
    case 6: return bus.peek(0xc000);
    default: return state.a;
    }
}

void cb_matrix() {
    struct Vector {
        std::uint8_t input;
        bool carry;
        std::array<std::uint8_t, 8> values;
        std::array<bool, 8> carries;
    };
    constexpr std::array vectors{
        Vector{0x81, false, {3, 0xc0, 2, 0x40, 2, 0xc0, 0x18, 0x40},
                            {true, true, true, true, true, true, false, true}},
        Vector{0x81, true, {3, 0xc0, 3, 0xc0, 2, 0xc0, 0x18, 0x40},
                           {true, true, true, true, true, true, false, true}},
        Vector{0, true, {0, 0, 1, 0x80, 0, 0, 0, 0},
                        {false, false, false, false, false, false, false, false}},
        Vector{0xff, false, {0xff, 0xff, 0xfe, 0x7f, 0xfe, 0xff, 0xff, 0x7f},
                            {true, true, true, true, true, true, false, true}}
    };
    for (const auto& vector : vectors) {
        for (unsigned opcode = 0; opcode < 256; ++opcode) {
            const unsigned index = opcode % 8;
            const unsigned operation = (opcode / 8) % 8;
            const unsigned group = opcode / 64;
            const std::array<std::uint8_t, 9> program{
                0x21, 0x00, 0xc0, 0xaf, // HL et Z
                static_cast<std::uint8_t>(vector.carry ? 0x37 : 0x00),
                static_cast<std::uint8_t>(0x06 + 8 * index), vector.input,
                0xcb, static_cast<std::uint8_t>(opcode)
            };
            const auto rom = rom_with(program);
            InterruptController interrupts;
            Bus bus(rom, interrupts);
            Cpu cpu(bus, interrupts);
            for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
            const auto initial_flags = cpu.state().f;
            const auto cycles = cpu.step();
            std::uint8_t expected = vector.input;
            std::uint8_t flags = initial_flags;
            const auto bit = static_cast<std::uint8_t>(1u << operation);
            if (group == 0) {
                expected = vector.values[operation];
                flags = static_cast<std::uint8_t>((expected == 0 ? 0x80 : 0) |
                        (vector.carries[operation] ? 0x10 : 0));
            } else if (group == 1) {
                flags = static_cast<std::uint8_t>(0x20 | (initial_flags & 0x10) |
                        ((vector.input & bit) == 0 ? 0x80 : 0));
            } else if (group == 2) {
                expected = static_cast<std::uint8_t>(vector.input & ~bit);
            } else {
                expected = static_cast<std::uint8_t>(vector.input | bit);
            }
            if (operand(cpu.state(), bus, index) != expected || cpu.state().f != flags ||
                cycles != (index == 6 ? (group == 1 ? 3u : 4u) : 2u) ||
                cpu.state().pc != 0x109) {
                std::cerr << "CB opcode " << opcode << ", entrée " << +vector.input << '\n';
                check(false, "CB résultat, drapeaux et cycles");
            }
        }
    }
}

void alu_matrix() {
    // A=$81, opérande=$0f, C=1, sauf le registre A qui vaut $81.
    constexpr std::array<std::uint8_t, 8> values{0x90, 0x91, 0x72, 0x71, 1, 0x8e, 0x8f, 0x81};
    constexpr std::array<std::uint8_t, 8> flags{0x20, 0x20, 0x60, 0x60, 0x20, 0, 0, 0x60};
    constexpr std::array<std::uint8_t, 8> self_values{2, 3, 0, 0xff, 0x81, 0, 0x81, 0x81};
    constexpr std::array<std::uint8_t, 8> self_flags{0x10, 0x10, 0xc0, 0x70, 0x20, 0x80, 0, 0xc0};
    for (unsigned operation = 0; operation < 8; ++operation) {
        for (unsigned index = 0; index < 9; ++index) {
            const auto opcode = static_cast<std::uint8_t>(
                index == 8 ? 0xc6 + 8 * operation : 0x80 + 8 * operation + index);
            const std::array<std::uint8_t, 10> program{
                0x21, 0, 0xc0, 0x37,
                static_cast<std::uint8_t>(index < 7 ? 0x06 + 8 * index : 0x06), 0x0f,
                0x3e, 0x81, opcode, 0x0f
            };
            const auto rom = rom_with(program);
            InterruptController interrupts;
            Bus bus(rom, interrupts);
            Cpu cpu(bus, interrupts);
            for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
            check(cpu.step() == (index == 6 || index == 8 ? 2u : 1u), "ALU cycles");
            check(cpu.state().a == (index == 7 ? self_values[operation] : values[operation]),
                  "ALU résultat");
            check(cpu.state().f == (index == 7 ? self_flags[operation] : flags[operation]),
                  "ALU drapeaux");
            check(cpu.state().pc == (index == 8 ? 0x10a : 0x109), "ALU PC");
        }
    }
}

void alu_edges() {
    struct Case { std::uint8_t a, value, opcode; bool carry; std::uint8_t result, flags; };
    constexpr std::array cases{
        Case{0xff, 0, 0xce, true, 0, 0xb0}, // ADC débordement
        Case{0xff, 0, 0xce, false, 0xff, 0},
        Case{0, 0, 0xde, true, 0xff, 0x70}, // SBC emprunt
        Case{0, 0, 0xde, false, 0, 0xc0},
        Case{0x10, 1, 0xd6, false, 0x0f, 0x60},
        Case{0, 1, 0xfe, false, 0, 0x70}, // CP conserve A
        Case{0xff, 0, 0xe6, true, 0, 0xa0},
        Case{0xff, 0xff, 0xee, true, 0, 0x80},
        Case{0, 0, 0xf6, true, 0, 0x80}
    };
    for (const auto& test : cases) {
        const std::array<std::uint8_t, 5> program{
            static_cast<std::uint8_t>(test.carry ? 0x37 : 0x00),
            0x3e, test.a, test.opcode, test.value
        };
        const auto rom = rom_with(program);
        InterruptController interrupts;
        Bus bus(rom, interrupts);
        Cpu cpu(bus, interrupts);
        static_cast<void>(cpu.step());
        static_cast<void>(cpu.step());
        check(cpu.step() == 2 && cpu.state().a == test.result && cpu.state().f == test.flags,
              "ALU limites et retenues");
    }
}

void load_matrix() {
    for (unsigned source = 0; source < 8; ++source) {
        for (unsigned dest = 0; dest < 8; ++dest) {
            if (source == 6 && dest == 6) continue; // HALT
            constexpr std::array<std::uint8_t, 8> initial{0x11, 0x22, 0x33, 0x44, 0xc0, 0, 0x55, 0x66};
            const std::array<std::uint8_t, 17> program{
                0x06, 0x11, 0x0e, 0x22, 0x16, 0x33, 0x1e, 0x44,
                0x21, 0, 0xc0, 0x36, 0x55, 0x3e, 0x66, 0x37,
                static_cast<std::uint8_t>(0x40 + 8 * dest + source)
            };
            const auto rom = rom_with(program);
            InterruptController interrupts;
            Bus bus(rom, interrupts);
            Cpu cpu(bus, interrupts);
            for (int i = 0; i < 8; ++i) static_cast<void>(cpu.step());
            check(cpu.step() == (source == 6 || dest == 6 ? 2u : 1u), "LD cycles");
            for (unsigned index = 0; index < 8; ++index) {
                check(operand(cpu.state(), bus, index) == (index == dest ? initial[source] : initial[index]),
                      "LD registre ou mémoire");
            }
            check(cpu.state().f == 0x10 && cpu.state().pc == 0x111, "LD drapeaux et PC");
        }
    }
}

void inc_dec_matrix() {
    for (unsigned index = 0; index < 8; ++index) {
        for (const bool dec : {false, true}) {
            const auto opcode = static_cast<std::uint8_t>(0x04 + 8 * index + (dec ? 1 : 0));
            const std::array<std::uint8_t, 7> program{
                0x21, 0, 0xc0, 0x37, static_cast<std::uint8_t>(0x06 + 8 * index),
                static_cast<std::uint8_t>(dec ? 0 : 0xff), opcode
            };
            const auto rom = rom_with(program);
            InterruptController interrupts;
            Bus bus(rom, interrupts);
            Cpu cpu(bus, interrupts);
            for (int i = 0; i < 3; ++i) static_cast<void>(cpu.step());
            check(cpu.step() == (index == 6 ? 3u : 1u), "INC/DEC cycles");
            check(operand(cpu.state(), bus, index) == (dec ? 0xff : 0), "INC/DEC résultat");
            check(cpu.state().f == (dec ? 0x70 : 0xb0), "INC/DEC conserve C");
        }
    }
}

void accumulator_flags() {
    constexpr std::array<std::uint8_t, 9> program{
        0xaf, 0x07, 0x37, 0x17, 0x0f, 0x1f, 0x2f, 0x37, 0x3f
    };
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    constexpr std::array<std::uint8_t, 9> values{0, 0, 0, 1, 0x80, 0xc0, 0x3f, 0x3f, 0x3f};
    constexpr std::array<std::uint8_t, 9> flags{0x80, 0, 0x10, 0, 0x10, 0, 0x60, 0x10, 0};
    for (std::size_t i = 0; i < program.size(); ++i) {
        check(cpu.step() == 1 && cpu.state().a == values[i] && cpu.state().f == flags[i],
              "Rotation sans CB, CPL, SCF ou CCF");
    }
}

void unsupported_access() {
    constexpr std::array<std::uint8_t, 1> program{0xd3};
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts);
    Cpu cpu(bus, interrupts);
    bool rejected = false;
    try {
        static_cast<void>(cpu.step());
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected, "Opcode non implémenté refusé");
    rejected = false;
    try {
        static_cast<void>(bus.peek(0x8000));
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected, "Région non implémentée refusée");
}

} // namespace

int main() {
    synthetic_program();
    interrupt_sequence();
    interrupt_cancel();
    arithmetic_edges();
    backward_branch();
    cb_matrix();
    alu_matrix();
    alu_edges();
    load_matrix();
    inc_dec_matrix();
    accumulator_flags();
    unsupported_access();
    std::cout << "CGB: programme, 33 M-cycles, IRQ, réexécution, matrices 8 bits et CB, refus OK\n";
}
