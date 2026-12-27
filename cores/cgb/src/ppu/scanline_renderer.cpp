#include "ppu/scanline_renderer.hpp"

namespace ravenhybride::cgb {

std::uint8_t ScanlineRenderer::read(std::uint16_t address) const noexcept {
    switch (address) {
    case 0xff42: return scy_;
    case 0xff43: return scx_;
    case 0xff4a: return wy_;
    case 0xff4b: return wx_;
    default: return 0xff;
    }
}

void ScanlineRenderer::write(std::uint16_t address, std::uint8_t value) noexcept {
    switch (address) {
    case 0xff42: scy_ = value; break;
    case 0xff43: scx_ = value; break;
    case 0xff4a: wy_ = value; break;
    case 0xff4b: wx_ = value; break;
    }
}

void ScanlineRenderer::reset_window() noexcept {
    window_line_ = 0;
    window_y_match_ = false;
}

void ScanlineRenderer::control_changed(std::uint8_t previous, std::uint8_t next) noexcept {
    if ((previous & 0x20) != 0 && (next & 0x20) == 0) window_y_match_ = false;
    if (((previous ^ next) & 0x80) != 0) {
        reset_window();
        if ((next & 0x80) == 0) pixels_.fill(0x7fff);
        else start_line(0);
    }
}

void ScanlineRenderer::start_line(unsigned line) noexcept {
    if (line == wy_) window_y_match_ = true;
}

void ScanlineRenderer::finish_frame() noexcept {
    ++frames_;
    reset_window();
}

std::uint16_t ScanlineRenderer::pixel(unsigned x, unsigned y, unsigned map,
    bool unsigned_tiles, const Vram& vram, const PaletteRam& palettes) noexcept {
    const unsigned entry = map + ((y & 0xffu) / 8) * 32 + ((x & 0xffu) / 8);
    const unsigned tile = vram[0][entry];
    const unsigned attributes = vram[1][entry];
    const unsigned bank = (attributes >> 3) & 1u;
    const unsigned row = (y & 7u) ^ ((attributes & 0x40) != 0 ? 7u : 0u);
    const unsigned bit = (x & 7u) ^ ((attributes & 0x20) != 0 ? 0u : 7u);
    const unsigned base = !unsigned_tiles && tile < 128 ? 0x1000u : 0u;
    const unsigned offset = base + tile * 16 + row * 2;
    const unsigned low = vram[bank][offset];
    const unsigned high = vram[bank][offset + 1];
    const unsigned index = ((low >> bit) & 1u) | (((high >> bit) & 1u) << 1);
    return palettes.color(attributes & 7u, index);
}

void ScanlineRenderer::render_line(unsigned line, std::uint8_t control, const Vram& vram,
    const PaletteRam& palettes) noexcept {
    if (line >= height) return;
    const unsigned bg_map = (control & 8) != 0 ? 0x1c00u : 0x1800u;
    const unsigned window_map = (control & 0x40) != 0 ? 0x1c00u : 0x1800u;
    const bool unsigned_tiles = (control & 0x10) != 0;
    const bool window_visible = (control & 0x20) != 0 && window_y_match_ && wx_ <= 166;
    for (unsigned x = 0; x < width; ++x) {
        const bool window_pixel = window_visible && x + 7 >= wx_;
        pixels_[line * width + x] = window_pixel
            ? pixel(x + 7 - wx_, window_line_, window_map, unsigned_tiles, vram, palettes)
            : pixel(x + scx_, line + scy_, bg_map, unsigned_tiles, vram, palettes);
    }
    if (window_visible) ++window_line_;
}

} // namespace ravenhybride::cgb
