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

void transfer_and_bounds() {
    for (unsigned sample = 0; sample < 16; ++sample) {
        const auto digital = static_cast<std::uint8_t>(sample);
        check(dac_level({digital, true}) == 15 - 2 * static_cast<int>(sample), "Polarité et amplitude DAC");
        check(dac_level({digital, false}) == 0, "DAC coupé");
    }
    const std::array<DacInput, 4> positive{{{0,true}, {0,true}, {0,true}, {0,true}}};
    const std::array<DacInput, 4> negative{{{15,true}, {15,true}, {15,true}, {15,true}}};
    check(mix_stereo(positive, 0x77, 0xff) == StereoLevel{480,480}, "Maximum positif sans saturation");
    check(mix_stereo(negative, 0x77, 0xff) == StereoLevel{-480,-480}, "Maximum négatif sans saturation");
    check(mix_stereo(negative, 0, 0xff) == StereoLevel{-60,-60}, "Gain minimum vaut un, pas zéro");
    check(mix_stereo(positive, 0x77, 0) == StereoLevel{}, "Aucun canal routé");
}

void dac_vs_generator() {
    Apu apu;
    write(apu, 0xff24, 0x77);
    write(apu, 0xff25, 0xff);
    check(apu.audio_level() == StereoLevel{} && apu.read(0xff24) == 0, "APU hors tension");
    write(apu, 0xff26, 0x80);
    write(apu, 0xff24, 0x77);
    write(apu, 0xff25, 0xff);
    check(apu.audio_level() == StereoLevel{}, "DAC tous coupés");
    write(apu, 0xff12, 0x08);
    check(apu.audio_level() == StereoLevel{120,120}, "DAC CH1 actif, générateur inactif");
    write(apu, 0xff17, 0xf0);
    write(apu, 0xff1a, 0x80);
    write(apu, 0xff21, 0x08);
    check(apu.read(0xff26) == 0xf0 && apu.read(0xff76) == 0 && apu.read(0xff77) == 0 &&
          apu.audio_level() == StereoLevel{480,480}, "Quatre DAC alimentés sans trigger");
    write(apu, 0xff12, 0);
    check(apu.audio_level() == StereoLevel{360,360}, "DAC CH1 coupé retire seulement son niveau");
    write(apu, 0xff17, 0);
    write(apu, 0xff1a, 0);
    write(apu, 0xff21, 0);
    check(apu.audio_level() == StereoLevel{}, "Tous DAC coupés, routage conservé");
}

Apu four_channels() {
    Apu apu;
    write(apu, 0xff26, 0x80);
    for (std::uint16_t address = 0xff30; address <= 0xff3f; ++address)
        write(apu, address, 0x99);
    write(apu, 0xff11, 0xc0);
    write(apu, 0xff12, 0x20);
    write(apu, 0xff13, 0xff);
    write(apu, 0xff14, 0x87);
    write(apu, 0xff16, 0xc0);
    write(apu, 0xff17, 0x70);
    write(apu, 0xff18, 0xff);
    write(apu, 0xff19, 0x87);
    write(apu, 0xff1a, 0x80);
    write(apu, 0xff1c, 0x20);
    write(apu, 0xff1d, 0xff);
    write(apu, 0xff1e, 0x87);
    write(apu, 0xff21, 0xc0);
    write(apu, 0xff22, 8);
    write(apu, 0xff23, 0x80);
    apu.tick(60);
    check(apu.read(0xff76) == 0x72 && apu.read(0xff77) == 0xc9 &&
          apu.read(0xff26) == 0xff, "Quatre générateurs aux niveaux numériques distincts");
    return apu;
}

