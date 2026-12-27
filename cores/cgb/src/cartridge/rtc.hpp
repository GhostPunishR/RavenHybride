#pragma once

#include <array>
#include <cstdint>

namespace ravenhybride::cgb {

// Horloge de référence alimentée uniquement par les dots émulés.
class Rtc {
public:
    static constexpr unsigned dots_per_second = 4194304;

    void tick(unsigned dots) noexcept {
        if ((live_[4] & 0x40u) != 0) return;
        const auto total = static_cast<std::uint64_t>(phase_) + dots;
        phase_ = static_cast<unsigned>(total % dots_per_second);
        for (auto seconds = total / dots_per_second; seconds != 0; --seconds)
            increment_second();
    }

    void latch(std::uint8_t value) noexcept {
        if (latch_armed_ && value == 1) latched_ = live_;
        latch_armed_ = value == 0;
    }

    [[nodiscard]] std::uint8_t read(unsigned selection) const noexcept {
        if (selection < 8 || selection > 12) return 0xff;
        return latched_[selection - 8];
    }

    void write(unsigned selection, std::uint8_t value) noexcept {
        if (selection < 8 || selection > 12) return;
        constexpr std::array<std::uint8_t, 5> masks{0x3f, 0x3f, 0x1f, 0xff, 0xc1};
        const auto index = selection - 8;
        live_[index] = static_cast<std::uint8_t>(value & masks[index]);
        if (selection == 8) phase_ = 0;
    }

private:
    // Retenue calendaire uniquement depuis la dernière valeur valide.
    static bool advance(std::uint8_t& value, unsigned limit, unsigned mask) noexcept {
        if (value == limit - 1) {
            value = 0;
            return true;
        }
        value = static_cast<std::uint8_t>((value + 1u) & mask);
        return false;
    }

    void increment_second() noexcept {
        if (!advance(live_[0], 60, 0x3f)) return;
        if (!advance(live_[1], 60, 0x3f)) return;
        if (!advance(live_[2], 24, 0x1f)) return;
        if (++live_[3] != 0) return;
        if ((live_[4] & 1u) != 0) live_[4] = static_cast<std::uint8_t>((live_[4] & 0xfeu) | 0x80u);
        else live_[4] |= 1u;
    }

    std::array<std::uint8_t, 5> live_{}, latched_{};
    unsigned phase_{};
    bool latch_armed_{};
};

} // namespace ravenhybride::cgb
