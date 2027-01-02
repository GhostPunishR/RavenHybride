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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
            Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
            Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
        Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
            Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
            Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, interrupts);
    constexpr std::array<std::uint8_t, 9> values{0, 0, 0, 1, 0x80, 0xc0, 0x3f, 0x3f, 0x3f};
    constexpr std::array<std::uint8_t, 9> flags{0x80, 0, 0x10, 0, 0x10, 0, 0x60, 0x10, 0};
    for (std::size_t i = 0; i < program.size(); ++i) {
        check(cpu.step() == 1 && cpu.state().a == values[i] && cpu.state().f == flags[i],
              "Rotation sans CB, CPL, SCF ou CCF");
    }
}

std::uint16_t pair_value(const CpuState& state, unsigned index) {
    switch (index) {
    case 0: return static_cast<std::uint16_t>(state.b * 256 + state.c);
    case 1: return static_cast<std::uint16_t>(state.d * 256 + state.e);
    case 2: return static_cast<std::uint16_t>(state.h * 256 + state.l);
    default: return state.sp;
    }
}

void word_arithmetic() {
    for (unsigned index = 0; index < 4; ++index) {
        const auto ld = static_cast<std::uint8_t>(1 + index * 16);
        const auto inc = static_cast<std::uint8_t>(3 + index * 16);
        const auto dec = static_cast<std::uint8_t>(11 + index * 16);
        const auto add = static_cast<std::uint8_t>(9 + index * 16);
        const std::array<std::uint8_t, 10> program{
            0xaf, ld, 0xff, 0xff, inc, dec, 0x21, 1, 0, add
        };
        const auto rom = rom_with(program);
        InterruptController interrupts;
        Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
        Cpu cpu(bus, interrupts);
        static_cast<void>(cpu.step());
        check(cpu.step() == 3 && pair_value(cpu.state(), index) == 0xffff, "LD r16");
        check(cpu.step() == 2 && pair_value(cpu.state(), index) == 0, "INC r16 débordement");
        check(cpu.step() == 2 && pair_value(cpu.state(), index) == 0xffff, "DEC r16 débordement");
        check(cpu.state().f == 0x80, "INC/DEC r16 conserve les drapeaux");
        static_cast<void>(cpu.step());
        check(cpu.step() == 2 && pair_value(cpu.state(), 2) == (index == 2 ? 2 : 0), "ADD HL,r16");
        check(cpu.state().f == (index == 2 ? 0x80 : 0xb0), "ADD HL drapeaux");
    }
}

void signed_sp() {
    struct Case { std::uint16_t sp; std::uint8_t offset; std::uint16_t result; std::uint8_t flags; };
    constexpr std::array cases{
        Case{0xffff, 1, 0, 0x30}, Case{0, 0xff, 0xffff, 0},
        Case{0x0001, 0xff, 0, 0x30}, Case{0x00f0, 0x10, 0x0100, 0x10},
        Case{0x000f, 1, 0x0010, 0x20}, Case{0xff80, 0x80, 0xff00, 0x10}
    };
    for (const auto& test : cases) {
        for (const auto opcode : {0xe8, 0xf8}) {
            const std::array<std::uint8_t, 6> program{
                0xaf, 0x31, static_cast<std::uint8_t>(test.sp),
                static_cast<std::uint8_t>(test.sp >> 8), static_cast<std::uint8_t>(opcode), test.offset
            };
            const auto rom = rom_with(program);
            InterruptController interrupts;
            Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
            Cpu cpu(bus, interrupts);
            static_cast<void>(cpu.step());
            static_cast<void>(cpu.step());
            check(cpu.step() == (opcode == 0xe8 ? 4u : 3u), "SP+e8 cycles");
            check(cpu.state().sp == (opcode == 0xe8 ? test.result : test.sp), "SP+e8 SP");
            check(pair_value(cpu.state(), 2) == (opcode == 0xf8 ? test.result : 0), "SP+e8 HL");
            check(cpu.state().f == test.flags, "SP+e8 drapeaux");
        }
    }
}

