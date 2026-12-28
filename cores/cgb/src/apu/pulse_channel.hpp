#pragma once

#include "apu/channel_counters.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Générateur carré commun à CH1 et CH2 natifs CGB ; le sweep appartient à CH1.
class PulseChannel {
public:
    enum class Register : unsigned { sweep, duty, envelope, period_low, control };
    explicit PulseChannel(bool has_sweep) noexcept : has_sweep_(has_sweep) {}

    void initialize_post_boot() noexcept;
    [[nodiscard]] std::uint8_t read(Register reg) const noexcept;
    void write(Register reg, std::uint8_t value, unsigned next_step) noexcept;
    void tick(unsigned dots) noexcept;
    void clock_length() noexcept;
    void clock_sweep() noexcept;
    void clock_envelope() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] bool dac_enabled() const noexcept { return envelope_.dac_enabled(); }
    [[nodiscard]] std::uint8_t output() const noexcept;

    // Identité CH1/CH2 incluse dans le bloc, sans horloge DIV-APU externe.
    static constexpr std::size_t snapshot_size = 13 + LengthCounter::snapshot_size + VolumeEnvelope::snapshot_size;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    void trigger(unsigned next_step) noexcept;
    [[nodiscard]] unsigned sweep_frequency() noexcept;
    [[nodiscard]] unsigned period() const noexcept { return (2048u - frequency_) * 4u; }

    LengthCounter length_{};
    VolumeEnvelope envelope_{};
    std::uint8_t sweep_{}, duty_{};
    unsigned frequency_{};
    unsigned timer_{8192}, position_{}, sample_duty_{};
    unsigned sweep_timer_{}, shadow_{};
    bool active_{}, sweep_enabled_{}, negate_used_{};
    bool first_sample_{true}, has_sweep_;
};

} // namespace ravenhybride::cgb
