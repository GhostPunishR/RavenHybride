#include "memory/bus.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;
// Plusieurs copies du framebuffer sont comparées en même temps, hors de la pile.
using State = std::vector<std::uint8_t>;
constexpr std::size_t lcd_offset = 2;
constexpr std::size_t palette_offset = lcd_offset + Lcd::snapshot_size;
constexpr std::size_t renderer_offset = 1 + Bus::lcd_palette_snapshot_size;
constexpr std::size_t bg_offset = renderer_offset + 19;
constexpr std::size_t obj_offset = bg_offset + BgFetcher::snapshot_size;
constexpr std::size_t pixels_offset = obj_offset + ObjFetcher::snapshot_size;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const Bus& bus) {
    State bytes(Bus::ppu_snapshot_size);
    check(bus.export_ppu_state(bytes), "Export PPU cohérent");
    return bytes;
}

void setup(Bus& bus) {
    bus.write_mcycle(0xff43, 3);
    bus.write_mcycle(0xff4a, 0);
    bus.write_mcycle(0xff4b, 40);
    bus.write_mcycle(0xff68, 0x82);
    bus.write_mcycle(0xff69, 0x34);
    bus.write_mcycle(0xff69, 0x12);
    bus.write_mcycle(0xff6a, 0x82);
    bus.write_mcycle(0xff6b, 0x67);
    bus.write_mcycle(0xff6b, 0x45);
    for (unsigned i = 0; i < 8; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0x8000 + i * 2), 0xff);
    bus.write_mcycle(0xfe00, 16);
    bus.write_mcycle(0xfe01, 30);
    bus.write_mcycle(0xfe04, 16);
    bus.write_mcycle(0xfe05, 10);
    bus.write_mcycle(0xff41, 0x78);
    bus.write_mcycle(0xff40, 0xf3);
}

void format_and_rejections() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    const auto blank = snapshot(bus);
    check(blank.size() == 46370 && blank[0] == 1 && blank[1] == 1 &&
          blank[lcd_offset] == 1 && blank[palette_offset] == 1 &&
          blank[renderer_offset] == 1 && blank[pixels_offset] == 0xff &&
          blank[pixels_offset + 1] == 0x7f, "Format composé");
    setup(bus);
    for (unsigned i = 0; i < 40; ++i) bus.idle_mcycle();
    const auto valid = snapshot(bus);
    check((bus.peek(0xff41) & 3) == 3 && valid[obj_offset + 1] == 2 &&
          valid[obj_offset + 10] == 10 && valid[obj_offset + 15] == 30, "Dessin et tri OBJ");
    const auto cycles = bus.mcycles(), dots = bus.dots();
    irq.set_flags(0);
    State extra(Bus::ppu_snapshot_size + 1);
    std::fill(extra.begin(), extra.end(), 0xa5);
    const auto sentinel = extra;
    check(!bus.export_ppu_state(extra) && !bus.export_ppu_state(std::span{extra}.first(valid.size() - 1)) &&
          !bus.export_ppu_state({}) && extra == sentinel, "Export taille exacte");
    check(!bus.import_ppu_state(extra) && !bus.import_ppu_state(std::span{extra}.first(valid.size() - 1)) &&
          !bus.import_ppu_state({}), "Import taille exacte");
    for (const auto [offset, value] : std::array<std::array<std::size_t, 2>, 12>{{
        {0, 2}, {1, 2}, {lcd_offset, 2}, {palette_offset, 2},
        {palette_offset + PaletteRam::snapshot_size, 2}, {renderer_offset, 2},
        {renderer_offset + 5, 160}, {renderer_offset + 9, 2},
        {obj_offset + 10, 40}, {obj_offset + 19, valid[obj_offset + 14]},
        {pixels_offset + 1, 0x80}, {valid.size() - 1, 0x80}}}) {
        auto bad = valid;
        bad[offset] = static_cast<std::uint8_t>(value);
        check(!bus.import_ppu_state(bad) && snapshot(bus) == valid &&
              bus.mcycles() == cycles && bus.dots() == dots && irq.flags() == 0xe0, "Rejet atomique PPU");
    }
    auto mixed = valid;
    std::copy_n(blank.begin() + 1, Bus::lcd_palette_snapshot_size, mixed.begin() + 1);
    check(!bus.import_ppu_state(mixed) && snapshot(bus) == valid, "LCD éteint et image active incompatibles");
    check(bus.import_ppu_state(blank) && snapshot(bus) == blank &&
          bus.mcycles() == cycles && bus.dots() == dots && irq.flags() == 0xe0, "Import sans cycle ni IRQ");
    check(bus.import_ppu_state(valid) && snapshot(bus) == valid &&
          irq.flags() == 0xe0, "Restauration complète du dessin");
    auto late = valid;
    late[lcd_offset + 5] = 0xc7; // Dot 455 : impossible de terminer les pixels restants.
    late[lcd_offset + 6] = 1;
    check(!bus.import_ppu_state(late) && snapshot(bus) == valid, "Temps de dessin insuffisant");
    check(bus.import_lcd_palette_state(std::span{blank}.subspan(1, Bus::lcd_palette_snapshot_size)),
          "Sous-bloc isolé LCD");
    auto output = std::span{extra}.first(valid.size());
    check(!bus.export_ppu_state(output) && extra == sentinel, "Export incohérent refusé sans écriture");
    check(bus.import_ppu_state(valid), "Réunir les sous-blocs");
    while ((bus.peek(0xff41) & 3) == 3) bus.idle_mcycle();
    const auto hblank = snapshot(bus);
    auto unfinished = hblank;
    unfinished[renderer_offset + 5] = 159;
    check(!bus.import_ppu_state(unfinished) && snapshot(bus) == hblank, "HBlank sans dernier pixel");
    auto pending = hblank;
    pending[obj_offset + 2] = 0;
    check(!bus.import_ppu_state(pending) && snapshot(bus) == hblank, "HBlank avec OBJ visible non traité");
    bus.write_mcycle(0xff40, 0);
    bus.write_mcycle(0xff40, 0xf3);
    const auto oam = snapshot(bus);
    auto wrong_scan = oam;
    std::copy_n(valid.begin() + static_cast<std::ptrdiff_t>(obj_offset), ObjFetcher::snapshot_size,
                wrong_scan.begin() + static_cast<std::ptrdiff_t>(obj_offset));
    check(!bus.import_ppu_state(wrong_scan) && snapshot(bus) == oam, "Sélection OAM dans le mauvais ordre");
}

