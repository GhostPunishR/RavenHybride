#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace corvuscore::cgb;

namespace {
void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void palette_registers() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    for (const auto base : {0xff68, 0xff6a}) {
        const auto index = static_cast<std::uint16_t>(base);
        const auto data = static_cast<std::uint16_t>(base + 1);
        const unsigned seed = base == 0xff68 ? 0x20u : 0x80u;
        bus.write_mcycle(index, 0xc0);
        check(bus.peek(index) == 0xc0, "Palette index bit 6");
        for (unsigned i = 0; i < 64; ++i) {
            bus.write_mcycle(data, static_cast<std::uint8_t>(seed + i));
            check(bus.peek(index) == (0xc0u | ((i + 1) & 63)), "Palette auto-incrément et bouclage");
        }
        check(bus.read_mcycle(data) == seed && bus.peek(index) == 0xc0, "Lecture sans incrément");
        bus.write_mcycle(index, 5);
        check(bus.peek(index) == 0x45 && bus.read_mcycle(data) == seed + 5, "Index sans auto-incrément");
        bus.write_mcycle(data, 0xff);
        bus.write_mcycle(data, 0x19);
        check(bus.peek(index) == 0x45 && bus.peek(data) == 0x19, "Écriture index fixe");
        bus.write_mcycle(index, 4);
        check(bus.peek(data) == seed + 4, "Octet voisin intact");
    }
    bus.write_mcycle(0xff68, 0);
    bus.write_mcycle(0xff6a, 0);
    check(bus.peek(0xff69) == 0x20 && bus.peek(0xff6b) == 0x80, "BG et OBJ séparées");
    bus.write_mcycle(0xff68, 0x80);
    bus.write_mcycle(0xff69, 0x1f);
    bus.write_mcycle(0xff69, 0x7c);
    bus.write_mcycle(0xff68, 0);
    check(bus.peek(0xff69) == 0x1f, "RGB555 octet bas");
    bus.write_mcycle(0xff68, 1);
    check(bus.peek(0xff69) == 0x7c, "RGB555 octet haut");
}
void native_monochrome_writes(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic);
    Bus b(rom, irq_b, Cartridge::ImageKind::synthetic);
    for (auto* bus : {&a, &b}) {
        if (doubled) {
            bus->write_mcycle(0xff4d, 1);
            check(bus->begin_stop(), "Préparation double vitesse");
            for (unsigned i = 0; i < 2050; ++i) bus->advance_speed_switch();
            check(bus->double_speed(), "Double vitesse");
        }
        bus->write_mcycle(0xff68, 0x80);
        bus->write_mcycle(0xff69, 0x1f);
        bus->write_mcycle(0xff69, 0x00);
        bus->write_mcycle(0xff6a, 0x82);
        bus->write_mcycle(0xff6b, 0xe0);
        bus->write_mcycle(0xff6b, 0x03);
    }
    const auto writes = [&] {
        const auto dots = a.dots();
        const auto cycles = a.mcycles();
        for (const auto address : std::array<std::uint16_t, 3>{0xff47, 0xff48, 0xff49}) {
            a.write_mcycle(address, 0xe4);
            b.idle_mcycle();
        }
        check(a.dots() - dots == (doubled ? 6u : 12u) && a.mcycles() - cycles == 3,
              "Écritures monochromes cadencées");
        std::vector<std::uint8_t> sa(a.snapshot_size()), sb(b.snapshot_size());
        check(a.export_state(sa) && b.export_state(sb) && sa == sb,
              "Aucun effet sur l'état CGB natif, palettes et rendu inclus");
    };
    writes(); // LCD éteint.
    a.write_mcycle(0xff40, 0x91); b.write_mcycle(0xff40, 0x91);
    check((a.peek(0xff41) & 3) == 2, "Mode 2 attendu");
    writes();
    for (unsigned i = 0; i < 40 && (a.peek(0xff41) & 3) == 2; ++i) {
        a.idle_mcycle(); b.idle_mcycle();
    }
    check((a.peek(0xff41) & 3) == 3, "Mode 3 attendu");
    writes();
    for (unsigned i = 0; i < 228 && (a.peek(0xff41) & 3) != 0; ++i) {
        a.idle_mcycle(); b.idle_mcycle();
    }
    check((a.peek(0xff41) & 3) == 0, "HBlank attendu");
    writes();
}
} // namespace

int main() {
    palette_registers();
    native_monochrome_writes(false);
    native_monochrome_writes(true);
    std::cout << "CGB: palettes BG/OBJ, index, auto-incrément et RGB555 OK\n";
}
