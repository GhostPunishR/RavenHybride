#pragma once

#include "apu/channel_counters.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// CH4 natif CGB : générateur déterministe de bruit à LFSR.
class NoiseChannel {
public:
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value, unsigned next_step) noexcept;
    void tick(unsigned dots) noexcept;
    void clock_length() noexcept { if (length_.clock()) active_ = false; }
    void clock_envelope() noexcept { if (active_) envelope_.clock(); }
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] bool dac_enabled() const noexcept { return envelope_.dac_enabled(); }
    [[nodiscard]] std::uint8_t output() const noexcept;

    // Le LFSR complet reste mémorisé même en mode court ou horloge arrêtée.
    static constexpr std::size_t snapshot_size = 9 + LengthCounter::snapshot_size + VolumeEnvelope::snapshot_size;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    [[nodiscard]] unsigned period() const noexcept;
    void trigger(unsigned next_step) noexcept;
    void shift_lfsr() noexcept;

    LengthCounter length_{};
    VolumeEnvelope envelope_{};
    std::uint8_t polynomial_{};
    std::uint16_t lfsr_{};
    unsigned timer_{8};
    bool active_{};
};

} // namespace ravenhybride::cgb
