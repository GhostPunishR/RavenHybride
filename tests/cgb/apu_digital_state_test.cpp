#include "memory/bus.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, Apu::digital_snapshot_size>;
constexpr std::size_t p1_offset = 5;
constexpr std::size_t p2_offset = p1_offset + PulseChannel::snapshot_size;
constexpr std::size_t wave_offset = p2_offset + PulseChannel::snapshot_size;
constexpr std::size_t noise_offset = wave_offset + WaveChannel::snapshot_size;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const Apu& apu) {
    State bytes{};
    check(apu.export_digital_state(bytes), "Export APU numérique");
    return bytes;
}

State snapshot(const Bus& bus) {
    State bytes{};
    check(bus.export_apu_digital_state(bytes), "Export APU via bus");
    return bytes;
}

void same(const Apu& a, const Apu& b) {
    check(snapshot(a) == snapshot(b) && a.audio_level() == b.audio_level(), "État et mixage numériques");
    for (unsigned address = 0xff10; address <= 0xff26; ++address)
        check(a.read(static_cast<std::uint16_t>(address)) == b.read(static_cast<std::uint16_t>(address)),
              "Registres APU identiques");
    check(a.read(0xff76) == b.read(0xff76) && a.read(0xff77) == b.read(0xff77), "PCM12/34 identiques");
}

void setup(Apu& a, bool divider_high = false) {
    a.write(0xff26, 0x80, divider_high);
    a.write(0xff24, 0xef, false);
    a.write(0xff25, 0xff, false);
    a.write(0xff10, 0x19, false);
    a.write(0xff11, 0x80, false);
    a.write(0xff12, 0xa2, false);
    a.write(0xff13, 0xff, false);
    a.write(0xff14, 0x83, false);
    a.write(0xff16, 0x40, false);
    a.write(0xff17, 0x99, false);
    a.write(0xff18, 0xfe, false);
    a.write(0xff19, 0x87, false);
    a.write(0xff30, 0xe9, false);
    a.write(0xff3f, 0x53, false);
    a.write(0xff1a, 0x80, false);
    a.write(0xff1c, 0x20, false);
    a.write(0xff1d, 0xff, false);
    a.write(0xff1e, 0x87, false);
    a.write(0xff21, 0xb1, false);
    a.write(0xff22, 8, false);
    a.write(0xff23, 0x80, false);
}

void format_and_rejections() {
    Apu a, b;
    const auto blank = snapshot(a);
    check(blank.size() == 93 && blank[0] == 1 && blank[4] == 0 &&
          blank[p1_offset] == 1 && blank[p2_offset] == 1 &&
          blank[wave_offset] == 1 && blank[noise_offset] == 1 &&
          a.read(0xff26) == 0x70, "Format initial");
    setup(a);
    a.tick(60);
    a.clock_divider_falling_edge();
    const auto valid = snapshot(a);
    check(valid[1] == 0xef && valid[2] == 0xff && valid[3] == 1 && valid[4] == 1 &&
          a.read(0xff26) == 0xff && a.read(0xff77) != 0, "Format quatre canaux et commandes");
    check(b.import_digital_state(valid), "Import APU complet numérique");
    same(a, b);
    std::array<std::uint8_t, State{}.size() + 1> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!a.export_digital_state(extra) && !a.export_digital_state(std::span{extra}.first(valid.size() - 1)) &&
          !a.export_digital_state({}) && extra == sentinel, "Export taille exacte");
    check(!a.import_digital_state(extra) && !a.import_digital_state(std::span{extra}.first(valid.size() - 1)) &&
          !a.import_digital_state({}), "Import taille exacte");
    for (const auto [i, v] : std::array<std::array<std::size_t, 2>, 9>{{
        {0, 2}, {3, 8}, {4, 4}, {4, 3}, {p1_offset, 2}, {p2_offset + 1, 1},
        {wave_offset, 2}, {noise_offset, 2}, {valid.size() - 1, 10}}}) {
        auto bad = valid;
        bad[i] = static_cast<std::uint8_t>(v);
        check(!a.import_digital_state(bad) && snapshot(a) == valid, "Rejet atomique APU");
    }
    auto off = blank;
    off[1] = 1;
    check(!a.import_digital_state(off) && snapshot(a) == valid, "NR50 non nul hors tension");
    off = blank;
    off[4] = 2;
    check(!a.import_digital_state(off) && snapshot(a) == valid, "Skip hors tension");
    off = blank;
    off[p2_offset + 3] = 2; // Duty écrit mais canal inactif : valide isolément, pas hors tension.
    check(!a.import_digital_state(off) && snapshot(a) == valid, "Canal non réinitialisé hors tension");
    off = valid;
    off[1] = off[2] = off[3] = off[4] = 0;
    check(!a.import_digital_state(off) && snapshot(a) == valid, "Canaux actifs hors tension");
    a.write(0xff26, 0, false);
    check(b.import_digital_state(snapshot(a)), "Import extinction NR52");
    same(a, b);
    check(b.read(0xff26) == 0x70 && b.read(0xff30) == 0xe9 && b.read(0xff3f) == 0x53,
          "RAM d'onde conservée hors tension");
    Apu boot;
    boot.initialize_post_boot();
    check(b.import_digital_state(snapshot(boot)), "Profil post-boot");
    same(boot, b);
}

