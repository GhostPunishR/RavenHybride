#include "apu/apu.hpp"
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

void write(Apu& apu, std::uint16_t reg, std::uint8_t value) {
    apu.write(reg, value, false);
}

void power_and_masks() {
    Apu apu;
    check(apu.read(0xff26) == 0x70 && apu.read(0xff10) == 0x80 &&
          apu.read(0xff11) == 0x3f && apu.read(0xff13) == 0xff &&
          apu.read(0xff14) == 0xbf, "Masques au démarrage");
    write(apu, 0xff12, 0xf0);
    check(apu.read(0xff12) == 0, "Écriture ignorée hors tension");
    write(apu, 0xff26, 0x8f);
    check(apu.read(0xff26) == 0xf0, "Bits état NR52 non modifiables");
    write(apu, 0xff10, 0xff);
    write(apu, 0xff11, 0xff);
    write(apu, 0xff24, 0x77);
    write(apu, 0xff25, 0x11);
    check(apu.read(0xff10) == 0xff && apu.read(0xff11) == 0xff &&
          apu.read(0xff24) == 0x77 && apu.read(0xff25) == 0x11, "Registres APU");
    write(apu, 0xff14, 0xc0);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff14) == 0xff, "DAC éteint interdit le trigger");
    write(apu, 0xff10, 0);
    write(apu, 0xff12, 0xf0);
    write(apu, 0xff14, 0x80);
    check(apu.read(0xff26) == 0xf1, "Trigger CH1");
    write(apu, 0xff26, 0x80);
    check(apu.read(0xff26) == 0xf1, "NR52 déjà allumé ne réinitialise pas");
    write(apu, 0xff12, 0);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff76) == 0, "DAC désactive canal");
    write(apu, 0xff26, 0x0f);
    write(apu, 0xff26, 0x80);
    check(apu.read(0xff11) == 0x3f && apu.read(0xff24) == 0 &&
          apu.read(0xff25) == 0 && apu.read(0xff26) == 0xf0, "Extinction efface registres");
}

Apu tone(std::uint8_t envelope, unsigned duty = 3) {
    Apu apu;
    write(apu, 0xff26, 0x80);
    write(apu, 0xff11, static_cast<std::uint8_t>(duty << 6u));
    write(apu, 0xff12, envelope);
    write(apu, 0xff13, 0xff);
    write(apu, 0xff14, 0x87); // Période 4 dots.
    return apu;
}

void pulse_and_envelope() {
    for (unsigned duty = 0; duty < 4; ++duty) {
        auto apu = tone(0xa0, duty);
        apu.tick(11);
        check(apu.read(0xff76) == 0, "Premier pas forcé à zéro");
        apu.tick(1);
        unsigned high = 0;
        for (unsigned step = 0; step < 8; ++step) {
            if (apu.read(0xff76) == 10) ++high;
            apu.tick(4);
        }
        constexpr std::array<unsigned, 4> expected{1, 2, 4, 6};
        check(high == expected[duty], "Rapport cyclique sur huit pas");
    }
    auto apu = tone(0x21);
    apu.tick(12);
    check(apu.read(0xff76) == 2, "Amplitude initiale");
    for (unsigned i = 0; i < 8; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff76) == 1 && apu.read(0xff12) == 0x21, "Enveloppe à 64 Hz");
    for (unsigned i = 0; i < 16; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff76) == 0 && apu.read(0xff26) == 0xf1, "Volume nul ne coupe pas canal");
    auto fixed = tone(0xa0);
    fixed.tick(12);
    for (unsigned i = 0; i < 128; ++i) fixed.clock_divider_falling_edge();
    check(fixed.read(0xff76) == 10, "Pace zéro conserve volume");
    auto rising = tone(0xe9);
    rising.tick(12);
    for (unsigned i = 0; i < 16; ++i) rising.clock_divider_falling_edge();
    check(rising.read(0xff76) == 15, "Enveloppe croissante saturée");
    write(rising, 0xff76, 0xff);
    check(rising.read(0xff76) == 15, "PCM12 lecture seule");
}

