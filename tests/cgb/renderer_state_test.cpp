#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, ScanlineRenderer::snapshot_size>;
constexpr std::size_t bg_offset = 19;
constexpr std::size_t obj_offset = bg_offset + BgFetcher::snapshot_size;
constexpr std::size_t pixels_offset = obj_offset + ObjFetcher::snapshot_size;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const ScanlineRenderer& renderer) {
    State bytes{};
    check(renderer.export_state(bytes), "Export moteur de rendu");
    return bytes;
}

State snapshot(const Bus& bus) {
    State bytes{};
    check(bus.export_renderer_state(bytes), "Export via bus");
    return bytes;
}

void color(PaletteRam& palette, unsigned index, std::uint16_t value) {
    palette.write_index(static_cast<std::uint8_t>(0x80u | (index * 2)));
    palette.write_data(static_cast<std::uint8_t>(value), true);
    palette.write_data(static_cast<std::uint8_t>(value >> 8), true);
}

void format_and_rejections() {
    ScanlineRenderer renderer;
    const auto initial = snapshot(renderer);
    check(initial.size() == 46228 && initial[0] == 1 && initial[bg_offset] == 1 &&
          initial[obj_offset] == 1 && initial[pixels_offset] == 0xff &&
          initial[pixels_offset + 1] == 0x7f && initial.back() == 0x7f, "Format initial");
    renderer.write(0xff42, 0xab);
    renderer.write(0xff43, 7);
    renderer.write(0xff4a, 0);
    renderer.write(0xff4b, 1);
    renderer.start_line(0);
    renderer.start_drawing(0xf3);
    const auto valid = snapshot(renderer);
    check(valid[1] == 0xab && valid[2] == 7 && valid[3] == 0 && valid[4] == 1 &&
          valid[5] == 0 && valid[6] == 25 && valid[7] == 0 && valid[8] == 6 &&
          valid[9] == 0 && valid[10] == 3, "Format et fenêtre précoce");
    std::array<std::uint8_t, State{}.size() + 1> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!renderer.export_state(extra) && !renderer.export_state(std::span{extra}.first(valid.size() - 1)) &&
          !renderer.export_state({}) && extra == sentinel, "Export taille exacte");
    check(!renderer.import_state(extra) && !renderer.import_state(std::span{extra}.first(valid.size() - 1)) &&
          !renderer.import_state({}) && snapshot(renderer) == valid, "Import taille exacte");
    for (const auto [index, value] : std::array<std::array<std::size_t, 2>, 14>{{
        {0, 0}, {5, 161}, {6, 26}, {7, 8}, {7, 1}, {8, 8}, {9, 145}, {9, 144}, {10, 4},
        {10, 2}, {bg_offset, 2}, {obj_offset, 2}, {pixels_offset + 1, 0x80},
        {valid.size() - 1, 0xff}}}) {
        auto bad = valid;
        bad[index] = static_cast<std::uint8_t>(value);
        check(!renderer.import_state(bad) && snapshot(renderer) == valid, "Rejet atomique");
    }
    auto wide = valid;
    for (unsigned i = 0; i < 8; ++i) wide[11 + i] = static_cast<std::uint8_t>(i + 1);
    wide[pixels_offset] = 0x34;
    wide[pixels_offset + 1] = 0x12;
    wide[wide.size() - 2] = 0x67;
    wide.back() = 0x45;
    check(renderer.import_state(wide) && renderer.frames() == 0x0807060504030201ull &&
          renderer.framebuffer().front() == 0x1234 && renderer.framebuffer().back() == 0x4567 &&
          snapshot(renderer) == wide, "Compteur 64 bits, ordre RGB555 et roundtrip");
    auto last = wide;
    last[5] = 160;
    last[6] = 0;
    last[8] = 0;
    last[9] = 144;
    check(renderer.import_state(last) && snapshot(renderer) == last, "Dernier pixel de la trame");
    renderer.finish_frame();
    check(renderer.frames() == 0x0807060504030202ull && snapshot(renderer)[9] == 0, "Compteur repris");
}

