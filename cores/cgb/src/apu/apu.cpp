#include "apu/apu.hpp"

#include <algorithm>
#include <array>

namespace corvuscore::cgb {

namespace {
constexpr auto pulse_register(std::uint16_t address, std::uint16_t base) noexcept {
    return static_cast<PulseChannel::Register>(address - base);
}
constexpr std::size_t pulse1_offset = 5;
constexpr std::size_t pulse2_offset = pulse1_offset + PulseChannel::snapshot_size;
constexpr std::size_t wave_offset = pulse2_offset + PulseChannel::snapshot_size;
constexpr std::size_t noise_offset = wave_offset + WaveChannel::snapshot_size;

template <typename Channel>
bool matches_state(const Channel& channel, std::span<const std::uint8_t> bytes) noexcept {
    std::array<std::uint8_t, Channel::snapshot_size> canonical{};
    return channel.export_state(canonical) && std::ranges::equal(canonical, bytes);
}
} // namespace

void Apu::initialize_post_boot() noexcept {
    // CH1 reste actif dans NR52, mais son enveloppe est déjà épuisée.
    powered_ = true;
    nr50_ = 0x77;
    nr51_ = 0xf3;
    pulse1_.initialize_post_boot();
    filter_.prime(audio_level());
}

std::uint8_t Apu::read(std::uint16_t address) const noexcept {
    if (address >= 0xff10 && address <= 0xff14) return pulse1_.read(pulse_register(address, 0xff10));
    if (address >= 0xff16 && address <= 0xff19) return pulse2_.read(pulse_register(address, 0xff15));
    if ((address >= 0xff1a && address <= 0xff1e) || WaveChannel::ram_address(address)) return wave_.read(address);
    if (address >= 0xff20 && address <= 0xff23) return noise_.read(address);
    switch (address) {
    case 0xff24: return nr50_;
    case 0xff25: return nr51_;
    case 0xff26: return static_cast<std::uint8_t>(0x70u | (powered_ ? 0x80u : 0u) |
                                                (pulse1_.active() ? 1u : 0u) |
                                                (pulse2_.active() ? 2u : 0u) |
                                                (wave_.active() ? 4u : 0u) |
                                                (noise_.active() ? 8u : 0u));
    case 0xff76: return static_cast<std::uint8_t>(pulse1_.output() | (pulse2_.output() << 4u));
    case 0xff77: return static_cast<std::uint8_t>(wave_.output() | (noise_.output() << 4u));
    default: return 0xff; // FF15, FF1F et FF27-FF2F sont inutilisés.
    }
}

void Apu::write(std::uint16_t address, std::uint8_t value, bool divider_high) noexcept {
    if (address == 0xff26) {
        const bool on = (value & 0x80u) != 0;
        if (powered_ && !on) power_down();
        else if (!powered_ && on) {
            powered_ = true;
            skip_edge_ = divider_high;
        }
        return;
    }
    if (WaveChannel::ram_address(address)) {
        wave_.write(address, value, next_step_);
        return;
    }
    if (!powered_) return;
    if (address >= 0xff10 && address <= 0xff14) {
        pulse1_.write(pulse_register(address, 0xff10), value, next_step_);
        return;
    }
    if (address >= 0xff16 && address <= 0xff19) {
        pulse2_.write(pulse_register(address, 0xff15), value, next_step_);
        return;
    }
    if (address >= 0xff1a && address <= 0xff1e) {
        wave_.write(address, value, next_step_);
        return;
    }
    if (address >= 0xff20 && address <= 0xff23) {
        noise_.write(address, value, next_step_);
        return;
    }
    switch (address) {
    case 0xff24: nr50_ = value; break;
    case 0xff25: nr51_ = value; break;
    default: break; // FF15, FF1F et FF27-FF2F inutilisés, PCM12 et PCM34 en lecture seule.
    }
}

StereoLevel Apu::audio_level() const noexcept {
    if (!powered_) return {};
    return mix_stereo({{
        {pulse1_.output(), pulse1_.dac_enabled()},
        {pulse2_.output(), pulse2_.dac_enabled()},
        {wave_.output(), wave_.dac_enabled()},
        {noise_.output(), noise_.dac_enabled()},
    }}, nr50_, nr51_);
}

bool Apu::any_dac_enabled() const noexcept {
    return powered_ && (pulse1_.dac_enabled() || pulse2_.dac_enabled() ||
                        wave_.dac_enabled() || noise_.dac_enabled());
}

FilteredStereoLevel Apu::filtered_audio_level() const noexcept {
    return filter_.level(audio_level(), any_dac_enabled());
}

void Apu::power_down() noexcept {
    pulse1_ = PulseChannel{true};
    pulse2_ = PulseChannel{false};
    wave_.reset();
    noise_ = NoiseChannel{};
    nr50_ = nr51_ = 0;
    next_step_ = 0;
    powered_ = skip_edge_ = false;
}

void Apu::tick(unsigned dots) noexcept {
    if (!powered_) {
        sampler_.advance({}, dots);
        return;
    }
    // Déconnexion de tous les DAC : conserver la charge des condensateurs.
    if (!any_dac_enabled() || (nr51_ == 0 && filter_.zero_charge())) {
        sampler_.advance({}, dots);
        tick_generators(dots);
        return;
    }
    for (unsigned dot = 0; dot < dots; ++dot) {
        sampler_.advance(filter_.tick(audio_level()), 1);
        tick_generators(1);
    }
}

void Apu::tick_generators(unsigned dots) noexcept {
    pulse1_.tick(dots);
    pulse2_.tick(dots);
    wave_.tick(dots);
    noise_.tick(dots);
}

void Apu::clock_divider_falling_edge() noexcept {
    if (!powered_) return;
    if (skip_edge_) {
        skip_edge_ = false;
        return;
    }
    if ((next_step_ & 1u) == 0) {
        pulse1_.clock_length();
        pulse2_.clock_length();
        wave_.clock_length();
        noise_.clock_length();
    }
    if (next_step_ == 2 || next_step_ == 6) pulse1_.clock_sweep();
    if (next_step_ == 7) {
        pulse1_.clock_envelope();
        pulse2_.clock_envelope();
        noise_.clock_envelope();
    }
    next_step_ = (next_step_ + 1u) & 7u;
}

bool Apu::export_digital_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != digital_snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = nr50_;
    bytes[2] = nr51_;
    bytes[3] = static_cast<std::uint8_t>(next_step_);
    bytes[4] = static_cast<std::uint8_t>((powered_ ? 1u : 0u) | (skip_edge_ ? 2u : 0u));
    return pulse1_.export_state(bytes.subspan(pulse1_offset, PulseChannel::snapshot_size)) &&
           pulse2_.export_state(bytes.subspan(pulse2_offset, PulseChannel::snapshot_size)) &&
           wave_.export_state(bytes.subspan(wave_offset, WaveChannel::snapshot_size)) &&
           noise_.export_state(bytes.subspan(noise_offset, NoiseChannel::snapshot_size));
}

