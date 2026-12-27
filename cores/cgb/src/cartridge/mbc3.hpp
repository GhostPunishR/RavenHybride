#pragma once

#include <cstddef>
#include <cstdint>

namespace ravenhybride::cgb {

// MBC3 standard sans RTC : les sélections hors RAM ne sont pas mappées.
class Mbc3 {
public:
    void write(std::uint16_t address, std::uint8_t value) noexcept {
        if (address < 0x2000) ram_enabled_ = (value & 0x0fu) == 0x0au;
        else if (address < 0x4000) rom_bank_ = value & 0x7fu;
        else if (address < 0x6000) ram_selection_ = value & 0x0fu;
    }

    [[nodiscard]] std::size_t rom_bank(std::uint16_t address, std::size_t bank_count) const noexcept {
        if (address < 0x4000) return 0;
        return (rom_bank_ == 0 ? 1u : rom_bank_) & (bank_count - 1);
    }

    [[nodiscard]] unsigned ram_selection() const noexcept { return ram_selection_; }
    [[nodiscard]] bool ram_enabled() const noexcept { return ram_enabled_; }

private:
    unsigned rom_bank_{1}, ram_selection_{};
    bool ram_enabled_{};
};

} // namespace ravenhybride::cgb
