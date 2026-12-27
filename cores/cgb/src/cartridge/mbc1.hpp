#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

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

    static constexpr std::size_t snapshot_size() noexcept { return 4; }
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size()) return false;
        bytes[0] = static_cast<std::uint8_t>(low_);
        bytes[1] = static_cast<std::uint8_t>(high_);
        bytes[2] = static_cast<std::uint8_t>(advanced_);
        bytes[3] = static_cast<std::uint8_t>(ram_enabled_);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size() || bytes[0] > 31 || bytes[1] > 3 ||
            bytes[2] > 1 || bytes[3] > 1) return false;
        low_ = bytes[0]; high_ = bytes[1];
        advanced_ = bytes[2] != 0; ram_enabled_ = bytes[3] != 0;
        return true;
    }

private:
    unsigned low_{}, high_{};
    bool advanced_{}, ram_enabled_{};
};

} // namespace ravenhybride::cgb
