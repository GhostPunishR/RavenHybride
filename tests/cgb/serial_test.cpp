#include "machine/machine.hpp"
#include "cartridge_fixture.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using State = std::vector<std::uint8_t>;
using SerialState = std::array<std::uint8_t, Bus::serial_snapshot_size>;
constexpr auto test_entry = Bus::BootProfile::test_entry;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

auto machine(Bus::BootProfile profile = test_entry) {
    return std::make_unique<Machine>(test::banked_rom(0, 0, 0), Cartridge::ImageKind::validated, profile);
}

SerialState serial_state(const Bus& bus) {
    SerialState result{};
    check(bus.export_serial_state(result), "Export série");
    return result;
}

State snapshot(const Machine& m) {
    State result(m.snapshot_size());
    check(m.export_state(result), "Export machine");
    return result;
}

void idle(Bus& bus, unsigned cycles) {
    for (unsigned i = 0; i < cycles; ++i) bus.idle_mcycle();
}

void set_double_speed(Bus& bus) {
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Préparation KEY1");
    while (bus.speed_switching()) bus.advance_speed_switch();
    check(bus.double_speed(), "Double vitesse");
}

void timing(bool fast, bool doubled, Bus::BootProfile profile = test_entry) {
    auto m = machine(profile);
    auto& bus = m->bus();
    if (doubled) set_double_speed(bus);
    bus.write_mcycle(0xff0f, 0);
    bus.write_mcycle(0xff01, 0x80);
    bus.write_mcycle(0xff02, fast ? 0x83 : 0x81);
    const auto period = fast ? 4u : 128u;
    const auto phase = profile == test_entry ? 0u : 29u;
    const auto first = period - static_cast<unsigned>((bus.mcycles() + phase) % period);
    const auto start = bus.dots();
    check(bus.peek(0xff02) == (fast ? 0xff : 0xfd) && bus.serial_outgoing_bit(), "SC et SB au départ");
    bus.clock_serial_external(false); // L'horloge externe ne commande pas le maître.
    check(bus.peek(0xff01) == 0x80, "Front externe ignoré en interne");
    idle(bus, first - 1);
    check(bus.peek(0xff01) == 0x80 && (bus.peek(0xff0f) & 8) == 0, "Avant le premier front");
    std::uint8_t expected = 0x80;
    for (unsigned i = 0; i < 8; ++i) {
        if (i != 0) idle(bus, period - 1);
        check(bus.peek(0xff01) == expected && (bus.peek(0xff02) & 0x80) != 0 &&
              (bus.peek(0xff0f) & 8) == 0, "Avant chaque front");
        bus.idle_mcycle();
        expected = static_cast<std::uint8_t>((static_cast<unsigned>(expected) << 1) | 1u);
        check(bus.peek(0xff01) == expected && serial_state(bus)[3] == 7u - i, "Décalage SB bit par bit");
    }
    check(bus.peek(0xff01) == 0xff && bus.peek(0xff02) == (fast ? 0x7f : 0x7d) &&
          (bus.peek(0xff0f) & 8) != 0, "Fin de transfert et IRQ");
    check(bus.dots() - start == (first + 7u * period) * (doubled ? 2u : 4u), "Fréquence en dots de base");
    bus.write_mcycle(0xff0f, 0);
    idle(bus, period * 2);
    check((bus.peek(0xff0f) & 8) == 0 && bus.peek(0xff01) == 0xff, "Pas de répétition IRQ");
}

