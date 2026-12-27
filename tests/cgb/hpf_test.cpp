#include "apu/apu.hpp"
#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
constexpr auto scale = FilteredStereoLevel::scale;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void response() {
    HighPassFilter filter;
    constexpr StereoLevel input{480, -240};
    check(filter.level(input, true) == FilteredStereoLevel{480 * scale, -240 * scale},
          "Condensateurs initialement déchargés");
    filter.tick(input);
    constexpr auto decay = scale - 17734;
    check(filter.level(input, true) == FilteredStereoLevel{480 * decay, -240 * decay},
          "Coefficient CGB et signes au premier dot");
    for (unsigned i = 1; i < 1000; ++i) filter.tick(input);
    const auto medium = filter.level(input, true);
    check(medium.left > 165 * scale && medium.left < 168 * scale &&
          medium.right < -82 * scale && medium.right > -84 * scale,
          "Réponse exponentielle après 1000 dots");
    for (unsigned i = 0; i < 20000; ++i) filter.tick(input);
    const auto settled = filter.level(input, true);
    check(settled.left >= 0 && settled.left < 1000 &&
          settled.right <= 0 && settled.right > -1000, "Suppression DC à la précision Q24");
    const auto reversed = filter.level({-480, 240}, true);
    check(reversed.left < -959 * scale && reversed.right > 479 * scale, "Réponse au changement de polarité sans écrêtage");
    check(filter.level(input, false) == FilteredStereoLevel{}, "Sortie déconnectée");
    check(filter.level(input, true) == settled, "Observation non destructive");
}

void configure(Apu& apu) {
    apu.write(0xff26, 0x80, false);
    apu.write(0xff24, 0x70, false);
    apu.write(0xff25, 0x11, false);
    apu.write(0xff12, 0x08, false);
}

void disconnect() {
    Apu apu;
    configure(apu);
    apu.tick(1000);
    const auto level = apu.filtered_audio_level();
    check(level.left > 0 && level.left < 120 * scale && level.right > 0 &&
          apu.audio_level() == StereoLevel{120,15}, "Filtre distinct du mixage brut");
    apu.write(0xff12, 0, false);
    apu.tick(5000);
    check(apu.filtered_audio_level() == FilteredStereoLevel{}, "Tous DAC coupés");
    apu.write(0xff12, 0x08, false);
    check(apu.filtered_audio_level() == level, "Charge conservée à la reconnexion");
    apu.write(0xff26, 0, false);
    apu.tick(5000);
    check(apu.filtered_audio_level() == FilteredStereoLevel{}, "NR52 coupe la sortie");
    configure(apu);
    check(apu.filtered_audio_level() == level, "NR52 ne réinitialise pas les condensateurs");

    apu.write(0xff25, 0, false);
    const auto unrouted = apu.filtered_audio_level();
    check(unrouted == FilteredStereoLevel{level.left - 120 * scale, level.right - 15 * scale},
          "DAC actif sans routage : filtre toujours connecté");
    apu.tick(1000);
    check(apu.filtered_audio_level().left > unrouted.left &&
          apu.filtered_audio_level().right > unrouted.right, "Décharge sans routage");
    apu.write(0xff25, 0x10, false);
    check(apu.audio_level() == StereoLevel{120,0}, "Sortie droite non routée");
    const auto before = apu.filtered_audio_level();
    apu.tick(1000);
    check(apu.filtered_audio_level().right > before.right &&
          apu.filtered_audio_level().right < 0, "Condensateurs indépendants");
}

void other_dacs() {
    for (const auto reg : std::array<std::uint16_t, 3>{0xff17, 0xff1a, 0xff21}) {
        Apu apu;
        apu.write(0xff26, 0x80, false);
        apu.write(0xff25, 0xff, false);
        apu.write(reg, reg == 0xff1a ? 0x80 : 0x08, false);
        apu.tick(1000);
        const auto level = apu.filtered_audio_level();
        check(level.left > 0 && level.left < 15 * scale && level.left == level.right,
              "Chaque DAC peut maintenir le filtre connecté");
        apu.write(reg, 0, false);
        apu.tick(1000);
        check(apu.filtered_audio_level() == FilteredStereoLevel{}, "Dernier DAC coupé");
    }
}

void partition() {
    Apu bulk;
    configure(bulk);
    bulk.write(0xff11, 0xc0, false);
    bulk.write(0xff12, 0xf0, false);
    bulk.write(0xff13, 0xff, false);
    bulk.write(0xff14, 0x87, false);
    auto single = bulk;
    auto edge = bulk;
    edge.tick(12);
    HighPassFilter reference;
    for (unsigned i = 0; i < 12; ++i) reference.tick({120,15});
    check(edge.audio_level() == StereoLevel{-120,-15} &&
          edge.filtered_audio_level() == reference.level({-120,-15}, true),
          "Le condensateur intègre 12 dots positifs avant le premier pas Pulse");
    bulk.tick(947);
    for (unsigned i = 0; i < 947; ++i) single.tick(1);
    check(bulk.filtered_audio_level() == single.filtered_audio_level() &&
          bulk.audio_level() == single.audio_level() && bulk.read(0xff76) == single.read(0xff76),
          "Signal variable identique quel que soit le découpage des dots");
    bulk.tick(0);
    check(bulk.filtered_audio_level() == single.filtered_audio_level(), "Aucun dot, aucun changement");
}

void bus_timing() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController normal_irq, double_irq;
    Bus normal(rom, normal_irq, Cartridge::ImageKind::synthetic), doubled(rom, double_irq, Cartridge::ImageKind::synthetic);
    doubled.write_mcycle(0xff4d, 1);
    check(doubled.begin_stop(), "Préparation vitesse double");
    while (doubled.speed_switching()) doubled.advance_speed_switch();
    for (auto* bus : {&normal, &doubled}) {
        bus->write_mcycle(0xff26, 0x80);
        bus->write_mcycle(0xff24, 0x70);
        bus->write_mcycle(0xff25, 0x11);
        bus->write_mcycle(0xff12, 0x08);
    }
    const auto start = normal.dots();
    for (unsigned i = 0; i < 512; ++i) {
        normal.idle_mcycle();
        doubled.idle_mcycle();
        doubled.idle_mcycle();
        check(normal.filtered_audio_level() == doubled.filtered_audio_level(),
              "Même réponse du filtre au même temps CGB");
    }
    check(normal.dots() == start + 2048, "Observation sans avancement du temps");
}
} // namespace

int main() {
    response();
    disconnect();
    other_dacs();
    partition();
    bus_timing();
    std::cout << "CGB: filtre passe-haut, DC, charge DAC et horloge OK\n";
}
