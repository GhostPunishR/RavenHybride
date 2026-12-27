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

constexpr std::uint8_t pattern(unsigned index) {
    return static_cast<std::uint8_t>(((15u - index) << 4u) | ((index + 3u) & 15u));
}

void fill_ram(Apu& apu) {
    for (unsigned i = 0; i < 16; ++i) write(apu, static_cast<std::uint16_t>(0xff30u + i), pattern(i));
}

void check_ram(const Apu& apu) {
    for (unsigned i = 0; i < 16; ++i)
        check(apu.read(static_cast<std::uint16_t>(0xff30u + i)) == pattern(i), "RAM d'onde adressable et conservée");
}

Apu wave() {
    Apu apu;
    fill_ram(apu);
    write(apu, 0xff26, 0x80);
    write(apu, 0xff1a, 0x80);
    write(apu, 0xff1c, 0x20);
    write(apu, 0xff1d, 0xff);
    write(apu, 0xff1e, 0x87); // Période de deux dots.
    return apu;
}

void power_and_ram() {
    Apu apu;
    check(apu.read(0xff1a) == 0x7f && apu.read(0xff1b) == 0xff &&
          apu.read(0xff1c) == 0x9f && apu.read(0xff1d) == 0xff &&
          apu.read(0xff1e) == 0xbf, "Masques au démarrage");
    fill_ram(apu);
    check_ram(apu);
    write(apu, 0xff1a, 0x80);
    check(apu.read(0xff1a) == 0x7f, "Registre ignoré hors tension");
    write(apu, 0xff26, 0x80);
    write(apu, 0xff1e, 0xc7);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff1e) == 0xff, "Trigger DAC éteint");
    write(apu, 0xff1a, 0x80);
    check_ram(apu); // DAC allumé mais canal inactif.
    write(apu, 0xff1c, 0x20);
    write(apu, 0xff1d, 0xff);
    write(apu, 0xff1e, 0x87);
    check(apu.read(0xff26) == 0xf4 && apu.read(0xff1a) == 0xff &&
          apu.read(0xff1c) == 0xbf && apu.read(0xff1e) == 0xbf, "CH3 actif");
    apu.tick(8);
    check(apu.read(0xff77) == 3, "PCM34 CH3");
    write(apu, 0xff77, 0xff);
    check(apu.read(0xff77) == 3, "PCM34 lecture seule");
    write(apu, 0xff26, 0);
    check(apu.read(0xff26) == 0x70 && apu.read(0xff77) == 0 &&
          apu.read(0xff1a) == 0x7f && apu.read(0xff1c) == 0x9f, "Coupure NR52");
    check_ram(apu);
    write(apu, 0xff3f, 0x42);
    write(apu, 0xff26, 0x80);
    check(apu.read(0xff3f) == 0x42 && apu.read(0xff26) == 0xf0, "RAM modifiable hors tension");
}

void samples_and_alias() {
    auto apu = wave();
    apu.tick(7);
    check(apu.read(0xff77) == 0 && apu.read(0xff3f) == pattern(0), "Délai initial et alias RAM");
    for (unsigned step = 1; step <= 32; ++step) {
        apu.tick(step == 1 ? 1u : 2u);
        const auto position = step & 31u;
        const auto byte = pattern(position / 2u);
        const auto expected = (position & 1u) != 0 ? byte & 15u : byte >> 4u;
        check(apu.read(0xff77) == expected, "32 échantillons, bas d'abord, puis bouclage");
        check(apu.read(0xff30) == byte && apu.read(0xff3f) == byte, "Alias RAM sur octet courant");
    }
    apu.tick(4); // Position 2, octet 1.
    check(apu.read(0xff77) == 14, "Échantillon haut de l'octet 1");
    write(apu, 0xff3f, 0xa5);
    check(apu.read(0xff77) == 14 && apu.read(0xff30) == 0xa5, "Écriture alias sans modifier tampon");
    apu.tick(2);
    check(apu.read(0xff77) == 5, "Nouvelle valeur au prochain échantillon");
    write(apu, 0xff1a, 0);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff77) == 0 &&
          apu.read(0xff31) == 0xa5 && apu.read(0xff3f) == pattern(15), "DAC coupe alias et sortie");
}