void indirect_loads() {
    constexpr std::array<std::uint8_t, 37> program{
        0x01, 0x00, 0xc0, 0x11, 0x01, 0xc0, 0x21, 0x02, 0xc0,
        0x3e, 0x41, 0x02, 0x12, 0x22, 0x32, 0x0a, 0x1a, 0x2a, 0x3a,
        0x31, 0x34, 0x12, 0x08, 0x04, 0xc0, 0xf9,
        0x0e, 0x80, 0xe2, 0xaf, 0xf2, 0xe0, 0x81, 0xaf, 0xf0, 0x81, 0x00
    };
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, interrupts);
    for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
    for (int i = 0; i < 4; ++i) check(cpu.step() == 2, "LD indirect écriture cycles");
    for (unsigned index = 0; index < 4; ++index)
        check(bus.peek(static_cast<std::uint16_t>(0xc000 + index)) == 0x41, "LD indirect mémoire");
    check(pair_value(cpu.state(), 2) == 0xc002, "HL après écritures HLI/HLD");
    for (int i = 0; i < 4; ++i) {
        check(cpu.step() == 2 && cpu.state().a == 0x41, "LD indirect lecture");
    }
    check(pair_value(cpu.state(), 2) == 0xc002, "HL après lectures HLI/HLD");
    static_cast<void>(cpu.step());
    check(cpu.step() == 5 && bus.peek(0xc004) == 0x34 && bus.peek(0xc005) == 0x12, "LD [n16],SP");
    check(cpu.step() == 2 && cpu.state().sp == 0xc002, "LD SP,HL");
    static_cast<void>(cpu.step());
    check(cpu.step() == 2 && bus.peek(0xff80) == 0x41, "LDH [C],A");
    static_cast<void>(cpu.step());
    check(cpu.step() == 2 && cpu.state().a == 0x41, "LDH A,[C]");
    check(cpu.step() == 3 && bus.peek(0xff81) == 0x41, "LDH [n8],A");
    static_cast<void>(cpu.step());
    check(cpu.step() == 3 && cpu.state().a == 0x41, "LDH A,[n8]");
}

void stack_pairs() {
    for (unsigned index = 0; index < 4; ++index) {
        const std::array<std::uint8_t, 11> program{
            0x31, 0xfe, 0xff, 0x3e, 0x12, 0x37,
            static_cast<std::uint8_t>(index == 3 ? 0x01 : 1 + index * 16), 0x67, 0x89,
            static_cast<std::uint8_t>(5 + 0xc0 + index * 16),
            static_cast<std::uint8_t>(1 + 0xc0 + index * 16)
        };
        const auto rom = rom_with(program);
        InterruptController interrupts;
        Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
        Cpu cpu(bus, interrupts);
        for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
        check(cpu.step() == 4 && cpu.state().sp == 0xfffc, "PUSH cycles et SP");
        check(bus.peek(0xfffc) == (index == 3 ? 0x10 : 0x67) &&
              bus.peek(0xfffd) == (index == 3 ? 0x12 : 0x89), "PUSH ordre des octets");
        bus.write_mcycle(0xfffc, 0x5f);
        bus.write_mcycle(0xfffd, 0xab);
        check(cpu.step() == 3 && cpu.state().sp == 0xfffe, "POP cycles et SP");
        if (index == 3) check(cpu.state().a == 0xab && cpu.state().f == 0x50, "POP AF masque F");
        else check(pair_value(cpu.state(), index) == 0xab5f && cpu.state().f == 0x10, "POP paire");
    }
}

