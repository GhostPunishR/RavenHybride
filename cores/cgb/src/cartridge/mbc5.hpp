#pragma once

#include <cstddef>
#include <cstdint>

namespace ravenhybride::cgb {

class Mbc5 {
public:
    explicit Mbc5(bool has_rumble = false) noexcept : has_rumble_(has_rumble) {}

    void write(std::uint16_t address, std::uint8_t value) noexcept {
        if (address < 0x2000) ram_enabled_ = (value & 0x0fu) == 0x0au;
        else if (address < 0x3000) rom_bank_ = (rom_bank_ & 0x100u) | value;
        else if (address < 0x4000) rom_bank_ = (rom_bank_ & 0xffu) | ((value & 1u) << 8);
        else if (address < 0x6000) ram_register_ = value & 0x0fu;
    }

    [[nodiscard]] std::size_t rom_bank(std::uint16_t address, std::size_t bank_count) const noexcept {
        // La banque zéro est sélectionnable dans la fenêtre haute du MBC5.
        return address < 0x4000 ? 0 : rom_bank_ & (bank_count - 1);
    }

    [[nodiscard]] unsigned ram_selection() const noexcept {
        return ram_register_ & (has_rumble_ ? 7u : 15u);
    }
    [[nodiscard]] bool rumble_active() const noexcept {
        return has_rumble_ && (ram_register_ & 8u) != 0;
    }
    [[nodiscard]] bool ram_enabled() const noexcept { return ram_enabled_; }

private:
    unsigned rom_bank_{1}, ram_register_{};
    bool ram_enabled_{};
    bool has_rumble_{};
};

} // namespace ravenhybride::cgb