void volume_and_retrigger() {
    auto apu = wave();
    apu.tick(10); // Position 2, valeur 14.
    check(apu.read(0xff77) == 14, "Volume entier");
    write(apu, 0xff1c, 0x40);
    check(apu.read(0xff77) == 7, "Volume moitié immédiat");
    write(apu, 0xff1c, 0x60);
    check(apu.read(0xff77) == 3, "Volume quart immédiat");
    write(apu, 0xff1c, 0);
    check(apu.read(0xff77) == 0 && apu.read(0xff26) == 0xf4, "Mute sans arrêt");
    write(apu, 0xff1c, 0x20);
    write(apu, 0xff1e, 0x87);
    apu.tick(7);
    check(apu.read(0xff77) == 14, "Redéclenchement conserve tampon durant délai");
    apu.tick(1);
    check(apu.read(0xff77) == 3, "Redéclenchement repart au pas 1");
    write(apu, 0xff1d, 0xfe); // Nouvelle période quatre dots au prochain pas.
    apu.tick(1);
    check(apu.read(0xff77) == 3, "Période courante inchangée");
    apu.tick(1);
    check(apu.read(0xff77) == 14, "Nouveau pas");
    apu.tick(3);
    check(apu.read(0xff77) == 14, "Nouvelle période quatre dots");
    apu.tick(1);
    check(apu.read(0xff77) == 4, "Prochain échantillon");
    write(apu, 0xff1a, 0);
    write(apu, 0xff1a, 0x80);
    write(apu, 0xff1e, 0x87);
    apu.tick(9);
    check(apu.read(0xff77) == 0, "Tampon vidé par désactivation DAC");
    apu.tick(1);
    check(apu.read(0xff77) == 3, "Premier échantillon après réactivation DAC");
    auto slow = wave();
    write(slow, 0xff1a, 0);
    write(slow, 0xff1a, 0x80);
    write(slow, 0xff1d, 0);
    write(slow, 0xff1e, 0x80);
    slow.tick(4101);
    check(slow.read(0xff77) == 0, "Période maximale et délai");
    slow.tick(1);
    check(slow.read(0xff77) == 3, "Premier échantillon à période maximale");
    auto grouped = apu, single = apu;
    for (unsigned i = 0; i < 32; ++i) {
        grouped.tick(17);
        for (unsigned dot = 0; dot < 17; ++dot) single.tick(1);
        check(grouped.read(0xff77) == single.read(0xff77) &&
              grouped.read(0xff30) == single.read(0xff30), "Découpage des dots déterministe");
    }
}

void length_and_independence() {
    auto apu = wave();
    write(apu, 0xff12, 0xa0);
    write(apu, 0xff14, 0x80);
    write(apu, 0xff17, 0x50);
    write(apu, 0xff19, 0x80);
    check(apu.read(0xff26) == 0xf7, "Trois canaux indépendants");
    write(apu, 0xff1b, 0xff);
    apu.clock_divider_falling_edge(); // Prochaine étape impaire.
    write(apu, 0xff1e, 0x47);
    check(apu.read(0xff26) == 0xf3, "Top de longueur supplémentaire CH3");
    write(apu, 0xff1e, 0xc7);
    for (unsigned i = 0; i < 508; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf7, "Recharge courte reste active après 254 tops");
    apu.clock_divider_falling_edge();
    apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf3, "Recharge courte après 255 tops");
    write(apu, 0xff1e, 0x87); // Désactive longueur, remet 256.
    for (unsigned i = 0; i < 520; ++i) apu.clock_divider_falling_edge();
    check(apu.read(0xff26) == 0xf7, "Longueur désactivée");
    auto full = wave();
    write(full, 0xff1e, 0xc7);
    for (unsigned i = 0; i < 510; ++i) full.clock_divider_falling_edge();
    check(full.read(0xff26) == 0xf4, "Longueur 256 encore active après 255 tops");
    full.clock_divider_falling_edge();
    check(full.read(0xff26) == 0xf0, "Expiration complète après 256 tops");
}

void bus_wave(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0xff30, 0xe9);
    bus.write_mcycle(0xff31, 0x53);
    bus.write_mcycle(0xff04, 0);
    const auto start = bus.dots();
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff1a, 0x80);
    bus.write_mcycle(0xff1b, 0xff);
    bus.write_mcycle(0xff1c, 0x20);
    bus.write_mcycle(0xff1d, 0xfe);
    bus.write_mcycle(0xff1e, 0xc7);
    const unsigned step = doubled ? 2u : 4u;
    for (unsigned dots = 0; dots < 8; dots += step) bus.idle_mcycle();
    check(bus.peek(0xff77) == 0, "Délai initial via bus");
    for (unsigned dots = 0; dots < 4; dots += step) bus.idle_mcycle();
    check(bus.peek(0xff77) == 9, "Premier échantillon à temps de base identique");
    for (unsigned dots = 0; dots < 4; dots += step) bus.idle_mcycle();
    check(bus.peek(0xff77) == 5 && bus.peek(0xff3f) == 0x53, "Deuxième échantillon et alias");
    check(bus.read_mcycle(0xff3f) == 0x53, "Alias RAM lors d'un accès CPU cadencé");
    while (bus.dots() - start < 8192u - step) bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == 0xf4, "CH3 actif avant le front DIV");
    bus.idle_halted_mcycle();
    check(bus.peek(0xff26) == 0xf0 && bus.peek(0xff77) == 0 &&
          bus.peek(0xff30) == 0xe9, "Longueur CH3 à 512 Hz en HALT");
}
} // namespace

int main() {
    power_and_ram();
    samples_and_alias();
    volume_and_retrigger();
    length_and_independence();
    bus_wave(false);
    bus_wave(true);
    std::cout << "CGB: Wave CH3, RAM, PCM34, tampon, volume et longueur OK\n";
}