void external_and_restart() {
    auto m = machine();
    auto& bus = m->bus();
    check(bus.peek(0xff01) == 0 && bus.peek(0xff02) == 0x7c, "Etat initial");
    bus.write_mcycle(0xff01, 0xa5);
    bus.write_mcycle(0xff02, 0xfe); // Bits non modifiables ignorés, externe rapide.
    idle(bus, 1024);
    check(bus.peek(0xff02) == 0xfe && bus.peek(0xff01) == 0xa5 &&
          (bus.peek(0xff0f) & 8) == 0, "Attente externe sans câble");
    const auto clock = bus.mcycles();
    constexpr unsigned outgoing = 0xa5, incoming = 0x3c;
    for (unsigned bit = 0; bit < 8; ++bit) {
        check(bus.serial_outgoing_bit() == ((outgoing & (0x80u >> bit)) != 0), "Sortie MSB");
        bus.clock_serial_external((incoming & (0x80u >> bit)) != 0);
        check(((bus.peek(0xff0f) & 8) != 0) == (bit == 7), "IRQ externe au huitième front");
    }
    check(bus.peek(0xff01) == incoming && bus.peek(0xff02) == 0x7e && bus.mcycles() == clock,
          "Réception externe sans cycle CPU");
    bus.clock_serial_external(true);
    check(bus.peek(0xff01) == incoming, "Front externe inactif ignoré");

    bus.write_mcycle(0xff0f, 0);
    bus.write_mcycle(0xff02, 0x83);
    idle(bus, 4);
    check(serial_state(bus)[3] == 7, "Transfert interne commencé");
    bus.write_mcycle(0xff02, 0x03);
    idle(bus, 32);
    check(serial_state(bus)[3] == 0 && (bus.peek(0xff0f) & 8) == 0, "Annulation sans IRQ");
    bus.write_mcycle(0xff02, 0x83);
    idle(bus, 4);
    bus.write_mcycle(0xff01, 0x40);
    check(bus.peek(0xff01) == 0x40, "SB écrit pendant transfert");
    bus.write_mcycle(0xff02, 0x83);
    check(serial_state(bus)[3] == 8 && bus.peek(0xff01) == 0x81, "Le front précède le redémarrage SC");
    const auto phase = bus.mcycles() % 4;
    idle(bus, static_cast<unsigned>(4 - phase));
    check(bus.peek(0xff01) == 0x03 && serial_state(bus)[3] == 7, "Premier front après redémarrage");
}

void phase_and_pause() {
    auto m = machine();
    auto& bus = m->bus();
    idle(bus, 1);
    bus.write_mcycle(0xff01, 0);
    bus.write_mcycle(0xff02, 0x83); // Phase 3.
    bus.write_mcycle(0xff04, 0); // Front série à phase 0 avant reset DIV.
    check(bus.peek(0xff01) == 1, "DIV ne pilote pas la phase série");
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Pause KEY1 en transfert");
    const auto before = serial_state(bus);
    const auto cycles = bus.mcycles();
    while (bus.speed_switching()) bus.advance_speed_switch();
    check(serial_state(bus) == before && bus.mcycles() == cycles, "Horloge série suspendue pendant KEY1");
    idle(bus, 3);
    check(bus.peek(0xff01) == 3, "Phase préservée en double vitesse");

    auto rom = test::banked_rom(0, 0, 0);
    rom[0x100] = 0x10;
    auto stopped = std::make_unique<Machine>(rom, Cartridge::ImageKind::validated, test_entry);
    stopped->bus().write_mcycle(0xff02, 0x81);
    check(stopped->step() == 1 && stopped->cpu_state().stopped, "STOP");
    const auto saved = serial_state(stopped->bus());
    for (unsigned i = 0; i < 200; ++i) check(stopped->step() == 0, "STOP sans temps CPU");
    check(serial_state(stopped->bus()) == saved, "Série interne en STOP");
}

