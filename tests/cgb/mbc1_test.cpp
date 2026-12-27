#include "cartridge/cartridge.hpp"
#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::vector<std::uint8_t>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void seal_header(Rom& rom) {
    unsigned sum = 0;
    for (std::size_t i = 0x134; i <= 0x14c; ++i) sum += rom[i] + 1u;
    rom[0x14d] = static_cast<std::uint8_t>(0u - sum);
}

Rom image(unsigned code, std::uint8_t type, std::uint8_t ram_code) {
    Rom rom(Cartridge::rom_size << code);
    for (std::size_t bank = 0; bank < rom.size() / 0x4000; ++bank)
        std::fill_n(rom.data() + bank * 0x4000, 0x4000, static_cast<std::uint8_t>(bank));
    rom[0x143] = 0x80;
    rom[0x147] = type;
    rom[0x148] = static_cast<std::uint8_t>(code);
    rom[0x149] = ram_code;
    seal_header(rom);
    return rom;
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
    auto rom = image(1, 1, 0);
    rom.pop_back();
    rejects(rom, "Taille ROM réelle incompatible");
    rom = image(1, 1, 0);
    rom[0x148] = 0xff;
    seal_header(rom);
    rejects(rom, "Code de taille ROM invalide");
    rejects(image(7, 1, 0), "ROM supérieure à 2 Mio");
    rejects(image(1, 0, 0), "ROM-only ne peut pas déclarer quatre banques");
    rejects(image(1, 1, 2), "MBC1 sans RAM ne peut pas déclarer de RAM");
    rejects(image(1, 2, 0), "MBC1+RAM exige une RAM");
    rejects(image(1, 3, 1), "Code RAM 01 non pris en charge");
    rejects(image(1, 3, 4), "RAM 128 Kio incompatible");
    rejects(image(5, 3, 3), "Grand MBC1 ne peut pas adresser 32 Kio de RAM");
    rom = image(1, 1, 0);
    ++rom[0x14d];
    rejects(rom, "Checksum MBC1 incorrect");
}

void rom_banks() {
    for (unsigned code = 0; code <= 6; ++code) {
        const auto rom = image(code, 1, 0);
        Cartridge cart(rom);
        const unsigned banks = 2u << code;
        check(cart.read(0x0000) == 0 && cart.read(0x4000) == 1, "Banques initiales MBC1");
        for (unsigned mode = 0; mode < 2; ++mode) {
            cart.write(0x7fff, static_cast<std::uint8_t>(0xfeu | mode));
            for (unsigned high = 0; high < 4; ++high) {
                cart.write(0x5fff, static_cast<std::uint8_t>(0xfcu | high));
                for (unsigned low = 0; low < 32; ++low) {
                    cart.write(0x3fff, static_cast<std::uint8_t>(0xe0u | low));
                    const unsigned first = (mode == 0 ? 0u : high * 32u) % banks;
                    const unsigned second = (high * 32u + (low == 0 ? 1u : low)) % banks;
                    check(cart.read(0) == first && cart.read(0x3fff) == first &&
                          cart.read(0x4000) == second && cart.read(0x7fff) == second,
                          "Matrice des banques, substitution avant masque et deux modes");
                }
            }
        }
        cart.write(0xa000, 0x42);
        cart.write(0x1fff, 0x0a);
        check(cart.read(0xa000) == 0xff && cart.read(0xbfff) == 0xff, "MBC1 sans RAM");
    }
}

