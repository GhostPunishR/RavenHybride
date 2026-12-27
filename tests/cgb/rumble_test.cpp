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
    rejects(banked_rom(1, 0x1c, 2), "Type 1C sans RAM");
    for (auto type : std::array<std::uint8_t, 2>{0x1d,0x1e}) {
        for (auto code : std::array<std::uint8_t, 5>{0,1,4,6,0xff})
            rejects(banked_rom(1, type, code), "RAM incompatible avec MBC5 et vibration");
    }
    auto rom = banked_rom(8, 0x1c, 0);
    rom[0x100u * 0x4000u + 1] = 0x42;
    Cartridge cart(rom);
    cart.write(0x2000, 0); cart.write(0x3000, 1);
    check(cart.read(0x4001) == 0x42, "ROM 8 Mio compatible avec vibration");
    cart.write(0x4000, 8);
    check(cart.rumble_active() && cart.read(0x4001) == 0x42, "ROM indépendante de la vibration");
}

void controls_without_ram() {
    Cartridge cart(banked_rom(0, 0x1c, 0));
    check(!cart.rumble_active(), "Moteur initialement arrêté");
    cart.write(0x4000, 8);
    check(cart.rumble_active(), "Vibration sans activation RAM");
    cart.write(0x0000, 0x0a); cart.write(0xa000, 0x55);
    check(cart.rumble_active() && cart.read(0xa000) == 0xff, "Vibration sans RAM externe");
    cart.write(0x0000, 0);
    cart.tick(10000);
    cart.write(0x6000, 0);
    check(cart.rumble_active(), "Vibration maintenue hors registre");
    cart.write(0x5fff, 0xf7);
    check(!cart.rumble_active(), "Arrêt du moteur par bit 3");
    for (unsigned value = 0; value < 256; ++value) {
        cart.write(value % 2 == 0 ? 0x4000 : 0x5fff, static_cast<std::uint8_t>(value));
        check(cart.rumble_active() == ((value & 8u) != 0), "Seul le bit 3 pilote le moteur");
    }
    Cartridge other(banked_rom(0, 0x1c, 0));
    check(cart.rumble_active() && !other.rumble_active(), "Instances de cartouche indépendantes");
}

void ram_and_motor() {
    for (auto type : std::array<std::uint8_t, 2>{0x1d,0x1e}) {
        for (auto code : std::array<std::uint8_t, 3>{2,3,5}) {
            const unsigned count = code == 2 ? 1u : (code == 3 ? 4u : 8u);
            Cartridge cart(banked_rom(1, type, code));
            cart.write(0, 0x0a);
            for (unsigned bank = 0; bank < 8; ++bank) {
                cart.write(0x4000, static_cast<std::uint8_t>(bank));
                cart.write(0xa000, static_cast<std::uint8_t>(bank + 1));
                cart.write(0xbfff, static_cast<std::uint8_t>(bank + 0x20));
            }
            for (unsigned value = 0; value < 256; ++value) {
                cart.write(0x5fff, static_cast<std::uint8_t>(value));
                const auto bank = value & 7u;
                check(cart.rumble_active() == ((value & 8u) != 0), "Bit moteur indépendant");
                check(cart.read(0xa000) == (bank < count ? bank + 1 : 0xffu) &&
                      cart.read(0xbfff) == (bank < count ? bank + 0x20 : 0xffu),
                      "Trois bits RAM, même banque avec ou sans vibration");
                if (bank >= count) cart.write(0xa000, 0x99);
            }
            cart.write(0, 0);
            cart.write(0x4000, 8);
            cart.write(0xa000, 0x99);
            check(cart.rumble_active() && cart.read(0xa000) == 0xff, "Accès RAM désactivé sans arrêter le moteur");
            cart.write(0x4000, 0);
            check(!cart.rumble_active(), "Moteur contrôlable sans accès RAM");
            cart.write(0, 0x0a);
            check(cart.read(0xa000) == 1, "RAM conservée");
        }
    }
}

void standard_unchanged() {
    Cartridge cart(banked_rom(1, 0x1b, 4));
    cart.write(0, 0x0a);
    cart.write(0xa000, 0x22);
    cart.write(0x4000, 8); cart.write(0xa000, 0x88);
    check(!cart.rumble_active() && cart.read(0xa000) == 0x88, "Bit 3 RAM standard");
    cart.write(0x4000, 0);
    check(!cart.rumble_active() && cart.read(0xa000) == 0x22, "Banques 0 et 8 distinctes");
    Cartridge rom_only(banked_rom(0, 0, 0));
    rom_only.write(0x4000, 8);
    check(!rom_only.rumble_active(), "Aucun moteur fictif pour ROM-only");
}

void bus_dma(bool doubled) {
    InterruptController irq;
    Bus bus(banked_rom(1, 0x1e, 5), irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0, 0x0a);
    bus.write_mcycle(0x4000, 7);
    for (unsigned i = 0; i < 160; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xa000u + i), static_cast<std::uint8_t>(i + 1));
    const auto start = bus.dots();
    bus.write_mcycle(0x4000, 15);
    check(bus.rumble_active() && bus.dots() == start + (doubled ? 2u : 4u),
          "Observation du moteur sans avancer le temps");
    bus.write_mcycle(0xff46, 0xa0);
    for (unsigned i = 0; i < 161; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00u + i)) == i + 1, "OAM DMA de banque 7 avec vibration");
    bus.write_mcycle(0xff51, 0xa0); bus.write_mcycle(0xff52, 0);
    bus.write_mcycle(0xff53, 0); bus.write_mcycle(0xff54, 0);
    bus.write_mcycle(0xff55, 0);
    while (bus.dma_blocked()) bus.idle_mcycle();
    check(bus.peek(0x8000) == 1 && bus.peek(0x800f) == 16 && bus.rumble_active(),
          "GDMA de banque 7 sans modifier le moteur");
    bus.write_mcycle(0x4000, 7);
    check(!bus.rumble_active() && bus.read_mcycle(0xa000) == 1, "Arrêt sans changer de banque");
}

void program() {
    auto rom = banked_rom(0, 0x1c, 0);
    constexpr std::array<std::uint8_t, 11> code{
        0x3e,0x08,0xea,0x00,0x40,0x3e,0x00,0xea,0xff,0x5f,0x76};
    std::copy(code.begin(), code.end(), rom.begin() + 0x100);
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 2; ++i) static_cast<void>(cpu.step());
    check(bus.rumble_active() && bus.mcycles() == 6, "Programme CPU : moteur actif");
    for (unsigned i = 0; i < 3; ++i) static_cast<void>(cpu.step());
    check(!bus.rumble_active() && cpu.state().halted && bus.mcycles() == 13,
          "Programme CPU : moteur arrêté et cycles conservés");
}
} // namespace

int main() {
    headers();
    controls_without_ram();
    ram_and_motor();
    standard_unchanged();
    bus_dma(false);
    bus_dma(true);
    program();
    std::cout << "CGB: MBC5 avec vibration, RAM trois bits, CPU et DMA OK\n";
}
