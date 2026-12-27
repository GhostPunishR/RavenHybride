#pragma once

#include "ppu/palette_ram.hpp"

#include <array>
#include <cstdint>

namespace ravenhybride::cgb {

// Rendu logiciel CGB par ligne, sans timing de FIFO pour cette tranche.
class ScanlineRenderer {
public:
    static constexpr unsigned width = 160;
    static constexpr unsigned height = 144;
    using Framebuffer = std::array<std::uint16_t, width * height>;
    using Vram = std::array<std::array<std::uint8_t, 0x2000>, 2>;
    using Oam = std::array<std::uint8_t, 160>;

    ScanlineRenderer() noexcept { pixels_.fill(0x7fff); }

    [[nodiscard]] const Framebuffer& framebuffer() const noexcept { return pixels_; }
    [[nodiscard]] std::uint64_t frames() const noexcept { return frames_; }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value) noexcept;

    void control_changed(std::uint8_t previous, std::uint8_t next) noexcept;
    void start_line(unsigned line) noexcept;
    void scan_object(unsigned entry, unsigned line, std::uint8_t control, const Oam& oam) noexcept;
    [[nodiscard]] unsigned drawing_length(std::uint8_t control) const noexcept;
    void render_line(unsigned line, std::uint8_t control, const Vram& vram,
                     const PaletteRam& bg, const PaletteRam& obj) noexcept;
    void finish_frame() noexcept;

private:
    struct LayerPixel {
        unsigned index{};
        unsigned attributes{};
    };
    struct ObjectRow {
        unsigned x{};
        unsigned offset{};
        unsigned attributes{};
    };
    [[nodiscard]] static LayerPixel background_pixel(unsigned x, unsigned y, unsigned map,
        bool unsigned_tiles, const Vram& vram) noexcept;
    [[nodiscard]] LayerPixel object_pixel(unsigned x, const Vram& vram) const noexcept;
    [[nodiscard]] bool window_visible(std::uint8_t control) const noexcept;
    void reset_window() noexcept;

    Framebuffer pixels_{};
    std::array<ObjectRow, 10> objects_{};
    unsigned object_count_{};
    std::uint64_t frames_{};
    unsigned window_line_{};
    std::uint8_t scy_{}, scx_{}, wy_{}, wx_{};
    bool window_y_match_{};
};

} // namespace ravenhybride::cgb
