#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Horloge de référence alimentée uniquement par les dots émulés.
class Rtc {
public:
    static constexpr unsigned dots_per_second = 4194304;
    static constexpr std::size_t battery_size = 10;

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
        const auto index = selection - 8;
        live_[index] = static_cast<std::uint8_t>(value & masks[index]);
        if (selection == 8) phase_ = 0;
    }

    // Version 1 : cinq registres vivants et phase en dots sur quatre octets LE.
    [[nodiscard]] bool export_battery(std::span<std::uint8_t> output) const noexcept {
        if (output.size() != battery_size) return false;
        output[0] = 1;
        for (std::size_t i = 0; i < live_.size(); ++i) output[1 + i] = live_[i];
        for (unsigned i = 0; i < 4; ++i)
            output[6 + i] = static_cast<std::uint8_t>(static_cast<std::uint32_t>(phase_) >> (8u * i));
        return true;
    }

    [[nodiscard]] bool import_battery(std::span<const std::uint8_t> input) noexcept {
        if (input.size() != battery_size || input[0] != 1) return false;
        for (std::size_t i = 0; i < live_.size(); ++i)
            if ((input[1 + i] & masks[i]) != input[1 + i]) return false;
        std::uint32_t phase{};
        for (unsigned i = 0; i < 4; ++i)
            phase |= static_cast<std::uint32_t>(input[6 + i]) << (8u * i);
        if (phase >= dots_per_second) return false;
        for (std::size_t i = 0; i < live_.size(); ++i) live_[i] = input[1 + i];
        phase_ = static_cast<unsigned>(phase);
        // Le latch et son armement ne sont modifiés que par la commande du jeu.
        return true;
    }

    // Le bloc batterie est préservé à l'identique, suivi du latch et de son armement.
    static constexpr std::size_t snapshot_size = battery_size + 6;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size || !export_battery(bytes.first(battery_size))) return false;
        for (std::size_t i = 0; i < latched_.size(); ++i) bytes[battery_size + i] = latched_[i];
        bytes.back() = static_cast<std::uint8_t>(latch_armed_);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes.back() > 1) return false;
        for (std::size_t i = 0; i < latched_.size(); ++i) {
            const auto value = bytes[battery_size + i];
            if ((value & masks[i]) != value) return false;
        }
        // Aucun refus possible après restauration des compteurs vivants.
        if (!import_battery(bytes.first(battery_size))) return false;
        for (std::size_t i = 0; i < latched_.size(); ++i) latched_[i] = bytes[battery_size + i];
        latch_armed_ = bytes.back() != 0;
        return true;
    }

private:
    static constexpr std::array<std::uint8_t, 5> masks{0x3f, 0x3f, 0x1f, 0xff, 0xc1};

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
