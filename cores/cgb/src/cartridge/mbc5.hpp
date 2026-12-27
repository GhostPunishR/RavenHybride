#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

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

    static constexpr std::size_t snapshot_size() noexcept { return 4; }
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size()) return false;
        bytes[0] = static_cast<std::uint8_t>(rom_bank_);
        bytes[1] = static_cast<std::uint8_t>(rom_bank_ >> 8);
        bytes[2] = static_cast<std::uint8_t>(ram_register_);
        bytes[3] = static_cast<std::uint8_t>(ram_enabled_);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size() || bytes[1] > 1 || bytes[2] > 15 || bytes[3] > 1)
            return false;
        rom_bank_ = bytes[0] | (static_cast<unsigned>(bytes[1]) << 8);
        ram_register_ = bytes[2]; ram_enabled_ = bytes[3] != 0;
        return true;
    }

private:
    unsigned rom_bank_{1}, ram_register_{};
    bool ram_enabled_{};
    bool has_rumble_{};
};

} // namespace ravenhybride::cgb
