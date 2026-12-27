#include "cartridge_fixture.hpp"
#include "memory/bus.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using test::Rom;
using test::banked_rom;
constexpr std::size_t bank_size = 0x2000;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void unavailable() {
    constexpr std::array<std::array<std::uint8_t, 2>, 10> cases{{
        {0,0},{1,0},{2,2},{5,0},{0x0f,0},{0x11,0},{0x12,2},{0x19,0},{0x1a,4},{0x1c,0}}};
    for (const auto& entry : cases) {
        Cartridge cart(banked_rom(0, entry[0], entry[1]));
        std::array<std::uint8_t, 512> bytes{};
        bytes.fill(0x55);
        check(cart.battery_ram_size() == 0 && !cart.export_battery_ram(bytes) &&
              !cart.import_battery_ram(bytes) && !cart.export_battery_ram({}) &&
              !cart.import_battery_ram({}) && bytes.front() == 0x55,
              "Pas de transfert RAM batterie sans RAM persistante");
    }
    Cartridge volatile_rumble(banked_rom(0, 0x1d, 5));
    check(volatile_rumble.battery_ram_size() == 0, "Type 1D non persistant");
    Cartridge synthetic(banked_rom(0, 3, 2), Cartridge::ImageKind::synthetic);
    check(synthetic.battery_ram_size() == 0, "En-tête synthétique ignoré");
}

void rejected_sizes(Cartridge& cart, const Rom& expected) {
    Rom short_buffer(expected.size() - 1, 0x55);
    Rom long_buffer(expected.size() + 1, 0x66);
    check(!cart.export_battery_ram(short_buffer) && !cart.export_battery_ram(long_buffer) &&
          !cart.export_battery_ram({}), "Export exige la taille exacte");
    check(std::all_of(short_buffer.begin(), short_buffer.end(), [](auto x) { return x == 0x55; }) &&
          std::all_of(long_buffer.begin(), long_buffer.end(), [](auto x) { return x == 0x66; }),
          "Export refusé ne touche pas les tampons");
    check(!cart.import_battery_ram(short_buffer) && !cart.import_battery_ram(long_buffer) &&
          !cart.import_battery_ram({}), "Import exige la taille exacte");
    Rom actual(expected.size());
    check(cart.export_battery_ram(actual) && actual == expected, "Import refusé laisse la RAM intacte");
}

void external_ram(std::uint8_t type, std::uint8_t code, unsigned banks) {
    const auto rom = banked_rom(1, type, code);
    Cartridge source(rom);
    check(source.battery_ram_size() == bank_size * banks, "Taille de RAM batterie externe");
    Rom expected(source.battery_ram_size());
    source.write(0, 0x0a);
    if (type == 3) source.write(0x6000, 1);
    for (unsigned bank = 0; bank < banks; ++bank) {
        source.write(0x4000, static_cast<std::uint8_t>(bank));
        for (unsigned i = 0; i < bank_size; ++i) {
            const auto value = static_cast<std::uint8_t>(bank * 17u + i + (i >> 8));
            source.write(static_cast<std::uint16_t>(0xa000u + i), value);
            expected[bank * bank_size + i] = value;
        }
    }
    source.write(0, 0);
    Rom saved(expected.size());
    check(source.export_battery_ram(saved) && saved == expected, "Export toutes banques, RAM désactivée");
    rejected_sizes(source, expected);
    Cartridge restored(rom);
    restored.write(0x2000, 2);
    if (type == 0x1e) restored.write(0x4000, 8);
    if (type == 0x10) {
        restored.write(0, 0x0a);
        restored.write(0x4000, 8); restored.write(0xa000, 42);
        restored.write(0x6000, 0); restored.write(0x6000, 1);
        restored.write(0, 0);
    }
    check(restored.import_battery_ram(saved), "Import dans une nouvelle instance");
    check(restored.read(0xa000) == 0xff && restored.read(0x4000) == 2,
          "Import ne modifie ni activation RAM ni banque ROM");
    if (type == 0x1e) check(restored.rumble_active(), "Import ne modifie pas le moteur");
    restored.write(0, 0x0a);
    if (type == 0x10) check(restored.read(0xa000) == 42, "RTC verrouillé indépendant de la sauvegarde RAM");
    if (type == 3) restored.write(0x6000, 1);
    for (unsigned bank = 0; bank < banks; ++bank) {
        restored.write(0x4000, static_cast<std::uint8_t>(bank));
        for (unsigned i = 0; i < bank_size; ++i)
            check(restored.read(static_cast<std::uint16_t>(0xa000u + i)) == expected[bank * bank_size + i],
                  "RAM restaurée dans chaque banque");
    }
    saved[0] ^= 0xff;
    Rom reexport(expected.size());
    check(restored.export_battery_ram(reexport) && reexport == expected,
          "Import copie les données sans conserver de référence");
}

