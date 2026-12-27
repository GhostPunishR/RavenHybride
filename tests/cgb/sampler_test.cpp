#include "apu/apu.hpp"
#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
constexpr auto scale = FilteredStereoLevel::scale;
constexpr auto clock = StereoSampler::dot_rate;
constexpr auto rate = StereoSampler::sample_rate;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void fractional_boundary() {
    StereoSampler sampler;
    std::array<FilteredStereoLevel, 2> output{};
    constexpr FilteredStereoLevel a{12 * scale, -24 * scale};
    constexpr FilteredStereoLevel b{-36 * scale, 48 * scale};
    sampler.advance(a, 87);
    check(sampler.read(output) == 0, "87 dots ne suffisent pas");
    sampler.advance(b, 1);
    check(sampler.read({}) == 0, "Lecture vide");
    constexpr auto first = 87 * rate;
    constexpr auto rest = clock - first;
    check(sampler.read(output) == 1 &&
          output[0] == FilteredStereoLevel{(a.left * first + b.left * rest) / clock,
                                          (a.right * first + b.right * rest) / clock},
          "Le dot frontalier est réparti exactement");
    sampler.advance(b, 87);
    check(sampler.read(output) == 1 && output[0] == b, "Reste du dot compté dans l'échantillon suivant");
    sampler.advance(a, 0);
    check(sampler.read(output) == 0, "Aucun échantillon sans dot");
}

void exact_rate() {
    StereoSampler sampler;
    std::array<FilteredStereoLevel, 1024> output{};
    unsigned produced = 0;
    constexpr FilteredStereoLevel input{960 * scale, -960 * scale};
    for (unsigned dots = 0; dots < clock; dots += 8192) {
        sampler.advance(input, 8192);
        const auto count = sampler.read(output);
        check(count == 93 || count == 94, "Cadence locale 93/94 échantillons");
        produced += static_cast<unsigned>(count);
        for (std::size_t i = 0; i < count; ++i)
            check(output[i] == input, "Signal constant aux bornes, sans écrêtage");
    }
    check(produced == rate && sampler.dropped() == 0, "48000 échantillons par seconde CGB sans dérive");
    sampler.advance(input, 87);
    check(sampler.read(output) == 0, "Phase nulle après une seconde exacte");
}

void overflow_and_order() {
    StereoSampler sampler;
    constexpr auto capacity = StereoSampler::capacity;
    // 32768 dots donnent exactement 375 échantillons ; les transitions sont alignées.
    sampler.advance({scale, -scale}, 32768);
    sampler.advance({2 * scale, -2 * scale}, 32768);
    sampler.advance({3 * scale, -3 * scale}, 32768);
    check(sampler.dropped() == 1125 - capacity, "Saturation signalée, les plus anciens sont retirés");
    std::array<FilteredStereoLevel, capacity> output{};
    check(sampler.read(std::span{output}.first(17)) == 17, "Lecture partielle");
    check(sampler.read(std::span{output}.subspan(17)) == capacity - 17, "Lecture du reste avec retour circulaire");
    for (std::size_t i = 0; i < output.size(); ++i) {
        const auto value = static_cast<std::int64_t>((i + 1125 - capacity) / 375 + 1) * scale;
        check(output[i] == FilteredStereoLevel{value, -value}, "Ordre FIFO conservé après débordement");
    }
    check(sampler.read(output) == 0, "FIFO vide après consommation");
    sampler.advance({4 * scale, 0}, 88);
    check(sampler.read(output) == 1 && output[0] == FilteredStereoLevel{4 * scale, 0},
          "La phase et la file restent utilisables après saturation");
}

void configure(Apu& apu) {
    apu.write(0xff26, 0x80, false);
    apu.write(0xff24, 0x70, false);
    apu.write(0xff25, 0x11, false);
    apu.write(0xff11, 0xc0, false);
    apu.write(0xff12, 0xf0, false);
    apu.write(0xff13, 0xff, false);
    apu.write(0xff14, 0x87, false);
}

