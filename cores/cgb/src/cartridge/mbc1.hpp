#pragma once

#include <cstddef>
#include <cstdint>

namespace ravenhybride::cgb {

// Registres du MBC1 standard. Les lignes d'adresse non câblées sont ignorées.
class Mbc1 {
public:
    void write(std::uint16_t address, std::uint8_t value) noexcept {
        if (address < 0x2000) ram_enabled_ = (value & 0x0fu) == 0x0au;
        else if (address < 0x4000) low_ = value & 0x1fu;
        else if (address < 0x6000) high_ = value & 3u;
        else if (address < 0x8000) advanced_ = (value & 1u) != 0;
    }

    [[nodiscard]] std::size_t rom_bank(std::uint16_t address, std::size_t bank_count) const noexcept {
        const auto upper = high_ << 5u;
        // La substitution 0 -> 1 précède le masquage des lignes de la ROM.
        const auto bank = address < 0x4000 ? (advanced_ ? upper : 0u)
                                         : (upper | (low_ == 0 ? 1u : low_));
        return bank & (bank_count - 1);
    }

    [[nodiscard]] std::size_t ram_bank(std::size_t bank_count) const noexcept {
        return (advanced_ ? high_ : 0u) & (bank_count - 1);
    }

    [[nodiscard]] bool ram_enabled() const noexcept { return ram_enabled_; }

private:
    unsigned low_{}, high_{};
    bool advanced_{}, ram_enabled_{};
};

} // namespace ravenhybride::cgb