void drawing_deadline() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Préparation double vitesse");
    while (bus.speed_switching()) bus.advance_speed_switch();
    bus.write_mcycle(0xff40, 0x91);
    while ((bus.peek(0xff41) & 3u) != 3) bus.idle_mcycle();
    auto valid = snapshot(bus);
    // Prélever un pipeline réel à deux pixels de la fin de ligne.
    while (valid[renderer_offset + 5] < 158) {
        bus.idle_mcycle();
        valid = snapshot(bus);
    }
    check(valid[renderer_offset + 5] == 158, "Deux pixels restants");
    auto edge = valid;
    edge[lcd_offset + 4] = 143;
    edge[lcd_offset + 5] = 0xc6; // Dot 454.
    edge[lcd_offset + 6] = 1;
    edge[renderer_offset + 10] = 0; // Pas de fenêtre en attente.
    State whole(bus.snapshot_size());
    check(bus.export_state(whole), "Export bus avant les refus");
    const auto cycles = bus.mcycles(), dots = bus.dots();
    irq.set_flags(0);
    check(bus.export_state(whole), "État de référence avec IF acquitté");
    constexpr auto ppu_offset = 10 + InterruptController::snapshot_size + Bus::memory_snapshot_size +
        Bus::clock_snapshot_size + Bus::dma_snapshot_size + Bus::joypad_snapshot_size;
    const auto reject = [&](const State& ppu) {
        auto bad_bus = whole;
        std::ranges::copy(ppu, bad_bus.begin() + static_cast<std::ptrdiff_t>(ppu_offset));
        check(!bus.import_ppu_state(ppu) && snapshot(bus) == valid &&
              !bus.import_state(bad_bus) && bus.export_state(bad_bus) && bad_bus == whole &&
              bus.mcycles() == cycles && bus.dots() == dots && irq.flags() == 0xe0,
              "Pipeline impossible refusé atomiquement par PPU et bus");
    };
    auto empty = edge;
    std::fill_n(empty.begin() + static_cast<std::ptrdiff_t>(bg_offset), BgFetcher::snapshot_size, 0);
    empty[bg_offset] = 1; // FIFO vide, phase tile 0 : six dots avant les premiers pixels.
    reject(empty);
    auto warm = edge;
    warm[renderer_offset + 6] = 1;
    reject(warm);
    auto obj = edge;
    obj[obj_offset + 1] = 1;
    obj[obj_offset + 10] = 167;
    obj[obj_offset + 14] = 0; // OBJ visible, fetch non commencé.
    reject(obj);
    auto window = edge;
    window[lcd_offset + 1] |= 0x20;
    window[renderer_offset + 4] = 165;
    window[renderer_offset + 10] = 2;
    reject(window);

    // Les deux derniers pixels réellement disponibles doivent rester acceptés.
    check(bus.import_ppu_state(edge) && snapshot(bus) == edge, "Frontière exacte acceptée");
    auto edge_bus = whole;
    std::ranges::copy(edge, edge_bus.begin() + static_cast<std::ptrdiff_t>(ppu_offset));
    check(bus.import_state(edge_bus) && snapshot(bus) == edge, "Frontière exacte via bus");
    bus.idle_mcycle();
    const auto vblank = snapshot(bus);
    check(bus.peek(0xff44) == 144 && (bus.peek(0xff41) & 3u) == 1 &&
          vblank[renderer_offset + 5] == 160 && bus.export_state(whole),
          "Fin au dernier dot et bus toujours exportable");
}