void replay_lines() {
    ScanlineRenderer a, b;
    ScanlineRenderer::Vram vram{};
    ScanlineRenderer::Oam oam{};
    PaletteRam bg, obj;
    color(bg, 1, 0x1234);
    color(bg, 2, 0x2345);
    color(obj, 3, 0x3456);
    for (unsigned row = 0; row < 8; ++row) {
        vram[0][row * 2] = 0xff;
        vram[0][0x10 + row * 2 + 1] = 0xff;
        vram[0][0x20 + row * 2] = 0xff;
        vram[0][0x20 + row * 2 + 1] = 0xff;
    }
    for (unsigned i = 0; i < 0x400; ++i) vram[0][0x1c00 + i] = 1;
    oam[0] = 16; oam[1] = 10; oam[2] = 2;
    oam[4] = 16; oam[5] = 12; oam[6] = 2;
    a.write(0xff43, 3);
    a.write(0xff4b, 30);
    constexpr std::uint8_t control = 0xf3;
    for (unsigned line = 0; line < 3; ++line) {
        a.start_line(line);
        for (unsigned i = 0; i < 40; ++i) {
            a.scan_object(i, line, control, oam);
            if (i == 0 || i == 39) check(b.import_state(snapshot(a)), "Restauration mode 2");
        }
        a.start_drawing(control);
        bool complete = false;
        for (unsigned dot = 0; dot < 400 && !complete; ++dot) {
            check(b.import_state(snapshot(a)), "Restauration intermédiaire du dessin");
            complete = a.tick_pixel(line, control, vram, bg, obj);
            check(b.tick_pixel(line, control, vram, bg, obj) == complete &&
                  snapshot(a) == snapshot(b), "Reprise au dot près et image identique");
        }
        check(complete, "Ligne terminée");
        check(a.framebuffer()[line * 160] == 0x1234 &&
              a.framebuffer()[line * 160 + 3] == 0x3456 &&
              a.framebuffer()[line * 160 + 159] == 0x2345, "Fond, OBJ et fenêtre");
        check(snapshot(a)[9] == line + 1, "Compteur de fenêtre");
    }
    a.finish_frame();
    b.finish_frame();
    check(snapshot(a) == snapshot(b) && a.frames() == 1 && snapshot(a)[9] == 0,
          "Fin de trame");
    a.control_changed(control, 0);
    check(b.import_state(snapshot(a)) && b.framebuffer().front() == 0x7fff &&
          b.framebuffer().back() == 0x7fff, "LCD éteint, image blanche et pipeline conservé");
}

void bus_boundary() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic);
    Bus b(rom, irq_b, Cartridge::ImageKind::synthetic);
    for (auto* bus : {&a, &b}) {
        bus->write_mcycle(0xff43, 3);
        bus->write_mcycle(0xff68, 0x80);
        bus->write_mcycle(0xff69, 0x34);
        bus->write_mcycle(0xff69, 0x12);
        bus->write_mcycle(0xff40, 0x91);
        for (unsigned i = 0; i < 32; ++i) bus->idle_mcycle();
    }
    const auto saved = snapshot(a);
    b.write_mcycle(0xff43, 42);
    a.idle_mcycle();
    // Importer seulement le rendu n'efface pas un cycle ou un état IRQ.
    const auto dots = b.dots(), cycles = b.mcycles();
    const auto flags = irq_b.flags();
    check(b.import_renderer_state(saved) && b.dots() == dots && b.mcycles() == cycles &&
          irq_b.flags() == flags && b.peek(0xff43) == 3, "Import via bus sans effet externe");
    check(b.import_renderer_state(snapshot(a)), "Synchroniser le pipeline à la même frontière");
    for (unsigned i = 0; i < 150; ++i) {
        a.idle_mcycle();
        b.idle_mcycle();
        check(a.peek(0xff41) == b.peek(0xff41) && a.peek(0xff44) == b.peek(0xff44) &&
              snapshot(a) == snapshot(b) && irq_a.flags() == irq_b.flags(), "Reprise bus et frontières LCD");
    }
}
} // namespace

int main() {
    format_and_rejections();
    replay_lines();
    bus_boundary();
}
