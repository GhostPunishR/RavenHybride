#pragma once

#include <array>
#include <cstdint>

namespace ravenhybride::cgb {

// Niveaux instantanés avant filtrage, en unités de DAC de référence.
// Chaque DAC va de -15 à +15 ; quatre DAC et un gain de huit donnent [-480, 480].
struct StereoLevel {
    std::int16_t left{}, right{};
    bool operator==(const StereoLevel&) const = default;
};

struct DacInput {
    std::uint8_t digital{}; // Sortie numérique de quatre bits du générateur.
    bool enabled{};
};

// Polarité négative : même un générateur inactif produit +15 si son DAC est actif.
// Un DAC coupé vaut zéro dans ce modèle sans transitoires analogiques.
[[nodiscard]] constexpr int dac_level(DacInput input) noexcept {
    return input.enabled ? 15 - 2 * static_cast<int>(input.digital) : 0;
}

[[nodiscard]] constexpr StereoLevel mix_stereo(const std::array<DacInput, 4>& channels,
                                               std::uint8_t nr50, std::uint8_t nr51) noexcept {
    int left = 0, right = 0;
    for (unsigned i = 0; i < channels.size(); ++i) {
        const int level = dac_level(channels[i]);
        if ((nr51 & (0x10u << i)) != 0) left += level;
        if ((nr51 & (1u << i)) != 0) right += level;
    }

    // Les gains vont de 1 à 8 ; VIN est mémorisé par NR50, sans source externe.
    const int left_gain = ((nr50 >> 4u) & 7) + 1;
    const int right_gain = (nr50 & 7) + 1;
    return {static_cast<std::int16_t>(left * left_gain),
            static_cast<std::int16_t>(right * right_gain)};
}

} // namespace ravenhybride::cgb
