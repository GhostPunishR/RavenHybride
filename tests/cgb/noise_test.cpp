#include "apu/apu.hpp"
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

void write(Apu& apu, std::uint16_t reg, std::uint8_t value) {
    apu.write(reg, value, false);
}

Apu noise(std::uint8_t polynomial, std::uint8_t envelope = 0xb0) {
    Apu apu;
    write(apu, 0xff26, 0x80);
    write(apu, 0xff21, envelope);
    write(apu, 0xff22, polynomial);
    write(apu, 0xff23, 0x80);
    return apu;
}

void power_and_masks() {
    Apu apu;
    check(apu.read(0xff1f) == 0xff && apu.read(0xff20) == 0xff &&
          apu.read(0xff21) == 0 && apu.read(0xff22) == 0 &&
          apu.read(0xff23) == 0xbf, "Masques CH4");
    write(apu, 0xff21, 0xf0);
    write(apu, 0xff22, 0xff);
    check(apu.read(0xff21) == 0 && apu.read(0xff22) == 0, "Registres ignorés hors tension");
    write(apu, 0xff26, 0x8f);
    write(apu, 0xff1f, 0xff);
    check(apu.read(0xff1f) == 0xff && apu.read(0xff26) == 0xf0, "FF1F et bits état NR52");
    write(apu, 0xff23, 0xc0);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff23) == 0xff, "Trigger DAC éteint");
    write(apu, 0xff21, 0xb0);
    write(apu, 0xff22, 0x08);
    write(apu, 0xff23, 0x80);
    check(apu.read(0xff26) == 0xf8 && apu.read(0xff21) == 0xb0 &&
          apu.read(0xff22) == 8 && apu.read(0xff23) == 0xbf, "CH4 actif");
    apu.tick(60);
    check(apu.read(0xff77) == 0xb0, "Noise sur demi-octet haut");
    write(apu, 0xff77, 0);
    check(apu.read(0xff77) == 0xb0, "PCM34 en lecture seule");
    write(apu, 0xff26, 0x80);
    check(apu.read(0xff77) == 0xb0 && apu.read(0xff26) == 0xf8, "NR52 inchangé");
    write(apu, 0xff21, 0);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff77) == 0, "DAC coupe CH4");
    write(apu, 0xff26, 0);
    check(apu.read(0xff22) == 0 && apu.read(0xff23) == 0xbf &&
          apu.read(0xff26) == 0x70, "Reset NR52");
}

void sequence(bool narrow) {
    const auto polynomial = static_cast<std::uint8_t>(narrow ? 8 : 0);
    auto apu = noise(polynomial);
    // Oracle indépendant : représentation XOR complémentaire, issue de RavenCore.
    unsigned reference = 0x7fffu;
    const unsigned steps = narrow ? 254u : 32767u;
    apu.tick(4); // Délai de départ supplémentaire.
    for (unsigned i = 0; i < steps; ++i) {
        const auto before = (reference & 1u) == 0 ? 0xb0 : 0;
        apu.tick(7);
        check(apu.read(0xff77) == before, "Pas de transition avant échéance");
        apu.tick(1);
        const unsigned bit = (reference ^ (reference >> 1u)) & 1u;
        reference = (reference >> 1u) | (bit << 14u);
        if (narrow) reference = (reference & ~0x40u) | (bit << 6u);
        check(apu.read(0xff77) == ((reference & 1u) == 0 ? 0xb0 : 0), "Séquence LFSR");
    }
    check(apu.read(0xff77) == 0, "Retour de sortie après période de séquence");
}

void divisors_and_retrigger() {
    constexpr std::array<unsigned, 8> periods{8, 16, 32, 48, 64, 80, 96, 112};
    // Le premier bit à 1 en mode court apparaît au septième pas.
    for (unsigned shift : {0u, 3u, 13u}) {
        for (unsigned divider = 0; divider < 8; ++divider) {
            auto apu = noise(static_cast<std::uint8_t>((shift << 4u) | 8u | divider));
            const unsigned first = 7u * (periods[divider] << shift) + 4u;
            apu.tick(first - 1);
            check(apu.read(0xff77) == 0, "Délai premier bit, diviseur et shift");
            apu.tick(1);
            check(apu.read(0xff77) == 0xb0, "Premier bit au dot prévu");
        }
    }
    auto apu = noise(8);
    apu.tick(60);
    write(apu, 0xff23, 0x80);
    apu.tick(63);
    check(apu.read(0xff77) == 0, "Redéclenchement efface le LFSR et ajoute huit dots");
    apu.tick(1);
    check(apu.read(0xff77) == 0xb0, "Premier bit après retrigger");
    for (const auto shift : {0xe8u, 0xf8u}) {
        auto frozen = noise(static_cast<std::uint8_t>(shift));
        frozen.tick(10000000);
        check(frozen.read(0xff77) == 0 && frozen.read(0xff26) == 0xf8, "Shift 14/15 ne cadence pas le LFSR");
        write(apu, 0xff22, static_cast<std::uint8_t>(shift));
        apu.tick(10000000);
        check(apu.read(0xff77) == 0xb0, "Shift 14/15 conserve le bit déjà haut");
    }
    auto locked = noise(0);
    locked.tick(124); // Quinze pas : les sept bits bas valent 1.
    check(locked.read(0xff77) == 0xb0, "Mode long premier bit haut");
    write(locked, 0xff22, 8);
    for (unsigned i = 0; i < 256; ++i) {
        locked.tick(8);
        check(locked.read(0xff77) == 0xb0, "Mode court verrouillé sans reset LFSR");
    }
    write(locked, 0xff23, 0x80);
    check(locked.read(0xff77) == 0, "Retrigger libère le verrou");
    auto changed = noise(8);
    changed.tick(11);
    write(changed, 0xff22, 9); // Le compteur courant expire au douzième dot.
    changed.tick(96);
    check(changed.read(0xff77) == 0, "Nouvelle période appliquée à la recharge");
    changed.tick(1);
    check(changed.read(0xff77) == 0xb0, "Septième pas avec nouvelle période");
    auto bulk = changed, single = changed;
    for (unsigned i = 0; i < 32; ++i) {
        bulk.tick(31);
        for (unsigned dot = 0; dot < 31; ++dot) single.tick(1);
        check(bulk.read(0xff77) == single.read(0xff77), "Découpage des dots déterministe");
    }
}