void ram_banks() {
    for (const auto type : std::array<std::uint8_t, 2>{2,3}) {
        Cartridge cart(image(4, type, 3));
        check(cart.read(0xa000) == 0xff, "RAM initialement désactivée");
        cart.write(0xa000, 0x99);
        cart.write(0x1fff, 0xfa);
        check(cart.read(0xa000) == 0, "Écriture désactivée ignorée");
        cart.write(0x6000, 1);
        for (unsigned bank = 0; bank < 4; ++bank) {
            cart.write(0x4000, static_cast<std::uint8_t>(bank));
            cart.write(0xa000, static_cast<std::uint8_t>(bank + 1));
            cart.write(0xbfff, static_cast<std::uint8_t>(bank + 0x10));
        }
        cart.write(0x0000, 0x1b);
        cart.write(0xbfff, 0x88);
        check(cart.read(0xbfff) == 0xff, "Désactivation sur valeur différente de A");
        cart.write(0x0000, 0x0a);
        for (unsigned bank = 0; bank < 4; ++bank) {
            cart.write(0x4000, static_cast<std::uint8_t>(bank));
            check(cart.read(0xa000) == bank + 1 && cart.read(0xbfff) == bank + 0x10,
                  "RAM indépendante, conservée après désactivation");
        }
        cart.write(0x6000, 0);
        check(cart.read(0xa000) == 1 && cart.read(0xbfff) == 0x10, "Mode simple impose RAM banque 0");
        cart.write(0x6000, 1);
        check(cart.read(0xa000) == 4 && cart.read(0xbfff) == 0x13, "Retour avancé banque 3");
    }
    for (unsigned code : {0u, 5u, 6u}) {
        Cartridge cart(image(code, 2, 2));
        cart.write(0x0000, 0x0a);
        cart.write(0xa000, 0x42);
        cart.write(0x6000, 1);
        for (unsigned bank = 0; bank < 4; ++bank) {
            cart.write(0x4000, static_cast<std::uint8_t>(bank));
            check(cart.read(0xa000) == 0x42, "RAM 8 Kio fixe même sur grand ROM");
        }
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
    const auto rom = image(2, 2, 3);
    InterruptController irq;
    Bus bus(rom, irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    const auto start = bus.dots();
    bus.write_mcycle(0x2000, 3);
    check(bus.read_mcycle(0x4000) == 3 && bus.dots() - start == (doubled ? 4u : 8u),
          "Sélection et lecture CPU cadencées");
    bus.write_mcycle(0xff46, 0x40);
    bus.idle_mcycle();
    check(bus.read_mcycle(0x4000) == 0xff, "Conflit OAM DMA avec CPU sur cartouche");
    for (unsigned i = 0; i < 159; ++i) bus.idle_mcycle();
    check(bus.peek(0xfe00) == 3 && bus.peek(0xfe9f) == 3, "OAM DMA lit la banque ROM sélectionnée");
    gdma(bus, 0x4000, 0);
    check(bus.peek(0x8000) == 3 && bus.peek(0x800f) == 3, "GDMA lit la banque ROM sélectionnée");

    bus.write_mcycle(0x0000, 0x0a);
    bus.write_mcycle(0x6000, 1);
    bus.write_mcycle(0x4000, 2);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xa000u + i), static_cast<std::uint8_t>(i ^ 0x80u));
    bus.write_mcycle(0xff46, 0xa0);
    bus.idle_mcycle();
    check(bus.read_mcycle(0xa000) == 0xff, "Conflit OAM DMA de RAM cartouche");
    check(bus.read_mcycle(0x4000) == 0xff, "Conflit sur ROM pendant OAM DMA de RAM");
    check(bus.read_mcycle(0xc000) == 0, "Bus WRAM disponible");
    for (unsigned i = 0; i < 157; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00u + i)) == (i ^ 0x80u), "OAM DMA de banque RAM 2");
    gdma(bus, 0xa000, 0x10);
    check(bus.peek(0x8010) == 0x80 && bus.peek(0x801f) == 0x8f, "GDMA de RAM externe");
    bus.write_mcycle(0x0000, 0);
    gdma(bus, 0xa000, 0x20);
    check(bus.peek(0x8020) == 0xff && bus.peek(0x802f) == 0xff, "GDMA de RAM désactivée");
}

void hdma_banks() {
    const auto rom = image(1, 1, 0);
    InterruptController irq;
    Bus bus(rom, irq);
    bus.write_mcycle(0x2000, 2);
    bus.write_mcycle(0xff51, 0x40);
    bus.write_mcycle(0xff52, 0);
    bus.write_mcycle(0xff53, 0);
    bus.write_mcycle(0xff54, 0);
    bus.write_mcycle(0xff40, 0x80);
    bus.write_mcycle(0xff55, 0x81);
    for (unsigned i = 0; i < 456 && bus.peek(0xff55) != 0; ++i) bus.idle_mcycle();
    check(bus.peek(0xff55) == 0 && bus.peek(0x8000) == 2 && bus.peek(0x800f) == 2 &&
          !bus.dma_blocked(), "Premier bloc HDMA depuis la banque ROM 2");
    bus.write_mcycle(0x2000, 3);
    for (unsigned i = 0; i < 456 && bus.peek(0xff55) != 0xff; ++i) bus.idle_mcycle();
    check(bus.peek(0xff55) == 0xff && bus.peek(0x8010) == 3 && bus.peek(0x801f) == 3,
          "HDMA observe la banque ROM modifiée entre deux blocs");
}

void program() {
    auto rom = image(1, 1, 0);
    constexpr std::array<std::uint8_t, 8> entry{0x3e,0x03,0xea,0x00,0x20,0xc3,0x00,0x40};
    constexpr std::array<std::uint8_t, 6> target{0x3e,0x42,0xea,0x00,0xc0,0x76};
    std::copy(entry.begin(), entry.end(), rom.begin() + 0x100);
    std::copy(target.begin(), target.end(), rom.begin() + 3 * 0x4000);
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 6; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && bus.peek(0xc000) == 0x42 && cpu.state().pc == 0x4006 &&
          bus.mcycles() == 17, "Programme CPU commute vers banque 3 à cycles exacts");
}
} // namespace

int main() {
    headers();
    rom_banks();
    ram_banks();
    bus_dma(false);
    bus_dma(true);
    hdma_banks();
    program();
    std::cout << "CGB: MBC1, ROM/RAM, modes, CPU et DMA OK\n";
}
