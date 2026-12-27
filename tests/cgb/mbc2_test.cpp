#include "cartridge_fixture.hpp"
#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using test::Rom;
using test::banked_rom;
using test::seal_header;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void rejects(const Rom& rom, std::string_view message) {
    try {
        const Cartridge cart(rom);
        static_cast<void>(cart);
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

void headers() {
    for (const auto type : std::array<std::uint8_t, 2>{5,6}) {
        rejects(banked_rom(4, type, 0), "MBC2 ne peut pas adresser plus de 256 Kio");
        for (auto ram_code : std::array<std::uint8_t, 4>{1,2,3,0xff})
            rejects(banked_rom(3, type, ram_code), "MBC2 n'a pas de RAM externe");
        auto rom = banked_rom(3, type, 0);
        --rom[0x14d];
        rejects(rom, "Checksum incorrect");
        rom = banked_rom(3, type, 0);
        rom.pop_back();
        rejects(rom, "Taille réelle incompatible");
        rom = banked_rom(3, type, 0);
        rom[0x148] = 0xff;
        seal_header(rom);
        rejects(rom, "Code de taille invalide");
    }
}

void rom_banks() {
    for (const auto type : std::array<std::uint8_t, 2>{5,6}) {
        for (unsigned code = 0; code <= 3; ++code) {
            Cartridge cart(banked_rom(code, type, 0));
            const unsigned banks = 2u << code;
            check(cart.read(0x0000) == 0 && cart.read(0x4000) == 1, "Banques initiales MBC2");
            // Toutes les valeurs possibles, aux extrémités des pages dont A8 vaut 1.
            for (unsigned page = 1; page < 0x40; page += 2) {
                for (unsigned value = 0; value < 256; ++value) {
                    const unsigned low = value % 16;
                    const unsigned expected = (low == 0 ? 1u : low) % banks;
                    cart.write(static_cast<std::uint16_t>((page << 8u) | (value & 1u ? 0xffu : 0u)),
                               static_cast<std::uint8_t>(value));
                    check(cart.read(0) == 0 && cart.read(0x3fff) == 0 &&
                          cart.read(0x4000) == expected && cart.read(0x7fff) == expected,
                          "Sélection MBC2 (A8, quatre bits, zéro avant masque)");
                }
            }
            check(cart.read(0xa000) == 0xff, "Les écritures de banque n'activent pas la RAM");
            cart.write(0x0100, 1);
            for (unsigned page = 0; page < 0x40; page += 2) {
                const auto address = static_cast<std::uint16_t>((page << 8u) | 0xffu);
                cart.write(address, 0xfa);
                check(cart.read(0xa000) == 0xf0 && cart.read(0x4000) == 1,
                      "A8 nul active la RAM sans modifier la banque");
                cart.write(address, 0x09);
                check(cart.read(0xa000) == 0xff && cart.read(0x4000) == 1,
                      "A8 nul désactive la RAM sans modifier la banque");
            }
            cart.write(0x4100, 0x0a);
            cart.write(0x7fff, 0x0a);
            check(cart.read(0x4000) == 1 && cart.read(0xa000) == 0xff,
                  "4000-7FFF n'a pas de registre MBC2");
        }
    }
}

void internal_ram() {
    for (const auto type : std::array<std::uint8_t, 2>{5,6}) {
        Cartridge cart(banked_rom(3, type, 0));
        cart.write(0xa000, 0xab);
        cart.write(0x2000, 0x0a);
        check(cart.read(0xa000) == 0xf0, "Écriture désactivée ignorée");
        // Trois motifs distinguent chaque cellule et détectent toute ligne d'adresse manquante.
        for (unsigned shift : {0u, 4u, 8u}) {
            for (unsigned i = 0; i < 512; ++i)
                cart.write(static_cast<std::uint16_t>(0xa000u + i),
                           static_cast<std::uint8_t>(0xa0u | ((i >> shift) & 0x0fu)));
            for (unsigned mirror = 0; mirror < 16; ++mirror) {
                for (unsigned i = 0; i < 512; ++i) {
                    const auto address = static_cast<std::uint16_t>(0xa000u + mirror * 512u + i);
                    check(cart.read(address) == (0xf0u | ((i >> shift) & 0x0fu)),
                          "512 cellules distinctes, 16 fenêtres miroir et nibble haut F");
                }
            }
        }
        cart.write(0xbfff, 0x9c);
        check(cart.read(0xa1ff) == 0xfc && cart.read(0xb1ff) == 0xfc, "Écriture depuis le dernier miroir");
        cart.write(0x2100, 0);
        check(cart.read(0xa1ff) == 0xfc && cart.read(0x4000) == 1, "Changement ROM ne désactive pas la RAM");
        cart.write(0x3eff, 0);
        cart.write(0xbfff, 0x09);
        check(cart.read(0xa1ff) == 0xff, "RAM inaccessible après désactivation");
        cart.write(0x0200, 0x7a);
        check(cart.read(0xbfff) == 0xfc, "Contenu conservé après réactivation");
        cart.write(0x8000, 0x10);
        cart.write(0xc000, 0x10);
        check(cart.read(0x8000) == 0xff && cart.read(0xc000) == 0xff &&
              cart.read(0xbfff) == 0xfc, "Hors cartouche sans effet");
    }
}

void gdma(Bus& bus, std::uint16_t source, std::uint8_t dest_low) {
    bus.write_mcycle(0xff51, static_cast<std::uint8_t>(source >> 8u));
    bus.write_mcycle(0xff52, static_cast<std::uint8_t>(source));
    bus.write_mcycle(0xff53, 0);
    bus.write_mcycle(0xff54, dest_low);
    bus.write_mcycle(0xff55, 0);
    while (bus.dma_blocked()) bus.idle_mcycle();
}

void bus_dma(bool doubled) {
    const auto rom = banked_rom(2, 5, 0);
    InterruptController irq;
    Bus bus(rom, irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    const auto start = bus.dots();
    bus.write_mcycle(0x2100, 6);
    check(bus.read_mcycle(0x4000) == 6 && bus.dots() - start == (doubled ? 4u : 8u),
          "Sélection et lecture CPU cadencées");
    gdma(bus, 0x4000, 0);
    check(bus.peek(0x8000) == 6 && bus.peek(0x800f) == 6, "GDMA depuis la banque ROM MBC2");
    bus.write_mcycle(0x2000, 0x0a);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xa000u + i), static_cast<std::uint8_t>(i));
    bus.write_mcycle(0xff46, 0xbe);
    bus.idle_mcycle();
    check(bus.read_mcycle(0xa000) == 0xff, "Conflit OAM DMA sur cartouche MBC2");
    for (unsigned i = 0; i < 159; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00u + i)) == (0xf0u | (i & 0x0fu)),
              "OAM DMA lit un miroir de la RAM interne avec nibble haut F");
    gdma(bus, 0xa200, 0x10);
    check(bus.peek(0x8010) == 0xf0 && bus.peek(0x801e) == 0xfe, "GDMA d'un miroir de RAM");
    bus.write_mcycle(0x0000, 0);
    gdma(bus, 0xa200, 0x20);
    check(bus.peek(0x8020) == 0xff && bus.peek(0x802e) == 0xff, "GDMA de RAM désactivée");
}

void program() {
    auto rom = banked_rom(1, 6, 0);
    constexpr std::array<std::uint8_t, 8> entry{0x3e,0x03,0xea,0x00,0x21,0xc3,0x00,0x40};
    constexpr std::array<std::uint8_t, 17> target{
        0x3e,0x0a,0xea,0x00,0x00,0x3e,0xba,0xea,0x23,0xa1,0xfa,0x23,0xb1,0xea,0x00,0xc0,0x76};
    std::copy(entry.begin(), entry.end(), rom.begin() + 0x100);
    std::copy(target.begin(), target.end(), rom.begin() + 3 * 0x4000);
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 10; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && bus.peek(0xc000) == 0xfa && cpu.state().pc == 0x4011 &&
          bus.mcycles() == 31, "Programme CPU : commutation, écriture nibble, lecture miroir");
}
} // namespace

int main() {
    headers();
    rom_banks();
    internal_ram();
    bus_dma(false);
    bus_dma(true);
    program();
    std::cout << "CGB: MBC2, A8, ROM, RAM interne, CPU et DMA OK\n";
}