void apu_signal() {
    Apu bulk;
    configure(bulk);
    auto single = bulk;
    // Oracle indépendant : moyenne pondérée des niveaux filtrés observés avant chaque dot.
    std::int64_t sum_l = 0, sum_r = 0;
    for (unsigned i = 0; i < 88; ++i) {
        const auto level = single.filtered_audio_level();
        const auto weight = i == 87 ? clock - 87 * rate : rate;
        sum_l += level.left * weight;
        sum_r += level.right * weight;
        single.tick(1);
    }
    bulk.tick(88);
    std::array<FilteredStereoLevel, 4> a{}, b{};
    check(bulk.read_audio_samples(a) == 1 && single.read_audio_samples(b) == 1 &&
          a[0] == b[0] && a[0] == FilteredStereoLevel{sum_l / clock, sum_r / clock},
          "Intégration du signal filtré avant les échéances des générateurs");
    bulk.tick(100);
    single.tick(100);
    bulk.write(0xff26, 0, false);
    single.write(0xff26, 0, false);
    bulk.tick(100);
    for (unsigned i = 0; i < 100; ++i) single.tick(1);
    const auto count = bulk.read_audio_samples(a);
    check(count == 2 && single.read_audio_samples(b) == count && a == b,
          "NR52 ne réinitialise ni phase ni moyenne partielle");
    bulk.tick(100);
    check(bulk.read_audio_samples(a) == 1 && a[0] == FilteredStereoLevel{},
          "Silence échantillonné lorsque l'APU est éteint");
}

void power_boundaries() {
    Apu apu;
    std::array<FilteredStereoLevel, 2> output{};
    apu.tick(87);
    configure(apu);
    const auto level = apu.filtered_audio_level();
    apu.tick(1);
    // Le premier échantillon contient 87 dots silencieux puis une fraction de dot actif.
    constexpr auto active_part = clock - 87 * rate;
    apu.write(0xff26, 0, false);
    apu.tick(87);
    check(apu.read_audio_samples(output) == 2 &&
          output[0] == FilteredStereoLevel{level.left * active_part / clock,
                                          level.right * active_part / clock} &&
          output[1] == FilteredStereoLevel{level.left * (rate - active_part) / clock,
                                          level.right * (rate - active_part) / clock},
          "NR52 préserve les échantillons accumulés et les fractions aux deux transitions");
}

void bus_timing() {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq1, irq2;
    Bus normal(rom, irq1, Cartridge::ImageKind::synthetic), doubled(rom, irq2, Cartridge::ImageKind::synthetic);
    doubled.write_mcycle(0xff4d, 1);
    check(doubled.begin_stop(), "Préparation KEY1");
    while (doubled.speed_switching()) doubled.advance_speed_switch();
    while (normal.dots() < doubled.dots()) normal.idle_mcycle();
    std::array<FilteredStereoLevel, 128> a{}, b{};
    const auto initial = normal.read_audio_samples(a);
    check(initial == normal.dots() * static_cast<std::uint64_t>(rate) / static_cast<std::uint64_t>(clock) &&
          doubled.read_audio_samples(b) == initial && a == b,
          "KEY1 produit les mêmes échantillons de silence aux mêmes dots");

    const auto write_both = [&](std::uint16_t address, std::uint8_t value) {
        normal.write_mcycle(address, value);
        doubled.idle_mcycle();
        doubled.write_mcycle(address, value);
    };
    write_both(0xff26, 0x80);
    write_both(0xff24, 0x70);
    write_both(0xff25, 0x11);
    write_both(0xff12, 0xf0);
    write_both(0xff11, 0xc0);
    write_both(0xff13, 0xff);
    write_both(0xff14, 0x87);
    for (unsigned i = 0; i < 1024; ++i) {
        normal.idle_mcycle();
        doubled.idle_mcycle();
        doubled.idle_mcycle();
    }
    const auto end = normal.dots();
    a.fill({});
    b.fill({});
    const auto count = normal.read_audio_samples(a);
    check(count > 40 && doubled.read_audio_samples(b) == count && a == b &&
          normal.dots() == end && doubled.dots() == end &&
          normal.dropped_audio_samples() == 0 && doubled.dropped_audio_samples() == 0,
          "Même flux stéréo aux deux vitesses, lecture sans effet sur le temps");
    bool nonzero = false;
    for (std::size_t i = 0; i < count; ++i) nonzero |= a[i] != FilteredStereoLevel{};
    check(nonzero, "Le flux contient bien le signal Pulse filtré");
}
} // namespace

int main() {
    fractional_boundary();
    exact_rate();
    overflow_and_order();
    apu_signal();
    power_boundaries();
    bus_timing();
    std::cout << "CGB: échantillonnage stéréo 48000 Hz, cadence, FIFO et deux vitesses OK\n";
}
