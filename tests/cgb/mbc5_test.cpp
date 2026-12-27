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

// Deux octets distinguent les 512 banques, y compris les paires 00/100.
Rom mbc5_rom(unsigned code, std::uint8_t type, std::uint8_t ram_code) {
    auto rom = banked_rom(code, type, ram_code);
    for (unsigned bank = 0; bank < (2u << code); ++bank) {
        rom[bank * 0x4000u + 1] = static_cast<std::uint8_t>(bank >> 8);
        rom[bank * 0x4000u + 0x3fffu] = static_cast<std::uint8_t>(bank >> 8);
    }
    return rom;
}

void headers() {
    rejects(banked_rom(1, 0x19, 2), "MBC5 sans RAM externe");
    for (auto type : std::array<std::uint8_t, 2>{0x1a,0x1b}) {
        for (auto code : std::array<std::uint8_t, 4>{0,1,6,0xff})
            rejects(banked_rom(1, type, code), "Code RAM invalide");
    }
    for (auto type : std::array<std::uint8_t, 3>{0x1c,0x1d,0x1e})
        rejects(banked_rom(1, type, type == 0x1c ? 0 : 2), "MBC5 avec vibration hors périmètre");
    for (auto code : std::array<std::uint8_t, 4>{9,0x52,0x53,0xff}) {
        auto rom = banked_rom(1, 0x19, 0);
        rom[0x148] = code;
        seal_header(rom);
        rejects(rom, "Code ROM invalide");
    }
    auto rom = banked_rom(8, 0x19, 0);
    rom.push_back(0);
    rejects(rom, "Plus de 8 Mio refusé");
    rom.pop_back();
    rom.pop_back();
    rejects(rom, "ROM 8 Mio tronquée");
    rom = banked_rom(7, 0x19, 0);
    rom[0x148] = 8;
    seal_header(rom);
    rejects(rom, "ROM 4 Mio déclarée 8 Mio");
}

void expect_rom_bank(const Cartridge& cart, unsigned bank) {
    check(cart.read(0x0000) == 0 && cart.read(0x0001) == 0 && cart.read(0x3fff) == 0,
          "Fenêtre basse fixe");
    check(cart.read(0x4000) == (bank & 0xffu) && cart.read(0x4001) == (bank >> 8) &&
          cart.read(0x7ffe) == (bank & 0xffu) && cart.read(0x7fff) == (bank >> 8),
          "Banque ROM neuf bits et fenêtres");
}

void rom_banks() {
    for (unsigned code = 0; code <= 8; ++code) {
        Cartridge cart(mbc5_rom(code, 0x19, 0));
        const auto mask = (2u << code) - 1;
        expect_rom_bank(cart, 1);
        for (unsigned high = 0; high < 2; ++high) {
            cart.write(high == 0 ? 0x3000 : 0x3fff, static_cast<std::uint8_t>(0xfeu | high));
            for (unsigned low = 0; low < 256; ++low) {
                cart.write(low % 2 == 0 ? 0x2000 : 0x2fff, static_cast<std::uint8_t>(low));
                expect_rom_bank(cart, ((high << 8) | low) & mask);
            }
        }
        // Réécrire le bit haut ne doit pas modifier l'octet bas.
        for (unsigned value = 0; value < 256; ++value) {
            cart.write(0x3000, static_cast<std::uint8_t>(value));
            expect_rom_bank(cart, (((value & 1u) << 8) | 0xffu) & mask);
        }
        cart.write(0x6000, 0); cart.write(0x7fff, 0);
        expect_rom_bank(cart, 0x1ffu & mask);
        cart.write(0x1fff, 0x0a); cart.write(0x4000, 0x0f);
        cart.write(0xa000, 0x42);
        check(cart.read(0xa000) == 0xff, "Type 19 sans RAM");
    }
}