void period_and_retrigger() {
    auto apu = tone(0xa0);
    apu.tick(12); // Position 1, rapport 75 %, actif.
    check(apu.read(0xff76) == 10, "Premier pas actif");
    write(apu, 0xff13, 0xfe); // Nouvelle période 8 dots, pas en cours encore à 4.
    write(apu, 0xff11, 0);
    apu.tick(3);
    check(apu.read(0xff76) == 10, "Duty et fréquence ne changent pas le pas en cours");
    apu.tick(1);
    check(apu.read(0xff76) == 0, "Nouveau duty au prochain pas");
    write(apu, 0xff11, 0xc0);
    apu.tick(7);
    check(apu.read(0xff76) == 0, "Nouvelle période de huit dots");
    apu.tick(1);
    check(apu.read(0xff76) == 10, "Nouveau pas actif");
    write(apu, 0xff11, 0); // Pas suivant bas, mais le pas courant reste haut.
    write(apu, 0xff12, 0x50);
    write(apu, 0xff14, 0x87);
    check(apu.read(0xff76) == 5, "Redéclenchement conserve position et recharge volume");
    apu.tick(11);
    check(apu.read(0xff76) == 5, "Délai de redéclenchement");
    apu.tick(1);
    check(apu.read(0xff76) == 0, "Position suivante basse après le délai exact");
    auto bulk = apu;
    auto incremental = apu;
    for (unsigned i = 0; i < 32; ++i) {
        bulk.tick(19);
        for (unsigned dot = 0; dot < 19; ++dot) incremental.tick(1);
        check(bulk.read(0xff76) == incremental.read(0xff76), "Découpage des dots déterministe");
    }
}

void simultaneous_length_retrigger() {
    auto apu = tone(0xa0);
    apu.tick(12);
    write(apu, 0xff11, 0x3f); // Longueur 1, prochain duty bas.
    apu.clock_divider_falling_edge();
    write(apu, 0xff14, 0xc7);
    apu.tick(7);
    check(apu.read(0xff76) == 10, "Trigger et expiration : pas courant conservé");
    apu.tick(1);
    check(apu.read(0xff76) == 0, "Délai de retrigger Pulse, pas de nouveau départ");
}

void sweep_and_length() {
    auto apu = tone(0xf0);
    write(apu, 0xff10, 0x01);
    write(apu, 0xff13, 0);
    write(apu, 0xff14, 0x86);
    check(apu.read(0xff26) == 0xf0, "Débordement sweep au trigger même pace zéro");
    write(apu, 0xff10, 0x11);
    write(apu, 0xff14, 0x84);
    check(apu.read(0xff26) == 0xf1, "Sweep initial valide");
    for (unsigned i = 0; i < 2; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf1, "Sweep pas avant étape 2");
    apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf0, "Second contrôle de débordement");
    write(apu, 0xff10, 0x19);
    write(apu, 0xff14, 0x84);
    check(apu.read(0xff26) == 0xf1, "Sweep descendant");
    write(apu, 0xff10, 0x11);
    check(apu.read(0xff26) == 0xf0, "Annulation du signe après calcul");
    auto length = tone(0xf0);
    write(length, 0xff11, 0x3f);
    length.clock_divider_falling_edge(); // Prochaine étape impaire.
    write(length, 0xff14, 0x47);
    check(length.read(0xff26) == 0xf0, "Top de longueur supplémentaire");
    write(length, 0xff14, 0xc7);
    for (unsigned i = 0; i < 124; ++i) length.clock_divider_falling_edge();
    check(length.read(0xff26) == 0xf1, "Recharge courte encore active après 62 tops");
    length.clock_divider_falling_edge();
    length.clock_divider_falling_edge();
    check(length.read(0xff26) == 0xf0, "Recharge courte 63 tops");
}

