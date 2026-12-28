#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, HighPassFilter::snapshot_size>;
constexpr auto scale = FilteredStereoLevel::scale;
constexpr auto limit = 480 * scale;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const HighPassFilter& filter) {
    State bytes{};
    check(filter.export_state(bytes), "Export filtre");
    return bytes;
}

State snapshot(const Apu& apu) {
    State bytes{};
    check(apu.export_filter_state(bytes), "Export filtre APU");
    return bytes;
}

void put(State& bytes, std::size_t offset, std::int64_t value) {
    auto bits = static_cast<std::uint64_t>(value);
    for (std::size_t i = 0; i < 8; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>(bits & 0xff);
        bits >>= 8;
    }
}

void format_and_rejections() {
    HighPassFilter filter;
    const auto empty = snapshot(filter);
    check(empty == State{1}, "Format initial 17 octets");
    filter.prime({480,-480});
    const State endpoints{1, 0,0,0,0xe0,1,0,0,0, 0,0,0,0x20,0xfe,0xff,0xff,0xff};
    check(snapshot(filter) == endpoints, "Format little-endian signé aux deux bornes");
    HighPassFilter restored;
    check(restored.import_state(endpoints) && snapshot(restored) == endpoints &&
          restored.level({-480,480}, true) == FilteredStereoLevel{-2 * limit, 2 * limit},
          "Bornes inclusives et sortie sans écrêtage");
    auto valid = empty;
    put(valid, 1, -1);
    put(valid, 9, 123456789);
    check(restored.import_state(valid) && snapshot(restored) == valid &&
          restored.level({}, true) == FilteredStereoLevel{1,-123456789},
          "Bits fractionnaires et signe conservés");

    std::array<std::uint8_t, State{}.size() + 1> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!restored.export_state(extra) && !restored.export_state({}) &&
          !restored.export_state(std::span{extra}.first(16)) && extra == sentinel,
          "Export de taille incorrecte non destructif");
    check(!restored.import_state(extra) && !restored.import_state({}) &&
          !restored.import_state(std::span{extra}.first(16)) && snapshot(restored) == valid,
          "Import de taille incorrecte non destructif");
    auto bad = valid;
    bad[0] = 2;
    check(!restored.import_state(bad) && snapshot(restored) == valid, "Version inconnue");
    for (const auto offset : {1u,9u}) {
        for (const auto value : {limit + 1, -limit - 1, std::numeric_limits<std::int64_t>::min(),
                                 std::numeric_limits<std::int64_t>::max()}) {
            bad = valid;
            put(bad, offset, value);
            check(!restored.import_state(bad) && snapshot(restored) == valid, "Charge invalide rejetée atomiquement");
        }
    }
}

void continuation() {
    HighPassFilter source, restored;
    source.prime({-480,480});
    for (unsigned i = 0; i < 137; ++i) source.tick({240,-120});
    check(restored.import_state(snapshot(source)), "Restauration charge fractionnaire");
    for (unsigned i = 0; i < 4096; ++i) {
        const StereoLevel input = i % 3 == 0 ? StereoLevel{-480,480} : StereoLevel{120,-240};
        check(source.tick(input) == restored.tick(input) && snapshot(source) == snapshot(restored),
              "Reprise exacte sur entrée variable");
    }
}

void configure(Apu& apu) {
    apu.write(0xff26, 0x80, false);
    apu.write(0xff24, 0x70, false);
    apu.write(0xff25, 0x11, false);
    apu.write(0xff12, 0x08, false);
}

void apu_boundary() {
    Apu source;
    configure(source);
    source.tick(1001);
    const auto charged = snapshot(source);
    const auto level = source.filtered_audio_level();
    check(charged != State{1} && level.left > 0, "Charge non nulle");
    source.write(0xff26, 0, false);
    Apu target;
    target.tick(1001);
    std::array<std::uint8_t, Apu::digital_snapshot_size> before{}, after{};
    check(target.export_digital_state(before), "État numérique avant import");
    check(target.import_filter_state(charged) && snapshot(target) == charged &&
          target.filtered_audio_level() == FilteredStereoLevel{}, "Restauration hors tension");
    target.tick(533);
    check(snapshot(target) == charged && target.filtered_audio_level() == FilteredStereoLevel{},
          "Charge conservée sans DAC");
    check(target.export_digital_state(after) && before == after, "Commandes et canaux inchangés");
    configure(source);
    configure(target);
    check(source.filtered_audio_level() == level && target.filtered_audio_level() == level,
          "Reconnexion sans prime ni saut artificiel");
    for (unsigned i = 0; i < 200; ++i) {
        source.tick(1);
        target.tick(1);
        check(source.filtered_audio_level() == target.filtered_audio_level(), "Continuité à chaque dot");
    }

    Apu sampler;
    sampler.tick(100000); // FIFO pleine, pertes non nulles.
    configure(sampler);
    sampler.tick(1001); // Intégration partielle non nulle.
    const auto own_charge = snapshot(sampler);
    Apu control = sampler;
    const auto dropped = sampler.dropped_audio_samples();
    check(dropped > 0 && own_charge != State{1}, "Préconditions FIFO et charge");
    check(sampler.import_filter_state(State{1}) && sampler.import_filter_state(own_charge) &&
          sampler.dropped_audio_samples() == dropped, "Aller-retour du filtre seul");
    sampler.tick(1001);
    control.tick(1001);
    std::array<FilteredStereoLevel, StereoSampler::capacity> a{}, b{};
    const auto count = sampler.read_audio_samples(a);
    check(count == StereoSampler::capacity && count == control.read_audio_samples(b) && a == b &&
          sampler.dropped_audio_samples() == control.dropped_audio_samples(),
          "FIFO et somme/phase partielles inchangées");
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
    for (unsigned i = 0; i < 100; ++i) bus.idle_mcycle();
    State saved{}, after{};
    check(bus.export_apu_filter_state(saved) && saved != State{1}, "Charge via bus");
    const auto level = bus.filtered_audio_level();
    const auto cycles = bus.mcycles(), dots = bus.dots();
    const auto flags = irq.flags();
    check(bus.import_apu_filter_state(State{1}) &&
          bus.filtered_audio_level() == FilteredStereoLevel{120 * scale,15 * scale}, "Charge nulle via bus");
    check(bus.import_apu_filter_state(saved) && bus.export_apu_filter_state(after) && after == saved &&
          bus.filtered_audio_level() == level && bus.mcycles() == cycles && bus.dots() == dots &&
          irq.flags() == flags, "Restauration bus sans cycle ni IRQ");
}
} // namespace

int main() {
    format_and_rejections();
    continuation();
    apu_boundary();
    bus_boundary(false);
    bus_boundary(true);
}
