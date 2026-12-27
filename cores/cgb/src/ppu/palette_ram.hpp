#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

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

    static constexpr std::size_t snapshot_size = 66;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = index_;
        std::copy(bytes_.begin(), bytes_.end(), bytes.begin() + 2);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || (bytes[1] & 0x40) != 0)
            return false;
        index_ = bytes[1];
        std::copy(bytes.begin() + 2, bytes.end(), bytes_.begin());
        return true;
    }

private:
    std::array<std::uint8_t, 64> bytes_{};
    std::uint8_t index_{};
};

} // namespace ravenhybride::cgb