void sequencer_and_skip() {
    Apu a, b;
    a.write(0xff26, 0x80, true);
    a.write(0xff16, 0x7f, false); // Longueur 1.
    a.write(0xff17, 0xf1, false);
    a.write(0xff19, 0xc7, false);
    check(snapshot(a)[3] == 0 && snapshot(a)[4] == 3 && a.read(0xff26) == 0xf2,
          "Premier front ignoré en attente");
    check(b.import_digital_state(snapshot(a)), "Reprise du front ignoré");
    a.clock_divider_falling_edge();
    b.clock_divider_falling_edge();
    same(a, b);
    check(a.read(0xff26) == 0xf2 && snapshot(a)[3] == 0 && snapshot(a)[4] == 1,
          "Le premier front ne cadence rien");
    a.clock_divider_falling_edge();
    b.clock_divider_falling_edge();
    same(a, b);
    check(a.read(0xff26) == 0xf0 && snapshot(a)[3] == 1, "Le suivant cadence longueur");
    a.write(0xff26, 0, false);
    setup(a);
    for (unsigned i = 0; i < 32; ++i) {
        check(b.import_digital_state(snapshot(a)), "Restauration à chaque phase DIV-APU");
        a.tick(97); b.tick(97);
        a.clock_divider_falling_edge(); b.clock_divider_falling_edge();
        same(a, b);
        check(snapshot(a)[3] == (i + 1u) % 8u, "Phase suivante");
    }
}

void preserve_analog() {
    Apu a;
    setup(a);
    a.tick(1000);
    Apu b = a;
    const auto before = snapshot(a);
    const auto filtered = a.filtered_audio_level();
    const auto dropped = a.dropped_audio_samples();
    const Apu off;
    check(a.import_digital_state(snapshot(off)) && a.import_digital_state(before),
          "Restauration numérique sans réinitialiser analogique");
    check(a.filtered_audio_level() == filtered && a.dropped_audio_samples() == dropped,
          "Charge et pertes inchangées");
    // Conserver aussi la phase fractionnaire de l'échantillonnage et les échantillons déjà produits.
    a.tick(1000); b.tick(1000);
    std::array<FilteredStereoLevel, 32> samples_a{}, samples_b{};
    const auto count = a.read_audio_samples(samples_a);
    check(count > 0 && count == b.read_audio_samples(samples_b) && samples_a == samples_b,
          "FIFO et intégration partielle inchangées");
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
    a.write_mcycle(0xff24, 0x77);
    a.write_mcycle(0xff25, 0x22);
    a.write_mcycle(0xff16, 0x7f);
    a.write_mcycle(0xff17, 0xf1);
    a.write_mcycle(0xff19, 0xc7);
    const auto saved = snapshot(a);
    check(saved[4] == 3, "Allumage avec DIV haut");
    std::array<std::uint8_t, Bus::clock_snapshot_size> clocks{};
    check(a.export_clock_state(clocks) && b.import_clock_state(clocks), "Restauration des horloges externes");
    const auto cycles = b.mcycles(), dots = b.dots();
    const auto flags = irq_b.flags();
    check(b.import_apu_digital_state(saved) && b.mcycles() == cycles && b.dots() == dots &&
          irq_b.flags() == flags, "Import APU bus sans cycle ni IRQ");
    a.write_mcycle(0xff04, 0); b.write_mcycle(0xff04, 0);
    check(snapshot(a) == snapshot(b) && snapshot(a)[3] == 0 &&
          a.peek(0xff26) == 0xf2, "Reset DIV consomme seulement le skip");
    for (unsigned i = 0; i < (doubled ? 4096u : 2048u); ++i) {
        a.idle_mcycle(); b.idle_mcycle();
        check(snapshot(a) == snapshot(b) && a.audio_level() == b.audio_level() &&
              a.peek(0xff76) == b.peek(0xff76), "Reprise aux frontières CPU");
    }
    check(a.peek(0xff26) == 0xf0 && snapshot(a)[3] == 1, "Front DIV naturel à la bonne vitesse");
}

} // namespace

int main() {
    format_and_rejections();
    sequencer_and_skip();
    preserve_analog();
    bus_boundary(false);
    bus_boundary(true);
}
