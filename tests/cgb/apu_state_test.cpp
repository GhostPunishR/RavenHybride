#include "memory/bus.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, Apu::snapshot_size>;
constexpr std::size_t digital_offset = 1;
constexpr std::size_t filter_offset = digital_offset + Apu::digital_snapshot_size;
constexpr std::size_t sampler_offset = filter_offset + Apu::filter_snapshot_size;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const Apu& apu) {
    State bytes{};
    check(apu.export_state(bytes), "Export APU");
    return bytes;
}

State snapshot(const Bus& bus) {
    State bytes{};
    check(bus.export_apu_state(bytes), "Export APU via bus");
    return bytes;
}

template <typename Write>
void configure(Write write) {
    write(0xff24, 0x77);
    write(0xff25, 0xff);
    write(0xff10, 0x19);
    write(0xff11, 0x80);
    write(0xff12, 0xa2);
    write(0xff13, 0xff);
    write(0xff14, 0x83);
    write(0xff16, 0x40);
    write(0xff17, 0x99);
    write(0xff18, 0xfe);
    write(0xff19, 0x87);
    write(0xff30, 0xe9);
    write(0xff3f, 0x53);
    write(0xff1a, 0x80);
    write(0xff1c, 0x20);
    write(0xff1d, 0xff);
    write(0xff1e, 0x87);
    write(0xff21, 0xb1);
    write(0xff22, 8);
    write(0xff23, 0x80);
}

void power_on(Apu& apu, bool divider_high = false) {
    apu.write(0xff26, 0x80, divider_high);
    configure([&](std::uint16_t address, std::uint8_t value) { apu.write(address, value, false); });
}

void format_and_rejections() {
    Apu source, target;
    power_on(source, true);
    source.tick(1001);
    const auto valid = snapshot(source);
    check(valid.size() == 16526 && filter_offset == 94 && sampler_offset == 111 &&
          valid[0] == 1 && valid[digital_offset] == 1 && valid[filter_offset] == 1 &&
          valid[sampler_offset] == 1, "Format et versions des trois composants");
    std::array<std::uint8_t, Apu::digital_snapshot_size> digital{};
    std::array<std::uint8_t, Apu::filter_snapshot_size> filter{};
    std::array<std::uint8_t, Apu::sampler_snapshot_size> sampler{};
    check(source.export_digital_state(digital) && source.export_filter_state(filter) &&
          source.export_sampler_state(sampler) &&
          std::ranges::equal(digital, std::span{valid}.subspan(digital_offset, digital.size())) &&
          std::ranges::equal(filter, std::span{valid}.subspan(filter_offset, filter.size())) &&
          std::ranges::equal(sampler, std::span{valid}.subspan(sampler_offset, sampler.size())),
          "Composition exacte des codecs existants");

    target.initialize_post_boot();
    target.tick(2001);
    const auto before = snapshot(target);
    check(before != valid, "État cible divergent");
    std::array<std::uint8_t, State{}.size() + 1> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!source.export_state(extra) && !source.export_state({}) &&
          !source.export_state(std::span{extra}.first(valid.size() - 1)) && extra == sentinel,
          "Export taille invalide non destructif");
    check(!target.import_state(extra) && !target.import_state({}) &&
          !target.import_state(std::span{extra}.first(valid.size() - 1)) && snapshot(target) == before,
          "Import taille invalide non destructif");
    for (const auto offset : {std::size_t{0}, digital_offset, filter_offset, sampler_offset}) {
        auto bad = valid;
        bad[offset] = 2;
        check(!target.import_state(bad) && snapshot(target) == before, "Version invalide, refus global");
    }
    auto bad = valid;
    bad[digital_offset + 4] = 4;
    check(!target.import_state(bad) && snapshot(target) == before, "Drapeaux numériques invalides");
    bad = valid;
    bad[filter_offset + 8] = 0x7f;
    check(!target.import_state(bad) && snapshot(target) == before, "Charge invalide après bloc numérique valide");
    bad = valid;
    bad.back() = 1;
    check(!target.import_state(bad) && snapshot(target) == before, "Dernier slot invalide, refus global");
    check(target.import_state(valid) && snapshot(target) == valid &&
          target.filtered_audio_level() == source.filtered_audio_level(), "Restauration complète");
    Apu boot;
    boot.initialize_post_boot();
    check(target.import_state(snapshot(boot)) && snapshot(target) == snapshot(boot), "Profil post-boot");
}

