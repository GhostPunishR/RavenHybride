#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <initializer_list>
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

unsigned mode(const Bus& bus) { return bus.peek(0xff41) & 3u; }

void double_speed(Bus& bus) {
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Changement de vitesse");
    for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
}

void check_length(std::uint8_t scx, std::uint8_t wx, std::uint8_t wy, std::uint8_t control,
                  std::initializer_list<std::uint8_t> xs, unsigned expected, bool doubled) {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) double_speed(bus);
    bus.write_mcycle(0xff43, scx);
    bus.write_mcycle(0xff4a, wy);
    bus.write_mcycle(0xff4b, wx);
    unsigned n = 0;
    for (const auto x : xs) {
        bus.write_mcycle(static_cast<std::uint16_t>(0xfe00 + 4 * n), 16);
        bus.write_mcycle(static_cast<std::uint16_t>(0xfe01 + 4 * n), x);
        ++n;
    }
    bus.write_mcycle(0xff41, 8);
    bus.write_mcycle(0xff40, control);
    const unsigned step = doubled ? 2u : 4u;
    const unsigned boundary = 80 + expected;
    const unsigned sampled = ((boundary + step - 1) / step) * step;
    tick(bus, 80);
    check(mode(bus) == 3, "Mode 2 toujours 80 dots");
    tick(bus, sampled - step - 80);
    check(mode(bus) == 3 && (irq.flags() & 2) == 0, "Pas de HBlank ni STAT prématuré");
    tick(bus, step);
    check(mode(bus) == 0 && (irq.flags() & 2) != 0, "Front STAT à la nouvelle frontière HBlank");
    tick(bus, 456 - sampled);
    check(mode(bus) == 2 && bus.peek(0xff44) == 1, "Ligne totale toujours 456 dots");
}

void timing_matrix() {
    for (const bool doubled : {false, true}) {
        for (unsigned scx = 0; scx < 8; ++scx)
            check_length(static_cast<std::uint8_t>(scx), 167, 0, 0x90, {}, 172 + scx, doubled);
        check_length(0, 7, 0, 0xb0, {}, 178, doubled);
        check_length(0, 167, 0, 0xb0, {}, 172, doubled);
        check_length(0, 7, 1, 0xb0, {}, 172, doubled);
        check_length(3, 0, 0, 0xb0, {}, 180, doubled);
        check_length(0, 167, 0, 0x92, {8}, 183, doubled);
        check_length(0, 167, 0, 0x90, {8}, 183, doubled); // Fetch OBJ même LCDC.1=0 en CGB.
        check_length(0, 167, 0, 0x92, {13}, 178, doubled);
        check_length(0, 167, 0, 0x92, {0, 168}, 183, doubled);
        check_length(0, 167, 0, 0x92, {10, 8}, 189, doubled); // Même tuile : 11 + 6.
        check_length(0, 15, 0, 0xb2, {17, 8, 16}, 206, doubled);
        check_length(0, 167, 0, 0x92, {0,0,0,0,0,0,0,0,0,168,8}, 271, doubled);
    }
}

void odd_hblank_dma(bool doubled) {
    Rom rom{};
    rom.fill(0x5a);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) double_speed(bus);
    bus.write_mcycle(0xff43, 1);
    bus.write_mcycle(0xff41, 8);
    bus.write_mcycle(0xff40, 0x90);
    const unsigned step = doubled ? 2u : 4u;
    bus.write_mcycle(0xff55, 0x80);
    tick(bus, 252 - step);
    check(mode(bus) == 3 && !bus.dma_blocked() && bus.peek(0x8000) == 0, "HDMA attend le dot impair 253");
    tick(bus, step);
    check(mode(bus) == 0 && bus.dma_blocked() && (irq.flags() & 2) != 0, "HDMA et STAT au HBlank retardé");
    check(bus.peek(0x8000) == (doubled ? 0 : 0x5a) && bus.peek(0x8001) == 0, "Premier octet après deux dots réels");
    tick(bus, 284 - 252 - step);
    check(bus.dma_blocked() && bus.peek(0x800e) == 0x5a && bus.peek(0x800f) == 0, "15 octets au dot 284");
    tick(bus, step);
    check(!bus.dma_blocked() && bus.peek(0x800f) == 0x5a && bus.peek(0xff55) == 0xff, "Fin HDMA au dot 285");
}

void progressive_oam() {
    const Rom rom{}; // DMA efface OAM.
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0x8010, 0xff);
    bus.write_mcycle(0x8012, 0xff);
    bus.write_mcycle(0xff6a, 0x82);
    bus.write_mcycle(0xff6b, 0x34);
    bus.write_mcycle(0xff6b, 0x12);
    bus.write_mcycle(0xfe00, 16);
    bus.write_mcycle(0xfe01, 8);
    bus.write_mcycle(0xfe02, 1);
    bus.write_mcycle(0xff40, 0x92);
    tick(bus, 4); // Les deux premières entrées ont déjà été examinées.
    bus.write_mcycle(0xff46, 0);
    tick(bus, 72);
    check(mode(bus) == 3 && bus.peek(0xfe00) == 0, "DMA a changé OAM avant fin mode 2");
    tick(bus, 180);
    check(bus.framebuffer()[0] == 0x1234 && bus.framebuffer()[159] == 0x7fff && mode(bus) == 3, "Objet retenu rendu progressivement et mode 3 prolongé malgré DMA");
    tick(bus, 4);
    check(mode(bus) == 0 && bus.framebuffer()[0] == 0x1234, "Objet déjà examiné reste dans la sélection");
    tick(bus, 456);
    check(bus.framebuffer()[160] == 0 && mode(bus) == 0, "Nouvelle sélection après modification OAM");
}

void latch_scroll_next_line() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    double_speed(bus);
    bus.write_mcycle(0xff43, 7);
    bus.write_mcycle(0xff40, 0x90);
    tick(bus, 80);
    bus.write_mcycle(0xff43, 0);
    tick(bus, 176);
    check(mode(bus) == 3, "Durée figée au début mode 3");
    tick(bus, 4);
    check(mode(bus) == 0, "Fin retardée par SCX initial");
    tick(bus, 196 + 252);
    check(mode(bus) == 0 && bus.peek(0xff44) == 1, "SCX nouveau appliqué à la ligne suivante");
}
} // namespace

int main() {
    timing_matrix();
    odd_hblank_dma(false);
    odd_hblank_dma(true);
    progressive_oam();
    latch_scroll_next_line();
    std::cout << "CGB: recherche OAM progressive, pénalités PPU, HBlank impair, STAT et HDMA OK\n";
}
