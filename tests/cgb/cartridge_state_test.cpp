#include "cartridge_fixture.hpp"
#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using test::banked_rom;
using Bytes = std::vector<std::uint8_t>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

Bytes snapshot(const Cartridge& cart) {
    Bytes bytes(cart.snapshot_size());
    check(cart.export_state(bytes), "Export cartouche");
    return bytes;
}

void rejects(Cartridge& cart, std::size_t index, std::uint8_t value) {
    const auto before = snapshot(cart);
    auto bad = before;
    bad[index] = value;
    if (bad.size() > 100 && index != bad.size() - 1) bad.back() ^= 1;
    check(!cart.import_state(bad) && snapshot(cart) == before, "Refus atomique");
}

void sizes_and_geometry() {
    Cartridge plain(banked_rom(0,0,0));
    Cartridge synthetic(banked_rom(0,0x1e,5),Cartridge::ImageKind::synthetic);
    check(snapshot(plain) == Bytes{1,0,0,0} && snapshot(synthetic) == Bytes{1,0xff,0,0},
          "ROM-only et synthétique");
    check(!plain.import_state(snapshot(synthetic)) && !synthetic.import_state(snapshot(plain)),
          "Identité du type");
    Cartridge a(banked_rom(0,2,2)), b(banked_rom(1,2,2)), c(banked_rom(0,3,2));
    check(!a.import_state(snapshot(b)) && !a.import_state(snapshot(c)), "Géométrie ROM et type");
    const auto normal = snapshot(a);
    Bytes over(normal.size()+1,0xa5), under(normal.size()-1,0xa5);
    const auto before = over;
    check(!a.export_state(over) && !a.export_state(under) && !a.export_state({}) &&
          over == before && std::all_of(under.begin(),under.end(),[](auto n){ return n == 0xa5; }),
          "Taille export exacte");
    check(!a.import_state(over) && !a.import_state(under) && !a.import_state({}) &&
          snapshot(a) == normal, "Taille import exacte");
    rejects(a,0,2); rejects(a,1,3); rejects(a,2,1); rejects(a,3,3);
}

void mbc1() {
    const auto rom = banked_rom(4,2,3);
    Cartridge a(rom), b(rom);
    a.write(0,0x0a); a.write(0x6000,1);
    for (unsigned bank=0; bank<4; ++bank) {
        a.write(0x4000,static_cast<std::uint8_t>(bank));
        a.write(0xa000,static_cast<std::uint8_t>(0x40+bank));
        a.write(0xbfff,static_cast<std::uint8_t>(0x50+bank));
    }
    a.write(0x2000,0);
    const auto bytes = snapshot(a);
    check(bytes.size() == 8+0x8000 && bytes[4] == 0 && bytes[5] == 3 &&
          bytes[6] == 1 && bytes[7] == 1 && bytes[8+3*0x2000] == 0x43, "Format MBC1");
    check(b.import_state(bytes) && snapshot(b) == bytes && b.read(0x4000) == 1 &&
          b.read(0xa000) == 0x43 && b.read(0xbfff) == 0x53 && b.battery_ram_size() == 0,
          "RAM volatile et zéro brut restaurés");
    for (unsigned bank=0; bank<4; ++bank) {
        b.write(0x4000,static_cast<std::uint8_t>(bank));
        check(b.read(0xa000) == 0x40+bank && b.read(0xbfff) == 0x50+bank, "RAM toutes banques");
    }
    rejects(a,4,32); rejects(a,5,4); rejects(a,6,2); rejects(a,7,2);
}

void mbc2() {
    for (auto type : std::array<std::uint8_t,2>{5,6}) {
        const auto rom = banked_rom(3,type,0);
        Cartridge a(rom), b(rom);
        a.write(0,0x0a); a.write(0x2100,0xf);
        a.write(0xa000,0x93); a.write(0xbfff,0xbe);
        a.write(0,0);
        const auto bytes = snapshot(a);
        check(bytes.size() == 518 && bytes[4] == 15 && bytes[5] == 0 &&
              bytes[6] == 3 && bytes.back() == 14, "Format MBC2");
        check(b.import_state(bytes) && b.read(0x4000) == 15 && b.read(0xa000) == 0xff,
              "Banque et verrou RAM");
        b.write(0,0x0a);
        check(b.read(0xa200) == 0xf3 && b.read(0xbfff) == 0xfe, "Cellules et miroirs");
        rejects(a,4,16); rejects(a,5,2); rejects(a,bytes.size()-1,0x10);
    }
}