void continuation() {
    Apu a, b;
    power_on(a, true);
    a.tick(100000);
    check(a.dropped_audio_samples() > 0, "FIFO saturée");
    std::array<FilteredStereoLevel, StereoSampler::capacity> out_a{}, out_b{};
    check(a.read_audio_samples(std::span{out_a}.first(17)) == 17, "Tête circulaire déplacée");
    a.tick(1001);
    const auto saved = snapshot(a);
    check(saved[digital_offset + 4] == 3 && a.read(0xff26) == 0xff,
          "Quatre canaux et front DIV ignoré");
    check(b.import_state(saved) && snapshot(b) == saved, "Reprise FIFO et quatre canaux");
    for (unsigned i = 0; i < 32; ++i) {
        a.clock_divider_falling_edge(); b.clock_divider_falling_edge();
        a.tick(127); b.tick(127);
        check(snapshot(a) == snapshot(b) && a.filtered_audio_level() == b.filtered_audio_level(),
              "Reprise du séquenceur et du flux");
    }
    const auto n = a.read_audio_samples(out_a);
    check(n > 0 && n == b.read_audio_samples(out_b) &&
          std::ranges::equal(std::span{out_a}.first(n), std::span{out_b}.first(n)),
          "Échantillons identiques en ordre logique");
    a.tick(101); b.tick(101);
    a.write(0xff26, 0, false);
    b.write(0xff26, 0, false);
    const auto off = snapshot(a);
    check(snapshot(b) == off, "Extinction identique après reprise");
    std::array<std::uint8_t, Apu::filter_snapshot_size> charge{};
    check(a.export_filter_state(charge) && charge != decltype(charge){1} &&
          a.filtered_audio_level() == FilteredStereoLevel{} && a.read(0xff30) == 0xe9,
          "Hors tension : RAM d'onde et charge conservées");
    Apu c;
    check(c.import_state(off) && snapshot(c) == off && c.read(0xff26) == 0x70, "Restauration hors tension");
    a.tick(533); c.tick(533);
    power_on(a); power_on(c);
    a.tick(500); c.tick(500);
    check(snapshot(a) == snapshot(c), "Charge et intégration conservées à la reconnexion");
}

void bus_boundary(bool doubled) {
    const std::array<std::uint8_t, Bus::rom_size> rom{};
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic);
    Bus b(rom, irq_b, Cartridge::ImageKind::synthetic);
    if (doubled) {
        a.write_mcycle(0xff4d, 1);
        check(a.begin_stop(), "Préparation double vitesse");
        while (a.speed_switching()) a.advance_speed_switch();
    }
    const unsigned mask = doubled ? 0x20 : 0x10;
    while ((a.peek(0xff04) & mask) == 0) a.idle_mcycle();
    a.write_mcycle(0xff26, 0x80);
    configure([&](std::uint16_t address, std::uint8_t value) { a.write_mcycle(address, value); });
    for (unsigned i = 0; i < 100; ++i) a.idle_mcycle();
    const auto saved = snapshot(a);
    check(saved[digital_offset + 4] == 3 && a.peek(0xff26) == 0xff, "Front ignoré en attente via bus");
    const auto before = snapshot(b);
    auto bad = saved;
    bad.back() = 1;
    const auto initial_dots = b.dots();
    check(!b.import_apu_state(bad) && snapshot(b) == before && b.dots() == initial_dots,
          "Refus atomique via bus");
    std::array<std::uint8_t, Bus::clock_snapshot_size> clocks{}, after{};
    check(a.export_clock_state(clocks) && b.import_clock_state(clocks), "Horloges restaurées séparément");
    const auto flags = irq_b.flags();
    check(b.import_apu_state(saved) && b.export_clock_state(after) && after == clocks &&
          irq_b.flags() == flags && snapshot(b) == saved, "APU sans cycle ni IRQ");
    a.write_mcycle(0xff04, 0); b.write_mcycle(0xff04, 0);
    check(snapshot(a) == snapshot(b) && snapshot(a)[digital_offset + 4] == 1, "Reset DIV consomme le front ignoré");
    for (unsigned i = 0; i < (doubled ? 8192u : 4096u); ++i) {
        a.idle_mcycle(); b.idle_mcycle();
        check(a.filtered_audio_level() == b.filtered_audio_level() && a.peek(0xff76) == b.peek(0xff76) &&
              a.peek(0xff77) == b.peek(0xff77), "Reprise au M-cycle");
        if (i % 128 == 0) check(snapshot(a) == snapshot(b), "État complet à chaque point de contrôle");
    }
    check(snapshot(a) == snapshot(b) && snapshot(a)[digital_offset + 3] == 2 &&
          a.dots() == b.dots() && a.mcycles() == b.mcycles(), "Deux fronts DIV naturels");
    std::array<FilteredStereoLevel, 64> left{}, right{};
    const auto count = a.read_audio_samples(left);
    check(count > 0 && count == b.read_audio_samples(right) && left == right, "Flux audio via bus");
}
} // namespace

int main() {
    format_and_rejections();
    continuation();
    bus_boundary(false);
    bus_boundary(true);
}
