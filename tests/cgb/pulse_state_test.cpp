#include "apu/pulse_channel.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Reg = PulseChannel::Register;
using State = std::array<std::uint8_t, PulseChannel::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

State snapshot(const PulseChannel& pulse) {
    State bytes{};
    check(pulse.export_state(bytes), "Export Pulse");
    return bytes;
}

PulseChannel restore(const PulseChannel& pulse, bool sweep) {
    PulseChannel next(sweep);
    check(next.import_state(snapshot(pulse)) && snapshot(next) == snapshot(pulse), "Restauration Pulse");
    return next;
}

void same(const PulseChannel& a, const PulseChannel& b) {
    check(snapshot(a) == snapshot(b) && a.output() == b.output() &&
          a.active() == b.active() && a.dac_enabled() == b.dac_enabled(), "Reprise du signal");
    for (const auto reg : {Reg::sweep, Reg::duty, Reg::envelope, Reg::period_low, Reg::control})
        check(a.read(reg) == b.read(reg), "Registres après reprise");
}

void shared_counters() {
    LengthCounter length, restored;
    length.load(256);
    check(!length.set_enabled(true, 0), "Activation longueur");
    std::array<std::uint8_t, LengthCounter::snapshot_size> bytes{};
    check(length.export_state(bytes) && bytes == decltype(bytes){1, 0, 1, 1}, "Longueur Wave 256 LE");
    check(!restored.import_state(bytes, 64) && restored.remaining() == 0, "Limite Pulse");
    check(restored.import_state(bytes, 256) && restored.remaining() == 256 && restored.enabled(), "Longueur Wave");
    check(!restored.clock() && restored.remaining() == 255, "Reprise longueur");
    VolumeEnvelope env, copy;
    env.write(0xf8);
    env.trigger(7);
    std::array<std::uint8_t, VolumeEnvelope::snapshot_size> envelope{};
    check(env.export_state(envelope) && envelope == decltype(envelope){1, 0xf8, 15, 9} &&
          copy.import_state(envelope), "Pace zéro et retard du top 7");
    env.write(0x11);
    copy.write(0x11);
    for (unsigned i = 0; i < 10; ++i) { env.clock(); copy.clock(); }
    check(env.volume() == 13 && copy.volume() == env.volume(), "Enveloppe et écriture sans recharge");
}

void format_and_rejections() {
    PulseChannel a(true), b(false);
    check(PulseChannel::snapshot_size == 21 && snapshot(a) ==
          State{1, 17, 0, 0, 0, 0, 0, 32, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0},
          "Format initial CH1");
    const auto ch2 = snapshot(b);
    check(ch2[1] == 16 && !b.import_state(snapshot(a)) &&
          !a.import_state(ch2) && snapshot(b) == ch2, "Identité CH1/CH2");
    a.write(Reg::sweep, 0x19, 0);
    a.write(Reg::duty, 0xbf, 0);
    a.write(Reg::envelope, 0xa2, 0);
    a.write(Reg::period_low, 0x34, 0);
    a.write(Reg::control, 0x83, 7);
    const auto valid = snapshot(a);
    check(valid[1] == 31 && valid[2] == 0x19 && valid[3] == 2 &&
          valid[4] == 0x34 && valid[5] == 3 && valid[8] == 0 && valid[9] == 0 &&
          valid[10] == 1 && valid[11] == 0x34 && valid[12] == 3 &&
          valid[14] == 1 && valid[18] == 0xa2 && valid[19] == 10 && valid[20] == 3,
          "Réglages et compteurs au trigger");
    std::array<std::uint8_t, 22> extra{};
    extra.fill(0xa5);
    const auto sentinel = extra;
    check(!a.export_state(extra) && !a.export_state(std::span{extra}.first(20)) &&
          !a.export_state({}) && extra == sentinel, "Export taille exacte");
    check(!a.import_state(extra) && !a.import_state(std::span{extra}.first(20)) &&
          !a.import_state({}) && snapshot(a) == valid, "Import taille exacte");
    for (const auto [i, v] : std::array<std::array<std::uint8_t, 2>, 18>{{
        {0, 2}, {1, 32}, {1, 27}, {2, 0x80}, {3, 4}, {5, 8}, {7, 33}, {8, 8},
        {8, 1}, {9, 4}, {10, 0}, {10, 9}, {12, 8}, {13, 2}, {14, 65},
        {16, 2}, {18, 0}, {20, 10}}}) {
        auto bad = valid;
        bad[i] = v;
        check(!a.import_state(bad) && snapshot(a) == valid, "Refus atomique Pulse");
    }
    auto zero = valid;
    zero[6] = zero[7] = 0;
    check(!a.import_state(zero) && snapshot(a) == valid, "Timer zéro interdit");
    auto no_sweep = ch2;
    no_sweep[2] = 1;
    check(!b.import_state(no_sweep) && snapshot(b) == ch2, "Sweep absent de CH2");
    auto restored = restore(a, true);
    a.write(Reg::sweep, 0x11, 0);
    restored.write(Reg::sweep, 0x11, 0);
    check(!a.active(), "Effacement negate après calcul soustractif");
    same(a, restored);
}