void two_pulses() {
    Apu apu;
    check(apu.read(0xff15) == 0xff && apu.read(0xff16) == 0x3f &&
          apu.read(0xff17) == 0 && apu.read(0xff18) == 0xff &&
          apu.read(0xff19) == 0xbf, "Masques CH2 hors tension");
    write(apu, 0xff17, 0x31);
    check(apu.read(0xff17) == 0, "CH2 ignoré hors tension");
    apu = tone(0xa0);
    write(apu, 0xff15, 0x77);
    check(apu.read(0xff15) == 0xff && apu.read(0xff10) == 0x80, "FF15 sans sweep");
    write(apu, 0xff16, 0xc0);
    write(apu, 0xff18, 0xfe);
    write(apu, 0xff19, 0x87);
    check(apu.read(0xff26) == 0xf1, "Trigger CH2 interdit DAC éteint");
    write(apu, 0xff17, 0x31);
    write(apu, 0xff19, 0x87);
    check(apu.read(0xff26) == 0xf3 && apu.read(0xff16) == 0xff &&
          apu.read(0xff17) == 0x31 && apu.read(0xff18) == 0xff &&
          apu.read(0xff19) == 0xbf, "Registres et statut CH2");
    apu.tick(12);
    check(apu.read(0xff76) == 0x0a, "CH1 démarre avant CH2");
    apu.tick(4);
    check(apu.read(0xff76) == 0x3a, "PCM12 combine deux sorties indépendantes");
    for (unsigned i = 0; i < 8; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff76) == 0x2a, "Enveloppe CH2 seule diminue");
    write(apu, 0xff76, 0);
    check(apu.read(0xff76) == 0x2a, "PCM12 reste en lecture seule");

    write(apu, 0xff10, 0x11);
    write(apu, 0xff14, 0x87);
    check(apu.read(0xff26) == 0xf2 && apu.read(0xff76) == 0x20, "Sweep coupe uniquement CH1");
    write(apu, 0xff10, 0);
    write(apu, 0xff14, 0x87);
    check(apu.read(0xff26) == 0xf3, "Restaurer CH1 sans retrigger CH2");
    write(apu, 0xff17, 0);
    check(apu.read(0xff26) == 0xf1 && (apu.read(0xff76) & 0xf0u) == 0, "DAC CH2 seul coupé");
    write(apu, 0xff17, 0xf0);
    write(apu, 0xff16, 0xff);
    write(apu, 0xff19, 0xc7);
    check(apu.read(0xff26) == 0xf3 && apu.read(0xff19) == 0xff, "Longueur CH2 activée");
    apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf1, "Expiration longueur CH2 indépendante");
    write(apu, 0xff19, 0x87);
    write(apu, 0xff26, 0x80);
    check(apu.read(0xff26) == 0xf3, "Réécriture NR52 ne coupe aucun canal");
    write(apu, 0xff26, 0);
    check(apu.read(0xff26) == 0x70 && apu.read(0xff76) == 0 &&
          apu.read(0xff16) == 0x3f && apu.read(0xff17) == 0 && apu.read(0xff19) == 0xbf,
          "Extinction réinitialise les deux générateurs");
    write(apu, 0xff26, 0x80);
    write(apu, 0xff19, 0x87);
    check(apu.read(0xff26) == 0xf0, "DAC CH2 reste éteint après rallumage");
}

void prepare_length(Bus& bus, bool second = false) {
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(second ? 0xff16 : 0xff11, 0x3f);
    bus.write_mcycle(second ? 0xff17 : 0xff12, 0xf0);
    bus.write_mcycle(second ? 0xff19 : 0xff14, 0xc0);
}

void bus_clock(bool doubled, bool second) {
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
    prepare_length(bus, second);
    const unsigned step = doubled ? 2u : 4u;
    while (bus.dots() - start < 8192u - step) bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == (second ? 0xf2 : 0xf1), "Avant le front DIV-APU");
    bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == 0xf0 && bus.dots() - start == 8192, "Front à 512 Hz en HALT");
    bus.write_mcycle(0xff26, 0);
    bus.write_mcycle(0xff04, 0);
    prepare_length(bus, second);
    while ((bus.peek(0xff04) & (doubled ? 0x20u : 0x10u)) == 0) bus.idle_mcycle();
    bus.write_mcycle(0xff04, 0);
    check(bus.peek(0xff26) == 0xf0, "Reset DIV déclenche la longueur");
}