void mbc2_ram() {
    const auto rom = banked_rom(3, 6, 0);
    Cartridge source(rom);
    check(source.battery_ram_size() == 512, "512 cellules MBC2");
    source.write(0, 0x0a);
    Rom expected(512);
    for (unsigned i = 0; i < 512; ++i) {
        source.write(static_cast<std::uint16_t>(0xb000u + i), static_cast<std::uint8_t>(0xa0u + i));
        expected[i] = static_cast<std::uint8_t>(i & 15u);
    }
    source.write(0, 0);
    Rom data(512);
    check(source.export_battery_ram(data) && data == expected, "Export MBC2 : un nibble par octet");
    rejected_sizes(source, expected);
    for (auto& value : data) value |= 0xf0u;
    Cartridge restored(rom);
    restored.write(0x2100, 7);
    check(restored.import_battery_ram(data) && restored.read(0xa000) == 0xff &&
          restored.read(0x4000) == 7, "Import MBC2 sans modifier les registres");
    restored.write(0, 0x0a);
    for (unsigned i = 0; i < 0x2000; ++i)
        check(restored.read(static_cast<std::uint16_t>(0xa000u + i)) == (0xf0u | expected[i & 511u]),
              "Miroirs et nibbles MBC2 restaurés");
    check(restored.export_battery_ram(data) && data == expected, "Nibbles hauts ignorés à l'import");
}

void bus_transfer(bool doubled) {
    const auto rom = banked_rom(1, 0x1b, 3);
    InterruptController irq;
    Bus bus(rom, irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    Rom saved(bus.battery_ram_size(), 0x42);
    check(saved.size() == 4 * bank_size, "Taille exposée par le bus");
    saved[3 * bank_size] = 0x99;
    bus.write_mcycle(0, 0x0a); bus.write_mcycle(0x4000, 3);
    const auto before = bus.dots();
    const auto cycles = bus.mcycles();
    check(bus.import_battery_ram(saved) && bus.peek(0xa000) == 0x99 &&
          bus.export_battery_ram(saved) && bus.dots() == before && bus.mcycles() == cycles,
          "Transferts batterie sans cycle ni sélection modifiée");
    bus.write_mcycle(0xff46, 0xa0);
    for (unsigned i = 0; i < 161; ++i) bus.idle_mcycle();
    check(bus.peek(0xfe00) == 0x99 && bus.peek(0xfe9f) == 0x42, "DMA de RAM importée");
    bus.write_mcycle(0xa001, 0x33);
    check(bus.export_battery_ram(saved) && saved[3 * bank_size + 1] == 0x33, "Écriture CPU exportée");
}
} // namespace

int main() {
    unavailable();
    external_ram(3, 2, 1); external_ram(3, 3, 4);
    external_ram(0x10, 2, 1); external_ram(0x10, 3, 4);
    external_ram(0x13, 2, 1); external_ram(0x13, 3, 4);
    external_ram(0x1b, 2, 1); external_ram(0x1b, 3, 4);
    external_ram(0x1b, 4, 16); external_ram(0x1b, 5, 8);
    external_ram(0x1e, 2, 1); external_ram(0x1e, 3, 4); external_ram(0x1e, 5, 8);
    mbc2_ram();
    bus_transfer(false);
    bus_transfer(true);
    std::cout << "CGB: RAM batterie, import/export, MBC2 et intégration bus OK\n";
}
