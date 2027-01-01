#include "machine/machine.hpp"
#include "cartridge_fixture.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using State = std::vector<std::uint8_t>;
constexpr auto bus_offset = 1 + Cpu::snapshot_size;
static_assert(!std::is_copy_constructible_v<Machine> && !std::is_move_constructible_v<Machine>);

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const Machine& machine) {
    State bytes(machine.snapshot_size());
    check(machine.export_state(bytes), "Export machine");
    return bytes;
}

auto machine(const test::Rom& rom, Bus::BootProfile profile = Bus::BootProfile::test_entry) {
    return std::make_unique<Machine>(rom, Cartridge::ImageKind::validated, profile);
}

void format_and_rejections() {
    auto rom = test::banked_rom(1, 0x03, 2);
    rom[0x100] = 0x3c; // INC A
    auto a = machine(rom), b = machine(rom);
    check(a->step() == 1, "Exécution CPU");
    a->bus().write_mcycle(0x0000, 0x0a);
    a->bus().write_mcycle(0xa000, 0x42);
    a->bus().write_mcycle(0xc000, 0x91);
    a->bus().write_mcycle(0xffff, 0x15);
    const auto saved = snapshot(*a);
    check(Machine::fixed_snapshot_size == 112418 && saved[0] == 2 && saved[1] == 1 &&
          saved[2] == 1 && saved[bus_offset] == 2, "Enveloppe v2, CPU v1");
    State bus_bytes(a->bus().snapshot_size());
    check(a->bus().export_state(bus_bytes) &&
          std::ranges::equal(bus_bytes, std::span{saved}.subspan(bus_offset)), "Bloc bus inchangé");
    b->bus().write_mcycle(0xc000, 0x12);
    const auto before = snapshot(*b);
    auto bad = saved;
    for (auto index : {std::size_t{0}, std::size_t{1}, std::size_t{3}, bus_offset,
                       bus_offset + 2, bus_offset + 10, bus_offset + Bus::fixed_snapshot_size}) {
        bad = saved;
        bad[index] ^= index == 3 ? 1u : 0x80u;
        check(!b->import_state(bad) && snapshot(*b) == before, "Refus atomique de chaque enveloppe");
    }
    bad = saved;
    bad[0] = 1;
    check(!b->import_state(bad) && snapshot(*b) == before, "Version machine v1 refusée");
    bad.push_back(0);
    check(!b->import_state(bad) && !b->import_state(std::span{saved}.first(saved.size() - 1)) &&
          !b->import_state({}) && snapshot(*b) == before, "Refus de taille");
    State output(saved.size() - 1, 0xa5);
    const auto sentinel = output;
    check(!a->export_state(output) && output == sentinel, "Export tronqué sans écriture");
    auto other_rom = rom;
    other_rom[0x200] ^= 1;
    auto different = machine(other_rom);
    auto post_boot = machine(rom, Bus::BootProfile::cgb_post_boot);
    const auto different_before = snapshot(*different), post_boot_before = snapshot(*post_boot);
    check(!different->import_state(saved) && snapshot(*different) == different_before &&
          !post_boot->import_state(saved) && snapshot(*post_boot) == post_boot_before, "ROM et profil");
    check(b->import_state(saved) && snapshot(*b) == saved && b->cpu_state() == a->cpu_state() &&
          b->bus().peek(0xa000) == 0x42 && b->bus().peek(0xc000) == 0x91, "Reprise complète");
}

void sleep_and_switch(bool speed_switch) {
    auto rom = test::banked_rom(0, 0, 0);
    rom[0x100] = 0x10; // STOP, padding, INC A
    rom[0x102] = 0x3c;
    auto a = machine(rom), b = machine(rom);
    a->bus().write_mcycle(0xff00, 0x20);
    if (speed_switch) a->bus().write_mcycle(0xff4d, 1);
    check(a->step() == 1 && a->cpu_state().stopped != speed_switch &&
          a->bus().speed_switching() == speed_switch, "Entrée STOP/KEY1");
    const auto saved = snapshot(*a);
    if (speed_switch) {
        const auto before = snapshot(*b);
        for (auto flag : {2u, 4u, 8u, 16u}) {
            auto bad = saved;
            bad[14] = static_cast<std::uint8_t>(flag);
            check(!b->import_state(bad) && snapshot(*b) == before, "KEY1 refuse HALT/HALT bug/STOP");
        }
    }
    check(b->import_state(saved) && snapshot(*b) == saved, "Reprise STOP/KEY1");
    if (speed_switch) {
        for (unsigned i = 0; i < 2050; ++i)
            check(a->step() == 0 && b->step() == 0, "Pause CPU KEY1");
        check(a->bus().double_speed() && b->bus().double_speed(), "Double vitesse");
    } else {
        check(a->step() == 0 && b->step() == 0, "STOP sans entrée");
        a->bus().set_buttons(1); b->bus().set_buttons(1);
    }
    check(a->step() == 1 && b->step() == 1 && a->cpu_state().a == 1 &&
          snapshot(*a) == snapshot(*b), "Reprise instruction et périphériques");
}

