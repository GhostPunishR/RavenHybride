#include "memory/bus.hpp"
#include "cartridge_fixture.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using State = std::vector<std::uint8_t>;
constexpr std::size_t irq_offset = 10;
constexpr std::size_t memory_offset = irq_offset + InterruptController::snapshot_size;
constexpr std::size_t clock_offset = memory_offset + Bus::memory_snapshot_size;
constexpr std::size_t dma_offset = clock_offset + Bus::clock_snapshot_size;
constexpr std::size_t joy_offset = dma_offset + Bus::dma_snapshot_size;
constexpr std::size_t ppu_offset = joy_offset + Bus::joypad_snapshot_size;
constexpr std::size_t apu_offset = ppu_offset + Bus::ppu_snapshot_size;
constexpr std::size_t serial_offset = apu_offset + Bus::apu_snapshot_size;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const Bus& bus) {
    State bytes(bus.snapshot_size());
    check(bus.export_state(bytes), "Export bus complet");
    return bytes;
}

void configure(Bus& bus) {
    bus.write_mcycle(0x0000, 0x0a);
    bus.write_mcycle(0x2000, 2);
    bus.write_mcycle(0x4000, 0);
    bus.write_mcycle(0xa011, 0x5a);
    bus.write_mcycle(0x4000, 8);
    bus.write_mcycle(0xa000, 37);
    bus.write_mcycle(0x6000, 0);
    bus.write_mcycle(0x6000, 1);
    bus.write_mcycle(0xff70, 5);
    bus.write_mcycle(0xd123, 0xa5);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xc000 + i), static_cast<std::uint8_t>(i + 1));
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0x8100, 0x92);
    bus.write_mcycle(0xff80, 0x21);
    bus.write_mcycle(0xff68, 0x80);
    bus.write_mcycle(0xff69, 0x1f);
    bus.write_mcycle(0xff69, 0x00);
    bus.write_mcycle(0xff00, 0x20);
    bus.set_buttons(1);
    bus.write_mcycle(0xffff, 0x1f);
    bus.write_mcycle(0xff06, 0x43);
    bus.write_mcycle(0xff05, 0xff);
    bus.write_mcycle(0xff07, 0x05);
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff24, 0x77);
    bus.write_mcycle(0xff25, 0x11);
    bus.write_mcycle(0xff11, 0xc0);
    bus.write_mcycle(0xff12, 0xf0);
    bus.write_mcycle(0xff13, 0xff);
    bus.write_mcycle(0xff14, 0x87);
    bus.write_mcycle(0xff40, 0x93);
    bus.write_mcycle(0xff41, 0x38);
    while ((bus.peek(0xff41) & 3) != 3) bus.idle_mcycle();
    bus.write_mcycle(0xff51, 0xc0);
    bus.write_mcycle(0xff52, 0);
    bus.write_mcycle(0xff53, 0);
    bus.write_mcycle(0xff54, 0);
    bus.write_mcycle(0xff55, 0x81);
    bus.write_mcycle(0xff46, 0xc0);
    for (unsigned i = 0; i < 5; ++i) bus.idle_mcycle();
    check((bus.peek(0xff41) & 3) == 3 && bus.peek(0xff55) == 1 && bus.peek(0xfe00) == 1,
          "Dessin, HDMA en attente et OAM DMA en cours");
}

