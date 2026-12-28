#pragma once

#include "apu/channel_counters.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// CH3 natif CGB : 32 échantillons de quatre bits, sans enveloppe.
class WaveChannel {
public:
    [[nodiscard]] static constexpr bool ram_address(std::uint16_t address) noexcept {
        return address >= 0xff30 && address <= 0xff3f;
    }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value, unsigned next_step) noexcept;
    void tick(unsigned dots) noexcept;
    void clock_length() noexcept;
    void reset() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] bool dac_enabled() const noexcept { return dac_enabled_; }
    [[nodiscard]] std::uint8_t output() const noexcept;

    // RAM physique et tampon courant distincts, même pendant un accès aliasé.
    static constexpr std::size_t snapshot_size = 9 + LengthCounter::snapshot_size + 16;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    [[nodiscard]] std::size_t ram_index(std::uint16_t address) const noexcept;
    [[nodiscard]] unsigned period() const noexcept { return (2048u - frequency_) * 2u; }
    void trigger(unsigned next_step) noexcept;

    std::array<std::uint8_t, 16> ram_{};
    LengthCounter length_{};
    unsigned frequency_{}, volume_code_{};
    unsigned timer_{4096}, position_{};
    std::uint8_t sample_{};
    bool active_{}, dac_enabled_{};
};

} // namespace ravenhybride::cgb
