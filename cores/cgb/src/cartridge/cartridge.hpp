#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

class Cartridge {
public:
    static constexpr std::size_t rom_size = 0x8000;
    enum class ImageKind { validated, synthetic };

    // Les programmes synthétiques sans en-tête doivent être explicitement identifiés.
    explicit Cartridge(std::span<const std::uint8_t> image, ImageKind kind = ImageKind::validated);

    [[nodiscard]] static constexpr bool handles(std::uint16_t address) noexcept {
        return address < 0x8000 || (address >= 0xa000 && address < 0xc000);
    }

    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    // ROM-only : aucune commande de banque ni RAM externe.
    void write(std::uint16_t, std::uint8_t) noexcept {}

private:
    std::array<std::uint8_t, rom_size> rom_{};
};

} // namespace ravenhybride::cgb
