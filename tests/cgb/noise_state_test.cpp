#include "apu/noise_channel.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using State = std::array<std::uint8_t, NoiseChannel::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const NoiseChannel& noise) {
    State bytes{};
    check(noise.export_state(bytes), "Export Noise");
    return bytes;
}

NoiseChannel restore(const NoiseChannel& noise) {
    NoiseChannel next;
    check(next.import_state(snapshot(noise)) && snapshot(next) == snapshot(noise), "Restauration Noise");
    return next;
}

void same(const NoiseChannel& a, const NoiseChannel& b) {
    check(snapshot(a) == snapshot(b) && a.output() == b.output() &&
          a.active() == b.active() && a.dac_enabled() == b.dac_enabled(), "Reprise du bruit");
    for (unsigned address = 0xff20; address <= 0xff23; ++address)
        check(a.read(static_cast<std::uint16_t>(address)) == b.read(static_cast<std::uint16_t>(address)),
              "Registres Noise");
}

unsigned lfsr(const NoiseChannel& noise) {
    const auto bytes = snapshot(noise);
    return bytes[3] | (static_cast<unsigned>(bytes[4]) << 8u);
}

std::uint32_t timer(const NoiseChannel& noise) {
    const auto bytes = snapshot(noise);
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(bytes[5 + i]) << (8u * i);
    return value;
}

NoiseChannel playing(std::uint8_t polynomial, std::uint8_t envelope = 0xb0) {
    NoiseChannel a;
    a.write(0xff21, envelope, 0);
    a.write(0xff22, polynomial, 0);
    a.write(0xff23, 0x80, 0);
    return a;
}

void format_and_rejections() {
    NoiseChannel a;
    check(NoiseChannel::snapshot_size == 17 && snapshot(a) ==
          State{1, 0, 0, 0, 0, 8, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, "Format initial");
    a = playing(8, 0xa2);
    a.write(0xff20, 0x3f, 0);
    a.write(0xff23, 0x40, 0);
    a.tick(12);
    const auto valid = snapshot(a);
    check(valid == State{1, 1, 8, 0x40, 0x40, 8, 0, 0, 0, 1, 1, 0, 1, 1, 0xa2, 10, 2},
          "Format actif, LFSR 15 bits et compteurs");
    std::array<std::uint8_t, 18> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!a.export_state(extra) && !a.export_state(std::span{extra}.first(16)) &&
          !a.export_state({}) && extra == sentinel, "Export taille exacte");
    check(!a.import_state(extra) && !a.import_state(std::span{extra}.first(16)) &&
          !a.import_state({}) && snapshot(a) == valid, "Import taille exacte");
    for (const auto [i, v] : std::array<std::array<std::uint8_t, 2>, 12>{{
        {0, 2}, {1, 2}, {4, 0x80}, {5, 0}, {8, 1}, {9, 2}, {10, 65},
        {11, 1}, {12, 2}, {13, 2}, {14, 0}, {16, 10}}}) {
        auto bad = valid;
        bad[i] = v;
        check(!a.import_state(bad) && snapshot(a) == valid, "Refus atomique Noise");
    }
    auto zero = valid;
    zero[10] = 0;
    check(!a.import_state(zero) && snapshot(a) == valid, "Canal actif sans longueur");
    zero = valid;
    zero[15] = zero[16] = 0;
    check(!a.import_state(zero) && snapshot(a) == valid, "Canal actif sans enveloppe démarrée");
}

void timer_and_frozen_modes() {
    auto a = playing(0xf7);
    check(timer(a) == 3670020, "Timer maximal du premier trigger");
    a.write(0xff23, 0x80, 0);
    check(timer(a) == 3670024, "Timer maximal du retrigger");
    const auto maximum = snapshot(a);
    auto bad = maximum;
    bad[5] = 9;
    check(!a.import_state(bad) && snapshot(a) == maximum, "Timer au-delà du maximum");
    a.write(0xff22, 8, 0);
    auto b = restore(a);
    a.tick(3670023); b.tick(3670023);
    same(a, b);
    check(timer(a) == 1 && lfsr(a) == 0, "NR43 ne recharge pas le timer courant");
    a.tick(1); b.tick(1);
    same(a, b);
    check(timer(a) == 8 && lfsr(a) == 0x4040, "Premier shift après échéance");
    a.tick(48);
    check(a.output() == 11, "Sortie haute en mode 7 bits");
    const unsigned saved_lfsr = lfsr(a);
    for (const auto polynomial : {0xe8u, 0xf8u}) {
        a.write(0xff22, static_cast<std::uint8_t>(polynomial), 0);
        b = restore(a);
        const auto remaining = timer(a);
        a.tick(remaining); b.tick(remaining);
        same(a, b);
        check(lfsr(a) == saved_lfsr && a.output() == 11 &&
              timer(a) == (8u << (polynomial >> 4u)), "Clock LFSR coupée mais timer rechargé");
    }
    a.write(0xff22, 8, 0);
    b = restore(a);
    a.tick(timer(a)); b.tick(timer(b));
    same(a, b);
    check(timer(a) == 8 && lfsr(a) != saved_lfsr, "Reprise du LFSR gelé");
}

