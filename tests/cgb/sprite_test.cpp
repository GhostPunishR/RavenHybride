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
    check(dots % step == 0, "Alignement des dots");
    for (unsigned i = 0; i < dots; i += step) bus.idle_mcycle();
}

void color(Bus& bus, bool obj, unsigned palette, unsigned index, std::uint16_t rgb) {
    const std::uint16_t reg = obj ? 0xff6a : 0xff68;
    bus.write_mcycle(reg, static_cast<std::uint8_t>(0x80u | (palette * 8 + index * 2)));
    bus.write_mcycle(static_cast<std::uint16_t>(reg + 1), static_cast<std::uint8_t>(rgb));
    bus.write_mcycle(static_cast<std::uint16_t>(reg + 1), static_cast<std::uint8_t>(rgb >> 8));
}

void setup_colors(Bus& bus) {
    color(bus, false, 0, 0, 0x1111);
    color(bus, false, 0, 1, 0x2222);
    color(bus, true, 0, 0, 0x7777); // Transparent même si RGB non nul.
    color(bus, true, 0, 1, 0x3333);
    color(bus, true, 0, 2, 0x4444);
    color(bus, true, 7, 1, 0x5555);
    color(bus, true, 7, 2, 0x6666);
}

void tile_row(Bus& bus, unsigned tile, unsigned row, std::uint8_t low, std::uint8_t high) {
    const auto address = static_cast<std::uint16_t>(0x8000 + tile * 16 + row * 2);
    bus.write_mcycle(address, low);
    bus.write_mcycle(static_cast<std::uint16_t>(address + 1), high);
}

void solid_tile(Bus& bus, unsigned tile, unsigned index) {
    for (unsigned row = 0; row < 8; ++row)
        tile_row(bus, tile, row, (index & 1u) != 0 ? 0xff : 0, (index & 2u) != 0 ? 0xff : 0);
}

void sprite(Bus& bus, unsigned n, std::array<std::uint8_t, 4> bytes) {
    for (unsigned i = 0; i < bytes.size(); ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xfe00 + 4 * n + i), bytes[i]);
}

std::uint16_t pixel(const Bus& bus, unsigned x, unsigned y) {
    return bus.framebuffer()[y * ScanlineRenderer::width + x];
}

void clipping_and_attributes() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    setup_colors(bus);
    solid_tile(bus, 1, 1);
    bus.write_mcycle(0xff4f, 1);
    tile_row(bus, 2, 7, 0x01, 0x02);
    sprite(bus, 0, {16, 4, 1, 0}); // X=-4, 4 pixels visibles.
    sprite(bus, 1, {12, 16, 1, 0}); // Y=-4, 4 lignes visibles.
    sprite(bus, 2, {16, 32, 2, 0x6f}); // Banque 1, palette 7, miroirs X et Y.
    sprite(bus, 3, {16, 167, 1, 0}); // Un seul pixel à droite.
    sprite(bus, 4, {0, 40, 1, 0}); // Y=0 invisible.
    sprite(bus, 5, {16, 0, 1, 0}); // X=0 invisible.
    sprite(bus, 6, {16, 168, 1, 0});
    sprite(bus, 7, {159, 48, 1, 0}); // Une seule ligne en bas.
    bus.write_mcycle(0xff40, 0x82); // Les objets utilisent toujours l'adressage non signé.
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x3333 && pixel(bus, 3, 0) == 0x3333 && pixel(bus, 4, 0) == 0x1111, "Clipping bord gauche");
    check(pixel(bus, 8, 0) == 0x3333 && pixel(bus, 15, 0) == 0x3333, "Clipping bord haut");
    check(pixel(bus, 24, 0) == 0x5555 && pixel(bus, 25, 0) == 0x6666 && pixel(bus, 26, 0) == 0x1111, "Attributs OBJ, couleur 0 transparente");
    check(pixel(bus, 159, 0) == 0x3333 && pixel(bus, 158, 0) == 0x1111 && pixel(bus, 32, 0) == 0x1111, "Clipping droite et Y=0");
    check(bus.peek(0xff4f) == 0xff && bus.peek(0xff6a) == 0xfe, "VBK et OBPI inchangés");
    tick(bus, 4 * 456);
    check(pixel(bus, 8, 4) == 0x1111 && pixel(bus, 0, 4) == 0x3333, "Sélection renouvelée à chaque ligne");
    tick(bus, 138 * 456);
    check(pixel(bus, 40, 142) == 0x1111, "Avant dernière ligne visible");
    tick(bus, 456);
    check(pixel(bus, 40, 143) == 0x3333, "Clipping bord inférieur");
}

