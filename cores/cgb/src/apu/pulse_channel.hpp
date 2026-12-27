#pragma once

#include <cstdint>

namespace ravenhybride::cgb {

// CH1 natif CGB : générateur numérique, sans mélange ni DAC analogique.
class PulseChannel {
public:
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value, unsigned next_step) noexcept;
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
    bool first_sample_{true};
};

} // namespace ravenhybride::cgb