void routing_matrix() {
    auto apu = four_channels();
    constexpr std::array<int, 4> level{11, 1, -3, -9};
    // Toutes les combinaisons NR51 et les 64 combinaisons de gain NR50.
    for (unsigned route = 0; route < 256; ++route) {
        write(apu, 0xff25, static_cast<std::uint8_t>(route));
        int left = 0, right = 0;
        for (unsigned i = 0; i < level.size(); ++i) {
            if ((route & (16u << i)) != 0) left += level[i];
            if ((route & (1u << i)) != 0) right += level[i];
        }
        for (unsigned gain_l = 1; gain_l <= 8; ++gain_l) {
            for (unsigned gain_r = 1; gain_r <= 8; ++gain_r) {
                const auto nr50 = static_cast<std::uint8_t>(((gain_l - 1u) << 4u) | (gain_r - 1u));
                write(apu, 0xff24, nr50);
                const StereoLevel expected{static_cast<std::int16_t>(left * static_cast<int>(gain_l)),
                                           static_cast<std::int16_t>(right * static_cast<int>(gain_r))};
                check(apu.audio_level() == expected, "Matrice routage et volume gauche/droite");
                check(apu.read(0xff24) == nr50 && apu.read(0xff25) == route &&
                      apu.read(0xff76) == 0x72 && apu.read(0xff77) == 0xc9,
                      "Mixage n'altère ni PCM ni registres");
                write(apu, 0xff24, static_cast<std::uint8_t>(nr50 | 0x88u));
                check(apu.audio_level() == expected && apu.read(0xff24) == (nr50 | 0x88u), "VIN mémorisé sans entrée externe");
            }
        }
    }
}

void mute_and_length() {
    auto apu = four_channels();
    write(apu, 0xff25, 0x44);
    write(apu, 0xff24, 0x77);
    check(apu.audio_level() == StereoLevel{-24,-24}, "CH3 seul");
    write(apu, 0xff1c, 0);
    check(apu.audio_level() == StereoLevel{120,120} && apu.read(0xff77) == 0xc0 &&
          apu.read(0xff26) == 0xff, "Mute Wave laisse DAC actif et ajoute DC");
    write(apu, 0xff1a, 0);
    check(apu.audio_level() == StereoLevel{}, "Coupure DAC Wave");
    write(apu, 0xff25, 0x11);
    write(apu, 0xff11, 0xff);
    write(apu, 0xff14, 0x47);
    apu.clock_divider_falling_edge();
    check((apu.read(0xff26) & 1u) == 0 && apu.audio_level() == StereoLevel{120,120},
          "Expiration de longueur n'éteint pas le DAC");
    write(apu, 0xff26, 0);
    check(apu.audio_level() == StereoLevel{} && apu.read(0xff24) == 0 &&
          apu.read(0xff25) == 0 && apu.read(0xff30) == 0x99, "Extinction et RAM d'onde conservée");
}

void bus_levels(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation double vitesse");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff24, 0x70);
    bus.write_mcycle(0xff25, 0x11);
    bus.write_mcycle(0xff11, 0xc0);
    bus.write_mcycle(0xff12, 0xf0);
    bus.write_mcycle(0xff13, 0xff);
    bus.write_mcycle(0xff14, 0x87);
    const auto start = bus.dots();
    check(bus.audio_level() == StereoLevel{120,15}, "Niveau initial avant pas Pulse");
    check(bus.audio_level() == StereoLevel{120,15} && bus.dots() == start, "Observation non destructive");
    const unsigned step = doubled ? 2u : 4u;
    for (unsigned dots = 0; dots < 12u - step; dots += step) bus.idle_mcycle();
    check(bus.audio_level() == StereoLevel{120,15}, "Niveau avant échéance");
    bus.idle_mcycle();
    check(bus.dots() - start == 12 && bus.audio_level() == StereoLevel{-120,-15} &&
          bus.peek(0xff76) == 15, "Même niveau au même dot aux deux vitesses CPU");
    bus.write_mcycle(0xff25, 0x01);
    check(bus.audio_level() == StereoLevel{0,-15}, "Routage immédiatement visible via bus");
    bus.write_mcycle(0xff26, 0);
    check(bus.audio_level() == StereoLevel{}, "Coupure audio via bus");
}
} // namespace

int main() {
    transfer_and_bounds();
    dac_vs_generator();
    routing_matrix();
    mute_and_length();
    bus_levels(false);
    bus_levels(true);
    std::cout << "CGB: DAC, mixage stéréo, NR50/NR51, PCM et deux vitesses OK\n";
}