void tall_objects(bool doubled) {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Changement de vitesse");
        for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    }
    setup_colors(bus);
    solid_tile(bus, 254, 1);
    solid_tile(bus, 255, 2);
    sprite(bus, 0, {16, 8, 255, 0}); // Bit faible du numéro ignoré.
    sprite(bus, 1, {16, 16, 255, 0x40}); // Miroir de l'objet entier.
    sprite(bus, 2, {2, 24, 255, 0}); // Deux dernières lignes visibles.
    bus.write_mcycle(0xff40, 0x96);
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x3333 && pixel(bus, 8, 0) == 0x4444 && pixel(bus, 16, 0) == 0x4444, "8x16 haut, miroir Y et clipping");
    tick(bus, 2 * 456);
    check(pixel(bus, 16, 2) == 0x1111, "8x16 hors hauteur");
    tick(bus, 6 * 456);
    check(pixel(bus, 0, 8) == 0x4444 && pixel(bus, 8, 8) == 0x3333, "8x16 deuxième tuile et miroir");
    tick(bus, 8 * 456);
    check(pixel(bus, 0, 16) == 0x1111, "Fin de l'objet 8x16");
}

void object_limit() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    setup_colors(bus);
    solid_tile(bus, 1, 1);
    for (unsigned i = 0; i < 9; ++i) sprite(bus, i, {16, 0, 1, 0});
    sprite(bus, 9, {16, 168, 1, 0});
    sprite(bus, 10, {16, 8, 1, 0});
    sprite(bus, 39, {24, 8, 1, 0});
    bus.write_mcycle(0xff40, 0x92);
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x1111, "Les dix objets hors écran consomment les places");
    // En HBlank, rendre un des dix objets non éligible sur la ligne suivante.
    bus.write_mcycle(0xfe00, 0);
    tick(bus, 452);
    check(pixel(bus, 0, 1) == 0x3333, "Onzième objet retenu quand une place se libère");
    tick(bus, 7 * 456);
    check(pixel(bus, 0, 8) == 0x3333, "Quarantième entrée OAM parcourue");
}

void priorities() {
    const Rom rom{};
    for (unsigned bg_index : {0u, 1u}) {
        for (unsigned flags = 0; flags < 8; ++flags) {
            InterruptController irq;
            Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
            setup_colors(bus);
            solid_tile(bus, 0, bg_index);
            solid_tile(bus, 1, 1);
            solid_tile(bus, 2, 2);
            // OBJ 0 a le plus grand X mais gagne en CGB natif.
            sprite(bus, 0, {16, 12, 1, static_cast<std::uint8_t>((flags & 2) != 0 ? 0x80 : 0)});
            sprite(bus, 1, {16, 8, 2, 0});
            bus.write_mcycle(0xff4f, 1);
            bus.write_mcycle(0x9800, static_cast<std::uint8_t>((flags & 4) != 0 ? 0x80 : 0));
            bus.write_mcycle(0xff40, static_cast<std::uint8_t>(0x92 | (flags & 1)));
            tick(bus, 400);
            const bool hidden = bg_index != 0 && (flags & 1) != 0 && (flags & 6) != 0;
            check(pixel(bus, 4, 0) == (hidden ? 0x2222 : 0x3333), "Matrice priorités CGB, OBJ masqué ne révèle pas le suivant");
        }
    }
}

