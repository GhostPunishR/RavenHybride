#pragma once

#include "ppu/bg_fetcher.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>

namespace ravenhybride::cgb {

// Recherche sélectionnée en mode 2, fetch par X et FIFO OBJ indépendante.
class ObjFetcher {
public:
    enum class BusUse { idle, align, fetch };
    struct Row {
        unsigned x{255}, offset{}, attributes{}, priority{255};
    };

    void reset_line() noexcept;
    void add(Row row) noexcept;
    void start() noexcept;
    [[nodiscard]] BusUse tick(unsigned x, unsigned scx, unsigned wx, bool window,
                              const BgFetcher::Vram& vram, std::optional<std::uint16_t> dma_word = std::nullopt,
                              bool tall = false) noexcept;
    [[nodiscard]] BgFetcher::Pixel pop() noexcept;

    [[nodiscard]] bool matches_scan(unsigned scanned, bool sorted, bool complete) const noexcept;

    // Les slots de FIFO sont exportés dans leur ordre de consommation.
    static constexpr std::size_t snapshot_size = 10 + 5 * 10 + 3 * 8;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    struct Entry {
        BgFetcher::Pixel pixel{};
        unsigned priority{255};
    };
    void begin(unsigned scx, unsigned wx, bool window) noexcept;
    void latch_tile(std::uint16_t word, bool tall) noexcept;
    void merge(unsigned x) noexcept;

    std::array<Row, 10> rows_{};
    std::array<Entry, 8> fifo_{};
    unsigned count_{}, next_{}, head_{};
    unsigned alignment_{}, phase_{}, low_{}, high_{};
    unsigned previous_tile_{0xffff};
    bool previous_window_{}, busy_{};
};

} // namespace ravenhybride::cgb
