#include "cartridge_fixture.hpp"
#include "memory/bus.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using test::banked_rom;
using Bytes = std::array<std::uint8_t, Rtc::battery_size>;
constexpr unsigned second = Rtc::dots_per_second;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void write_reg(Cartridge& cart, std::uint8_t reg, std::uint8_t value) {
    cart.write(0x4000, reg);
    cart.write(0xa000, value);
}

std::uint8_t read_reg(Cartridge& cart, std::uint8_t reg) {
    cart.write(0x4000, reg);
    return cart.read(0xa000);
}

void latch(Cartridge& cart) {
    cart.write(0x6000, 0);
    cart.write(0x6000, 1);
}

void unavailable() {
    constexpr std::array<std::array<std::uint8_t, 2>, 12> cases{{
        {0,0},{1,0},{3,2},{5,0},{6,0},{0x11,0},{0x12,2},{0x13,2},
        {0x19,0},{0x1b,4},{0x1c,0},{0x1e,5}}};
    for (const auto& entry : cases) {
        Cartridge cart(banked_rom(0, entry[0], entry[1]));
        Bytes data{1,1,2,3,4,0,0,0,0,0};
        const auto initial = data;
        check(cart.battery_rtc_size() == 0 && !cart.export_battery_rtc(data) &&
              !cart.import_battery_rtc(data) && data == initial &&
              !cart.export_battery_rtc({}) && !cart.import_battery_rtc({}), "RTC absent");
    }
    Cartridge synthetic(banked_rom(0, 0x0f, 0), Cartridge::ImageKind::synthetic);
    check(synthetic.battery_rtc_size() == 0, "RTC synthétique non déclaré");
}

void encoding_and_invalid() {
    Cartridge cart(banked_rom(1, 0x0f, 0));
    cart.write(0, 0x0a);
    write_reg(cart, 8, 63); write_reg(cart, 9, 62); write_reg(cart, 10, 31);
    write_reg(cart, 11, 0xab); write_reg(cart, 12, 0x81);
    cart.tick(0x345678u);
    latch(cart);
    write_reg(cart, 9, 61);
    const Bytes expected{1,63,61,31,0xab,0x81,0x78,0x56,0x34,0};
    Bytes saved{};
    check(cart.battery_rtc_size() == saved.size() && cart.export_battery_rtc(saved) &&
          saved == expected && read_reg(cart, 9) == 62, "Version, ordre LE, valeurs hors plage et latch distinct");
    std::array<std::uint8_t, 9> short_buffer{};
    std::array<std::uint8_t, 11> long_buffer{};
    short_buffer.fill(0x55); long_buffer.fill(0x66);
    check(!cart.export_battery_rtc(short_buffer) && !cart.export_battery_rtc(long_buffer) &&
          !cart.export_battery_rtc({}) && !cart.import_battery_rtc(short_buffer) &&
          !cart.import_battery_rtc(long_buffer) && !cart.import_battery_rtc({}), "Taille exacte exigée");
    check(std::all_of(short_buffer.begin(), short_buffer.end(), [](auto x) { return x == 0x55; }) &&
          std::all_of(long_buffer.begin(), long_buffer.end(), [](auto x) { return x == 0x66; }),
          "Export refusé ne touche pas le tampon");
    constexpr std::array<std::array<std::uint8_t, 2>, 7> invalid{{
        {0,2},{1,0x40},{2,0x80},{3,0x20},{5,0x02},{8,0x40},{9,0x80}}};
    cart.write(0x6000, 0);
    for (const auto& entry : invalid) {
        auto malformed = saved;
        malformed[entry[0]] = entry[1];
        Bytes after{};
        check(!cart.import_battery_rtc(malformed) && cart.export_battery_rtc(after) &&
              after == expected && read_reg(cart, 9) == 62, "Import invalide atomique");
    }
    cart.write(0x6000, 1);
    check(read_reg(cart, 9) == 61, "Armement préservé après refus");
    // Les valeurs hors plage calendaire sont des états matériels représentables.
    Cartridge restored(banked_rom(1, 0x0f, 0));
    check(restored.import_battery_rtc(saved), "Valeurs hors plage mais bits valides acceptés");
    restored.write(0, 0x0a);
    check(read_reg(restored, 8) == 0, "Latch initial non restauré");
    latch(restored);
    check(read_reg(restored, 8) == 63 && read_reg(restored, 10) == 31, "Latch après import");
}