void conditional_flow() {
    for (unsigned cond = 0; cond < 4; ++cond) {
        for (const bool taken : {false, true}) {
            const bool set = taken == ((cond & 1u) != 0);
            const bool z = cond < 2 && set;
            const bool carry = cond >= 2 && set;
            for (unsigned kind = 0; kind < 4; ++kind) {
                constexpr std::array<unsigned, 4> opcodes{0x20, 0xc2, 0xc4, 0xc0};
                const std::array<std::uint8_t, 10> program{
                    0x31, 0xfc, 0xff, 0x3e, 1,
                    static_cast<std::uint8_t>(z ? 0xaf : 0xb7),
                    static_cast<std::uint8_t>(carry ? 0x37 : 0x00),
                    static_cast<std::uint8_t>(opcodes[kind] + cond * 8), 0x20, 0x01
                };
                const auto rom = rom_with(program);
                InterruptController interrupts;
                Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
                Cpu cpu(bus, interrupts);
                bus.write_mcycle(0xfffc, 0x34);
                bus.write_mcycle(0xfffd, 0x12);
                for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
                constexpr std::array<unsigned, 4> yes{3, 4, 6, 5};
                constexpr std::array<unsigned, 4> no{2, 3, 3, 2};
                constexpr std::array<std::uint16_t, 4> targets{0x129, 0x120, 0x120, 0x1234};
                constexpr std::array<std::uint16_t, 4> next{0x109, 0x10a, 0x10a, 0x108};
                check(cpu.step() == (taken ? yes[kind] : no[kind]), "Saut conditionnel cycles");
                check(cpu.state().pc == (taken ? targets[kind] : next[kind]), "Saut conditionnel PC");
                const auto sp = taken && kind == 2 ? 0xfffa : taken && kind == 3 ? 0xfffe : 0xfffc;
                check(cpu.state().sp == sp, "Saut conditionnel SP");
                if (taken && kind == 2)
                    check(bus.peek(0xfffa) == 0x0a && bus.peek(0xfffb) == 1, "CALL conditionnel pile");
            }
        }
    }
}

void unconditional_flow() {
    constexpr std::array<std::uint8_t, 12> program{
        0x31, 0xfe, 0xff, 0xcd, 0x20, 0x01, 0x18, 2, 0xd3, 0xd3, 0xc3, 0x30
    };
    auto rom = rom_with(program);
    rom[0x10c] = 1;
    rom[0x120] = 0xc9;
    rom[0x130] = 0x21;
    rom[0x131] = 0x40;
    rom[0x132] = 1;
    rom[0x133] = 0xe9;
    InterruptController interrupts;
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, interrupts);
    static_cast<void>(cpu.step());
    check(cpu.step() == 6 && cpu.state().pc == 0x120 && cpu.state().sp == 0xfffc, "CALL");
    check(bus.peek(0xfffc) == 6 && bus.peek(0xfffd) == 1, "CALL pile");
    check(cpu.step() == 4 && cpu.state().pc == 0x106 && cpu.state().sp == 0xfffe, "RET");
    check(cpu.step() == 3 && cpu.state().pc == 0x10a, "JR");
    check(cpu.step() == 4 && cpu.state().pc == 0x130, "JP");
    static_cast<void>(cpu.step());
    check(cpu.step() == 1 && cpu.state().pc == 0x140, "JP HL");
    for (unsigned i = 0; i < 8; ++i) {
        const std::array<std::uint8_t, 4> rst{0x31, 0xfe, 0xff, static_cast<std::uint8_t>(0xc7 + i * 8)};
        const auto rst_rom = rom_with(rst);
        InterruptController irq;
        Bus memory(rst_rom, irq, Cartridge::ImageKind::synthetic);
        Cpu core(memory, irq);
        static_cast<void>(core.step());
        check(core.step() == 4 && core.state().pc == i * 8 && core.state().sp == 0xfffc, "RST");
        check(memory.peek(0xfffc) == 4 && memory.peek(0xfffd) == 1, "RST pile");
    }
}

void decimal_adjust() {
    const auto bcd = [](int value) {
        return static_cast<std::uint8_t>(16 * (value / 10) + value % 10);
    };
    for (int lhs = 0; lhs < 100; ++lhs) {
        for (int rhs = 0; rhs < 100; ++rhs) {
            for (const bool subtract : {false, true}) {
                for (const bool carry : {false, true}) {
                    const std::array<std::uint8_t, 6> program{
                        static_cast<std::uint8_t>(carry ? 0x37 : 0), 0x3e, bcd(lhs),
                        static_cast<std::uint8_t>(subtract ? 0xde : 0xce), bcd(rhs), 0x27
                    };
                    const auto rom = rom_with(program);
                    InterruptController irq;
                    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
                    Cpu cpu(bus, irq);
                    for (int i = 0; i < 3; ++i) static_cast<void>(cpu.step());
                    const int raw = lhs + (subtract ? -rhs - carry : rhs + carry);
                    const int result = (raw + 200) % 100;
                    const auto flags = static_cast<std::uint8_t>((result == 0 ? 0x80 : 0) |
                        (subtract ? 0x40 : 0) | (raw < 0 || raw > 99 ? 0x10 : 0));
                    check(cpu.step() == 1 && cpu.state().a == bcd(result) && cpu.state().f == flags,
                          "DAA addition/soustraction BCD");
                }
            }
        }
    }
}

