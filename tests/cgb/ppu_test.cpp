#include "memory/bus.hpp"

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
    check(dots % step == 0, "Alignement des dots de test");
    for (unsigned i = 0; i < dots; i += step) bus.idle_mcycle();
}

unsigned mode(const Bus& bus) { return bus.peek(0xff41) & 3u; }
unsigned flags(const InterruptController& irq) { return irq.flags() & 3u; }

void frame_timing(bool doubled) {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    }
    check(mode(bus) == 0 && bus.peek(0xff44) == 0, "LCD initialement éteint");
    tick(bus, 456);
    check(bus.peek(0xff44) == 0 && flags(irq) == 0, "LCD éteint immobile");
    bus.write_mcycle(0xff40, 0x91);
    const auto start = bus.dots();
    check(mode(bus) == 2 && bus.peek(0xff40) == 0x91, "LCD mode 2 au départ");
    tick(bus, 76);
    check(mode(bus) == 2, "Mode 2 avant 80 dots");
    tick(bus, 4);
    check(mode(bus) == 3, "Mode 3 à 80 dots");
    tick(bus, 168);
    check(mode(bus) == 3, "Mode 3 avant 252 dots");
    tick(bus, 4);
    check(mode(bus) == 0, "HBlank à 252 dots");
    tick(bus, 204);
    check(mode(bus) == 2 && bus.peek(0xff44) == 1, "Ligne suivante à 456 dots");
    tick(bus, 143 * 456);
    check(mode(bus) == 1 && bus.peek(0xff44) == 144 && flags(irq) == 1, "Entrée VBlank");
    irq.set_flags(0);
    tick(bus, 9 * 456);
    check(mode(bus) == 1 && bus.peek(0xff44) == 153 && flags(irq) == 0, "Dernière ligne VBlank");
    tick(bus, 4);
    check(bus.peek(0xff44) == 0 && mode(bus) == 1, "LY revient à zéro avant fin VBlank");
    tick(bus, 452);
    check(bus.peek(0xff44) == 0 && mode(bus) == 2 && bus.dots() - start == 70224, "Trame complète");
    bus.write_mcycle(0xff40, 0);
    tick(bus, 456);
    check(mode(bus) == 0 && bus.peek(0xff44) == 0, "Extinction LCD");
}

void stat_edges() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff41, 0x6f);
    check(bus.peek(0xff41) == 0xec && flags(irq) == 0, "STAT bits écrits et LY=LYC");
    bus.write_mcycle(0xff40, 0x80);
    check(flags(irq) == 2, "Front STAT au démarrage");
    irq.set_flags(0);
    tick(bus, 252);
    check(flags(irq) == 0, "LYC maintient la ligne STAT haute");
    tick(bus, 204);
    check(flags(irq) == 0 && bus.peek(0xff44) == 1, "Blocage STAT mode 0 vers mode 2");
    tick(bus, 80);
    check(flags(irq) == 0, "Mode 3 et LY différent abaissent la ligne");
    bus.write_mcycle(0xff45, 1);
    check(flags(irq) == 2 && (bus.peek(0xff41) & 4) != 0, "Écriture LYC déclenche STAT");
    irq.set_flags(0);
    bus.write_mcycle(0xff44, 99);
    check(bus.peek(0xff44) == 1 && flags(irq) == 0, "LY en lecture seule");
    bus.write_mcycle(0xff41, 0);
    bus.write_mcycle(0xff41, 0x40);
    check(flags(irq) == 2, "Réactivation STAT sur condition vraie");
}

void video_access() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0x8000, 0x42);
    bus.write_mcycle(0xfe00, 0x23);
    bus.write_mcycle(0xff68, 0x80);
    bus.write_mcycle(0xff69, 0x55);
    bus.write_mcycle(0xff68, 0x80);
    bus.write_mcycle(0xff6a, 0xbf);
    bus.write_mcycle(0xff40, 0x80);
    check(bus.read_mcycle(0xfe00) == 0xff && bus.read_mcycle(0x8000) == 0x42, "Mode 2 accès OAM seul bloqué");
    bus.write_mcycle(0xfe00, 0xaa);
    tick(bus, 68);
    check(mode(bus) == 3, "Entrée mode 3");
    check(bus.read_mcycle(0x8000) == 0xff && bus.read_mcycle(0xfe00) == 0xff, "Mode 3 VRAM et OAM bloqués");
    bus.write_mcycle(0x8000, 0xee);
    bus.write_mcycle(0xfe00, 0xee);
    check(bus.read_mcycle(0xff69) == 0xff && bus.peek(0xff68) == 0xc0, "Lecture palette bloquée sans incrément");
    bus.write_mcycle(0xff69, 0xaa);
    bus.write_mcycle(0xff6b, 0xbb);
    check(bus.peek(0xff68) == 0xc1 && bus.peek(0xff6a) == 0xc0, "Auto-incrément malgré écriture bloquée");
    bus.write_mcycle(0xff68, 0);
    bus.write_mcycle(0xff6a, 63);
    check(bus.peek(0xff69) == 0x55 && bus.peek(0xff6b) == 0, "Palettes préservées");
    tick(bus, 136);
    check(mode(bus) == 0 && bus.read_mcycle(0x8000) == 0x42 && bus.read_mcycle(0xfe00) == 0x23, "Accès rétablis en HBlank");
    check(bus.read_mcycle(0xff69) == 0x55, "Palette accessible en HBlank");
}

void hdma_vblank_double_speed() {
    Rom rom{};
    rom[0] = 0x34;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Préparation double vitesse VDMA");
    for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    bus.write_mcycle(0xff40, 0x80);
    tick(bus, 144 * 456);
    bus.write_mcycle(0xff55, 0x80);
    check(!bus.dma_blocked(), "HDMA armé en VBlank sans copie");
    tick(bus, 10 * 456 - 2 + 250);
    check(mode(bus) == 3 && !bus.dma_blocked() && bus.peek(0x8000) == 0, "Aucun bloc durant VBlank");
    tick(bus, 2);
    check(bus.dma_blocked(), "HBlank double vitesse");
    tick(bus, 30);
    check(bus.dma_blocked() && bus.peek(0x8000) == 0x34, "HDMA encore actif après 15 cycles");
    tick(bus, 2);
    check(!bus.dma_blocked() && bus.peek(0xff55) == 0xff, "HDMA 16 cycles double vitesse");
}

void hdma_lcd_off() {
    Rom rom{};
    rom[0] = 0x56;
    rom[16] = 0x78;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff55, 0x81);
    check(bus.dma_blocked(), "HDMA LCD éteint premier bloc immédiat");
    tick(bus, 32);
    tick(bus, 456);
    check(bus.peek(0x8000) == 0x56 && bus.peek(0x8010) == 0 && bus.peek(0xff55) == 0, "HDMA attend LCD allumé");
    bus.write_mcycle(0xff40, 0x80);
    tick(bus, 252);
    check(bus.dma_blocked() && bus.peek(0x8010) == 0, "HBlank arme le bloc sans copie anticipée");
    tick(bus, 32);
    check(bus.peek(0x8010) == 0x78 && bus.peek(0xff55) == 0xff, "HDMA repris après activation LCD");
}
} // namespace

int main() {
    frame_timing(false);
    frame_timing(true);
    stat_edges();
    video_access();
    hdma_lcd_off();
    hdma_vblank_double_speed();
    std::cout << "CGB: LCD, modes, LY, STAT, accès vidéo et HDMA OK\n";
}