void format_and_rejections() {
    const auto rom = test::banked_rom(2, 0x10, 2);
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a), b(rom, irq_b);
    configure(a);
    const auto saved = snapshot(a);
    check(Bus::fixed_snapshot_size == 112403 && saved.size() == Bus::fixed_snapshot_size + a.cartridge_snapshot_size() &&
          saved[0] == 2 && saved[1] == 0, "Enveloppe et taille dynamique");
    check(saved[irq_offset] == 1 && saved[memory_offset] == 1 && saved[clock_offset] == 1 &&
          saved[dma_offset] == 1 && saved[joy_offset] == 1 && saved[ppu_offset] == 1 &&
          saved[apu_offset] == 1 && saved[serial_offset] == 1 && saved[Bus::fixed_snapshot_size] == 1, "Version de chaque sous-bloc");
    State cart(a.cartridge_snapshot_size());
    check(a.export_cartridge_state(cart) && std::ranges::equal(cart, std::span{saved}.last(cart.size())),
          "Bloc cartouche inchangé en fin d'enveloppe");

    b.write_mcycle(0xc000, 0xee);
    b.write_mcycle(0xff80, 0x99);
    b.write_mcycle(0xffff, 0x80);
    b.write_mcycle(0x0000, 0x0a);
    b.write_mcycle(0xa011, 0x6a);
    const auto before = snapshot(b);
    State extra(saved.size() + 1, 0xa5);
    check(!a.export_state(extra) && !a.export_state({}) &&
          !a.export_state(std::span{extra}.first(saved.size() - 1)) &&
          std::ranges::all_of(extra, [](auto byte) { return byte == 0xa5; }), "Export taille invalide");
    check(!b.import_state(extra) && !b.import_state({}) &&
          !b.import_state(std::span{extra}.first(saved.size() - 1)) && snapshot(b) == before,
          "Import taille invalide");
    for (const auto offset : {std::size_t{0}, std::size_t{1}, std::size_t{2}, irq_offset, memory_offset,
                              clock_offset, dma_offset, joy_offset, ppu_offset, apu_offset, serial_offset, Bus::fixed_snapshot_size}) {
        auto bad = saved;
        bad[offset] ^= 0x80;
        check(!b.import_state(bad) && snapshot(b) == before, "Refus atomique de chaque bloc");
    }
    auto bad = saved;
    bad[0] = 1;
    check(!b.import_state(bad) && snapshot(b) == before, "Version bus v1 refusée");
    bad = saved;
    bad[Bus::fixed_snapshot_size + 4] = 0xff;
    check(!b.import_state(bad) && snapshot(b) == before, "Dernier contrôleur RTC invalide");
    bad = saved;
    bad[clock_offset + 9] ^= 2;
    check(!b.import_state(bad) && snapshot(b) == before, "Phase audio incompatible avec les dots");
    check(b.import_state(saved) && snapshot(b) == saved, "Restauration globale");
    check(b.peek(0xd123) == 0xa5 && b.peek(0x8100) == 0x92 && b.peek(0xa000) == 37 &&
          b.peek(0x4000) == 2 && b.peek(0xff80) == 0x21 && b.peek(0xfe00) == 1 &&
          irq_b.enable() == irq_a.enable() && irq_b.flags() == irq_a.flags(), "Mémoire, RTC, IRQ et DMA restaurés");
}

void identity() {
    auto rom = test::banked_rom(0, 0, 0);
    InterruptController irq;
    Bus source(rom, irq);
    const auto saved = snapshot(source);
    // FNV-1a indépendant sur l'image chargée, en little-endian.
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto byte : rom) hash = (hash ^ byte) * 1099511628211ull;
    for (unsigned i = 0; i < 8; ++i)
        check(saved[2 + i] == static_cast<std::uint8_t>(hash >> (8u * i)), "Empreinte de ROM");
    rom[0x200] ^= 1;
    InterruptController wrong_irq, boot_irq;
    Bus wrong(rom, wrong_irq);
    const auto wrong_before = snapshot(wrong);
    check(!wrong.import_state(saved) && snapshot(wrong) == wrong_before, "Même géométrie, ROM différente");
    rom[0x200] ^= 1;
    Bus boot(rom, boot_irq, Cartridge::ImageKind::validated, Bus::BootProfile::cgb_post_boot);
    const auto boot_before = snapshot(boot);
    check(!boot.import_state(saved) && snapshot(boot) == boot_before && boot.import_state(boot_before),
          "Profil de démarrage distinct et post-boot restaurable");
}

void cartridge_variants() {
    for (const auto type : {std::uint8_t{0x03}, std::uint8_t{0x06}, std::uint8_t{0x1e}}) {
        const auto ram_code = static_cast<std::uint8_t>(type == 6 ? 0 : (type == 0x1e ? 5 : 2));
        const auto rom = test::banked_rom(2, type, ram_code);
        InterruptController irq_a, irq_b;
        Bus a(rom, irq_a), b(rom, irq_b);
        a.write_mcycle(0x0000, 0x0a);
        a.write_mcycle(0x2100, 2);
        if (type == 0x1e) a.write_mcycle(0x4000, 8);
        a.write_mcycle(0xa011, 0x5a);
        const auto saved = snapshot(a);
        check(b.import_state(saved) && snapshot(b) == saved && b.peek(0x4000) == 2 &&
              b.peek(0xa011) == (type == 6 ? 0xfa : 0x5a) &&
              b.rumble_active() == (type == 0x1e), "Tailles MBC1/MBC2/MBC5 et rumble");
        if (type == 6) {
            auto bad = saved;
            bad.back() = 0xff;
            check(!b.import_state(bad) && snapshot(b) == saved, "Dernière cellule MBC2 invalide");
        }
    }
}

