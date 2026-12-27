#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <span>

namespace ravenhybride::cgb {

class Mbc2 {
public:
    static constexpr std::size_t ram_size = 512;

    void write(std::uint16_t address, std::uint8_t value) noexcept {
        if (address < 0x4000) {
            if ((address & 0x0100u) != 0) bank_ = value & 0x0fu;
            else ram_enabled_ = (value & 0x0fu) == 0x0au;
        } else if (address >= 0xa000 && address < 0xc000 && ram_enabled_) {
            cells_[address & 0x01ffu] = static_cast<std::uint8_t>(value & 0x0fu);
        }
    }

    [[nodiscard]] std::size_t rom_bank(std::uint16_t address, std::size_t bank_count) const noexcept {
        if (address < 0x4000) return 0;
        // La substitution de zéro précède le masquage des lignes de ROM.
        return (bank_ == 0 ? 1u : bank_) & (bank_count - 1);
    }

    [[nodiscard]] std::uint8_t read_ram(std::uint16_t address) const noexcept {
        if (!ram_enabled_ || address < 0xa000 || address >= 0xc000) return 0xff;
        // Le nibble haut est indéfini sur matériel ; le modèle le fixe à F.
        return static_cast<std::uint8_t>(0xf0u | cells_[address & 0x01ffu]);
    }

    [[nodiscard]] std::span<const std::uint8_t, ram_size> ram_cells() const noexcept { return cells_; }

    void restore_ram(std::span<const std::uint8_t, ram_size> data) noexcept {
        for (std::size_t i = 0; i < cells_.size(); ++i)
            cells_[i] = static_cast<std::uint8_t>(data[i] & 0x0fu);
    }

    static constexpr std::size_t snapshot_size() noexcept { return 2 + ram_size; }
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size()) return false;
        bytes[0] = static_cast<std::uint8_t>(bank_);
        bytes[1] = static_cast<std::uint8_t>(ram_enabled_);
        std::copy(cells_.begin(), cells_.end(), bytes.begin() + 2);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size() || bytes[0] > 15 || bytes[1] > 1)
            return false;
        const auto cells = bytes.subspan<2, ram_size>();
        if (std::any_of(cells.begin(), cells.end(), [](auto cell) { return cell > 15; }))
            return false;
        bank_ = bytes[0]; ram_enabled_ = bytes[1] != 0;
        restore_ram(cells);
        return true;
    }

private:
    // Une cellule de quatre bits par octet ; seules les neuf lignes basses sont câblées.
    std::array<std::uint8_t, ram_size> cells_{};
    unsigned bank_{1};
    bool ram_enabled_{};
};

} // namespace ravenhybride::cgb
