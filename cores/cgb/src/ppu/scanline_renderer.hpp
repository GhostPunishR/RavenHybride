#pragma once

#include "ppu/palette_ram.hpp"
#include "ppu/bg_fetcher.hpp"
#include "ppu/obj_fetcher.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

class Lcd;

// Rendu CGB progressif avec FIFO BG et OBJ indépendantes.
class ScanlineRenderer {
public:
    static constexpr unsigned width = 160;
    static constexpr unsigned height = 144;
    using Framebuffer = std::array<std::uint16_t, width * height>;
    using Vram = BgFetcher::Vram;
    using Oam = std::array<std::uint8_t, 160>;

    ScanlineRenderer() noexcept { pixels_.fill(0x7fff); }

    [[nodiscard]] const Framebuffer& framebuffer() const noexcept { return pixels_; }
    [[nodiscard]] std::uint64_t frames() const noexcept { return frames_; }
    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value) noexcept;

    void control_changed(std::uint8_t previous, std::uint8_t next) noexcept;
    void start_line(unsigned line) noexcept;
    void scan_object(unsigned entry, unsigned line, std::uint8_t control, const Oam& oam) noexcept;
    void start_drawing(std::uint8_t control) noexcept;
    [[nodiscard]] bool tick_pixel(unsigned line, std::uint8_t control, const Vram& vram,
                                  const PaletteRam& bg, const PaletteRam& obj,
                                  std::optional<std::uint16_t> dma_word = std::nullopt) noexcept;
    void finish_frame() noexcept;

    [[nodiscard]] bool matches_lcd(const Lcd& lcd) const noexcept;

    // Le bloc couvre le rendu en cours et les deux pipelines, hors LCD et VRAM.
    static constexpr std::size_t snapshot_size =
        19 + BgFetcher::snapshot_size + ObjFetcher::snapshot_size + 2 * width * height;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    static constexpr std::size_t bg_offset = 19;
    static constexpr std::size_t obj_offset = bg_offset + BgFetcher::snapshot_size;
    static constexpr std::size_t pixel_offset = obj_offset + ObjFetcher::snapshot_size;
    void start_window() noexcept;
    void fetch_bg(unsigned line, std::uint8_t control, const Vram& vram) noexcept;
    [[nodiscard]] bool window_visible(std::uint8_t control) const noexcept;
    void reset_window() noexcept;
    [[nodiscard]] bool can_finish_line(const Lcd& lcd) const noexcept;

    Framebuffer pixels_{};
    BgFetcher fetcher_;
    ObjFetcher objects_;
    unsigned x_{}, warmup_{}, fine_discard_{}, window_clip_{};
    bool window_active_{};
    std::uint64_t frames_{};
    unsigned window_line_{};
    std::uint8_t scy_{}, scx_{}, wy_{}, wx_{};
    bool window_y_match_{};
};

} // namespace ravenhybride::cgb