void envelope_and_length() {
    auto apu = noise(8, 0x21);
    apu.tick(60);
    for (unsigned i = 0; i < 8; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff77) == 0x10 && apu.read(0xff21) == 0x21, "Enveloppe décroissante");
    for (unsigned i = 0; i < 8; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff77) == 0 && apu.read(0xff26) == 0xf8, "Volume zéro sans désactiver");
    auto up = noise(8, 0xe9);
    up.tick(60);
    for (unsigned i = 0; i < 16; ++i) up.clock_divider_falling_edge();
    check(up.read(0xff77) == 0xf0, "Enveloppe croissante saturée");
    auto fixed = noise(8);
    fixed.tick(60);
    for (unsigned i = 0; i < 128; ++i) fixed.clock_divider_falling_edge();
    check(fixed.read(0xff77) == 0xb0, "Pace zéro conserve amplitude");

    auto simultaneous = noise(8);
    write(simultaneous, 0xff20, 0x3f);
    simultaneous.clock_divider_falling_edge();
    write(simultaneous, 0xff23, 0xc0);
    simultaneous.tick(63);
    check(simultaneous.read(0xff77) == 0, "Trigger et expiration supplémentaire : délai de retrigger");
    simultaneous.tick(1);
    check(simultaneous.read(0xff77) == 0xb0, "Premier bit après retrigger simultané");

    auto length = noise(8);
    write(length, 0xff20, 0x3f);
    length.clock_divider_falling_edge();
    write(length, 0xff23, 0x40);
    check(length.read(0xff26) == 0xf0, "Top supplémentaire CH4");
    write(length, 0xff23, 0xc0);
    for (unsigned i = 0; i < 124; ++i) length.clock_divider_falling_edge();
    check(length.read(0xff26) == 0xf8, "Recharge courte active après 62 tops");
    length.clock_divider_falling_edge();
    length.clock_divider_falling_edge();
    check(length.read(0xff26) == 0xf0, "Recharge courte 63 tops");
    auto full = noise(8);
    write(full, 0xff23, 0xc0);
    for (unsigned i = 0; i < 126; ++i) full.clock_divider_falling_edge();
    check(full.read(0xff26) == 0xf8, "Longueur 64 encore active après 63 tops");
    full.clock_divider_falling_edge();
    check(full.read(0xff26) == 0xf0, "Expiration complète CH4");
}

void four_channels() {
    auto apu = noise(8);
    for (std::uint16_t a = 0xff30; a <= 0xff3f; ++a) write(apu, a, 0x33);
    write(apu, 0xff12, 0xf0);
    write(apu, 0xff14, 0x80);
    write(apu, 0xff17, 0xf0);
    write(apu, 0xff19, 0x80);
    write(apu, 0xff1a, 0x80);
    write(apu, 0xff1c, 0x20);
    write(apu, 0xff1d, 0xff);
    write(apu, 0xff1e, 0x87);
    apu.tick(60);
    check(apu.read(0xff26) == 0xff && apu.read(0xff77) == 0xb3, "Quatre canaux, PCM34 combiné");
    write(apu, 0xff21, 0);
    check(apu.read(0xff26) == 0xf7 && apu.read(0xff77) == 3, "DAC CH4 ne coupe pas CH3");
    write(apu, 0xff26, 0);
    check(apu.read(0xff26) == 0x70 && apu.read(0xff77) == 0 &&
          apu.read(0xff3f) == 0x33, "Coupure conserve RAM d'onde");
}

void bus_noise(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0xff04, 0);
    const auto start = bus.dots();
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff20, 0x3f);
    bus.write_mcycle(0xff21, 0xb0);
    bus.write_mcycle(0xff22, 8);
    bus.write_mcycle(0xff23, 0xc0);
    const unsigned step = doubled ? 2u : 4u;
    for (unsigned dots = 0; dots < 60u - step; dots += step) bus.idle_mcycle();
    check(bus.peek(0xff77) == 0, "Premier bit avant échéance via bus");
    bus.idle_mcycle();
    check(bus.peek(0xff77) == 0xb0, "Premier bit au dot 60 via bus");
    while (bus.dots() - start < 8192u - step) bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == 0xf8, "CH4 actif avant front DIV");
    bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == 0xf0 && bus.peek(0xff77) == 0, "Longueur CH4 à 512 Hz en HALT");
}
} // namespace

int main() {
    power_and_masks();
    sequence(false);
    sequence(true);
    divisors_and_retrigger();
    envelope_and_length();
    four_channels();
    bus_noise(false);
    bus_noise(true);
    std::cout << "CGB: Noise CH4, LFSR 7/15 bits, diviseur, enveloppe, PCM34 et DIV-APU OK\n";
}
