#include "ppu/scanline_renderer.hpp"

#include <algorithm>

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
    object_count_ = 0;
    if (line == wy_) window_y_match_ = true;
}

void ScanlineRenderer::finish_frame() noexcept {
    ++frames_;
    reset_window();
}

namespace {
// Le décodage 2bpp et le miroir horizontal sont communs aux deux couches.
unsigned color_index(const ScanlineRenderer::Vram& vram, unsigned offset,
    unsigned attributes, unsigned x) noexcept {
    const unsigned bank = (attributes >> 3) & 1u;
    const unsigned bit = (x & 7u) ^ ((attributes & 0x20) != 0 ? 0u : 7u);
    const unsigned low = vram[bank][offset];
    const unsigned high = vram[bank][offset + 1];
    return ((low >> bit) & 1u) | (((high >> bit) & 1u) << 1);
}
} // namespace

ScanlineRenderer::LayerPixel ScanlineRenderer::background_pixel(unsigned x, unsigned y,
    unsigned map, bool unsigned_tiles, const Vram& vram) noexcept {
    const unsigned entry = map + ((y & 0xffu) / 8) * 32 + ((x & 0xffu) / 8);
    const unsigned tile = vram[0][entry];
    const unsigned attributes = vram[1][entry];
    const unsigned row = (y & 7u) ^ ((attributes & 0x40) != 0 ? 7u : 0u);
    const unsigned base = !unsigned_tiles && tile < 128 ? 0x1000u : 0u;
    const unsigned offset = base + tile * 16 + row * 2;
    return {color_index(vram, offset, attributes, x), attributes};
}

void ScanlineRenderer::scan_object(unsigned entry, unsigned line, std::uint8_t control, const Oam& oam) noexcept {
    if (entry >= 40 || object_count_ == objects_.size()) return;
    const unsigned i = entry * 4;
    const unsigned size = (control & 4) != 0 ? 16u : 8u;
    const unsigned screen_y = line + 16;
    const unsigned y = oam[i];
    if (screen_y < y || screen_y >= y + size) return;
    const unsigned attributes = oam[i + 3];
    const unsigned tile = size == 16 ? oam[i + 2] & 0xfeu : oam[i + 2];
    const unsigned row = (screen_y - y) ^ ((attributes & 0x40) != 0 ? size - 1 : 0u);
    objects_[object_count_++] = {oam[i + 1], tile * 16 + row * 2, attributes};
}

bool ScanlineRenderer::window_visible(std::uint8_t control) const noexcept {
    return (control & 0x20) != 0 && window_y_match_ && wx_ <= 166;
}

unsigned ScanlineRenderer::drawing_length(std::uint8_t control) const noexcept {
    const bool window = window_visible(control);
    const unsigned fine_scroll = scx_ & 7u;
    unsigned length = 172 + fine_scroll + (window ? 6u : 0u);
    if (window && wx_ == 0 && fine_scroll != 0) --length;
    // En CGB, masquer les OBJ (LCDC.1) ne supprime pas leurs fetchs.

    // Les fetchs suivent X, mais l'ordre OAM de composition reste inchangé.
    std::array<unsigned, 10> xs{};
    xs.fill(255); // Les entrées non sélectionnées sont hors écran.
    for (unsigned i = 0; i < object_count_; ++i) xs[i] = objects_[i].x;
    std::ranges::sort(xs);
    unsigned previous_tile = 0xffff;
    bool previous_window = false;
    for (const unsigned x : xs) {
        if (x == 0) { length += 11; continue; }
        if (x >= 168) continue;
        const bool in_window = window && x > wx_;
        // Ajouter 8 garde les coordonnées des tuiles BG négatives représentables.
        const unsigned coordinate = in_window ? x - wx_ + 7 : x + scx_;
        const unsigned tile = coordinate / 8;
        const unsigned within = coordinate & 7u;
        length += 6;
        if (tile != previous_tile || in_window != previous_window) {
            if (within < 5) length += 5 - within;
            previous_tile = tile;
            previous_window = in_window;
        }
    }
    return length;
}

ScanlineRenderer::LayerPixel ScanlineRenderer::object_pixel(unsigned x, const Vram& vram) const noexcept {
    const unsigned screen_x = x + 8;
    for (unsigned i = 0; i < object_count_; ++i) {
        const auto& object = objects_[i];
        if (screen_x < object.x || screen_x >= object.x + 8) continue;
        const unsigned index = color_index(vram, object.offset, object.attributes, screen_x - object.x);
        if (index != 0) return {index, object.attributes};
    }
    return {};
}

void ScanlineRenderer::render_line(unsigned line, std::uint8_t control, const Vram& vram,
    const PaletteRam& bg, const PaletteRam& obj) noexcept {
    if (line >= height) return;
    const unsigned bg_map = (control & 8) != 0 ? 0x1c00u : 0x1800u;
    const unsigned window_map = (control & 0x40) != 0 ? 0x1c00u : 0x1800u;
    const bool unsigned_tiles = (control & 0x10) != 0;
    const bool show_window = window_visible(control);
    const bool objects_enabled = (control & 2) != 0;
    for (unsigned x = 0; x < width; ++x) {
        const bool window_pixel = show_window && x + 7 >= wx_;
        const auto background = window_pixel
            ? background_pixel(x + 7 - wx_, window_line_, window_map, unsigned_tiles, vram)
            : background_pixel(x + scx_, line + scy_, bg_map, unsigned_tiles, vram);
        const auto object = objects_enabled ? object_pixel(x, vram) : LayerPixel{};
        // Le choix OBJ/OBJ précède le masquage par BG, même si l'OBJ choisi est caché.
        const bool bg_wins = (control & 1) != 0 && background.index != 0 &&
            ((background.attributes | object.attributes) & 0x80) != 0;
        pixels_[line * width + x] = object.index != 0 && !bg_wins
            ? obj.color(object.attributes & 7u, object.index)
            : bg.color(background.attributes & 7u, background.index);
    }
    if (show_window) ++window_line_;
}

} // namespace ravenhybride::cgb