void ram_banks() {
    constexpr std::array<unsigned, 6> banks{0,0,1,4,16,8};
    for (auto type : std::array<std::uint8_t, 2>{0x1a,0x1b}) {
        for (std::uint8_t code = 2; code <= 5; ++code) {
            Cartridge cart(banked_rom(8, type, code));
            cart.write(0xa000, 0x99);
            check(cart.read(0xa000) == 0xff, "RAM initialement désactivée");
            cart.write(0x1fff, 0xfa);
            check(cart.read(0xa000) == 0, "Écriture désactivée ignorée");
            for (unsigned bank = 0; bank < 16; ++bank) {
                cart.write(0x5fff, static_cast<std::uint8_t>(0xf0u | bank));
                cart.write(0xa000, static_cast<std::uint8_t>(bank + 1));
                cart.write(0xbfff, static_cast<std::uint8_t>(bank + 0x20));
                if (bank >= banks[code])
                    check(cart.read(0xa000) == 0xff && cart.read(0xbfff) == 0xff, "Banque RAM absente");
            }
            for (unsigned value = 0; value < 256; ++value) {
                cart.write(0x4000, static_cast<std::uint8_t>(value));
                const auto bank = value & 15u;
                check(cart.read(0xa000) == (bank < banks[code] ? bank + 1 : 0xffu) &&
                      cart.read(0xbfff) == (bank < banks[code] ? bank + 0x20 : 0xffu),
                      "Quatre bits RAM et conservation des banques");
            }
            cart.write(0x4000, 0);
            for (unsigned value = 0; value < 256; ++value) {
                cart.write(0, static_cast<std::uint8_t>(value));
                const bool enabled = (value & 15u) == 10;
                check(cart.read(0xa000) == (enabled ? 1 : 0xff), "Activation par nibble bas");
                if (!enabled) cart.write(0xa000, 0x99);
            }
            cart.write(0, 0x0a);
            cart.write(0x2000, 0xff); cart.write(0x3000, 1);
            cart.write(0x4000, 0);
            check(cart.read(0xa000) == 1 && cart.read(0x4000) == 0xff, "RAM intacte après désactivation");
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
    InterruptController irq;
    Bus bus(mbc5_rom(8, 0x1b, 4), irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    const auto start = bus.dots();
    bus.write_mcycle(0x2000, 0xff); bus.write_mcycle(0x3000, 1);
    check(bus.read_mcycle(0x4000) == 0xff && bus.read_mcycle(0x4001) == 1 &&
          bus.dots() - start == (doubled ? 8u : 16u), "Accès CPU banque 1FF et cycles");
    gdma(bus, 0x4000, 0);
    check(bus.peek(0x8000) == 0xff && bus.peek(0x8001) == 1 && bus.peek(0x800f) == 0xff,
          "GDMA depuis banque ROM 1FF");
    bus.write_mcycle(0, 0x0a); bus.write_mcycle(0x4000, 15);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xa000u + i), static_cast<std::uint8_t>(i + 1));
    bus.write_mcycle(0xff46, 0xa0);
    for (unsigned i = 0; i < 161; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00u + i)) == i + 1, "OAM DMA de banque RAM F");
    gdma(bus, 0xa000, 0x10);
    check(bus.peek(0x8010) == 1 && bus.peek(0x801f) == 16, "GDMA de banque RAM F");
    bus.write_mcycle(0, 0);
    gdma(bus, 0xa000, 0x20);
    check(bus.peek(0x8020) == 0xff && bus.peek(0x802f) == 0xff, "GDMA RAM désactivée");
}

void program() {
    auto rom = mbc5_rom(8, 0x1a, 4);
    constexpr std::array<std::uint8_t, 13> entry{
        0x3e,0xff,0xea,0x00,0x20,0x3e,0x01,0xea,0x00,0x30,0xc3,0x00,0x40};
    constexpr std::array<std::uint8_t, 22> target{
        0x3e,0x0a,0xea,0x00,0x00,0x3e,0x0f,0xea,0x00,0x40,0x3e,0xba,0xea,0x23,0xa1,
        0xfa,0x23,0xa1,0xea,0x00,0xc0,0x76};
    std::copy(entry.begin(), entry.end(), rom.begin() + 0x100);
    std::copy(target.begin(), target.end(), rom.begin() + 0x1ff * 0x4000);
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 14; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && bus.peek(0xc000) == 0xba && cpu.state().pc == 0x4016 &&
          bus.mcycles() == 43, "Programme CPU : banque ROM 1FF et RAM F");
}
} // namespace

int main() {
    headers();
    rom_banks();
    ram_banks();
    bus_dma(false);
    bus_dma(true);
    program();
    std::cout << "CGB: MBC5, ROM neuf bits, RAM quatre bits, CPU et DMA OK\n";
}
