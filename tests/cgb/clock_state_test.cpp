#include "cpu/cpu.hpp"
#include "cartridge_fixture.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;
using Clock = std::array<std::uint8_t, Bus::clock_snapshot_size>;
using TimerState = std::array<std::uint8_t, Timer::snapshot_size>;
using IrqState = std::array<std::uint8_t, InterruptController::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

Clock snapshot(const Bus& bus) {
    Clock bytes{};
    check(bus.export_clock_state(bytes), "Export horloges");
    return bytes;
}

TimerState snapshot(const Timer& timer) {
    TimerState bytes{};
    check(timer.export_state(bytes), "Export timer");
    return bytes;
}

void timer_format() {
    InterruptController irq;
    Timer timer(irq,0x1234);
    timer.write_tma(0x56);
    timer.write_tima(0x78);
    timer.write_tac(4);
    constexpr TimerState expected{1,0x34,0x12,0x79,0x56,4,0};
    check(snapshot(timer) == expected, "Ordre timer et front d'activation");
    std::array<std::uint8_t,8> over{};
    over.fill(0xa5);
    const auto sentinel = over;
    auto under = std::span{over}.first(6);
    check(!timer.export_state(over) && !timer.export_state(under) && over == sentinel &&
          !timer.import_state(over) && !timer.import_state(under) &&
          !timer.import_state({}) && snapshot(timer) == expected, "Tailles timer");
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,5>{{
        {0,2},{5,8},{6,3},{6,1},{6,2}}}) {
        auto bad = expected;
        bad[index] = value;
        check(!timer.import_state(bad) && snapshot(timer) == expected, "Timer refus atomique");
    }
    irq.set_flags(0x10);
    check(timer.import_state(TimerState{1,0xff,0xff,0,1,7,1}) && irq.flags() == 0xf0,
          "Import timer sans IRQ");
    timer.tick_mcycle();
    check(timer.read_tima() == 1 && irq.flags() == 0xf4, "Recharge après reprise");
}

void bus_format() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom,irq,Cartridge::ImageKind::synthetic);
    Clock initial{};
    initial[0] = 1; initial[20] = 1;
    check(snapshot(bus) == initial, "Format initial");
    const auto validated = test::banked_rom(0,0,0);
    Bus boot(validated,irq,Cartridge::ImageKind::validated,Bus::BootProfile::cgb_post_boot);
    auto boot_expected = initial;
    boot_expected[21] = 0x74; boot_expected[22] = 0x26;
    check(snapshot(boot) == boot_expected, "DIV post-boot exact");
    constexpr Clock sample{1,0x08,7,6,5,4,3,2,1,0x10,0x0e,0x0c,0x0a,8,6,4,2,
                           0,0,3,1,0x78,0x56,0x34,0x12,5,0};
    bus.write_mcycle(0xc000,0x99);
    bus.write_mcycle(0xff68,0x80);
    bus.write_mcycle(0xff69,0x65);
    bus.write_mcycle(0xff68,0);
    irq.set_enable(0xff); irq.set_flags(0x1f);
    check(bus.import_clock_state(sample) && snapshot(bus) == sample &&
          bus.mcycles() == 0x0102030405060708ull && bus.dots() == 0x020406080a0c0e10ull &&
          bus.peek(0xff4d) == 0xff && bus.peek(0xff04) == 0x56 && bus.peek(0xff05) == 0x34 &&
          bus.peek(0xc000) == 0x99 && bus.peek(0xff69) == 0x65 &&
          irq.enable() == 0xff && irq.flags() == 0xff, "Compteurs LE et composants indépendants");
    std::array<std::uint8_t,Bus::clock_snapshot_size+1> over{};
    over.fill(0xa5);
    auto under = std::span{over}.first(Bus::clock_snapshot_size-1);
    const auto sentinel = over;
    check(!bus.export_clock_state(over) && !bus.export_clock_state(under) && over == sentinel &&
          !bus.import_clock_state(over) && !bus.import_clock_state(under) &&
          !bus.import_clock_state({}) && snapshot(bus) == sample, "Tailles horloges");
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,7>{{
        {0,2},{9,0x11},{17,1},{18,9},{19,4},{20,2},{25,8}}}) {
        auto bad = sample;
        bad[index] = value;
        if (index >= 20) bad[1] ^= 0xff;
        check(!bus.import_clock_state(bad) && snapshot(bus) == sample, "Refus horloges atomique");
    }
}