void opcode_coverage() {
    constexpr std::array<unsigned, 11> rejected{
        0xd3, 0xdb, 0xdd, 0xe3, 0xe4, 0xeb, 0xec, 0xed, 0xf4, 0xfc, 0xfd
    };
    for (unsigned opcode = 0; opcode < 256; ++opcode) {
        const std::array<std::uint8_t, 17> program{
            0x01, 0x80, 0xc0, 0x11, 0x00, 0xc1, 0x21, 0x00, 0xc2,
            0x31, 0xfc, 0xff, 0x3e, 0x40,
            static_cast<std::uint8_t>(opcode), 0x80, 0xc0
        };
        const auto rom = rom_with(program);
        InterruptController irq;
        Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
        Cpu cpu(bus, irq);
        for (int i = 0; i < 5; ++i) static_cast<void>(cpu.step());
        bool refused = false;
        try {
            static_cast<void>(cpu.step());
        } catch (const std::runtime_error&) {
            refused = true;
        }
        if (refused != (std::find(rejected.begin(), rejected.end(), opcode) != rejected.end())) {
            std::cerr << "Opcode principal " << opcode << '\n';
            check(false, "Couverture des opcodes principaux");
        }
    }
}

void halt_wake() {
    for (const bool ime : {false, true}) {
        const std::array<std::uint8_t, 7> program{
            0x31, 0xfe, 0xff, static_cast<std::uint8_t>(ime ? 0xfb : 0x00), 0x00, 0x76, 0x04
        };
        auto rom = rom_with(program);
        rom[0x40] = 0xd9;
        InterruptController irq;
        Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
        Cpu cpu(bus, irq);
        irq.set_enable(1);
        for (int i = 0; i < 3; ++i) static_cast<void>(cpu.step());
        check(cpu.step() == 1 && cpu.state().halted && cpu.state().pc == 0x106, "HALT entrée");
        irq.request(2); // Requête non activée.
        for (int i = 0; i < 3; ++i)
            check(cpu.step() == 1 && cpu.state().halted && cpu.state().pc == 0x106, "HALT attente");
        irq.request(1);
        check(cpu.step() == (ime ? 5u : 1u) && !cpu.state().halted, "HALT réveil");
        if (ime) {
            check(cpu.state().pc == 0x40 && bus.peek(0xfffc) == 6 && bus.peek(0xfffd) == 1,
                  "HALT réveil IRQ pile");
            check(cpu.step() == 4 && cpu.state().pc == 0x106, "HALT RETI");
            check(cpu.step() == 1 && cpu.state().b == 1, "HALT instruction après RETI");
        } else {
            check(cpu.state().pc == 0x107 && cpu.state().b == 1 && irq.pending() == 1,
                  "HALT réveil sans acquittement");
        }
    }
}

