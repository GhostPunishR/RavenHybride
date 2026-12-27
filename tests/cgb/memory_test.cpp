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

void banked_wram() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    check(bus.peek(0xff70) == 0xf9, "SVBK initial synthétique");
    bus.write_mcycle(0xc000, 0x11);
    bus.write_mcycle(0xcfff, 0x22);
    for (unsigned bank = 1; bank <= 7; ++bank) {
        bus.write_mcycle(0xff70, static_cast<std::uint8_t>(0xf8 | bank));
        check(bus.peek(0xff70) == (0xf8 | bank), "SVBK masque");
        check(bus.peek(0xd000) == 0 && bus.peek(0xdfff) == 0, "WRAM banque initialement indépendante");
        bus.write_mcycle(0xd000, static_cast<std::uint8_t>(bank));
        bus.write_mcycle(0xfdff, static_cast<std::uint8_t>(0x10 + bank));
        bus.write_mcycle(0xdfff, static_cast<std::uint8_t>(0x20 + bank));
        check(bus.peek(0xf000) == bank && bus.peek(0xddff) == 0x10 + bank, "WRAM miroir banque");
        check(bus.peek(0xe000) == 0x11 && bus.peek(0xefff) == 0x22, "WRAM banque fixe");
    }
    for (unsigned bank = 1; bank <= 7; ++bank) {
        bus.write_mcycle(0xff70, static_cast<std::uint8_t>(bank));
        check(bus.read_mcycle(0xd000) == bank && bus.peek(0xf000) == bank &&
              bus.peek(0xddff) == 0x10 + bank && bus.peek(0xdfff) == 0x20 + bank,
              "WRAM conservation banque et extrémités");
    }
    bus.write_mcycle(0xff70, 0xf8);
    check(bus.peek(0xff70) == 0xf8 && bus.peek(0xd000) == 1, "SVBK zéro mappe banque 1");
    bus.write_mcycle(0xe000, 0x44);
    check(bus.peek(0xc000) == 0x44, "Miroir fixe écriture");
}

void banked_vram() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    check(bus.peek(0xff4f) == 0xfe, "VBK initial");
    bus.write_mcycle(0x8000, 0x11);
    bus.write_mcycle(0x9fff, 0x22);
    bus.write_mcycle(0xff4f, 0xff);
    check(bus.peek(0xff4f) == 0xff && bus.peek(0x8000) == 0 && bus.peek(0x9fff) == 0,
          "VRAM banque 1 séparée");
    bus.write_mcycle(0x8000, 0x33);
    bus.write_mcycle(0x9fff, 0x44);
    bus.write_mcycle(0xff4f, 0xfe);
    check(bus.peek(0x8000) == 0x11 && bus.peek(0x9fff) == 0x22, "VRAM conservation banque 0");
    bus.write_mcycle(0xff4f, 1);
    const auto cycles = bus.mcycles();
    check(bus.read_mcycle(0x8000) == 0x33 && bus.mcycles() == cycles + 1 &&
          bus.peek(0x9fff) == 0x44 && bus.mcycles() == cycles + 1,
          "VRAM lecture cadencée et observation");
}
} // namespace

int main() {
    banked_wram();
    banked_vram();
    std::cout << "CGB: 8 banques WRAM, 2 banques VRAM et miroirs OK\n";
}
