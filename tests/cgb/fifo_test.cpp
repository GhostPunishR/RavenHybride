#include "memory/bus.hpp"
#include "ppu/bg_fetcher.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void fetcher_stages() {
    BgFetcher fetcher;
    BgFetcher::Vram vram{};
    vram[0][0x1800] = 1;
    vram[1][0x1800] = 0x0f; // Banque 1, palette 7.
    vram[1][16] = 0xff;
    vram[1][17] = 0;
    auto tick = [&] { fetcher.tick(vram, 0x1800, fetcher.tile_number() * 8, 0, true); };
    tick(); tick(); // Index et attribut capturés.
    vram[0][0x1800] = 0;
    vram[1][0x1800] = 0;
    tick(); tick(); // Plan bas capturé.
    vram[1][16] = 0;
    vram[1][17] = 0xff;
    tick();
    check(fetcher.empty(), "FIFO vide avant le plan haut");
    tick();
    check(!fetcher.empty() && fetcher.tile_number() == 1, "Premier groupe après six dots");
    for (unsigned i = 0; i < 8; ++i) {
        const auto p = fetcher.pop();
        check(p.index == 3 && p.attributes == 0x0f, "Plans bas et haut échantillonnés séparément");
    }
    check(fetcher.empty(), "Huit pixels consommés");
    fetcher.reset();
    check(fetcher.empty() && fetcher.tile_number() == 0, "Reset fetcher");
}

void backpressure() {
    BgFetcher fetcher;
    BgFetcher::Vram vram{};
    vram[0][0x1800] = 1;
    vram[0][0x1801] = 2;
    vram[0][0x1802] = 3;
    vram[0][16] = 0xff;
    vram[0][33] = 0xff;
    vram[0][48] = 0xff;
    vram[0][49] = 0xff;
    auto tick = [&] { fetcher.tick(vram, 0x1800, fetcher.tile_number() * 8, 0, true); };
    for (unsigned i = 0; i < 32; ++i) tick();
    check(fetcher.tile_number() == 2, "FIFO pleine bloque la troisième tuile");
    for (unsigned i = 0; i < 8; ++i) check(fetcher.pop().index == 1, "Première tuile préservée");
    tick();
    check(fetcher.tile_number() == 3, "Push débloqué après consommation");
    for (unsigned i = 0; i < 8; ++i) check(fetcher.pop().index == 2, "Deuxième tuile préservée");
    for (unsigned i = 0; i < 8; ++i) check(fetcher.pop().index == 3, "Troisième tuile en ordre FIFO");
    check(fetcher.empty(), "FIFO vidée sans débordement");
}

void progressive_scroll() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0x8000, 0xff); // Ligne 0 : index 1.
    bus.write_mcycle(0x8003, 0xff); // Ligne 1 : index 2.
    bus.write_mcycle(0xff68, 0x82);
    bus.write_mcycle(0xff69, 0x11);
    bus.write_mcycle(0xff69, 0x11);
    bus.write_mcycle(0xff69, 0x22);
    bus.write_mcycle(0xff69, 0x22);
    bus.write_mcycle(0xff40, 0x90);
    for (unsigned i = 0; i < 23; ++i) bus.idle_mcycle(); // Dot 92 : préchauffage terminé.
    check(bus.framebuffer()[0] == 0x7fff, "Pas de pixel prématuré");
    bus.idle_mcycle();
    check(bus.framebuffer()[0] == 0x1111 && bus.framebuffer()[3] == 0x1111 &&
          bus.framebuffer()[4] == 0x7fff, "Quatre premiers pixels pendant mode 3");
    for (unsigned i = 0; i < 6; ++i) bus.idle_mcycle();
    bus.write_mcycle(0xff42, 1);
    for (unsigned i = 0; i < 32; ++i) bus.idle_mcycle(); // Dot 252.
    check((bus.peek(0xff41) & 3) == 0 && bus.framebuffer()[0] == 0x1111 &&
          bus.framebuffer()[159] == 0x2222, "SCY affecte les fetchs futurs, pas les pixels émis");
    bus.write_mcycle(0xff40, 0);
    check(bus.framebuffer()[0] == 0x7fff && bus.framebuffer()[159] == 0x7fff, "Extinction efface le tampon");
}
} // namespace

int main() {
    fetcher_stages();
    backpressure();
    progressive_scroll();
    std::cout << "CGB: fetch BG, FIFO bornée, pixels progressifs et écriture SCY en mode 3 OK\n";
}