void halt_bug_cases() {
    constexpr std::array<std::uint8_t, 4> program{0x76, 0x06, 0x12, 0x00};
    const auto rom = rom_with(program);
    InterruptController irq;
    irq.set_enable(1);
    irq.request(1);
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    check(cpu.step() == 1 && cpu.state().halt_bug && !cpu.state().halted && cpu.state().pc == 0x101,
          "HALT bug armé");
    check(cpu.step() == 2 && !cpu.state().halt_bug && cpu.state().b == 6 && cpu.state().pc == 0x102,
          "HALT bug seul fetch opcode sans incrément");
    constexpr std::array<std::uint8_t, 6> rst{0x31, 0xfe, 0xff, 0x76, 0xc7, 0x00};
    const auto rst_rom = rom_with(rst);
    Bus rst_bus(rst_rom, irq, Cartridge::ImageKind::synthetic);
    Cpu rst_cpu(rst_bus, irq);
    static_cast<void>(rst_cpu.step());
    static_cast<void>(rst_cpu.step());
    check(rst_cpu.step() == 4 && rst_cpu.state().pc == 0 &&
          rst_bus.peek(0xfffc) == 4 && rst_bus.peek(0xfffd) == 1, "HALT bug RST retourne sur RST");

    constexpr std::array<std::uint8_t, 6> ei_program{0x31, 0xfe, 0xff, 0xfb, 0x76, 0x00};
    auto ei_rom = rom_with(ei_program);
    ei_rom[0x40] = 0xd9;
    Bus ei_bus(ei_rom, irq, Cartridge::ImageKind::synthetic);
    Cpu ei_cpu(ei_bus, irq);
    static_cast<void>(ei_cpu.step());
    static_cast<void>(ei_cpu.step());
    check(ei_cpu.step() == 1 && ei_cpu.state().ime && ei_cpu.state().halt_bug, "EI HALT");
    check(ei_cpu.step() == 5 && ei_cpu.state().pc == 0x40 && !ei_cpu.state().halt_bug &&
          ei_bus.peek(0xfffc) == 4 && ei_bus.peek(0xfffd) == 1, "EI HALT retour sur HALT");
    check(ei_cpu.step() == 4 && ei_cpu.state().pc == 0x104, "EI HALT RETI");
    check(ei_cpu.step() == 1 && ei_cpu.state().halted, "EI HALT réexécuté");
}

void joypad_matrix() {
    constexpr std::array<std::uint8_t, 0> program{};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    check(bus.peek(0xff00) == 0xff, "JOYP aucune rangée");
    bus.set_buttons(0x21); // droite et B.
    check(bus.peek(0xff00) == 0xff && irq.flags() == 0xe0, "JOYP rangées non sélectionnées");
    bus.write_mcycle(0xff00, 0x20);
    check(bus.peek(0xff00) == 0xee && irq.flags() == 0xf0, "JOYP direction et IRQ");
    irq.set_flags(0);
    bus.write_mcycle(0xff00, 0x10);
    check(bus.peek(0xff00) == 0xdd && irq.flags() == 0xf0, "JOYP actions et IRQ");
    irq.set_flags(0);
    bus.write_mcycle(0xff00, 0);
    check(bus.peek(0xff00) == 0xcc && irq.flags() == 0xf0, "JOYP deux rangées");
    irq.set_flags(0);
    bus.set_buttons(0x21);
    check(irq.flags() == 0xe0, "JOYP pas de nouvelle chute");
    bus.set_buttons(0);
    check(bus.peek(0xff00) == 0xcf && irq.flags() == 0xe0, "JOYP relâchement sans IRQ");
}

void stop_wake() {
    constexpr std::array<std::uint8_t, 3> program{0x10, 0x00, 0x04};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    bus.write_mcycle(0xff00, 0x20);
    bus.set_buttons(1);
    bus.set_buttons(0); // Ne pas réveiller STOP avec un ancien appui.
    irq.set_flags(0);
    check(cpu.step() == 1 && cpu.state().stopped && cpu.state().pc == 0x102, "STOP entrée et padding");
    const auto dots = bus.dots();
    const auto cycles = bus.mcycles();
    check(cpu.step() == 0 && cpu.state().stopped, "STOP attente");
    bus.set_buttons(0x10); // Bouton A non sélectionné.
    check(cpu.step() == 0 && cpu.state().stopped && bus.dots() == dots && bus.mcycles() == cycles,
          "STOP pas de réveil par rangée non sélectionnée");
    bus.set_buttons(0x11);
    check(cpu.step() == 1 && !cpu.state().stopped && cpu.state().b == 1 &&
          cpu.state().pc == 0x103 && irq.flags() == 0xf0, "STOP réveil sur ligne basse");
}

