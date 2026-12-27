#include "memory/bus.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void tick(Bus& bus, unsigned dots) {
    const unsigned step = bus.double_speed() ? 2u : 4u;
    check(dots % step == 0, "Alignement des dots");
    for (unsigned i = 0; i < dots; i += step) bus.idle_mcycle();
}

void color(Bus& bus, unsigned palette, unsigned index, std::uint16_t rgb) {
    bus.write_mcycle(0xff68, static_cast<std::uint8_t>(0x80u | (palette * 8 + index * 2)));
    bus.write_mcycle(0xff69, static_cast<std::uint8_t>(rgb));
    bus.write_mcycle(0xff69, static_cast<std::uint8_t>(rgb >> 8));
}

void tile_row(Bus& bus, unsigned address, unsigned row, std::uint8_t low, std::uint8_t high) {
    bus.write_mcycle(static_cast<std::uint16_t>(address + row * 2), low);
    bus.write_mcycle(static_cast<std::uint16_t>(address + row * 2 + 1), high);
}

void solid_tile(Bus& bus, unsigned address, unsigned index) {
    for (unsigned row = 0; row < 8; ++row)
        tile_row(bus, address, row, (index & 1u) != 0 ? 0xff : 0, (index & 2u) != 0 ? 0xff : 0);
}

std::uint16_t pixel(const Bus& bus, unsigned x, unsigned y) {
    return bus.framebuffer()[y * ScanlineRenderer::width + x];
}

void tile_attributes() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    color(bus, 0, 0, 0x001f);
    color(bus, 0, 1, 0x03e0);
    color(bus, 0, 2, 0x7c00);
    color(bus, 0, 3, 0xffff); // Le bit 15 n'est pas une composante RGB.
    color(bus, 7, 0, 0x1234);
    color(bus, 7, 1, 0x5678);
    color(bus, 7, 2, 0x4567);
    color(bus, 7, 3, 0x3210);
    tile_row(bus, 0x8000, 0, 0x50, 0x30); // 0, 1, 2, 3, 0, 0, 0, 0.
    bus.write_mcycle(0xff4f, 1);
    tile_row(bus, 0x8000, 7, 0x0a, 0x0c);
    bus.write_mcycle(0x9801, 0x6f); // Banque 1, palette 7, miroir X et Y.
    bus.write_mcycle(0x9802, 0x80); // Priorité BG ignorée sans objets.
    bus.write_mcycle(0xff40, 0x90); // Bit 0 à zéro : BG reste visible en CGB.
    tick(bus, 248);
    check(pixel(bus, 0, 0) == 0x001f && pixel(bus, 159, 0) == 0x7fff && bus.frames() == 0, "Rendu progressif avant HBlank");
    tick(bus, 4);
    check(pixel(bus, 0, 0) == 0x001f && pixel(bus, 1, 0) == 0x03e0 &&
          pixel(bus, 2, 0) == 0x7c00 && pixel(bus, 3, 0) == 0x7fff, "Décodage des deux plans et RGB555");
    check(pixel(bus, 8, 0) == 0x1234 && pixel(bus, 9, 0) == 0x5678 &&
          pixel(bus, 10, 0) == 0x4567 && pixel(bus, 11, 0) == 0x3210,
          "Attributs VRAM banque, palette 7, miroirs X et Y");
    check(pixel(bus, 16, 0) == 0x001f && pixel(bus, 17, 0) == 0x03e0 &&
          bus.peek(0xff4f) == 0xff, "VBK CPU indépendant du rendu");
    check(bus.peek(0xff68) == 0xc0, "Lecture palette PPU ne modifie pas l'index CPU");
}

void signed_tiles_and_scroll() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    color(bus, 0, 0, 0x1111);
    color(bus, 0, 1, 0x2222);
    color(bus, 0, 2, 0x3333);
    color(bus, 0, 3, 0x4444);
    solid_tile(bus, 0x9000, 1); // Index signé 0.
    solid_tile(bus, 0x97f0, 2); // Index signé +127.
    solid_tile(bus, 0x8800, 3); // Index signé -128.
    solid_tile(bus, 0x8ff0, 2); // Index signé -1.
    bus.write_mcycle(0x9fff, 0x80);
    bus.write_mcycle(0x9fe0, 0xff);
    bus.write_mcycle(0x9fe1, 0x7f);
    bus.write_mcycle(0xff42, 255);
    bus.write_mcycle(0xff43, 255);
    check(bus.read_mcycle(0xff42) == 255 && bus.read_mcycle(0xff43) == 255, "Registres SCX et SCY");
    bus.write_mcycle(0xff40, 0x88);
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x4444 && pixel(bus, 1, 0) == 0x3333 &&
          pixel(bus, 9, 0) == 0x3333 && pixel(bus, 17, 0) == 0x2222, "Tilemap haute, index signés et wrap X");
    tick(bus, 456);
    check(pixel(bus, 0, 1) == 0x2222, "Wrap Y de 255 à 0");
}

