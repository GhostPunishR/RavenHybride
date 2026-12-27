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
// Décodage OBJ direct, en attendant le fetcher et la FIFO des objets.
unsigned color_index(const ScanlineRenderer::Vram& vram, unsigned offset,
    unsigned attributes, unsigned x) noexcept {
    const unsigned bank = (attributes >> 3) & 1u;
    const unsigned bit = (x & 7u) ^ ((attributes & 0x20) != 0 ? 0u : 7u);
    const unsigned low = vram[bank][offset];
    const unsigned high = vram[bank][offset + 1];
    return ((low >> bit) & 1u) | (((high >> bit) & 1u) << 1);
}
} // namespace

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

void ScanlineRenderer::schedule_object_stalls(bool window) noexcept {
    object_stalls_.fill(0);
    // Les fetchs suivent X, mais l'ordre OAM de composition reste inchangé.
    std::array<unsigned, 10> xs{};
    xs.fill(255);
    for (unsigned i = 0; i < object_count_; ++i) xs[i] = objects_[i].x;
    std::ranges::sort(xs);
    unsigned previous_tile = 0xffff;
    bool previous_window = false;
    for (const unsigned x : xs) {
        if (x == 0) { object_stalls_[0] += 11; continue; }
        if (x >= 168) continue;
        const bool in_window = window && x > wx_;
        const unsigned coordinate = in_window ? x - wx_ + 7 : x + scx_;
        const unsigned tile = coordinate / 8;
        const unsigned within = coordinate & 7u;
        unsigned penalty = 6;
        if (tile != previous_tile || in_window != previous_window) {
            if (within < 5) penalty += 5 - within;
            previous_tile = tile;
            previous_window = in_window;
        }
        object_stalls_[x < 8 ? 0 : x - 8] += penalty;
    }
}

void ScanlineRenderer::start_window() noexcept {
    window_active_ = true;
    fetcher_.reset();
    window_clip_ = wx_ < 7 ? 7u - wx_ : 0u;
}

void ScanlineRenderer::start_drawing(std::uint8_t control) noexcept {
    x_ = 0;
    warmup_ = 12;
    fine_discard_ = scx_ & 7u;
    window_clip_ = 0;
    window_active_ = false;
    fetcher_.reset();
    const bool window = window_visible(control);
    schedule_object_stalls(window);
    if (window && wx_ <= 7) {
        start_window();
        warmup_ += 6 + fine_discard_;
        if (wx_ == 0 && fine_discard_ != 0) --warmup_;
        fine_discard_ = 0;
    }
}

void ScanlineRenderer::fetch_bg(unsigned line, std::uint8_t control, const Vram& vram) noexcept {
    const unsigned map_bit = window_active_ ? 0x40u : 8u;
    const unsigned map = (control & map_bit) != 0 ? 0x1c00u : 0x1800u;
    const unsigned x = fetcher_.tile_number() * 8 + (window_active_ ? 0u : scx_ & 0xf8u);
    const unsigned y = window_active_ ? window_line_ : line + scy_;
    fetcher_.tick(vram, map, x, y, (control & 0x10) != 0);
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

bool ScanlineRenderer::tick_pixel(unsigned line, std::uint8_t control, const Vram& vram,
    const PaletteRam& bg, const PaletteRam& obj) noexcept {
    if (line >= height || x_ >= width) return false;
    if (warmup_ == 0 && fine_discard_ == 0 && !window_active_ && window_visible(control) && x_ + 7 >= wx_) {
        start_window();
        warmup_ = 6;
    }
    if (warmup_ == 0 && fine_discard_ == 0 && object_stalls_[x_] != 0) {
        --object_stalls_[x_];
        return false;
    }
    fetch_bg(line, control, vram);
    while (window_clip_ != 0 && !fetcher_.empty()) {
        static_cast<void>(fetcher_.pop());
        --window_clip_;
    }
    if (warmup_ != 0) { --warmup_; return false; }
    if (fetcher_.empty()) return false;
    const auto background = fetcher_.pop();
    if (fine_discard_ != 0) { --fine_discard_; return false; }
    const auto object = (control & 2) != 0 ? object_pixel(x_, vram) : LayerPixel{};
    const bool bg_wins = (control & 1) != 0 && background.index != 0 &&
        ((background.attributes | object.attributes) & 0x80) != 0;
    pixels_[line * width + x_] = object.index != 0 && !bg_wins
        ? obj.color(object.attributes & 7u, object.index)
        : bg.color(background.attributes & 7u, background.index);
    if (++x_ != width) return false;
    if (window_active_) ++window_line_;
    return true;
}

} // namespace ravenhybride::cgb
