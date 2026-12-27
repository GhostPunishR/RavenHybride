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
    unsupported_access();
    std::cout << "CGB: programme, 33 M-cycles, IRQ, réexécution et refus OK\n";
}
