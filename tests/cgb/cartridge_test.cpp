#include "cartridge/cartridge.hpp"
#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Cartridge::rom_size>;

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

Rom image(std::uint8_t flag = 0x80) {
    Rom rom{};
    rom[0x143] = flag;
    rom[0x134] = 'R';
    rom[0x135] = 'H';
    seal_header(rom);
    return rom;
}

void rejects(std::span<const std::uint8_t> bytes, std::string_view message) {
    try {
        const Cartridge cart(bytes);
        static_cast<void>(cart);
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

void headers() {
    for (const auto flag : std::array<std::uint8_t, 2>{0x80, 0xc0}) {
        const auto rom = image(flag);
        const Cartridge cart(rom);
        check(cart.read(0x143) == flag && cart.read(0x14d) == rom[0x14d], "En-tête CGB valide et conservé");
    }

    auto rom = image();
    rejects({}, "Image vide refusée avant tout accès");
    rejects(std::span{rom}.first(0x14d), "En-tête tronqué refusé");
    rejects(std::span{rom}.first(rom.size() - 1), "ROM tronquée d'un octet");
    const std::vector<std::uint8_t> oversized(rom.size() + 1);
    rejects(oversized, "ROM trop grande");
    for (const auto offset : std::array<std::size_t, 4>{0x143, 0x147, 0x148, 0x149}) {
        for (const auto value : std::array<std::uint8_t, 4>{1, 2, 0x52, 0xff}) {
            auto bad = rom;
            bad[offset] = value;
            seal_header(bad);
            rejects(bad, "Champ d'en-tête non pris en charge malgré checksum valide");
        }
    }
    auto dmg = image(0);
    rejects(dmg, "Mode DMG non pris en charge");
    rom[0x134] ^= 1;
    rejects(rom, "Altération de l'en-tête détectée");
    rom = image();
    ++rom[0x14d];
    rejects(rom, "Checksum incorrect détecté");

    bool rejected = false;
    InterruptController irq;
    try {
        Bus bus(rom, irq);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "Le bus exige un en-tête valide par défaut");
    Bus synthetic(rom, irq, Cartridge::ImageKind::synthetic);
    check(synthetic.peek(0x14d) == rom[0x14d], "Programmes synthétiques explicitement sans validation");
}

void bus_mapping(bool doubled) {
    auto rom = image();
    rom[0x0000] = 0x12;
    rom[0x3fff] = 0x34;
    rom[0x4000] = 0x56;
    rom[0x7fff] = 0x78;
    InterruptController irq;
    Bus bus(rom, irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    rom.fill(0); // La cartouche possède sa propre copie.
    const auto start = bus.dots();
    check(bus.peek(0) == 0x12 && bus.peek(0x3fff) == 0x34 &&
          bus.peek(0x4000) == 0x56 && bus.peek(0x7fff) == 0x78, "Deux fenêtres ROM et copie indépendante");
    check(bus.dots() == start, "Observation sans cycle");
    for (const auto address : std::array<std::uint16_t, 6>{0, 0x2000, 0x3fff, 0x4000, 0x6000, 0x7fff})
        bus.write_mcycle(address, 0xff);
    check(bus.peek(0) == 0x12 && bus.peek(0x3fff) == 0x34 &&
          bus.peek(0x4000) == 0x56 && bus.peek(0x7fff) == 0x78, "Écritures ROM sans effet");
    check(bus.read_mcycle(0xa000) == 0xff && bus.read_mcycle(0xbfff) == 0xff, "RAM externe absente");
    bus.write_mcycle(0xa000, 0x42);
    bus.write_mcycle(0xbfff, 0x19);
    check(bus.peek(0xa000) == 0xff && bus.peek(0xbfff) == 0xff, "Aucune RAM fantôme");
    check(bus.read_mcycle(0x4000) == 0x56 && bus.dots() - start == 11u * (doubled ? 2u : 4u),
          "Accès cartouche cadencés aux deux vitesses");
}

void execution() {
    auto rom = image();
    // JP $4000, LD A,$42, LD ($C000),A, HALT : programme original.
    rom[0x100] = 0xc3; rom[0x101] = 0; rom[0x102] = 0x40;
    rom[0x4000] = 0x3e; rom[0x4001] = 0x42;
    rom[0x4002] = 0xea; rom[0x4003] = 0; rom[0x4004] = 0xc0;
    rom[0x4005] = 0x76;
    InterruptController irq;
    Bus bus(rom, irq);
    Cpu cpu(bus, irq);
    for (unsigned i = 0; i < 4; ++i) static_cast<void>(cpu.step());
    check(cpu.state().halted && bus.peek(0xc000) == 0x42 && cpu.state().pc == 0x4006,
          "Exécution depuis la seconde banque ROM-only");
    check(bus.mcycles() == 11 && bus.dots() == 44, "Cycles du programme cartouche");
}
} // namespace

int main() {
    headers();
    bus_mapping(false);
    bus_mapping(true);
    execution();
    std::cout << "CGB: en-tête, ROM-only, accès cartouche et CPU OK\n";
}