void bus_pcm_speed(bool second) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController normal_irq, double_irq;
    Bus normal(rom, normal_irq, Cartridge::ImageKind::synthetic), doubled(rom, double_irq, Cartridge::ImageKind::synthetic);
    doubled.write_mcycle(0xff4d, 1);
    check(doubled.begin_stop(), "Préparation PCM double vitesse");
    while (doubled.speed_switching()) doubled.advance_speed_switch();
    for (auto* bus : {&normal, &doubled}) {
        bus->write_mcycle(0xff26, 0x80);
        bus->write_mcycle(second ? 0xff16 : 0xff11, 0xc0);
        bus->write_mcycle(second ? 0xff17 : 0xff12, 0xa0);
        bus->write_mcycle(second ? 0xff18 : 0xff13, 0xff);
        bus->write_mcycle(second ? 0xff19 : 0xff14, 0x87);
    }
    unsigned high = 0;
    for (unsigned i = 0; i < 10; ++i) {
        normal.idle_mcycle();
        doubled.idle_mcycle();
        doubled.idle_mcycle();
        const auto pcm = normal.peek(0xff76);
        check(pcm == doubled.peek(0xff76), "PCM12 indépendant de la vitesse CPU");
        if (pcm == (second ? 0xa0 : 0x0a)) ++high;
        if (i < 2) check(pcm == 0, "Délai initial PCM via bus");
    }
    check(high == 6, "Le bus avance réellement les huit pas du canal");
}

void unused_audio_registers(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic);
    Bus b(rom, irq_b, Cartridge::ImageKind::synthetic);
    for (auto* bus : {&a, &b}) {
        if (doubled) {
            bus->write_mcycle(0xff4d, 1);
            check(bus->begin_stop(), "Préparation double vitesse");
            while (bus->speed_switching()) bus->advance_speed_switch();
        }
    }
    for (const bool powered : {false, true}) {
        for (auto* bus : {&a, &b}) {
            bus->write_mcycle(0xff26, powered ? 0x80 : 0);
            bus->write_mcycle(0xff11, 0xc0);
            bus->write_mcycle(0xff12, 0xa0);
            bus->write_mcycle(0xff14, 0x87);
        }
        const auto start = a.dots();
        for (std::uint16_t reg = 0xff27; reg <= 0xff2f; ++reg) {
            a.write_mcycle(reg, 0x55);
            check(a.read_mcycle(reg) == 0xff, "Registre audio inutilisé à 0xff");
            b.idle_mcycle();
            b.idle_mcycle();
        }
        check(a.dots() - start == (doubled ? 36u : 72u), "Cadence des accès inutilisés");
        std::vector<std::uint8_t> sa(a.snapshot_size()), sb(b.snapshot_size());
        check(a.export_state(sa) && b.export_state(sb) && sa == sb,
              "Accès audio inutilisés sans effet sur la machine");
    }
}

void power_on_high_divider() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    for (unsigned i = 0; i < 1024; ++i) bus.idle_mcycle();
    prepare_length(bus);
    bus.write_mcycle(0xff04, 0);
    check(bus.peek(0xff26) == 0xf1, "Premier front ignoré après allumage DIV haut");
    for (unsigned i = 0; i < 1024; ++i) bus.idle_mcycle();
    check(!bus.begin_stop() && bus.peek(0xff26) == 0xf0, "STOP reset DIV cadence APU");
}
} // namespace

int main() {
    power_and_masks();
    pulse_and_envelope();
    period_and_retrigger();
    simultaneous_length_retrigger();
    sweep_and_length();
    two_pulses();
    for (const bool second : {false, true}) {
        bus_clock(false, second);
        bus_clock(true, second);
        bus_pcm_speed(second);
    }
    unused_audio_registers(false);
    unused_audio_registers(true);
    power_on_high_divider();
    std::cout << "CGB: NR52, Pulse 1/2, PCM12, longueur, enveloppe, sweep et DIV-APU OK\n";
}