void live_line() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff43, 7);
    bus.write_mcycle(0xff4b, 80);
    for (unsigned i = 0; i < 10; ++i) {
        bus.write_mcycle(static_cast<std::uint16_t>(0xfe00 + 4 * i), 16);
        bus.write_mcycle(static_cast<std::uint16_t>(0xfe01 + 4 * i), static_cast<std::uint8_t>(8 + 15 * i));
    }
    bus.write_mcycle(0xff40, 0xf3);
    while ((bus.peek(0xff41) & 3u) != 3) bus.idle_mcycle();
    unsigned steps = 0;
    while ((bus.peek(0xff41) & 3u) == 3 && steps < 94) {
        if (steps == 12) bus.write_mcycle(0xff43, 3);
        else if (steps == 20) bus.write_mcycle(0xff4b, 55);
        else bus.idle_mcycle();
        static_cast<void>(snapshot(bus));
        ++steps;
    }
    check((bus.peek(0xff41) & 3u) == 0 && steps < 94, "Ligne réelle avec dix OBJ et écritures en mode 3");
}

void transfer_boundary(Bus& a, Bus& b, InterruptController& irq_a, InterruptController& irq_b) {
    std::array<std::uint8_t, Bus::memory_snapshot_size> memory{};
    std::array<std::uint8_t, Bus::clock_snapshot_size> clocks{};
    std::array<std::uint8_t, Bus::dma_snapshot_size> dma{};
    std::array<std::uint8_t, InterruptController::snapshot_size> irq{};
    const auto ppu = snapshot(a);
    check(a.export_memory_state(memory) && a.export_clock_state(clocks) &&
          a.export_dma_state(dma) && irq_a.export_state(irq), "Export autres blocs");
    check(b.import_memory_state(memory) && b.import_clock_state(clocks) &&
          b.import_dma_state(dma) && irq_b.import_state(irq), "Import autres blocs");
    check(b.import_ppu_state(ppu) && snapshot(b) == ppu &&
          a.dots() == b.dots() && a.mcycles() == b.mcycles() && irq_a.flags() == irq_b.flags(),
          "Reprise sur bus distinct");
}

void replay_frame(bool double_speed) {
    const Rom rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic);
    Bus b(rom, irq_b, Cartridge::ImageKind::synthetic);
    if (double_speed) {
        a.write_mcycle(0xff4d, 1);
        check(a.begin_stop(), "Déclenchement KEY1");
        while (a.speed_switching()) a.advance_speed_switch();
    }
    setup(a);
    // Fenêtres de phase séparées, puis une trame complète avec comparaisons régulières.
    unsigned seen = 0;
    const unsigned steps = 71000u / (double_speed ? 2u : 4u);
    for (unsigned i = 0; i < steps; ++i) {
        const unsigned mode = a.peek(0xff41) & 3u;
        const unsigned bit = 1u << mode;
        if ((seen & bit) == 0 || i % 127 == 0) {
            transfer_boundary(a, b, irq_a, irq_b);
            seen |= bit;
        }
        a.idle_mcycle();
        b.idle_mcycle();
        check(a.peek(0xff41) == b.peek(0xff41) && a.peek(0xff44) == b.peek(0xff44) &&
              irq_a.flags() == irq_b.flags(), "Frontières LCD et IRQ après restauration");
        if (i % 127 == 0 || (a.peek(0xff41) & 3u) != mode)
            check(snapshot(a) == snapshot(b), "État PPU identique après reprise");
    }
    check(seen == 15 && a.frames() == 1 && a.framebuffer() == b.framebuffer(), "Trame et quatre modes");
    // Interrompre le mode 3, conserver son pipeline et reprendre la recherche OAM.
    while ((a.peek(0xff41) & 3u) != 3) a.idle_mcycle();
    for (unsigned i = 0; i < 20; ++i) a.idle_mcycle();
    a.write_mcycle(0xff40, 0);
    transfer_boundary(a, b, irq_a, irq_b);
    check(a.framebuffer().front() == 0x7fff && a.framebuffer().back() == 0x7fff, "LCD éteint");
    a.write_mcycle(0xff40, 0xf3);
    transfer_boundary(a, b, irq_a, irq_b);
    for (unsigned i = 0; i < 200; ++i) {
        a.idle_mcycle();
        b.idle_mcycle();
        check(snapshot(a) == snapshot(b), "Redémarrage LCD, pipeline conservé jusqu'au mode 3");
    }
}

} // namespace

int main() {
    format_and_rejections();
    drawing_deadline();
    live_line();
    replay_frame(false);
    replay_frame(true);
}
