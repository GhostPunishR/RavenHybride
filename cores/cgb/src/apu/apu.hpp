#pragma once

#include "apu/high_pass_filter.hpp"
#include "apu/noise_channel.hpp"
#include "apu/pulse_channel.hpp"
#include "apu/stereo_mixer.hpp"
#include "apu/stereo_sampler.hpp"
#include "apu/wave_channel.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

class Apu {
public:
    void initialize_post_boot() noexcept;

    [[nodiscard]] static constexpr bool handles(std::uint16_t address) noexcept {
        return (address >= 0xff10 && address <= 0xff26) ||
               WaveChannel::ram_address(address) || address == 0xff76 || address == 0xff77;
    }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value, bool divider_high) noexcept;
    // Niveau stéréo brut, sans faire avancer le temps.
    [[nodiscard]] StereoLevel audio_level() const noexcept;
    [[nodiscard]] FilteredStereoLevel filtered_audio_level() const noexcept;
    static constexpr auto audio_sample_rate = StereoSampler::sample_rate;
    [[nodiscard]] std::size_t read_audio_samples(std::span<FilteredStereoLevel> output) noexcept {
        return sampler_.read(output);
    }
    [[nodiscard]] std::uint64_t dropped_audio_samples() const noexcept { return sampler_.dropped(); }
    void tick(unsigned dots) noexcept;
    void clock_divider_falling_edge() noexcept;

    // Commandes, séquenceur et générateurs, hors filtre et échantillonneur.
    static constexpr std::size_t digital_snapshot_size =
        5 + 2 * PulseChannel::snapshot_size + WaveChannel::snapshot_size + NoiseChannel::snapshot_size;
    [[nodiscard]] bool export_digital_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_digital_state(std::span<const std::uint8_t> bytes) noexcept;

    static constexpr std::size_t filter_snapshot_size = HighPassFilter::snapshot_size;
    [[nodiscard]] bool export_filter_state(std::span<std::uint8_t> bytes) const noexcept {
        return filter_.export_state(bytes);
    }
    [[nodiscard]] bool import_filter_state(std::span<const std::uint8_t> bytes) noexcept {
        return filter_.import_state(bytes);
    }

    static constexpr std::size_t sampler_snapshot_size = StereoSampler::snapshot_size;
    [[nodiscard]] bool export_sampler_state(std::span<std::uint8_t> bytes) const noexcept {
        return sampler_.export_state(bytes);
    }
    [[nodiscard]] bool import_sampler_state(std::span<const std::uint8_t> bytes) noexcept {
        return sampler_.import_state(bytes);
    }

    [[nodiscard]] bool matches_clock(std::uint64_t dots, bool divider_high) const noexcept {
        return (!skip_edge_ || divider_high) && sampler_.matches_dots(dots);
    }

    // Composition atomique des trois blocs audio, hors horloges du bus.
    static constexpr std::size_t snapshot_size = 1 + digital_snapshot_size + filter_snapshot_size + sampler_snapshot_size;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    void power_down() noexcept;
    [[nodiscard]] bool any_dac_enabled() const noexcept;
    void tick_generators(unsigned dots) noexcept;

    PulseChannel pulse1_{true}, pulse2_{false};
    WaveChannel wave_{};
    NoiseChannel noise_{};
    HighPassFilter filter_{};
    StereoSampler sampler_{};
    std::uint8_t nr50_{}, nr51_{};
    unsigned next_step_{};
    bool powered_{}, skip_edge_{};
};

} // namespace ravenhybride::cgb