void stop_atypical(bool doubled, bool held, bool pending, bool armed) {
    constexpr std::array<std::uint8_t, 3> program{0x10, 0x04, 0x0c};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    std::array<std::uint8_t, Bus::clock_snapshot_size> clock{};
    check(bus.export_clock_state(clock), "Export horloges STOP");
    clock[19] = doubled ? 1 : 0;
    clock[22] = 1; // DIV=$0100.
    check(bus.import_clock_state(clock), "Vitesse et DIV STOP");
    bus.write_mcycle(0xff00, 0x20);
    if (held) bus.set_buttons(1);
    bus.write_mcycle(0xff4d, armed ? 1 : 0);
    irq.set_enable(1);
    irq.set_flags(pending ? 1 : 4); // Une IRQ masquée ne compte pas.
    const auto dots = bus.dots();
    std::optional<std::uint8_t> opcode;
    check(cpu.step(&opcode) == 1 && opcode == 0x10 &&
          bus.dots() - dots == (doubled ? 2u : 4u), "STOP atypique un M-cycle");
    check(cpu.state().pc == (pending ? 0x101 : 0x102) &&
          cpu.state().stopped == !held && cpu.state().halted == (held && !pending) &&
          !cpu.state().halt_bug && !bus.speed_switching(), "Taille et mode STOP atypique");
    check(bus.peek(0xff04) == (held ? 1 : 0) &&
          (bus.peek(0xff4d) & 1) == (armed ? 1 : 0) &&
          irq.flags() == (pending ? 0xe1 : 0xe4), "DIV, KEY1 et IF STOP atypique");

    if (!held) {
        check(cpu.step() == 0 && !cpu.state().halted, "STOP réel attend JOYP malgré IRQ");
        bus.set_buttons(1);
    } else if (!pending) {
        check(cpu.step() == 1 && cpu.state().halted, "STOP transformé en HALT attend IRQ");
        irq.request(1);
    }
    check(cpu.step() == 1 && !cpu.state().stopped && !cpu.state().halted &&
          cpu.state().pc == (pending ? 0x102 : 0x103) &&
          cpu.state().b == (pending ? 1 : 0) && cpu.state().c == (pending ? 0 : 1),
          "STOP reprise à la bonne adresse");
}

void speed_switch_pending(bool doubled) {
    constexpr std::array<std::uint8_t, 7> program{0x31, 0xfe, 0xff, 0x10, 0x04, 0xfb, 0x00};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    check(cpu.step() == 3, "Préparation pile KEY1/IRQ");
    bus.write_mcycle(0xff4d, 1);
    std::array<std::uint8_t, Bus::clock_snapshot_size> clock{};
    check(bus.export_clock_state(clock), "Export horloges KEY1/IRQ");
    clock[19] = doubled ? 3 : 2;
    clock[21] = 0x20; clock[22] = 1; // DIV=$0120, entrée timer bit 5 haute.
    clock[23] = 0x20; clock[25] = 6;
    check(bus.import_clock_state(clock), "Préparation DIV/TIMA KEY1/IRQ");
    irq.set_enable(1);
    irq.request(1);
    const auto dots = bus.dots();
    std::optional<std::uint8_t> opcode;
    check(cpu.step(&opcode) == 1 && opcode == 0x10 &&
          bus.dots() - dots == (doubled ? 2u : 4u), "Fetch STOP à vitesse initiale");
    check(cpu.state().pc == 0x104 && !cpu.state().stopped && !cpu.state().halted &&
          !cpu.state().ime && !bus.speed_switching() && bus.double_speed() != doubled,
          "STOP d'un octet, transition sans pause avec IME désactivé");
    check(bus.peek(0xff4d) == (doubled ? 0x7e : 0xfe) &&
          bus.peek(0xff04) == 0 && bus.peek(0xff05) == 0x21 && irq.flags() == 0xe1,
          "KEY1 désarmé, DIV reset avec front TIMA, IF conservé");
    const auto after = bus.dots();
    check(cpu.step(&opcode) == 1 && opcode == 0x04 && cpu.state().b == 1 &&
          cpu.state().pc == 0x105 && bus.dots() - after == (doubled ? 4u : 2u),
          "Octet suivant exécuté à nouvelle vitesse");
    check(cpu.step() == 1 && !cpu.state().ime && cpu.step() == 1 && cpu.state().ime,
          "EI différé après transition");
    check(cpu.step(&opcode) == 5 && !opcode && cpu.state().pc == 0x40 &&
          bus.peek(0xfffc) == 7 && bus.peek(0xfffd) == 1 && irq.flags() == 0xe0,
          "IRQ conservée puis servie à nouvelle vitesse");
}