void clocks_and_skip() {
    const auto rom = test::banked_rom(0, 0, 0);
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a), b(rom, irq_b);
    while ((a.peek(0xff04) & 0x10) == 0) a.idle_mcycle();
    a.write_mcycle(0xff26, 0x80);
    auto saved = snapshot(a);
    check(saved[apu_offset + 5] == 3, "Front DIV ignoré en attente");
    auto bad = saved;
    bad[clock_offset + 22] &= 0xef;
    const auto before = snapshot(b);
    check(!b.import_state(bad) && snapshot(b) == before, "Front ignoré sans DIV haut");
    std::array<std::uint8_t, Bus::clock_snapshot_size> clock{};
    check(a.export_clock_state(clock), "Horloge avant désynchronisation");
    auto altered = clock;
    altered[9] ^= 2;
    check(a.import_clock_state(altered), "Import indépendant des horloges");
    State output(saved.size(), 0xa5);
    check(!a.export_state(output) && std::ranges::all_of(output, [](auto byte) { return byte == 0xa5; }),
          "Refus d'export global incohérent");
    check(a.import_clock_state(clock) && snapshot(a) == saved, "Retour à la cohérence");
    a.write_mcycle(0xff4d, 1);
    check(a.begin_stop(), "Début KEY1");
    for (unsigned i = 0; i < 17; ++i) a.advance_speed_switch();
    saved = snapshot(a);
    check(b.import_state(saved) && b.speed_switching() && snapshot(b) == saved, "Reprise pendant KEY1");
    bad = saved;
    bad[clock_offset + 21] = 4;
    check(!b.import_state(bad) && snapshot(b) == saved, "DIV non nul pendant KEY1");
    check(a.export_clock_state(clock), "Horloge pendant KEY1");
    altered = clock;
    altered[22] = 0x10;
    check(a.import_clock_state(altered) && !a.export_state(output) && a.import_clock_state(clock),
          "Refus d'export avec DIV non nul pendant KEY1");
    while (a.speed_switching()) {
        a.advance_speed_switch(); b.advance_speed_switch();
    }
    check(b.double_speed() && snapshot(a) == snapshot(b), "Fin KEY1 identique");
}

void continuation(bool doubled) {
    const auto rom = test::banked_rom(2, 0x10, 2);
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a), b(rom, irq_b);
    if (doubled) {
        a.write_mcycle(0xff4d, 1);
        check(a.begin_stop(), "Préparation double vitesse");
        while (a.speed_switching()) a.advance_speed_switch();
    }
    configure(a);
    const auto saved = snapshot(a);
    check(b.import_state(saved) && snapshot(b) == saved, "Reprise à mi-dessin et DMA");
    for (unsigned i = 0; i < (doubled ? 40000u : 20000u); ++i) {
        a.idle_mcycle(); b.idle_mcycle();
        if (i % 257 == 0) check(snapshot(a) == snapshot(b), "État identique pendant la reprise");
    }
    check(snapshot(a) == snapshot(b) && a.frames() > 0 && a.frames() == b.frames() &&
          a.framebuffer() == b.framebuffer() && a.peek(0xff55) == 0xff &&
          a.peek(0xfe9f) == 160 && a.peek(0x8000) == 1 && a.peek(0x801f) == 32,
          "Trame, HDMA et OAM DMA terminés");
    std::array<FilteredStereoLevel, StereoSampler::capacity> x{}, y{};
    const auto count = a.read_audio_samples(x);
    check(count > 0 && count == b.read_audio_samples(y) && x == y && a.take_stop_wake() && b.take_stop_wake(),
          "Flux sonore et réveil identiques");
    check(snapshot(a) == snapshot(b), "État après consommation");
}
} // namespace

int main() {
    format_and_rejections();
    identity();
    cartridge_variants();
    clocks_and_skip();
    continuation(false);
    continuation(true);
}
