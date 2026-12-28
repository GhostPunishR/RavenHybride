#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, StereoSampler::snapshot_size>;
constexpr auto scale = FilteredStereoLevel::scale;
constexpr auto limit = 960 * scale;
constexpr auto clock = StereoSampler::dot_rate;
constexpr auto rate = StereoSampler::sample_rate;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const StereoSampler& sampler) {
    State bytes{};
    check(sampler.export_state(bytes), "Export échantillonneur");
    return bytes;
}

State snapshot(const Apu& apu) {
    State bytes{};
    check(apu.export_sampler_state(bytes), "Export échantillonneur APU");
    return bytes;
}

void put(State& bytes, std::size_t offset, std::size_t count, std::uint64_t value) {
    for (std::size_t i = 0; i < count; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>(value & 0xff);
        value >>= 8;
    }
}

void signed_value(State& bytes, std::size_t offset, std::int64_t value) {
    put(bytes, offset, 8, static_cast<std::uint64_t>(value));
}

void format_and_rejections() {
    StereoSampler source, restored;
    check(snapshot(source) == State{1} && State{}.size() == 16415, "Format initial");
    constexpr FilteredStereoLevel input{limit, -limit};
    source.advance(input, 88);
    auto valid = State{1};
    constexpr auto phase = 88 * rate - clock;
    put(valid, 1, 4, phase);
    signed_value(valid, 5, input.left * phase);
    signed_value(valid, 13, input.right * phase);
    put(valid, 21, 2, 1);
    signed_value(valid, 31, input.left);
    signed_value(valid, 39, input.right);
    check(snapshot(source) == valid && restored.import_state(valid) && snapshot(restored) == valid,
          "Format de la phase, sommes, taille et niveaux signés");

    std::array<std::uint8_t, State{}.size() + 1> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!restored.export_state(extra) && !restored.export_state({}) &&
          !restored.export_state(std::span{extra}.first(valid.size() - 1)) && extra == sentinel,
          "Export taille invalide");
    check(!restored.import_state(extra) && !restored.import_state({}) &&
          !restored.import_state(std::span{extra}.first(valid.size() - 1)) && snapshot(restored) == valid,
          "Import taille invalide");
    auto bad = valid;
    bad[0] = 2;
    check(!restored.import_state(bad) && snapshot(restored) == valid, "Version inconnue");
    for (const auto invalid_phase : {0, 1, static_cast<int>(clock)}) {
        bad = valid;
        put(bad, 1, 4, static_cast<std::uint64_t>(invalid_phase));
        check(!restored.import_state(bad) && snapshot(restored) == valid, "Phase incompatible");
    }
    bad = valid;
    put(bad, 21, 2, StereoSampler::capacity + 1);
    check(!restored.import_state(bad) && snapshot(restored) == valid, "Taille FIFO hors limite");
    for (const auto offset : {5u,13u}) {
        for (const auto v : {limit * phase + 128, -limit * phase - 128, std::int64_t{1},
                             std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max()}) {
            bad = valid;
            signed_value(bad, offset, v);
            check(!restored.import_state(bad) && snapshot(restored) == valid, "Somme partielle incohérente");
        }
    }
    for (const auto offset : {31u,39u}) {
        for (const auto v : {limit + 1, -limit - 1, std::numeric_limits<std::int64_t>::min(),
                             std::numeric_limits<std::int64_t>::max()}) {
            bad = valid;
            signed_value(bad, offset, v);
            check(!restored.import_state(bad) && snapshot(restored) == valid, "Amplitude FIFO invalide");
        }
    }
    bad = valid;
    bad.back() = 1;
    check(!restored.import_state(bad) && snapshot(restored) == valid, "Slot inutilisé non canonique");
}

