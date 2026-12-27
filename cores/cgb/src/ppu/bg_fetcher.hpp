#pragma once

#include <array>
#include <cstdint>

namespace ravenhybride::cgb {

// Une ligne de tuile est lue en trois étapes, puis poussée dans la FIFO BG.
class BgFetcher {
public:
    using Vram = std::array<std::array<std::uint8_t, 0x2000>, 2>;
    struct Pixel {
        unsigned index{};
        unsigned attributes{};
    };

    void reset() noexcept;
    void tick(const Vram& vram, unsigned map, unsigned x, unsigned y, bool unsigned_tiles) noexcept;
    [[nodiscard]] bool empty() const noexcept { return count_ == 0; }
    [[nodiscard]] unsigned tile_number() const noexcept { return tile_number_; }
    [[nodiscard]] Pixel pop() noexcept;

private:
    enum class Stage { tile, low, high, push, sleep };
    void push_row() noexcept;

    std::array<Pixel, 16> fifo_{};
    unsigned head_{}, count_{}, tile_number_{};
    unsigned offset_{}, attributes_{}, low_{}, high_{};
    unsigned phase_{};
    Stage stage_{Stage::tile};
};

} // namespace ravenhybride::cgb