void interrupt_replay() {
    auto rom = test::banked_rom(0, 0, 0);
    constexpr std::array<std::uint8_t, 6> program{0x31, 0xfe, 0xff, 0xfb, 0x00, 0x76};
    std::ranges::copy(program, rom.begin() + 0x100);
    rom[0x50] = 0xd9; // RETI
    auto a = machine(rom), b = machine(rom);
    check(a->step() == 3 && a->step() == 1 && a->cpu_state().ei_pending, "EI différé");
    check(b->import_state(snapshot(*a)) && a->step() == b->step() &&
          snapshot(*a) == snapshot(*b) && a->cpu_state().ime, "Reprise EI");
    check(a->step() == 1 && a->cpu_state().halted, "HALT");
    const auto halted = snapshot(*a);
    check(b->import_state(halted), "Restauration HALT");
    // Les accès unitaires permettent de fabriquer un HALT incompatible avec KEY1.
    b->bus().write_mcycle(0xff4d, 1);
    check(b->bus().begin_stop(), "Construction de la contradiction CPU/KEY1");
    State output(b->snapshot_size(), 0xa5);
    const auto sentinel = output;
    check(!b->export_state(output) && output == sentinel, "Export incohérent refusé sans écriture");
    check(b->import_state(halted), "Retour à HALT cohérent");
    for (auto* m : {a.get(), b.get()}) {
        m->bus().write_mcycle(0xffff, 4);
        m->bus().write_mcycle(0xff0f, 4);
        check(m->step() == 5 && m->cpu_state().pc == 0x50 &&
              !m->cpu_state().halted && m->bus().peek(0xff0f) == 0xe0, "IRQ et pile CPU");
        check(m->step() == 4 && m->cpu_state().pc == 0x106 && m->cpu_state().ime, "RETI");
    }
    check(snapshot(*a) == snapshot(*b), "IRQ restaurée sur le même contrôleur");
}

void frame_replay(bool double_speed) {
    auto rom = test::banked_rom(0, 0, 0);
    rom[0x100] = 0xc3; rom[0x101] = 0x80; rom[0x102] = 0xff; // JP HRAM
    auto a = machine(rom), b = machine(rom);
    auto& bus = a->bus();
    if (double_speed) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) (void)a->step();
        check(bus.double_speed(), "Double vitesse avant trame");
    }
    constexpr std::array<std::uint8_t, 5> loop{0x3c, 0xe0, 0x90, 0x18, 0xfb};
    for (unsigned i = 0; i < loop.size(); ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xff80 + i), loop[i]);
    check(a->step() == 4 && a->cpu_state().pc == 0xff80, "Boucle CPU HRAM");
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff24, 0x77);
    bus.write_mcycle(0xff25, 0x11);
    bus.write_mcycle(0xff12, 0xf0);
    bus.write_mcycle(0xff14, 0x87);
    bus.write_mcycle(0xff40, 0x91);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xc000 + i), static_cast<std::uint8_t>(i + 1));
    while ((bus.peek(0xff41) & 3) != 3) (void)a->step();
    bus.write_mcycle(0xff51, 0xc0);
    bus.write_mcycle(0xff52, 0);
    bus.write_mcycle(0xff53, 0);
    bus.write_mcycle(0xff54, 0);
    bus.write_mcycle(0xff55, 0x81);
    bus.write_mcycle(0xff46, 0xc0);
    check(a->step() > 0 && (bus.peek(0xff41) & 3) == 3 &&
          bus.peek(0xff55) == 1, "CPU pendant dessin, OAM DMA et HDMA");
    check(b->import_state(snapshot(*a)), "Restauration dessin et DMA");
    const auto next_frame = bus.frames() + 1;
    for (unsigned i = 0; bus.frames() < next_frame && i < 80000; ++i) {
        check(a->step() == b->step() && a->cpu_state() == b->cpu_state(), "Rejeu CPU cycle par cycle");
        if (i % 257 == 0) check(snapshot(*a) == snapshot(*b), "Points de contrôle machine");
    }
    check(bus.frames() == next_frame && snapshot(*a) == snapshot(*b), "Trame complète déterministe");
    std::array<FilteredStereoLevel, 1024> audio_a{}, audio_b{};
    const auto count = bus.read_audio_samples(audio_a);
    check(count != 0 && count == b->bus().read_audio_samples(audio_b) &&
          std::ranges::equal(std::span{audio_a}.first(count), std::span{audio_b}.first(count)),
          "Flux audio identique");
}
}

int main() {
    format_and_rejections();
    sleep_and_switch(false);
    sleep_and_switch(true);
    interrupt_replay();
    frame_replay(false);
    frame_replay(true);
}
