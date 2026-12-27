#include "ppu/bg_fetcher.hpp"

namespace ravenhybride::cgb {

void BgFetcher::reset() noexcept {
    head_ = count_ = tile_number_ = phase_ = 0;
    stage_ = Stage::tile;
}

BgFetcher::Pixel BgFetcher::pop() noexcept {
    const auto pixel = fifo_[head_];
    head_ = (head_ + 1) & 15u;
    --count_;
    return pixel;
}

void BgFetcher::push_row() noexcept {
    for (unsigned x = 0; x < 8; ++x) {
        const unsigned bit = (attributes_ & 0x20) != 0 ? x : 7 - x;
        const unsigned index = ((low_ >> bit) & 1u) | (((high_ >> bit) & 1u) << 1);
        fifo_[(head_ + count_) & 15u] = {index, attributes_};
        ++count_;
    }
    ++tile_number_;
    stage_ = Stage::sleep;
}

void BgFetcher::tick(const Vram& vram, unsigned map, unsigned x, unsigned y, bool unsigned_tiles) noexcept {
    if (stage_ == Stage::push) {
        if (count_ <= 8) push_row();
        return;
    }
    if (++phase_ != 2) return;
    phase_ = 0;
    switch (stage_) {
    case Stage::tile: {
        const unsigned entry = map + ((y & 255u) / 8) * 32 + ((x & 255u) / 8);
        const unsigned tile = vram[0][entry];
        attributes_ = vram[1][entry];
        const unsigned row = (y & 7u) ^ ((attributes_ & 0x40) != 0 ? 7u : 0u);
        const unsigned base = !unsigned_tiles && tile < 128 ? 0x1000u : 0u;
        offset_ = base + tile * 16 + row * 2;
        stage_ = Stage::low;
        break;
    }
    case Stage::low:
        low_ = vram[(attributes_ >> 3) & 1u][offset_];
        stage_ = Stage::high;
        break;
    case Stage::high:
        high_ = vram[(attributes_ >> 3) & 1u][offset_ + 1];
        if (count_ <= 8) push_row();
        else stage_ = Stage::push;
        break;
    case Stage::sleep: stage_ = Stage::tile; break;
    case Stage::push: break;
    }
}

} // namespace ravenhybride::cgb
