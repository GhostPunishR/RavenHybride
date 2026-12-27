#include "memory/bus.hpp"
#include "ppu/obj_fetcher.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Use = ObjFetcher::BusUse;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void separate_reads() {
    ObjFetcher fetcher;
    BgFetcher::Vram vram{};
    fetcher.reset_line();
    fetcher.add({13, 16, 0x0f, 0}); // Alignement nul, banque 1, palette 7.
    fetcher.start();
    vram[1][16] = 0xff;
    for (unsigned dot = 0; dot < 4; ++dot)
        check(fetcher.tick(5, 0, 0, false, vram) == Use::fetch, "Fetch OBJ actif");
    vram[1][16] = 0;
    vram[1][17] = 0xff;
    check(fetcher.tick(5, 0, 0, false, vram) == Use::fetch, "Cinquième dot OBJ");
    check(fetcher.tick(5, 0, 0, false, vram) == Use::fetch, "Sixième dot OBJ");
    check(fetcher.tick(5, 0, 0, false, vram) == Use::idle, "Fin fetch après six dots");
    for (unsigned i = 0; i < 8; ++i) {
        const auto pixel = fetcher.pop();
        check(pixel.index == 3 && pixel.attributes == 0x0f, "Plans OBJ capturés séparément");
    }
    check(fetcher.pop().index == 0, "FIFO OBJ vidée et slots effacés");
}

void overlap_and_priority() {
    ObjFetcher fetcher;
    BgFetcher::Vram vram{};
    vram[0][16] = 0xff;
    vram[0][33] = 0x7f; // Premier pixel transparent.
    fetcher.reset_line();
    fetcher.add({10, 32, 0x80, 1}); // OAM prioritaire mais X plus grand.
    fetcher.add({8, 16, 0, 5});
    fetcher.start();
    for (unsigned dot = 0; dot < 5; ++dot)
        check(fetcher.tick(0, 0, 0, false, vram) == Use::align, "Alignement premier OBJ");
    for (unsigned dot = 0; dot < 6; ++dot)
        check(fetcher.tick(0, 0, 0, false, vram) == Use::fetch, "Fetch premier OBJ");
    check(fetcher.pop().index == 1 && fetcher.pop().index == 1, "Deux pixels déjà émis");
    for (unsigned dot = 0; dot < 6; ++dot)
        check(fetcher.tick(2, 0, 0, false, vram) == Use::fetch, "Seconde tuile partage alignement");
    check(fetcher.pop().index == 1, "Transparence conserve l'objet précédent");
    const auto overlap = fetcher.pop();
    check(overlap.index == 2 && overlap.attributes == 0x80, "Priorité OAM remplace le pixel malgré X supérieur");
    for (unsigned i = 0; i < 6; ++i) check(fetcher.pop().index == 2, "Fusion et extension de FIFO");
    check(fetcher.pop().index == 0, "Pas de fuite après le dernier OBJ");
    fetcher.reset_line();
    fetcher.start();
    check(fetcher.tick(0, 0, 0, false, vram) == Use::idle && fetcher.pop().index == 0, "Reset nouvelle ligne");
}

void live_alignment() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Changement de vitesse");
    for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    bus.write_mcycle(0xfe00, 16);
    bus.write_mcycle(0xfe01, 24);
    bus.write_mcycle(0xff40, 0x92);
    for (unsigned i = 0; i < 50; ++i) bus.idle_mcycle(); // Dot 100 avant le fetch OBJ à X=16.
    bus.write_mcycle(0xff43, 5); // Modifie l'alignement futur, pas le discard initial.
    for (unsigned i = 0; i < 77; ++i) bus.idle_mcycle(); // Dot 256.
    check((bus.peek(0xff41) & 3) == 3, "Mode 3 avant fin fetch dynamique");
    bus.idle_mcycle(); // Dot 258 : 172+6, au lieu de 172+11 préplanifié.
    check((bus.peek(0xff41) & 3) == 0, "HBlank suit le fetch OBJ déclenché en cours de ligne");
}
} // namespace

int main() {
    separate_reads();
    overlap_and_priority();
    live_alignment();
    std::cout << "CGB: fetch OBJ, FIFO indépendante, fusion OAM et arbitrage dynamique OK\n";
}