void prepare_overflow(Bus& bus) {
    bus.write_mcycle(0xff06,0x42);
    bus.write_mcycle(0xff07,5);
    bus.write_mcycle(0xff04,0);
    bus.write_mcycle(0xff05,0xff);
    for (int i=0; i<3; ++i) bus.idle_mcycle();
}

void reload_replay() {
    const Rom rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
    prepare_overflow(a);
    const auto pending = snapshot(a);
    check(pending[26] == 1 && b.import_clock_state(pending) && irq_b.flags() == 0xe0,
          "Cycle A restauré sans requête");
    a.idle_mcycle(); b.idle_mcycle();
    const auto reloaded = snapshot(a);
    check(reloaded[26] == 2 && snapshot(b) == reloaded && b.peek(0xff05) == 0x42 &&
          irq_b.flags() == 0xe4, "Reprise cycle B avec IRQ");
    TimerState timer_bytes{};
    std::copy(reloaded.begin()+20,reloaded.end(),timer_bytes.begin());
    Timer timer(irq_b);
    check(timer.import_state(timer_bytes), "Restauration pendant cycle B");
    timer.write_tima(0x99);
    check(timer.read_tima() == 0x42, "TIMA ignoré cycle B");
    timer.write_tma(0x65);
    check(timer.read_tima() == 0x65 && timer.read_tma() == 0x65, "TMA recopié cycle B");
    timer.tick_mcycle();
    timer.write_tima(0x37);
    check(timer.read_tima() == 0x37, "Fin du cycle B");
    check(b.import_clock_state(pending), "Retour cycle A");
    irq_b.set_flags(0);
    check(a.import_clock_state(pending), "Retour source cycle A");
    irq_a.set_flags(0);
    a.idle_mcycle(); b.idle_mcycle();
    for (unsigned i=0;i<16;++i) {
        a.idle_mcycle(); b.idle_mcycle();
        check(snapshot(a) == snapshot(b) && irq_a.flags() == irq_b.flags(), "Chronologie timer");
    }
}

void switching_replay() {
    Rom rom{};
    rom[0x100] = 0x10; rom[0x102] = 0x10;
    InterruptController irq_a, irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
    Cpu cpu_a(a,irq_a), cpu_b(b,irq_b);
    for (bool was_double : {false,true}) {
        a.write_mcycle(0xff4d,1);
        check(cpu_a.step() == 1 && a.speed_switching() && a.double_speed() == was_double,
              "Début transition");
        for (int i=0;i<123;++i) check(cpu_a.step() == 0, "Pause initiale");
        const auto saved = snapshot(a);
        std::array<std::uint8_t,Cpu::snapshot_size> cpu_bytes{};
        check(saved[17] == 0x87 && saved[18] == 7 &&
              cpu_a.export_state(cpu_bytes) && cpu_b.import_state(cpu_bytes) &&
              b.import_clock_state(saved) && b.speed_switching(), "Transition partielle restaurée");
        const auto before = b.dots(), cycles = b.mcycles();
        for (int i=0;i<1927;++i) {
            check(cpu_a.step() == 0 && cpu_b.step() == 0 && snapshot(a) == snapshot(b) &&
                  cpu_a.state() == cpu_b.state(), "Rejeu transition");
        }
        check(!b.speed_switching() && b.double_speed() != was_double &&
              b.dots()-before == 1927u*(was_double ? 2u : 4u) && b.mcycles() == cycles &&
              b.peek(0xff04) == 0, "Fin transition au dot attendu");
    }
    const auto before = b.dots();
    check(cpu_a.step() == 1 && cpu_b.step() == 1 && b.dots()-before == 4 &&
          snapshot(a) == snapshot(b), "Reprise vitesse normale");
}
}

int main() {
    timer_format();
    bus_format();
    reload_replay();
    switching_replay();
}
