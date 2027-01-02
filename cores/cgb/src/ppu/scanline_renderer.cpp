#include "ppu/scanline_renderer.hpp"
#include "ppu/lcd.hpp"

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
    objects_.reset_line();
    if (line == wy_) window_y_match_ = true;
}

void ScanlineRenderer::finish_frame() noexcept {
    ++frames_;
    reset_window();
}

void ScanlineRenderer::scan_object(unsigned entry, unsigned line, std::uint8_t control, const Oam& oam) noexcept {
    if (entry >= 40) return;
    const unsigned i = entry * 4;
    const unsigned size = (control & 4) != 0 ? 16u : 8u;
    const unsigned screen_y = line + 16;
    const unsigned y = oam[i];
    if (screen_y < y || screen_y >= y + size) return;
    const unsigned attributes = oam[i + 3];
    const unsigned tile = size == 16 ? oam[i + 2] & 0xfeu : oam[i + 2];
    const unsigned row = (screen_y - y) ^ ((attributes & 0x40) != 0 ? size - 1 : 0u);
    objects_.add({oam[i + 1], tile * 16 + row * 2, attributes, entry});
}

bool ScanlineRenderer::window_visible(std::uint8_t control) const noexcept {
    return (control & 0x20) != 0 && window_y_match_ && wx_ <= 166;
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
    objects_.start();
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

bool ScanlineRenderer::tick_pixel(unsigned line, std::uint8_t control, const Vram& vram,
    const PaletteRam& bg, const PaletteRam& obj, std::optional<std::uint16_t> dma_word) noexcept {
    if (line >= height || x_ >= width) return false;
    if (warmup_ == 0 && fine_discard_ == 0 && !window_active_ && window_visible(control) && x_ + 7 >= wx_) {
        start_window();
        warmup_ = 6;
    }
    if (warmup_ == 0 && fine_discard_ == 0) {
        const auto use = objects_.tick(x_, scx_, wx_, window_active_, vram, dma_word, (control & 4) != 0);
        if (use == ObjFetcher::BusUse::align) {
            fetch_bg(line, control, vram);
            return false;
        }
        if (use == ObjFetcher::BusUse::fetch) return false;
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
    const auto object = objects_.pop();
    const bool bg_wins = (control & 1) != 0 && background.index != 0 &&
        ((background.attributes | object.attributes) & 0x80) != 0;
    pixels_[line * width + x_] = (control & 2) != 0 && object.index != 0 && !bg_wins
        ? obj.color(object.attributes & 7u, object.index)
        : bg.color(background.attributes & 7u, background.index);
    if (++x_ != width) return false;
    if (window_active_) ++window_line_;
    return true;
}

bool ScanlineRenderer::can_finish_line(const Lcd& lcd) const noexcept {
    // Les octets VRAM et les couleurs n'influencent pas les délais des deux fetchers.
    // Rejouer la fin de ligne à registres constants, sans avancer le bus ni émettre d'IRQ.
    static constexpr Vram blank_vram{};
    static constexpr PaletteRam blank_palette{};
    auto probe = *this;
    for (unsigned dot = lcd.dot(); dot < 456; ++dot) {
        if (probe.tick_pixel(lcd.ly(), lcd.control(), blank_vram, blank_palette, blank_palette))
            return probe.objects_.matches_scan(40, true, true);
    }
    return false;
}

bool ScanlineRenderer::matches_lcd(const Lcd& lcd) const noexcept {
    if (!lcd.enabled()) {
        // LCD éteint : image et condition Y réinitialisées, ancien pipeline conservé.
        return window_line_ == 0 && !window_y_match_ &&
               std::ranges::all_of(pixels_, [](auto pixel) { return pixel == 0x7fff; });
    }
    switch (lcd.mode()) {
    case Lcd::Mode::oam:
        // Avant start_drawing(), X et le pipeline OBJ peuvent appartenir à l'ancienne ligne.
        return window_line_ <= lcd.ly() && objects_.matches_scan(lcd.dot() / 2, false, false);
    case Lcd::Mode::drawing:
        return x_ < width && (x_ == 0 || x_ + 12 <= lcd.dot() - 80) &&
               width - x_ <= 456 - lcd.dot() && window_line_ <= lcd.ly() &&
               objects_.matches_scan(40, true, false) && can_finish_line(lcd);
    case Lcd::Mode::hblank:
        return x_ == width && lcd.dot() >= 80 + 12 + width &&
               window_line_ <= static_cast<unsigned>(lcd.ly()) + (window_active_ ? 1u : 0u) &&
               objects_.matches_scan(40, true, true);
    case Lcd::Mode::vblank:
        // LY peut déjà lire zéro sur la dernière ligne VBlank.
        return x_ == width && window_line_ == 0 && !window_y_match_ &&
               objects_.matches_scan(40, true, true);
    }
    return false;
}

bool ScanlineRenderer::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = scy_;
    bytes[2] = scx_;
    bytes[3] = wy_;
    bytes[4] = wx_;
    bytes[5] = static_cast<std::uint8_t>(x_);
    bytes[6] = static_cast<std::uint8_t>(warmup_);
    bytes[7] = static_cast<std::uint8_t>(fine_discard_);
    bytes[8] = static_cast<std::uint8_t>(window_clip_);
    bytes[9] = static_cast<std::uint8_t>(window_line_);
    bytes[10] = static_cast<std::uint8_t>((window_active_ ? 1u : 0u) | (window_y_match_ ? 2u : 0u));
    for (unsigned i = 0; i < 8; ++i)
        bytes[11 + i] = static_cast<std::uint8_t>(frames_ >> (8 * i));
    if (!fetcher_.export_state(bytes.subspan(bg_offset, BgFetcher::snapshot_size)) ||
        !objects_.export_state(bytes.subspan(obj_offset, ObjFetcher::snapshot_size))) return false;
    std::size_t pos = pixel_offset;
    for (const auto pixel : pixels_) {
        bytes[pos++] = static_cast<std::uint8_t>(pixel);
        bytes[pos++] = static_cast<std::uint8_t>(pixel >> 8);
    }
    return true;
}

bool ScanlineRenderer::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1) return false;
    const unsigned x = bytes[5], warmup = bytes[6], fine = bytes[7], clip = bytes[8], line = bytes[9];
    const bool active = (bytes[10] & 1u) != 0, match = (bytes[10] & 2u) != 0;
    if (x > width || warmup > 25 || fine > 7 || clip > 7 || line > height || bytes[10] > 3 ||
        (active ? fine != 0 : (clip != 0 || warmup > 12)) ||
        (x != 0 && fine != 0) || (line == height && x != width) ||
        (x == width && (warmup != 0 || clip != 0))) return false;
    BgFetcher bg;
    ObjFetcher obj;
    if (!bg.import_state(bytes.subspan(bg_offset, BgFetcher::snapshot_size)) ||
        !obj.import_state(bytes.subspan(obj_offset, ObjFetcher::snapshot_size))) return false;
    // Vérifier toute l'image RGB555 avant de modifier le moindre champ.
    for (std::size_t pos = pixel_offset + 1; pos < bytes.size(); pos += 2)
        if ((bytes[pos] & 0x80) != 0) return false;
    std::uint64_t frames = 0;
    for (unsigned i = 0; i < 8; ++i)
        frames |= static_cast<std::uint64_t>(bytes[11 + i]) << (8 * i);
    scy_ = bytes[1];
    scx_ = bytes[2];
    wy_ = bytes[3];
    wx_ = bytes[4];
    x_ = x;
    warmup_ = warmup;
    fine_discard_ = fine;
    window_clip_ = clip;
    window_line_ = line;
    window_active_ = active;
    window_y_match_ = match;
    frames_ = frames;
    fetcher_ = bg;
    objects_ = obj;
    std::size_t pos = pixel_offset;
    for (auto& pixel : pixels_) {
        pixel = static_cast<std::uint16_t>(bytes[pos] | (static_cast<unsigned>(bytes[pos + 1]) << 8));
        pos += 2;
    }
    return true;
}

} // namespace ravenhybride::cgb