void timer_and_latches() {
    PulseChannel a(false);
    a.write(Reg::duty, 0x40, 0);
    a.write(Reg::envelope, 0xf1, 0);
    a.write(Reg::control, 0x80, 0);
    a.tick(1);
    a.write(Reg::envelope, 0, 0);
    a.write(Reg::envelope, 0xf1, 0);
    a.write(Reg::control, 0x80, 0);
    auto state = snapshot(a);
    check((state[6] | (static_cast<unsigned>(state[7]) << 8)) == 8203, "Timer maximal et phase basse");
    a.write(Reg::period_low, 0xff, 0);
    a.write(Reg::control, 7, 0);
    auto b = restore(a, false);
    check(a.output() == 0, "Premier échantillon forcé à zéro");
    a.tick(8203); b.tick(8203);
    same(a, b);
    check(snapshot(a)[8] == 1 && snapshot(a)[9] == 1, "Phase et duty latched");
    a.write(Reg::duty, 0xc0, 0);
    b.write(Reg::duty, 0xc0, 0);
    check(snapshot(a)[9] == 1, "Écriture duty sans relatch immédiat");
    a.tick(4); b.tick(4);
    same(a, b);
    check(snapshot(a)[9] == 3 && a.output() == 15, "Relatch au prochain top");
    a.write(Reg::duty, 0xff, 0); b.write(Reg::duty, 0xff, 0);
    a.write(Reg::control, 0x47, 1); b.write(Reg::control, 0x47, 1);
    check(!a.active(), "Extra top longueur");
    same(a, b);
}

void sweep_and_boot() {
    PulseChannel a(true);
    a.initialize_post_boot();
    auto b = restore(a, true);
    check(a.active() && a.output() == 0 && a.dac_enabled(), "Post-boot enveloppe épuisée");
    same(a, b);
    a.write(Reg::sweep, 0x11, 0);
    a.write(Reg::envelope, 0x91, 0);
    a.write(Reg::period_low, 0, 0);
    a.write(Reg::control, 0x83, 0);
    b = restore(a, true);
    a.clock_sweep(); b.clock_sweep();
    same(a, b);
    check(a.active() && snapshot(a)[5] == 4 && snapshot(a)[4] == 0x80, "Sweep fréquence mise à jour");
    a.clock_sweep(); b.clock_sweep();
    same(a, b);
    check(!a.active(), "Second calcul déborde");
}

void replay(bool sweep) {
    PulseChannel a(sweep);
    std::uint32_t seed = 0x12345678u;
    for (unsigned i = 0; i < 5000; ++i) {
        auto b = restore(a, sweep);
        seed = seed * 1664525u + 1013904223u;
        const auto value = static_cast<std::uint8_t>(seed >> 24);
        const unsigned step = (seed >> 16) & 7u;
        const unsigned action = (seed >> 8) % 9;
        if (action < 5) {
            const auto reg = static_cast<Reg>(action);
            a.write(reg, value, step); b.write(reg, value, step);
        } else if (action == 5) {
            a.clock_length(); b.clock_length();
        } else if (action == 6) {
            a.clock_sweep(); b.clock_sweep();
        } else if (action == 7) {
            a.clock_envelope(); b.clock_envelope();
        } else {
            a.tick((seed & 0x3ffu) + 1); b.tick((seed & 0x3ffu) + 1);
        }
        same(a, b);
    }
}
} // namespace

int main() {
    shared_counters();
    format_and_rejections();
    timer_and_latches();
    sweep_and_boot();
    replay(true);
    replay(false);
}
