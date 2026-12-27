#include "cartridge_fixture.hpp"
#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
constexpr auto second = Rtc::dots_per_second;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void write_reg(Cartridge& cart, std::uint8_t reg, std::uint8_t value) {
    cart.write(0x4000, reg);
    cart.write(0xbfff, value);
}

std::uint8_t read_reg(Cartridge& cart, std::uint8_t reg) {
    cart.write(0x5fff, reg);
    const auto value = cart.read(0xa000);
    check(cart.read(0xbfff) == value, "Miroir RTC sur toute la fenêtre");
    return value;
}

void latch(Cartridge& cart) {
    cart.write(0x6000, 0);
    cart.write(0x7fff, 1);
}

void selection() {
    Cartridge cart(test::banked_rom(6, 0x10, 3));
    write_reg(cart, 8, 42);
    latch(cart);
    check(read_reg(cart, 8) == 0xff, "RTC initialement désactivé");
    cart.write(0x1fff, 0xfa);
    check(read_reg(cart, 8) == 0, "Écriture RTC désactivée ignorée");
    write_reg(cart, 0xf8, 42);
    write_reg(cart, 3, 0x55);
    latch(cart);
    check(read_reg(cart, 8) == 42, "RTC indépendant de la RAM");
    cart.write(0x4000, 3);
    check(cart.read(0xbfff) == 0x55 && cart.read(0xa000) == 0,
          "RAM indépendante du RTC, sans miroir de registre");
    for (auto reg : std::array<std::uint8_t, 7>{4,5,6,7,13,14,15}) {
        write_reg(cart, reg, 0xff);
        check(read_reg(cart, reg) == 0xff, "Sélection invalide ouverte");
    }
    cart.write(0, 0);
    cart.tick(second);
    write_reg(cart, 8, 1);
    latch(cart);
    cart.write(0, 0x0a);
    check(read_reg(cart, 8) == 43, "Horloge indépendante de l'activation RAM");
    Cartridge timer(test::banked_rom(1, 0x0f, 0));
    timer.write(0, 0x0a);
    write_reg(timer, 0, 0x42);
    check(read_reg(timer, 0) == 0xff, "Type 0F sans RAM");
    timer.tick(second);
    latch(timer);
    check(read_reg(timer, 8) == 1, "Type 0F avec RTC indépendant");
    for (auto type : std::array<std::uint8_t, 3>{0x11,0x12,0x13}) {
        Cartridge no_timer(test::banked_rom(1, type, type == 0x11 ? 0 : 2));
        no_timer.write(0, 0x0a);
        no_timer.tick(second);
        write_reg(no_timer, 8, 42);
        latch(no_timer);
        check(read_reg(no_timer, 8) == 0xff, "RTC absent pour types 11 à 13");
    }
}

void snapshots() {
    Cartridge cart(test::banked_rom(1, 0x0f, 0));
    cart.write(0, 0x0a);
    write_reg(cart, 8, 58);
    cart.write(0x6000, 1);
    check(read_reg(cart, 8) == 0, "Première écriture 1 sans armement");
    latch(cart);
    check(read_reg(cart, 8) == 58, "Verrouillage initial");
    cart.tick(second - 1);
    latch(cart);
    check(read_reg(cart, 8) == 58, "Pas de seconde anticipée");
    cart.tick(1);
    check(read_reg(cart, 8) == 58, "Copie stable après progression");
    cart.write(0x6000, 1);
    check(read_reg(cart, 8) == 58, "1 répété sans verrouillage");
    cart.write(0x6000, 0);
    cart.write(0x6000, 2);
    cart.write(0x6000, 1);
    check(read_reg(cart, 8) == 58, "Séquence interrompue");
    latch(cart);
    check(read_reg(cart, 8) == 59, "Séquence valide");
    cart.tick(second);
    latch(cart);
    check(read_reg(cart, 8) == 0 && read_reg(cart, 9) == 1, "Retenue minute");
    write_reg(cart, 8, 12);
    check(read_reg(cart, 8) == 0, "Écriture sur registre vivant uniquement");
    latch(cart);
    check(read_reg(cart, 8) == 12, "Nouveau verrouillage après écriture");
}

