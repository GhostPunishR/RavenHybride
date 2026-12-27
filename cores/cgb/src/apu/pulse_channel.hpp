#pragma once

#include <cstdint>

namespace ravenhybride::cgb {

// Générateur carré commun à CH1 et CH2 natifs CGB ; le sweep appartient à CH1.
class PulseChannel {
public:
    enum class Register : unsigned { sweep, duty, envelope, period_low, control };
    explicit PulseChannel(bool has_sweep) noexcept : has_sweep_(has_sweep) {}

    [[nodiscard]] std::uint8_t read(Register reg) const noexcept;
    void write(Register reg, std::uint8_t value, unsigned next_step) noexcept;
    void tick(unsigned dots) noexcept;
    void clock_length() noexcept;
    void clock_sweep() noexcept;
    void clock_envelope() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] std::uint8_t output() const noexcept;

private:
    void trigger(unsigned next_step) noexcept;
    [[nodiscard]] unsigned sweep_frequency() noexcept;
    [[nodiscard]] unsigned period() const noexcept { return (2048u - frequency_) * 4u; }
    [[nodiscard]] bool dac_enabled() const noexcept { return (envelope_ & 0xf8u) != 0; }

    std::uint8_t sweep_{}, duty_{}, envelope_{};
    unsigned frequency_{}, length_{}, volume_{};
    unsigned timer_{8192}, position_{}, sample_duty_{};
    unsigned envelope_timer_{}, sweep_timer_{}, shadow_{};
    bool active_{}, length_enabled_{}, sweep_enabled_{}, negate_used_{};
    bool first_sample_{true}, has_sweep_;
};

} // namespace ravenhybride::cgb