void ring_and_continuation() {
    StereoSampler a, b;
    constexpr auto capacity = StereoSampler::capacity;
    for (unsigned i = 1; i <= 3; ++i) {
        const auto value = static_cast<std::int64_t>(i) * scale;
        a.advance({value, -value}, 32768);
    }
    check(a.dropped() == 1125 - capacity, "Pertes initiales");
    auto full = snapshot(a);
    check(full[21] == 0 && full[22] == 4 && full[23] == 101 &&
          b.import_state(full) && snapshot(b) == full, "FIFO pleine et pertes au format logique");
    std::array<FilteredStereoLevel, capacity> out_a{}, out_b{};
    check(a.read(std::span{out_a}.first(17)) == 17 && b.read(std::span{out_b}.first(17)) == 17 &&
          out_a == out_b, "Premiers échantillons après restauration");
    a.advance({-limit,limit}, 88);
    const auto partial = snapshot(a);
    check(b.import_state(partial) && snapshot(b) == partial, "FIFO partielle avec phase non nulle");
    check(partial.back() == 0, "Slots périmés non sérialisés");
    for (unsigned i = 0; i < 500; ++i) {
        const FilteredStereoLevel level{static_cast<std::int64_t>(i) * scale, -limit};
        a.advance(level, i % 177); b.advance(level, i % 177);
        if (i % 7 == 0) {
            const auto n = a.read(std::span{out_a}.first(3));
            check(n == b.read(std::span{out_b}.first(3)) && out_a == out_b, "Reprise du flux variable");
        }
    }
    check(snapshot(a) == snapshot(b) && a.dropped() == b.dropped(), "Reprise exacte de FIFO et pertes");
    const auto n = a.read(out_a);
    check(n == b.read(out_b) && out_a == out_b && snapshot(a) == snapshot(b), "Ordre final");
    // Le compteur non signé conserve aussi sa valeur maximale et son retour modulo 2^64.
    put(full, 23, 8, std::numeric_limits<std::uint64_t>::max());
    check(a.import_state(full) && a.dropped() == std::numeric_limits<std::uint64_t>::max(), "Compteur maximal");
    a.advance({}, 88);
    check(a.dropped() == 0, "Retour modulo après une perte");
}

void configure(Apu& apu) {
    apu.write(0xff26, 0x80, false);
    apu.write(0xff24, 0x70, false);
    apu.write(0xff25, 0x11, false);
    apu.write(0xff12, 0x08, false);
}

void apu_boundary() {
    Apu a, b;
    configure(a);
    configure(b);
    a.tick(1001);
    b.tick(1001);
    const auto saved = snapshot(a);
    std::array<std::uint8_t, Apu::digital_snapshot_size> digital{}, after_digital{};
    std::array<std::uint8_t, Apu::filter_snapshot_size> filter{}, after_filter{};
    check(b.export_digital_state(digital) && b.export_filter_state(filter), "Blocs voisins");
    check(b.import_sampler_state(State{1}) && b.import_sampler_state(saved) &&
          b.export_digital_state(after_digital) && b.export_filter_state(after_filter) &&
          digital == after_digital && filter == after_filter && snapshot(b) == saved,
          "Import échantillonneur seul");
    a.write(0xff26, 0, false);
    b.write(0xff26, 0, false);
    a.tick(132); b.tick(132);
    configure(a); configure(b);
    a.tick(1000); b.tick(1000);
    check(snapshot(a) == snapshot(b), "Continuité à travers NR52");
    std::array<FilteredStereoLevel, 32> x{}, y{};
    const auto n = a.read_audio_samples(x);
    check(n > 0 && n == b.read_audio_samples(y) && x == y, "Échantillons identiques");
}

void bus_boundary(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) {
        bus.write_mcycle(0xff4d, 1);
        check(bus.begin_stop(), "Préparation vitesse double");
        while (bus.speed_switching()) bus.advance_speed_switch();
    }
    bus.write_mcycle(0xff26, 0x80);
    bus.write_mcycle(0xff24, 0x70);
    bus.write_mcycle(0xff25, 0x11);
    bus.write_mcycle(0xff12, 0x08);
    for (unsigned i = 0; i < 200; ++i) bus.idle_mcycle();
    State saved{}, after{};
    check(bus.export_apu_sampler_state(saved) && saved != State{1}, "Export bus");
    const auto cycles = bus.mcycles(), dots = bus.dots();
    const auto flags = irq.flags();
    const auto level = bus.filtered_audio_level();
    check(bus.import_apu_sampler_state(State{1}) && bus.import_apu_sampler_state(saved) &&
          bus.export_apu_sampler_state(after) && after == saved && bus.mcycles() == cycles &&
          bus.dots() == dots && irq.flags() == flags && bus.filtered_audio_level() == level,
          "Restauration sans avance temporelle");
}
} // namespace

int main() {
    format_and_rejections();
    ring_and_continuation();
    apu_boundary();
    bus_boundary(false);
    bus_boundary(true);
}