void window_counter() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    color(bus, 0, 0, 0x1111);
    color(bus, 0, 1, 0x2222);
    color(bus, 0, 2, 0x3333);
    color(bus, 0, 3, 0x4444);
    tile_row(bus, 0x8010, 0, 0xff, 0);
    tile_row(bus, 0x8010, 1, 0, 0xff);
    tile_row(bus, 0x8010, 2, 0xff, 0xff);
    bus.write_mcycle(0x9c00, 1);
    bus.write_mcycle(0xff4a, 1);
    bus.write_mcycle(0xff4b, 15);
    bus.write_mcycle(0xff40, 0xf0);
    tick(bus, 400);
    check(pixel(bus, 8, 0) == 0x1111, "Fenêtre avant WY invisible");
    tick(bus, 456);
    check(pixel(bus, 7, 1) == 0x1111 && pixel(bus, 8, 1) == 0x2222 &&
          pixel(bus, 16, 1) == 0x1111, "Fenêtre WX-7 et carte indépendante");
    bus.write_mcycle(0xff4b, 167);
    tick(bus, 452);
    check(pixel(bus, 8, 2) == 0x1111, "WX 167 masque la fenêtre");
    bus.write_mcycle(0xff4b, 15);
    bus.write_mcycle(0xff4a, 90); // Le match WY reste mémorisé.
    tick(bus, 448);
    check(pixel(bus, 8, 3) == 0x3333, "Compteur fenêtre reprend la ligne non consommée");
    bus.write_mcycle(0xff4b, 166);
    tick(bus, 452);
    check(pixel(bus, 158, 4) == 0x1111 && pixel(bus, 159, 4) == 0x4444, "WX 166 dernier pixel");
    bus.write_mcycle(0xff40, 0xd0);
    bus.write_mcycle(0xff40, 0xf0);
    bus.write_mcycle(0xff4b, 7);
    tick(bus, 444);
    check(pixel(bus, 0, 5) == 0x1111, "Désactivation fenêtre efface le match WY CGB");
}

void window_clip_and_reset() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    color(bus, 0, 0, 0x1111);
    color(bus, 0, 1, 0x2222);
    color(bus, 0, 2, 0x3333);
    tile_row(bus, 0x8010, 0, 0x04, 0x02);
    solid_tile(bus, 0x8020, 2);
    bus.write_mcycle(0x9800, 1);
    bus.write_mcycle(0x9801, 2);
    bus.write_mcycle(0xff4a, 0);
    bus.write_mcycle(0xff4b, 2); // Les cinq premiers pixels sont hors écran.
    bus.write_mcycle(0xff40, 0xb8); // BG carte haute, fenêtre carte basse.
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x2222 && pixel(bus, 1, 0) == 0x3333 &&
          pixel(bus, 2, 0) == 0x1111 && pixel(bus, 3, 0) == 0x3333, "Fenêtre coupée à gauche");
    tick(bus, 70224);
    check(bus.frames() == 1 && pixel(bus, 0, 0) == 0x2222, "Compteur fenêtre réinitialisé à chaque trame");
}

void complete_frame(bool doubled) {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Changement de vitesse");
        for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    }
    color(bus, 0, 1, 0x2a55);
    solid_tile(bus, 0x8000, 1);
    bus.write_mcycle(0xff40, 0x90);
    tick(bus, 144 * 456);
    check(bus.frames() == 1 && (bus.peek(0xff41) & 3) == 1, "Trame disponible au VBlank");
    check(std::ranges::all_of(bus.framebuffer(), [](auto value) { return value == 0x2a55; }), "Tous les 23040 pixels");
    tick(bus, 10 * 456);
    check(bus.frames() == 1, "Pas de nouvelle trame pendant VBlank");
    tick(bus, 144 * 456);
    check(bus.frames() == 2 && pixel(bus, 159, 143) == 0x2a55, "Deux trames déterministes");
    bus.write_mcycle(0xff40, 0);
    check(std::ranges::all_of(bus.framebuffer(), [](auto value) { return value == 0x7fff; }), "LCD éteint image blanche");
    tick(bus, 70224);
    check(bus.frames() == 2, "LCD éteint ne produit pas de trame");
}

void hdma_order() {
    Rom rom{};
    rom[0] = 0xff;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    color(bus, 0, 0, 0x1111);
    color(bus, 0, 1, 0x2222);
    bus.write_mcycle(0xff40, 0x90);
    bus.write_mcycle(0xff55, 0x80);
    tick(bus, 248);
    check(bus.dma_blocked() && pixel(bus, 0, 0) == 0x1111, "Ligne rendue avant copie HDMA");
    tick(bus, 32);
    check(bus.peek(0x8000) == 0xff && pixel(bus, 0, 0) == 0x1111, "HDMA ne rétroagit pas sur la ligne");
}
} // namespace

int main() {
    tile_attributes();
    signed_tiles_and_scroll();
    window_counter();
    window_clip_and_reset();
    complete_frame(false);
    complete_frame(true);
    hdma_order();
    std::cout << "CGB: rendu BG, fenêtre, attributs, trames RGB555 et HDMA OK\n";
}
