#pragma once

#include "apu/stereo_mixer.hpp"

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

private:
    static constexpr std::int64_t charge_step = 17734; // arrondi de (1 - 0,998943) * 2^24
    FilteredStereoLevel charge_{};
};

} // namespace ravenhybride::cgb