void transparent_and_window() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    setup_colors(bus);
    solid_tile(bus, 1, 2);
    tile_row(bus, 2, 0, 0x80, 0);
    solid_tile(bus, 3, 1);
    sprite(bus, 0, {16, 8, 2, 0});
    sprite(bus, 1, {16, 8, 1, 0});
    bus.write_mcycle(0x9c00, 3);
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0x9c00, 0x80);
    bus.write_mcycle(0xff4a, 0);
    bus.write_mcycle(0xff4b, 11); // Fenêtre à X=4.
    bus.write_mcycle(0xff40, 0xf3);
    tick(bus, 400);
    check(pixel(bus, 0, 0) == 0x3333 && pixel(bus, 1, 0) == 0x4444, "Égalité X, ordre OAM et transparence du premier");
    check(pixel(bus, 4, 0) == 0x2222, "Priorité de fenêtre sur OBJ");
    bus.write_mcycle(0xff40, 0xf1);
    tick(bus, 452);
    check(pixel(bus, 0, 1) == 0x1111 && pixel(bus, 4, 1) == 0x2222, "LCDC.1 désactive les OBJ");
}

void dma_snapshot(bool doubled) {
    Rom rom{};
    rom[2] = 1; // Mot DMA d’une entrée non sélectionnée.
    rom[4] = 16;
    rom[5] = 8;
    rom[6] = 2;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    setup_colors(bus);
    solid_tile(bus, 1, 1);
    solid_tile(bus, 2, 2);
    sprite(bus, 0, {0, 0, 0, 7});
    sprite(bus, 1, {16, 8, 2, 0});
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse OBJ");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0xff40, 0x92);
    tick(bus, doubled ? 88 : 80); // Aligner le mot DMA sur le premier dot du fetch.
    bus.write_mcycle(0xff46, 0);
    tick(bus, 316);
    check(bus.peek(0xfe02) == 1 && pixel(bus, 0, 0) == 0x5555, "Fetch OBJ lit la tuile DMA et l’attribut voisin non encore copié");
    tick(bus, 456);
    check(pixel(bus, 0, 1) == (doubled ? 0x4444 : 0x1111), "Recherche OAM selon durée du DMA");
    tick(bus, 456);
    check(pixel(bus, 0, 2) == 0x4444, "Sélection rétablie après DMA");
}
void dma_scan_conflict(bool doubled, bool partial) {
    Rom rom{};
    const unsigned step = doubled ? 2u : 4u;
    const unsigned last_blocked = 10 * step / 2 - 1;
    auto object = [&](unsigned index, std::uint8_t x) {
        const auto offset = 0x200 + index * 4;
        rom[offset] = 16;
        rom[offset + 1] = x;
        rom[offset + 2] = 1;
    };
    object(0, 8);
    object(last_blocked, 16);
    object(39, 24);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse OAM");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    setup_colors(bus);
    solid_tile(bus, 1, 1);
    bus.write_mcycle(0xff41, 8); // IRQ STAT à l'entrée HBlank.
    bus.write_mcycle(0xff46, 2);
    // Après 150 M-cycles, 149 octets copiés. L'écriture LCDC en copie un de plus.
    tick(bus, (partial ? 150u : 1u) * step);
    bus.write_mcycle(0xff40, 0x92);
    tick(bus, 80);
    check((bus.peek(0xff41) & 3) == 3, "Recherche OAM reste de 80 dots");
    tick(bus, 172);
    check((bus.peek(0xff41) & 3) == (partial ? 3 : 0) &&
          ((irq.flags() & 2) != 0) == !partial, "Pénalité OBJ et front STAT selon sélection");
    tick(bus, 148);
    check((irq.flags() & 2) != 0, "HBlank atteint après sélection partielle");
    check(pixel(bus, 0, 0) == 0x1111 && pixel(bus, 8, 0) == 0x1111,
          "OAM DMA masque les entrées déjà copiées, dernier M-cycle inclus");
    check(pixel(bus, 16, 0) == (partial ? 0x3333 : 0x1111),
          "Recherche reprend seulement après libération du port OAM");
    tick(bus, 2 * 456);
    check(pixel(bus, 0, 2) == 0x3333 && pixel(bus, 8, 2) == 0x3333 &&
          pixel(bus, 16, 2) == 0x3333, "Tous les objets redeviennent visibles après DMA");
}

} // namespace

int main() {
    clipping_and_attributes();
    tall_objects(false);
    tall_objects(true);
    object_limit();
    priorities();
    transparent_and_window();
    for (bool doubled : {false, true}) {
        dma_snapshot(doubled);
        dma_scan_conflict(doubled, false);
        dma_scan_conflict(doubled, true);
    }
    std::cout << "CGB: sprites 8x8/8x16, clipping, sélection OAM, transparence et priorités OK\n";
}
