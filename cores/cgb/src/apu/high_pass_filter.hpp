#pragma once

#include "apu/stereo_mixer.hpp"

#include <cstddef>
#include <span>

namespace ravenhybride::cgb {

// Niveaux filtrés en unités DAC avec 24 bits fractionnaires.
struct FilteredStereoLevel {
    static constexpr std::int64_t scale = 1 << 24;
    std::int64_t left{}, right{};
    bool operator==(const FilteredStereoLevel&) const = default;
};

class HighPassFilter {
public:
    // Charge initiale à l'équilibre pour un DAC déjà actif.
    void prime(StereoLevel input) noexcept {
        charge_ = {input.left * FilteredStereoLevel::scale, input.right * FilteredStereoLevel::scale};
    }

    [[nodiscard]] FilteredStereoLevel level(StereoLevel input, bool connected) const noexcept {
        if (!connected) return {};
        return {input.left * FilteredStereoLevel::scale - charge_.left,
                input.right * FilteredStereoLevel::scale - charge_.right};
    }

    // Un dot CGB : facteur de décroissance 0,998943 (Pan Docs), quantifié en Q24.
    FilteredStereoLevel tick(StereoLevel input) noexcept {
        const auto output = level(input, true);
        charge_.left += output.left * charge_step / FilteredStereoLevel::scale;
        charge_.right += output.right * charge_step / FilteredStereoLevel::scale;
        return output;
    }

    [[nodiscard]] bool zero_charge() const noexcept { return charge_ == FilteredStereoLevel{}; }

    static constexpr std::size_t snapshot_size = 17;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        encode(bytes.subspan(1, 8), charge_.left);
        encode(bytes.subspan(9, 8), charge_.right);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1) return false;
        const FilteredStereoLevel charge{decode(bytes.subspan(1, 8)), decode(bytes.subspan(9, 8))};
        // Le mixeur est borné à +/-480 ; la charge converge sans dépasser cette plage.
        constexpr auto limit = 480 * FilteredStereoLevel::scale;
        if (charge.left < -limit || charge.left > limit ||
            charge.right < -limit || charge.right > limit) return false;
        charge_ = charge;
        return true;
    }

private:
    static void encode(std::span<std::uint8_t> bytes, std::int64_t value) noexcept {
        const auto bits = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < bytes.size(); ++i)
            bytes[i] = static_cast<std::uint8_t>(bits >> (8 * i));
    }

    [[nodiscard]] static std::int64_t decode(std::span<const std::uint8_t> bytes) noexcept {
        std::uint64_t bits = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            bits |= static_cast<std::uint64_t>(bytes[i]) << (8 * i);
        return static_cast<std::int64_t>(bits);
    }

    static constexpr std::int64_t charge_step = 17734; // arrondi de (1 - 0,998943) * 2^24
    FilteredStereoLevel charge_{};
};

} // namespace ravenhybride::cgb