bool Apu::import_digital_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != digital_snapshot_size || bytes[0] != 1 || bytes[3] > 7 || bytes[4] > 3)
        return false;
    const bool powered = (bytes[4] & 1u) != 0, skip = (bytes[4] & 2u) != 0;
    if ((skip && (!powered || bytes[3] != 0)) ||
        (!powered && (bytes[1] != 0 || bytes[2] != 0 || bytes[3] != 0))) return false;

    const auto p1_bytes = bytes.subspan(pulse1_offset, PulseChannel::snapshot_size);
    const auto p2_bytes = bytes.subspan(pulse2_offset, PulseChannel::snapshot_size);
    const auto wave_bytes = bytes.subspan(wave_offset, WaveChannel::snapshot_size);
    const auto noise_bytes = bytes.subspan(noise_offset, NoiseChannel::snapshot_size);
    PulseChannel p1(true), p2(false);
    WaveChannel wave;
    NoiseChannel noise;
    if (!p1.import_state(p1_bytes) || !p2.import_state(p2_bytes) ||
        !wave.import_state(wave_bytes) || !noise.import_state(noise_bytes)) return false;
    if (!powered) {
        // NR52 éteint réinitialise tous les générateurs, sauf la RAM d'onde.
        auto reset_wave = wave;
        reset_wave.reset();
        if (!matches_state(PulseChannel{true}, p1_bytes) || !matches_state(PulseChannel{false}, p2_bytes) ||
            !matches_state(reset_wave, wave_bytes) || !matches_state(NoiseChannel{}, noise_bytes)) return false;
    }
    pulse1_ = p1;
    pulse2_ = p2;
    wave_ = wave;
    noise_ = noise;
    nr50_ = bytes[1];
    nr51_ = bytes[2];
    next_step_ = bytes[3];
    powered_ = powered;
    skip_edge_ = skip;
    return true;
}

bool Apu::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    return export_digital_state(bytes.subspan(1, digital_snapshot_size)) &&
           export_filter_state(bytes.subspan(1 + digital_snapshot_size, filter_snapshot_size)) &&
           export_sampler_state(bytes.last(sampler_snapshot_size));
}

bool Apu::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1) return false;
    Apu restored;
    if (!restored.import_digital_state(bytes.subspan(1, digital_snapshot_size)) ||
        !restored.import_filter_state(bytes.subspan(1 + digital_snapshot_size, filter_snapshot_size)) ||
        !restored.import_sampler_state(bytes.last(sampler_snapshot_size))) return false;
    *this = restored;
    return true;
}

} // namespace corvuscore::cgb
