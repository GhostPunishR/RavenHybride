#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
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
void tick(Bus& bus, unsigned count) {
    for (unsigned i = 0; i < count; ++i) bus.idle_mcycle();
}

void divider_and_frequencies() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    check(bus.peek(0xff04) == 0 && bus.peek(0xff07) == 0xf8, "DIV/TAC init");
    tick(bus, 63);
    check(bus.peek(0xff04) == 0, "DIV avant 64 M-cycles");
    tick(bus, 1);
    check(bus.peek(0xff04) == 1 && bus.peek(0xff05) == 0, "DIV indépendant de TAC");
    tick(bus, 16320);
    check(bus.peek(0xff04) == 0, "DIV débordement 16 bits");
    constexpr std::array<unsigned, 4> periods{256, 4, 16, 64};
    for (unsigned mode = 0; mode < periods.size(); ++mode) {
        Bus clock(rom, irq, Cartridge::ImageKind::synthetic);
        clock.write_mcycle(0xff07, static_cast<std::uint8_t>(0xfc | mode));
        clock.write_mcycle(0xff04, 0xab);
        clock.write_mcycle(0xff05, 0);
        tick(clock, periods[mode] - 2);
        check(clock.peek(0xff05) == 0, "TIMA avant front");
        tick(clock, 1);
        check(clock.peek(0xff05) == 1 && clock.peek(0xff07) == (0xfc | mode), "TIMA fréquence");
        tick(clock, periods[mode]);
        check(clock.peek(0xff05) == 2, "TIMA période suivante");
    }
}

void cgb_edges() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff07, 5); // DIV=4, bit 3 bas.
    bus.idle_mcycle(); // DIV=8.
    bus.write_mcycle(0xff04, 0xff); // DIV=12 avant reset.
    check(bus.peek(0xff04) == 0 && bus.peek(0xff05) == 1, "DIV reset front descendant");

    bus.idle_mcycle(); // DIV=4.
    bus.idle_mcycle(); // DIV=8.
    bus.write_mcycle(0xff07, 6); // DIV=12, bit 3 haut vers bit 5 bas.
    check(bus.peek(0xff05) == 2, "TAC changement de source");
    bus.write_mcycle(0xff07, 5); // DIV=16.
    bus.idle_mcycle(); // DIV=20.
    bus.write_mcycle(0xff07, 1); // DIV=24, désactivation avec bit 3 haut.
    check(bus.peek(0xff05) == 2, "CGB désactivation sans tick");
    bus.write_mcycle(0xff07, 5); // DIV=28, activation avec bit 3 haut.
    check(bus.peek(0xff05) == 3, "CGB variante activation sur entrée haute");
}

// Place DIV à 4 et TIMA à FF, trois M-cycles avant le prochain front.
void prepare_overflow(Bus& bus) {
    bus.write_mcycle(0xff06, 0x42);
    bus.write_mcycle(0xff07, 5);
    bus.write_mcycle(0xff04, 0);
    bus.write_mcycle(0xff05, 0xff);
}

void overflow_reload() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    prepare_overflow(bus);
    tick(bus, 2);
    check(bus.peek(0xff05) == 0xff, "TIMA avant débordement");
    tick(bus, 1);
    check(bus.peek(0xff05) == 0 && irq.flags() == 0xe0, "TIMA zéro sans IRQ cycle A");
    tick(bus, 1);
    check(bus.peek(0xff05) == 0x42 && irq.flags() == 0xe4, "TIMA recharge et IRQ cycle B");
    tick(bus, 3);
    check(bus.peek(0xff05) == 0x43, "TIMA période après recharge");
}

void overflow_writes() {
    const Rom rom{};
    for (unsigned kind = 0; kind < 4; ++kind) {
        InterruptController irq;
        Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
        prepare_overflow(bus);
        if (kind == 0) {
            tick(bus, 2);
            bus.write_mcycle(0xff05, 0x19); // Cycle A.
            tick(bus, 1);
            check(bus.peek(0xff05) == 0x19 && irq.flags() == 0xe0, "TIMA écriture annule recharge");
        } else {
            tick(bus, 3);
            if (kind == 1) {
                bus.write_mcycle(0xff05, 0x19); // Cycle B.
                check(bus.peek(0xff05) == 0x42, "TIMA écriture ignorée pendant recharge");
            } else if (kind == 2) {
                bus.write_mcycle(0xff06, 0x19); // Cycle B.
                check(bus.peek(0xff05) == 0x19 && bus.peek(0xff06) == 0x19, "TMA écrit et rechargé");
            } else {
                bus.write_mcycle(0xff07, 0); // Ne doit pas annuler le reload.
                check(bus.peek(0xff05) == 0x42, "TAC ne bloque pas la recharge");
            }
            check(irq.flags() == 0xe4, "IRQ après recharge");
        }
    }
}

void halt_timer_interrupt() {
    Rom rom{};
    constexpr std::array<std::uint8_t, 7> program{0x31, 0xfe, 0xff, 0xfb, 0x00, 0x76, 0x00};
    for (unsigned i = 0; i < program.size(); ++i) rom[0x100 + i] = program[i];
    rom[0x50] = 0xd9;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    irq.set_enable(4);
    for (int i = 0; i < 4; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && cpu.state().ime, "HALT avec timer");
    prepare_overflow(bus);
    for (int i = 0; i < 4; ++i) {
        check(cpu.step() == 1 && cpu.state().halted, "HALT compte le timer");
    }
    check(irq.pending() == 4 && cpu.step() == 5 && cpu.state().pc == 0x50 &&
          !cpu.state().halted, "Timer réveille HALT et déclenche IRQ");
    check(cpu.step() == 4 && cpu.state().pc == 0x106, "Timer RETI");
}

void stop_and_speed_timer() {
    Rom rom{};
    rom[0x100] = 0x10;
    rom[0x102] = 0x10;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    bus.write_mcycle(0xff00, 0x20);
    tick(bus, 64);
    check(bus.peek(0xff04) == 1, "DIV avant STOP");
    check(cpu.step() == 1 && cpu.state().stopped && bus.peek(0xff04) == 0, "STOP reset DIV");
    for (int i = 0; i < 64; ++i)
        check(cpu.step() == 0 && bus.peek(0xff04) == 0, "STOP gèle DIV");
    bus.set_buttons(1);
    bus.set_buttons(0);
    bus.write_mcycle(0xff4d, 1);
    check(cpu.step() == 1 && bus.speed_switching() && bus.peek(0xff04) == 0, "STOP KEY1 reset DIV");
    for (int i = 0; i < 2050; ++i)
        check(cpu.step() == 0 && bus.peek(0xff04) == 0, "Transition gèle DIV");
    const auto dots = bus.dots();
    tick(bus, 64);
    check(bus.double_speed() && bus.peek(0xff04) == 1 &&
          bus.dots() - dots == 128, "DIV deux fois plus rapide en dots");
    bus.write_mcycle(0xff07, 5);
    bus.write_mcycle(0xff04, 0);
    bus.write_mcycle(0xff05, 0);
    const auto phase = bus.dots();
    tick(bus, 3);
    check(bus.peek(0xff05) == 1 && bus.dots() - phase == 6, "TIMA compte le CPU en double vitesse");
}
} // namespace

int main() {
    divider_and_frequencies();
    cgb_edges();
    overflow_reload();
    overflow_writes();
    halt_timer_interrupt();
    stop_and_speed_timer();
    std::cout << "CGB: DIV, fréquences TIMA, fronts CGB, recharge, IRQ, STOP et KEY1 OK\n";
}