void halt_irq() {
    auto rom = test::banked_rom(0, 0, 0);
    rom[0x100] = 0x76; // HALT, puis INC A.
    rom[0x101] = 0x3c;
    auto m = std::make_unique<Machine>(rom, Cartridge::ImageKind::validated, test_entry);
    auto& bus = m->bus();
    bus.write_mcycle(0xffff, 8);
    bus.write_mcycle(0xff02, 0x83);
    check(m->step() == 1 && m->cpu_state().halted, "HALT avant la fin série");
    for (unsigned i = 0; i < 40 && (bus.peek(0xff0f) & 8) == 0; ++i)
        check(m->step() == 1 && m->cpu_state().halted, "HALT cadence la série");
    check((bus.peek(0xff0f) & 8) != 0 && m->step() == 1 && !m->cpu_state().halted &&
          m->cpu_state().a == 1, "IRQ série réveille HALT même sans IME");

    constexpr std::array<std::uint8_t, 6> program{0x31, 0xfe, 0xff, 0xfb, 0x00, 0x76};
    std::ranges::copy(program, rom.begin() + 0x100);
    rom[0x58] = 0xd9; // RETI
    auto enabled = std::make_unique<Machine>(rom, Cartridge::ImageKind::validated, test_entry);
    auto& enabled_bus = enabled->bus();
    enabled_bus.write_mcycle(0xffff, 8);
    enabled_bus.write_mcycle(0xff02, 0x83);
    check(enabled->step() == 3 && enabled->step() == 1 && enabled->step() == 1 &&
          enabled->step() == 1 && enabled->cpu_state().halted && enabled->cpu_state().ime, "HALT avec IME");
    for (unsigned i = 0; i < 40 && (enabled_bus.peek(0xff0f) & 8) == 0; ++i)
        check(enabled->step() == 1, "Attente IRQ série");
    check(enabled->step() == 5 && enabled->cpu_state().pc == 0x58 &&
          !enabled->cpu_state().ime && (enabled_bus.peek(0xff0f) & 8) == 0, "Vecteur IRQ série");
    check(enabled->step() == 4 && enabled->cpu_state().pc == 0x106 &&
          enabled->cpu_state().ime, "RETI après IRQ série");
}

void state_replay() {
    auto a = machine(), b = machine();
    auto& bus = a->bus();
    bus.write_mcycle(0xff01, 0x12);
    bus.write_mcycle(0xff02, 0x83);
    idle(bus, 7);
    const auto saved_serial = serial_state(bus);
    const auto saved = snapshot(*a);
    const auto before = snapshot(*b);
    check(saved_serial == SerialState{1, 0x4b, 0x83, 6}, "Format série v1 en transfert");
    for (const auto invalid : {SerialState{2, 0, 0, 0}, SerialState{1, 0, 4, 0},
                               SerialState{1, 0, 0x83, 0}, SerialState{1, 0, 0, 1},
                               SerialState{1, 0, 0x83, 9}}) {
        check(!b->bus().import_serial_state(invalid) && snapshot(*b) == before, "Refus codec série atomique");
        auto corrupt = saved;
        constexpr auto offset = Machine::fixed_snapshot_size - Bus::serial_snapshot_size;
        std::ranges::copy(invalid, corrupt.begin() + static_cast<std::ptrdiff_t>(offset));
        check(!b->import_state(corrupt) && snapshot(*b) == before, "Refus machine atomique");
    }
    check(b->bus().import_serial_state(saved_serial) && b->bus().mcycles() == 0 &&
          (b->bus().peek(0xff0f) & 8) == 0, "Import unitaire sans phase ni IRQ");
    check(b->import_state(saved) && snapshot(*b) == saved, "Reprise complète de la phase");
    for (unsigned i = 0; i < 32; ++i) {
        check(a->step() == b->step() && serial_state(bus) == serial_state(b->bus()) &&
              bus.peek(0xff0f) == b->bus().peek(0xff0f), "Réexécution série");
    }
    check(bus.peek(0xff01) == 0xff && (bus.peek(0xff0f) & 8) != 0 && snapshot(*a) == snapshot(*b),
          "Fin de transfert identique");

    bus.write_mcycle(0xff0f, 0);
    bus.write_mcycle(0xff01, 0x80);
    bus.write_mcycle(0xff02, 0x80);
    bus.clock_serial_external(true);
    bus.clock_serial_external(false);
    check(b->import_state(snapshot(*a)) && serial_state(b->bus())[3] == 6, "Reprise externe");
    for (unsigned bit = 0; bit < 6; ++bit) {
        bus.clock_serial_external((bit & 1u) != 0);
        b->bus().clock_serial_external((bit & 1u) != 0);
    }
    check(snapshot(*a) == snapshot(*b) && bus.peek(0xff01) == 0x95 &&
          (bus.peek(0xff0f) & 8) != 0, "Reprise externe jusqu'à IRQ");
}
}

int main() {
    for (bool fast : {false, true})
        for (bool doubled : {false, true}) timing(fast, doubled);
    timing(false, false, Bus::BootProfile::cgb_post_boot);
    timing(true, false, Bus::BootProfile::cgb_post_boot);
    external_and_restart();
    phase_and_pause();
    halt_irq();
    state_replay();
}