void sequence_and_lock() {
    for (const std::uint8_t polynomial : {std::uint8_t{0}, std::uint8_t{8}}) {
        auto a = playing(polynomial);
        // Oracle complémentaire XOR ; la sauvegarde doit garder aussi les bits hauts en mode court.
        unsigned reference = 0x7fffu;
        a.tick(4);
        const unsigned steps = polynomial == 0 ? 32767u : 254u;
        for (unsigned i = 0; i < steps; ++i) {
            a.tick(7);
            auto b = restore(a);
            a.tick(1); b.tick(1);
            const unsigned bit = (reference ^ (reference >> 1u)) & 1u;
            reference = (reference >> 1u) | (bit << 14u);
            if (polynomial != 0) reference = (reference & ~0x40u) | (bit << 6u);
            same(a, b);
            check(lfsr(a) == (reference ^ 0x7fffu), "Oracle de séquence LFSR");
        }
    }
    auto a = playing(0);
    a.tick(124);
    a.write(0xff22, 8, 0);
    a.tick(8 * 32);
    check(lfsr(a) == 0x7fff && a.output() == 11, "Mode court verrouillé, quinze bits conservés");
    auto b = restore(a);
    a.tick(800); b.tick(800);
    same(a, b);
    check(lfsr(a) == 0x7fff, "Verrou restauré sans reset");
    a.write(0xff23, 0x80, 0); b.write(0xff23, 0x80, 0);
    same(a, b);
    check(lfsr(a) == 0 && timer(a) == 16, "Retrigger libère le verrou");
}

void envelope_and_length() {
    auto a = playing(8, 0x21);
    a.tick(60);
    check(a.output() == 2, "Volume de départ");
    auto b = restore(a);
    a.clock_envelope(); b.clock_envelope();
    same(a, b);
    check(a.output() == 1, "Top enveloppe après reprise");
    a.clock_envelope(); b.clock_envelope();
    same(a, b);
    check(a.output() == 0 && a.active(), "Volume épuisé sans arrêt");
    a.write(0xff20, 0x3f, 0);
    a.write(0xff23, 0x40, 1);
    check(!a.active() && lfsr(a) != 0, "Extra top longueur conserve LFSR");
    b = restore(a);
    a.tick(100); b.tick(100);
    same(a, b);
    a.write(0xff23, 0xc0, 1); b.write(0xff23, 0xc0, 1);
    same(a, b);
    check(a.active() && snapshot(a)[10] == 63, "Recharge courte de 63");
    a.tick(60); b.tick(60);
    a.write(0xff21, 0, 0);
    b = restore(a);
    same(a, b);
    check(!a.active() && !a.dac_enabled() && lfsr(a) != 0 && snapshot(a)[15] == 2,
          "DAC coupé conserve LFSR et volume interne");
}

void replay() {
    auto a = playing(8);
    std::uint32_t seed = 0x4abc1234u;
    for (unsigned i = 0; i < 5000; ++i) {
        auto b = restore(a);
        seed = seed * 1664525u + 1013904223u;
        const auto value = static_cast<std::uint8_t>(seed >> 24);
        const unsigned step = (seed >> 16) & 7u;
        const unsigned action = (seed >> 8) % 8;
        if (action < 4) {
            const auto address = static_cast<std::uint16_t>(0xff20 + action);
            a.write(address, value, step); b.write(address, value, step);
        } else if (action == 4) {
            a.clock_length(); b.clock_length();
        } else if (action == 5) {
            a.clock_envelope(); b.clock_envelope();
        } else {
            a.tick((seed & 0x7ffu) + 1); b.tick((seed & 0x7ffu) + 1);
        }
        same(a, b);
    }
}
} // namespace

int main() {
    format_and_rejections();
    timer_and_frozen_modes();
    sequence_and_lock();
    envelope_and_length();
    replay();
}
