#pragma once

#include "apu/pulse_channel.hpp"

namespace ravenhybride::cgb {

class Apu {
public:
    [[nodiscard]] static constexpr bool handles(std::uint16_t address) noexcept {
        return (address >= 0xff10 && address <= 0xff14) ||
               (address >= 0xff24 && address <= 0xff26) || address == 0xff76;
    }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value, bool divider_high) noexcept;
    void tick(unsigned dots) noexcept { if (powered_) pulse_.tick(dots); }
    void clock_divider_falling_edge() noexcept;

private:
    PulseChannel pulse_{};
    std::uint8_t nr50_{}, nr51_{};
    unsigned next_step_{};
    bool powered_{}, skip_edge_{};
};

} // namespace ravenhybride::cgb