void resume(bool halted) {
    Cartridge source(banked_rom(1, 0x0f, 0));
    source.write(0, 0x0a);
    write_reg(source, 8, 59); write_reg(source, 9, 59); write_reg(source, 10, 23);
    write_reg(source, 11, 255); write_reg(source, 12, 1);
    source.tick(second - 1);
    if (halted) write_reg(source, 12, 0x41);
    source.write(0, 0);
    Bytes saved{};
    check(source.export_battery_rtc(saved), "Export RTC sans activation RAM");
    Cartridge restored(banked_rom(1, 0x0f, 0));
    check(restored.import_battery_rtc(saved) && restored.read(0xa000) == 0xff,
          "Import RTC sans modifier activation RAM");
    restored.write(0, 0x0a); source.write(0, 0x0a);
    if (halted) {
        restored.tick(second * 2);
        Bytes same{};
        check(restored.export_battery_rtc(same) && same == saved, "Halt et fraction préservés");
        write_reg(restored, 12, 1); write_reg(source, 12, 1);
    }
    restored.tick(1); source.tick(1);
    Bytes expected{}, actual{};
    check(source.export_battery_rtc(expected) && restored.export_battery_rtc(actual) &&
          actual == expected && actual == Bytes{1,0,0,0,0,0x80,0,0,0,0},
          "Reprise exacte et report au jour 512");
    restored.tick(second + 42); source.tick(second + 42);
    check(source.export_battery_rtc(expected) && restored.export_battery_rtc(actual) &&
          actual == expected, "Reprises déterministes");
}

void independent_ram_latch() {
    Cartridge cart(banked_rom(1, 0x10, 3));
    cart.write(0, 0x0a);
    cart.write(0x2000, 2);
    write_reg(cart, 3, 0x55);
    write_reg(cart, 8, 42);
    latch(cart);
    cart.write(0x6000, 0);
    const Bytes saved{1,9,8,7,6,0x80,1,2,3,0};
    check(cart.import_battery_rtc(saved) && cart.read(0xa000) == 42 &&
          cart.read(0x4000) == 2, "Import ne modifie ni copie verrouillée ni sélection ROM/RTC");
    cart.write(0x6000, 1);
    check(cart.read(0xa000) == 9 && read_reg(cart, 3) == 0x55, "Armement et RAM préservés");
    test::Rom ram(cart.battery_ram_size(), 0x77);
    Bytes actual{};
    check(cart.import_battery_ram(ram) && cart.export_battery_rtc(actual) && actual == saved,
          "Import RAM ne modifie pas les compteurs vivants");
}

void bus_transfer(bool doubled) {
    InterruptController irq;
    Bus bus(banked_rom(1, 0x0f, 0), irq);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0, 0x0a); bus.write_mcycle(0x4000, 8);
    const auto before = bus.dots();
    const auto cycles = bus.mcycles();
    const unsigned step = doubled ? 2 : 4;
    const auto phase = second - 3 * step;
    const Bytes data{1,12,0,0,0,0,static_cast<std::uint8_t>(phase),
                     static_cast<std::uint8_t>(phase >> 8),static_cast<std::uint8_t>(phase >> 16),0};
    Bytes out{};
    check(bus.battery_rtc_size() == data.size() && bus.import_battery_rtc(data) &&
          bus.export_battery_rtc(out) && out == data && bus.dots() == before &&
          bus.mcycles() == cycles, "Transferts RTC sans cycle");
    bus.write_mcycle(0x6000, 0); bus.write_mcycle(0x6000, 1);
    check(bus.peek(0xa000) == 12, "Avant la seconde");
    bus.write_mcycle(0x6000, 0); bus.write_mcycle(0x6000, 1);
    check(bus.peek(0xa000) == 13 && bus.dots() - before == step * 4,
          "Fraction restaurée aux deux vitesses");
}
} // namespace

int main() {
    unavailable();
    encoding_and_invalid();
    resume(false);
    resume(true);
    independent_ram_latch();
    bus_transfer(false);
    bus_transfer(true);
    std::cout << "CGB: RTC batterie, reprise déterministe et validation OK\n";
}
