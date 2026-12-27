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
    rejects(banked_rom(7, 0x11, 0), "MBC30 ROM non prise en charge");
    rejects(banked_rom(6, 0x13, 5), "MBC30 RAM non prise en charge");
    rejects(banked_rom(1, 0x11, 2), "MBC3 sans RAM");
    for (auto type : std::array<std::uint8_t, 2>{0x12,0x13}) {
        rejects(banked_rom(1, type, 0), "MBC3+RAM exige une RAM");
        rejects(banked_rom(1, type, 4), "RAM trop grande");
    }
    rejects(banked_rom(1, 0x0f, 0), "RTC non encore pris en charge");
    rejects(banked_rom(1, 0x10, 3), "RTC+RAM non encore pris en charge");
    auto rom = banked_rom(3, 0x11, 0);
    rom[0x148] = 0xff;
    seal_header(rom);
    rejects(rom, "Code ROM invalide");
    rom = banked_rom(3, 0x11, 0);
    rom.pop_back();
    rejects(rom, "Taille ROM incohérente");
    rom = banked_rom(3, 0x11, 0);
    ++rom[0x14d];
    rejects(rom, "Checksum incorrect");
}

void rom_banks() {
    for (unsigned code = 0; code <= 6; ++code) {
        Cartridge cart(banked_rom(code, 0x11, 0));
        const auto count = 2u << code;
        check(cart.read(0x0000) == 0 && cart.read(0x4000) == 1, "Banques initiales MBC3");
        for (unsigned value = 0; value < 256; ++value) {
            cart.write(value % 2 == 0 ? 0x2000 : 0x3fff, static_cast<std::uint8_t>(value));
            const auto low = value % 128;
            const auto expected = (low == 0 ? 1u : low) % count;
            check(cart.read(0) == 0 && cart.read(0x3fff) == 0 &&
                  cart.read(0x4000) == expected && cart.read(0x7fff) == expected,
                  "Sept bits, banques 20/40/60, zéro avant masque, fenêtre basse fixe");
        }
        cart.write(0x1fff, 0x0a);
        cart.write(0xa000, 0x42);
        check(cart.read(0xa000) == 0xff, "Type 11 sans RAM");
    }
}

void ram_banks() {
    for (auto type : std::array<std::uint8_t, 2>{0x12,0x13}) {
        Cartridge cart(banked_rom(6, type, 3));
        cart.write(0xa000, 0x55);
        check(cart.read(0xa000) == 0xff, "RAM initialement désactivée");
        cart.write(0x1fff, 0xfa);
        check(cart.read(0xa000) == 0, "Écriture désactivée ignorée");
        for (unsigned bank = 0; bank < 4; ++bank) {
            cart.write(0x5fff, static_cast<std::uint8_t>(0xf0u | bank));
            cart.write(0xa000, static_cast<std::uint8_t>(bank + 1));
            cart.write(0xbfff, static_cast<std::uint8_t>(bank + 0x10));
        }
        for (unsigned sel = 4; sel < 16; ++sel) {
            cart.write(0x4000, static_cast<std::uint8_t>(sel));
            check(cart.read(0xa000) == 0xff && cart.read(0xbfff) == 0xff,
                  "Sélections hors RAM, y compris RTC, non mappées");
            cart.write(0xa000, 0x88);
            cart.write(0xbfff, 0x99);
        }
        cart.write(0x0000, 0x1b);
        cart.write(0x4000, 3);
        cart.write(0xa000, 0x99);
        check(cart.read(0xa000) == 0xff, "Désactivation RAM");
        cart.write(0x0000, 0x0a);
        cart.write(0x6000, 0);
        cart.write(0x7fff, 1);
        for (unsigned bank = 0; bank < 4; ++bank) {
            cart.write(0x4000, static_cast<std::uint8_t>(bank));
            cart.write(0x2000, static_cast<std::uint8_t>(bank + 0x20));
            check(cart.read(0xa000) == bank + 1 && cart.read(0xbfff) == bank + 0x10 &&
                  cart.read(0x4000) == bank + 0x20, "Banques ROM/RAM indépendantes et conservées");
        }
        Cartridge small(banked_rom(1, type, 2));
        small.write(0x0000, 0x0a);
        small.write(0xa000, 0x42);
        small.write(0x4000, 1);
        check(small.read(0xa000) == 0xff, "Banque RAM absente non mappée");
        small.write(0xa000, 0x99);
        small.write(0x4000, 0);
        check(small.read(0xa000) == 0x42, "RAM 8 Kio intacte");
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
    const auto rom = banked_rom(6, 0x13, 3);
    InterruptController irq;
    Bus bus(rom, irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    const auto start = bus.dots();
    bus.write_mcycle(0x2000, 0x60);
    check(bus.read_mcycle(0x4000) == 0x60 && bus.dots() - start == (doubled ? 4u : 8u),
          "Sélection et lecture CPU cadencées");
    gdma(bus, 0x4000, 0);
    check(bus.peek(0x8000) == 0x60 && bus.peek(0x800f) == 0x60, "GDMA de banque ROM 60");
    bus.write_mcycle(0x0000, 0x0a);
    bus.write_mcycle(0x4000, 3);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xa000u + i), static_cast<std::uint8_t>(i));
    bus.write_mcycle(0xff46, 0xa0);
    bus.idle_mcycle();
    check(bus.read_mcycle(0xa000) == 0xff, "Conflit OAM DMA sur cartouche");
    for (unsigned i = 0; i < 159; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00u + i)) == i, "OAM DMA de banque RAM 3");
    gdma(bus, 0xa000, 0x10);
    check(bus.peek(0x8010) == 0 && bus.peek(0x801e) == 14, "GDMA RAM sélectionnée");
    bus.write_mcycle(0x4000, 8);
    gdma(bus, 0xa000, 0x20);
    check(bus.peek(0x8020) == 0xff && bus.peek(0x802f) == 0xff, "GDMA sélection RTC non mappée");
}

void program() {
    auto rom = banked_rom(5, 0x12, 3);
    constexpr std::array<std::uint8_t, 8> entry{0x3e,0x20,0xea,0x00,0x20,0xc3,0x00,0x40};
    constexpr std::array<std::uint8_t, 22> target{
        0x3e,0x0a,0xea,0x00,0x00,0x3e,0x03,0xea,0x00,0x40,0x3e,0xba,0xea,0x23,0xa1,
        0xfa,0x23,0xa1,0xea,0x00,0xc0,0x76};
    std::copy(entry.begin(), entry.end(), rom.begin() + 0x100);
    std::copy(target.begin(), target.end(), rom.begin() + 0x20 * 0x4000);
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 12; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && bus.peek(0xc000) == 0xba && cpu.state().pc == 0x4016 &&
          bus.mcycles() == 37, "Programme CPU : commutation ROM 20, RAM 3 et lecture");
}
} // namespace

int main() {
    headers();
    rom_banks();
    ram_banks();
    bus_dma(false);
    bus_dma(true);
    program();
    std::cout << "CGB: MBC3 sans RTC, ROM/RAM, CPU et DMA OK\n";
}
