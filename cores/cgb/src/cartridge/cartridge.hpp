#pragma once

#include "cartridge/mbc1.hpp"
#include "cartridge/mbc2.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace ravenhybride::cgb {

class Cartridge {
public:
    static constexpr std::size_t rom_size = 0x8000; // ROM-only et taille minimale.
    static constexpr std::size_t max_rom_size = 0x200000; // MBC1 standard.
    enum class ImageKind { validated, synthetic };

    // Les programmes synthétiques sans en-tête doivent être explicitement identifiés.
    explicit Cartridge(std::span<const std::uint8_t> image, ImageKind kind = ImageKind::validated);

    [[nodiscard]] static constexpr bool handles(std::uint16_t address) noexcept {
        return address < 0x8000 || (address >= 0xa000 && address < 0xc000);
    }

    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value) noexcept;

private:
    [[nodiscard]] bool ram_accessible(std::uint16_t address, const Mbc1& mbc) const noexcept;
    [[nodiscard]] std::size_t ram_offset(std::uint16_t address, const Mbc1& mbc) const noexcept;

    std::vector<std::uint8_t> rom_;
    std::vector<std::uint8_t> ram_;
    std::variant<std::monostate, Mbc1, Mbc2> controller_;
};

} // namespace ravenhybride::cgb