void stop_unsupported() {
    constexpr std::array<std::uint8_t, 3> program{0xfb, 0x10, 0x00};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    bus.write_mcycle(0xff4d, 1);
    irq.set_enable(1);
    irq.request(1);
    check(cpu.step() == 1 && cpu.state().ei_pending, "EI avant STOP atypique");
    bool refused = false;
    try {
        static_cast<void>(cpu.step());
    } catch (const std::runtime_error&) {
        refused = true;
    }
    check(refused && !cpu.state().stopped && !bus.speed_switching() &&
          (bus.peek(0xff4d) & 1) != 0, "STOP KEY1 avec EI/IRQ non modélisé explicitement refusé");
}

void speed_switch() {
    constexpr std::array<std::uint8_t, 6> program{0x10, 0x00, 0x00, 0x10, 0x00, 0x00};
    const auto rom = rom_with(program);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    check(bus.peek(0xff4d) == 0x7e && !bus.double_speed(), "KEY1 initial");
    bus.write_mcycle(0xff4d, 0x80);
    check(bus.peek(0xff4d) == 0x7e, "KEY1 état vitesse lecture seule");
    for (const bool was_double : {false, true}) {
        bus.write_mcycle(0xff4d, 0xff);
        check(bus.peek(0xff4d) == (was_double ? 0xff : 0x7f), "KEY1 armement");
        const auto start = bus.dots();
        check(cpu.step() == 1 && bus.speed_switching() && !cpu.state().stopped &&
              bus.dots() - start == (was_double ? 2u : 4u), "STOP armé");
        const auto pc = cpu.state().pc;
        const auto dots = bus.dots();
        const auto cycles = bus.mcycles();
        for (int i = 0; i < 2049; ++i)
            check(cpu.step() == 0 && bus.speed_switching() && cpu.state().pc == pc &&
                  bus.double_speed() == was_double, "Pause de changement de vitesse");
        check(cpu.step() == 0 && !bus.speed_switching() && bus.double_speed() != was_double,
              "Fin de transition");
        check(bus.dots() - dots == (was_double ? 4100u : 8200u) && bus.mcycles() == cycles,
              "Pause horloge CPU arrêtée et dots écoulés");
        check(bus.peek(0xff4d) == (was_double ? 0x7e : 0xfe), "KEY1 après transition");
        const auto after = bus.dots();
        check(cpu.step() == 1 && bus.dots() - after == (was_double ? 4u : 2u) &&
              cpu.state().pc == pc + 1, "Reprise à nouvelle vitesse");
    }
}

void unsupported_access() {
    constexpr std::array<std::uint8_t, 1> program{0xd3};
    const auto rom = rom_with(program);
    InterruptController interrupts;
    Bus bus(rom, interrupts, Cartridge::ImageKind::synthetic);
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
        static_cast<void>(bus.peek(0xff03));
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
    word_arithmetic();
    signed_sp();
    indirect_loads();
    stack_pairs();
    conditional_flow();
    unconditional_flow();
    decimal_adjust();
    opcode_coverage();
    halt_wake();
    halt_bug_cases();
    joypad_matrix();
    stop_wake();
    for (const bool doubled : {false, true}) {
        for (const bool pending : {false, true}) {
            stop_atypical(doubled, false, pending, false);
            stop_atypical(doubled, true, pending, false);
            stop_atypical(doubled, true, pending, true);
        }
    }
    speed_switch_pending(false);
    speed_switch_pending(true);
    stop_unsupported();
    speed_switch();
    unsupported_access();
    std::cout << "CGB: programme, 33 M-cycles, IRQ, réexécution, matrices 8 bits et CB, 16 bits, pile, contrôle, DAA, couverture, HALT, STOP, JOYP, KEY1 OK\n";
}
