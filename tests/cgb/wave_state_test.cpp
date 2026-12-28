#include "apu/wave_channel.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, WaveChannel::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const WaveChannel& wave) {
    State bytes{};
    check(wave.export_state(bytes), "Export Wave");
    return bytes;
}

WaveChannel restore(const WaveChannel& wave) {
    WaveChannel next;
    check(next.import_state(snapshot(wave)) && snapshot(next) == snapshot(wave), "Restauration Wave");
    return next;
}

void same(const WaveChannel& a, const WaveChannel& b) {
    check(snapshot(a) == snapshot(b) && a.output() == b.output() &&
          a.active() == b.active() && a.dac_enabled() == b.dac_enabled(), "Reprise du signal Wave");
    for (unsigned address = 0xff1a; address <= 0xff1e; ++address)
        check(a.read(static_cast<std::uint16_t>(address)) == b.read(static_cast<std::uint16_t>(address)),
              "Registres Wave");
    for (unsigned address = 0xff30; address <= 0xff3f; ++address)
        check(a.read(static_cast<std::uint16_t>(address)) == b.read(static_cast<std::uint16_t>(address)),
              "RAM physique ou alias Wave");
}

constexpr std::uint8_t pattern(unsigned i) {
    return static_cast<std::uint8_t>(((15u - i) << 4u) | ((i + 3u) & 15u));
}

WaveChannel playing() {
    WaveChannel a;
    for (unsigned i = 0; i < 16; ++i)
        a.write(static_cast<std::uint16_t>(0xff30 + i), pattern(i), 0);
    a.write(0xff1a, 0x80, 0);
    a.write(0xff1c, 0x20, 0);
    a.write(0xff1d, 0xff, 0);
    a.write(0xff1e, 0x87, 0);
    return a;
}

void format_and_rejections() {
    WaveChannel a;
    State initial{};
    initial[0] = 1;
    initial[5] = 16;
    initial[9] = 1;
    check(initial.size() == 29 && snapshot(a) == initial, "Format initial");
    a = playing();
    a.tick(10);
    const auto valid = snapshot(a);
    check(valid[1] == 3 && valid[2] == 0xff && valid[3] == 7 &&
          valid[4] == 2 && valid[5] == 0 && valid[6] == 1 && valid[7] == 2 &&
          valid[8] == 14 && valid[9] == 1 && valid[10] == 0 && valid[11] == 1 &&
          valid[12] == 0, "Format CH3 actif et longueur 256 LE");
    for (unsigned i = 0; i < 16; ++i)
        check(valid[13 + i] == pattern(i), "RAM physique dans le bloc, sans alias");
    std::array<std::uint8_t, 30> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!a.export_state(extra) && !a.export_state(std::span{extra}.first(28)) &&
          !a.export_state({}) && extra == sentinel, "Export taille exacte");
    check(!a.import_state(extra) && !a.import_state(std::span{extra}.first(28)) &&
          !a.import_state({}) && snapshot(a) == valid, "Import taille exacte");
    for (const auto [i, v] : std::array<std::array<std::uint8_t, 2>, 12>{{
        {0, 2}, {1, 4}, {1, 1}, {1, 0}, {3, 8}, {5, 17}, {6, 4}, {7, 32},
        {8, 16}, {9, 2}, {10, 1}, {12, 2}}}) {
        auto bad = valid;
        bad[i] = v;
        check(!a.import_state(bad) && snapshot(a) == valid, "Refus atomique Wave");
    }
    auto zero = valid;
    zero[4] = zero[5] = 0;
    check(!a.import_state(zero) && snapshot(a) == valid, "Timer zéro interdit");
    zero = valid;
    zero[10] = zero[11] = 0;
    check(!a.import_state(zero) && snapshot(a) == valid, "Canal actif sans longueur");
}