void rollover() {
    Rtc rtc;
    rtc.write(8, 59);
    rtc.write(9, 59);
    rtc.write(10, 23);
    rtc.write(11, 0xff);
    rtc.write(12, 0);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(9) == 0 && rtc.read(10) == 0 &&
          rtc.read(11) == 0 && rtc.read(12) == 1, "Jour 255 vers 256 sans Carry");
    rtc.write(8, 59);
    rtc.write(9, 59);
    rtc.write(10, 23);
    rtc.write(11, 0xff);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(9) == 0 && rtc.read(10) == 0 &&
          rtc.read(11) == 0 && rtc.read(12) == 0x80, "Jour 511 vers 0 avec Carry");
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 1 && rtc.read(12) == 0x80, "Carry persistant");
    rtc.write(12, 0);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(12) == 0, "Carry effaçable");
    rtc.write(8,0xff); rtc.write(9,0xff); rtc.write(10,0xff); rtc.write(12,0xff);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0x3f && rtc.read(9) == 0x3f &&
          rtc.read(10) == 0x1f && rtc.read(12) == 0xc1, "Masques des registres");
}

void halt_and_phase() {
    Rtc rtc;
    rtc.tick(second / 2);
    rtc.write(12, 0x40);
    rtc.tick(second * 3);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(12) == 0x40, "Halt gèle les compteurs");
    rtc.write(12, 0);
    rtc.write(9, 5);
    rtc.tick(second / 2 - 1);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(9) == 5 && rtc.read(12) == 0, "Phase préservée pendant Halt et écriture minute");
    rtc.tick(1);
    rtc.tick(second * 3 + 12);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 4, "Plusieurs secondes en un tick");
    rtc.tick(second - 12);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 5, "Fraction conservée après tick groupé");
}

void seconds_reset_phase() {
    Rtc rtc;
    rtc.tick(second / 2);
    rtc.write(8, 5);
    rtc.tick(second - 1);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 5, "Écriture seconde remet la phase à zéro");
    rtc.tick(1);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 6, "Seconde entière après écriture");
}

void invalid_rollovers() {
    Rtc rtc;
    rtc.write(8, 60); rtc.write(9, 63); rtc.write(10, 28);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 61 && rtc.read(9) == 63 && rtc.read(10) == 28,
          "Seconde hors plage avance sans retenue");
    rtc.tick(second * 3);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(9) == 63, "Débordement six bits seconde sans retenue");
    rtc.write(8, 59);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(8) == 0 && rtc.read(9) == 0 && rtc.read(10) == 28,
          "Débordement six bits minute sans retenue");
    rtc.write(8, 59); rtc.write(9, 59); rtc.write(10, 31);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(10) == 0 && rtc.read(11) == 0, "Débordement cinq bits heure sans retenue");
    rtc.write(8, 59); rtc.write(9, 60);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(9) == 61 && rtc.read(10) == 0, "Minute hors plage avance");
    rtc.write(8, 59); rtc.write(9, 59); rtc.write(10, 24);
    rtc.tick(second);
    rtc.latch(0); rtc.latch(1);
    check(rtc.read(10) == 25 && rtc.read(11) == 0, "Heure hors plage avance");
}

void bus_clock(bool doubled) {
    InterruptController irq;
    Bus bus(test::banked_rom(1, 0x0f, 0), irq);
    bus.write_mcycle(0, 0x0a);
    bus.write_mcycle(0x4000, 8);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation KEY1");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    check(bus.double_speed() == doubled, "Vitesse attendue");
    const unsigned step = doubled ? 2 : 4;
    bus.write_mcycle(0x6000, 0);
    while (bus.dots() < second - 2 * step) bus.idle_halted_mcycle();
    bus.write_mcycle(0x6000, 1);
    check(bus.dots() == second - step && bus.peek(0xa000) == 0,
          "Avant la frontière en dots");
    bus.write_mcycle(0x6000, 0);
    bus.write_mcycle(0x6000, 1);
    check(bus.dots() == second + step && bus.peek(0xa000) == 1,
          "Horloge RTC indépendante de vitesse CPU, y compris KEY1 et HALT");
    bus.write_mcycle(0xa000, 42);
    bus.write_mcycle(0x6000, 0);
    bus.write_mcycle(0x6000, 1);
    bus.write_mcycle(0xff46, 0xa0);
    for (unsigned i = 0; i < 161; ++i) bus.idle_mcycle();
    check(bus.peek(0xfe00) == 42 && bus.peek(0xfe9f) == 42, "OAM DMA lit la copie RTC");
}
} // namespace

int main() {
    selection();
    snapshots();
    rollover();
    halt_and_phase();
    seconds_reset_phase();
    invalid_rollovers();
    bus_clock(false);
    bus_clock(true);
    std::cout << "CGB: RTC MBC3, verrouillage, Halt, Carry, dots et DMA OK\n";
}