void write_rtc(Cartridge& cart, std::uint8_t reg, std::uint8_t value) {
    cart.write(0x4000,reg); cart.write(0xa000,value);
}

void mbc3() {
    const auto rom = banked_rom(2,0x10,3);
    Cartridge a(rom), b(rom);
    a.write(0,0x0a); a.write(0x2000,7); a.write(0x4000,2); a.write(0xa000,0x83);
    write_rtc(a,8,7);
    a.write(0x6000,0); a.write(0x6000,1);
    write_rtc(a,8,59);
    write_rtc(a,9,59); write_rtc(a,10,23); write_rtc(a,11,255); write_rtc(a,12,1);
    a.tick(Rtc::dots_per_second-1);
    a.write(0x4000,8); a.write(0x6000,0);
    const auto bytes = snapshot(a);
    check(bytes.size() == 23+0x8000 && bytes[4] == 7 && bytes[5] == 8 &&
          bytes[7] == 1 && bytes[8] == 59 && bytes[17] == 7 && bytes[22] == 1,
          "Format MBC3 et latch distinct");
    check(b.import_state(bytes) && snapshot(b) == bytes &&
          b.read(0xa000) == 7 && b.read(0x4000) == 7, "Latch et banque restaurés");
    a.tick(1); b.tick(1); a.write(0x6000,1); b.write(0x6000,1);
    check(b.read(0xa000) == 0 && snapshot(a) == snapshot(b), "Reprise phase et armement");
    b.write(0x4000,12);
    check(b.read(0xa000) == 0x80, "Carry RTC après reprise");
    b.write(0x4000,2);
    check(b.read(0xa000) == 0x83, "RAM MBC3 restaurée");
    check(a.import_state(bytes), "Retour avant tick");
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,8>{{
        {4,128},{5,16},{6,2},{7,2},{8,64},{16,1},{17,64},{22,2}}})
        rejects(a,index,value);
    Cartridge no_rtc(banked_rom(1,0x12,2));
    no_rtc.write(0,0x0a); no_rtc.write(0x4000,15);
    const auto saved = snapshot(no_rtc);
    check(saved.size() == 7+0x2000 && saved[5] == 15 && no_rtc.import_state(saved), "MBC3 sans RTC");
}

void mbc5() {
    auto rom = banked_rom(8,0x1e,5);
    rom[0x100*0x4000] = 0x9a;
    Cartridge a(rom), b(rom);
    a.write(0,0x0a); a.write(0x2000,0); a.write(0x3000,1);
    a.write(0x4000,15); a.write(0xbfff,0x84);
    const auto bytes = snapshot(a);
    check(bytes.size() == 8+0x10000 && bytes[4] == 0 && bytes[5] == 1 &&
          bytes[6] == 15 && bytes[7] == 1 && bytes.back() == 0x84, "Format MBC5 rumble");
    check(b.import_state(bytes) && snapshot(b) == bytes && b.rumble_active() &&
          b.read(0x4000) == 0x9a && b.read(0xbfff) == 0x84, "Banque 256 et rumble");
    rejects(a,5,2); rejects(a,6,16); rejects(a,7,2);
    Cartridge standard(banked_rom(0,0x1b,4));
    standard.write(0,0x0a); standard.write(0x4000,15); standard.write(0xbfff,0x61);
    const auto high = snapshot(standard);
    check(high.size() == 8+0x20000 && high.back() == 0x61 && standard.import_state(high) &&
          !standard.rumble_active() && standard.read(0xbfff) == 0x61, "16 banques sans rumble");
}

void bus_boundary() {
    const auto rom = banked_rom(1,3,2);
    InterruptController irq;
    Bus bus(rom,irq);
    bus.write_mcycle(0,0x0a); bus.write_mcycle(0x2000,3); bus.write_mcycle(0xa000,0x11);
    Bytes saved(bus.cartridge_snapshot_size());
    check(bus.export_cartridge_state(saved), "Export bus");
    bus.write_mcycle(0xa000,0x22); bus.write_mcycle(0xc000,0x55); bus.write_mcycle(0xffff,0x1f);
    const auto cycles = bus.mcycles(), dots = bus.dots();
    check(bus.import_cartridge_state(saved) && bus.peek(0xa000) == 0x11 &&
          bus.peek(0x4000) == 3 && bus.peek(0xc000) == 0x55 && irq.enable() == 0x1f &&
          bus.mcycles() == cycles && bus.dots() == dots, "Bus : aucun cycle ni effet annexe");
}
}

int main() {
    sizes_and_geometry();
    mbc1();
    mbc2();
    mbc3();
    mbc5();
    bus_boundary();
}