void alias_buffer_and_retrigger() {
    auto a = playing();
    a.tick(10); // Position 2 : nibble haut de l'octet 1.
    check(a.output() == 14, "Tampon avant écriture");
    a.write(0xff3f, 0xa5, 0);
    check(a.read(0xff30) == 0xa5 && a.output() == 14, "Alias RAM indépendant du tampon");
    auto b = restore(a);
    same(a, b);
    a.tick(1); b.tick(1);
    same(a, b);
    check(a.output() == 14, "Pas de relecture anticipée");
    a.tick(1); b.tick(1);
    same(a, b);
    check(a.output() == 5, "Prochain demi-octet relu");
    a.write(0xff1e, 0x87, 0);
    b = restore(a);
    check(a.output() == 5 && a.read(0xff3f) == pattern(0), "Trigger conserve le tampon et remet X à zéro");
    a.tick(7); b.tick(7);
    same(a, b);
    check(a.output() == 5, "Délai de retrigger");
    a.tick(1); b.tick(1);
    same(a, b);
    check(a.output() == 3, "Lecture du pas 1");
    bool wrapped = false;
    for (unsigned i = 0; i < 64; ++i) {
        b = restore(a);
        a.tick(1); b.tick(1);
        same(a, b);
        if (snapshot(a)[7] == 0 && a.output() == 15) wrapped = true;
    }
    check(wrapped, "Bouclage des 32 échantillons");
    a.write(0xff1a, 0, 0);
    b = restore(a);
    same(a, b);
    check(!a.active() && snapshot(a)[8] == 0 && a.read(0xff31) == 0xa5 &&
          a.read(0xff3f) == pattern(15), "DAC éteint : accès RAM direct");
    a.reset();
    b = restore(a);
    same(a, b);
    check(a.read(0xff31) == 0xa5 && !a.dac_enabled() && snapshot(a)[5] == 16,
          "Reset préserve RAM et réinitialise pipeline");
}

void timers_and_length() {
    auto a = playing();
    a.write(0xff1d, 0, 0);
    a.write(0xff1e, 0x80, 0);
    check(snapshot(a)[4] == 6 && snapshot(a)[5] == 16, "Timer maximal 4102");
    a.write(0xff1d, 0xff, 0);
    a.write(0xff1e, 7, 0);
    auto b = restore(a);
    a.tick(4101); b.tick(4101);
    same(a, b);
    check(a.output() == 0, "Timer conservé malgré nouvelle fréquence");
    a.tick(1); b.tick(1);
    same(a, b);
    check(a.output() == 3, "Reprise du premier pas");
    a.write(0xff1c, 0, 0);
    b = restore(a);
    check(a.active() && a.output() == 0 && snapshot(a)[8] == 3, "Mute sans effacer le tampon");
    a.write(0xff1c, 0x40, 0); b.write(0xff1c, 0x40, 0);
    same(a, b);
    check(a.output() == 1, "Volume restauré");
    a.write(0xff1b, 0xff, 0);
    a.write(0xff1e, 0x47, 1);
    check(!a.active() && a.dac_enabled() && snapshot(a)[8] == 3, "Expiration garde le tampon");
    b = restore(a);
    a.write(0xff1e, 0xc7, 1); b.write(0xff1e, 0xc7, 1);
    same(a, b);
    check(snapshot(a)[10] == 255, "Recharge courte de 255");
    for (unsigned i = 0; i < 254; ++i) { a.clock_length(); b.clock_length(); }
    same(a, b);
    check(a.active(), "Dernier top restant");
    b = restore(a);
    a.clock_length(); b.clock_length();
    same(a, b);
    check(!a.active(), "Expiration après restauration");
}

void replay() {
    auto a = playing();
    std::uint32_t seed = 0xa1234567u;
    for (unsigned i = 0; i < 5000; ++i) {
        auto b = restore(a);
        seed = seed * 1664525u + 1013904223u;
        const auto value = static_cast<std::uint8_t>(seed >> 24);
        const unsigned step = (seed >> 16) & 7u;
        const unsigned action = (seed >> 8) % 10;
        if (action < 5) {
            const auto address = static_cast<std::uint16_t>(0xff1a + action);
            a.write(address, value, step); b.write(address, value, step);
        } else if (action < 7) {
            const auto address = static_cast<std::uint16_t>(0xff30 + (seed & 15u));
            a.write(address, value, step); b.write(address, value, step);
        } else if (action == 7) {
            a.clock_length(); b.clock_length();
        } else if (action == 8) {
            a.reset(); b.reset();
        } else {
            a.tick((seed & 0x7ffu) + 1); b.tick((seed & 0x7ffu) + 1);
        }
        same(a, b);
    }
}
} // namespace

int main() {
    format_and_rejections();
    alias_buffer_and_retrigger();
    timers_and_length();
    replay();
}
