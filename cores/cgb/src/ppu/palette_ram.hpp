#pragma once

#include <array>
#include <cstdint>

namespace ravenhybride::cgb {

// Une banque de 8 palettes, 4 couleurs RGB555 little-endian par palette.
class PaletteRam {
public:
    [[nodiscard]] std::uint8_t read_index() const noexcept {
        return static_cast<std::uint8_t>(index_ | 0x40);
    }
    void write_index(std::uint8_t value) noexcept { index_ = value & 0xbf; }
    [[nodiscard]] std::uint8_t read_data() const noexcept { return bytes_[index_ & 0x3f]; }
    [[nodiscard]] std::uint16_t color(unsigned palette, unsigned index) const noexcept {
        const unsigned offset = (palette & 7u) * 8 + (index & 3u) * 2;
        const unsigned low = bytes_[offset];
        const unsigned high = bytes_[offset + 1];
        return static_cast<std::uint16_t>(low | ((high & 0x7fu) << 8));
    }
    void write_data(std::uint8_t value, bool accessible) noexcept {
        if (accessible) bytes_[index_ & 0x3f] = value;
        if ((index_ & 0x80) != 0)
            index_ = static_cast<std::uint8_t>(0x80u | ((index_ + 1u) & 0x3fu));
    }

private:
    std::array<std::uint8_t, 64> bytes_{};
    std::uint8_t index_{};
};

} // namespace ravenhybride::cgb
