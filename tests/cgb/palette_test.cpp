#include "memory/bus.hpp"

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
} // namespace

int main() {
    palette_registers();
    std::cout << "CGB: palettes BG/OBJ, index, auto-incrément et RGB555 OK\n";
}
