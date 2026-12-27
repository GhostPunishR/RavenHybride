#include "ppu/bg_fetcher.hpp"

namespace ravenhybride::cgb {

bool BgFetcher::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = static_cast<std::uint8_t>(stage_);
    bytes[2] = static_cast<std::uint8_t>(phase_);
    bytes[3] = static_cast<std::uint8_t>(count_);
    for (unsigned i = 0; i < 4; ++i)
        bytes[4 + i] = static_cast<std::uint8_t>(tile_number_ >> (8u * i));
    bytes[8] = static_cast<std::uint8_t>(offset_);
    bytes[9] = static_cast<std::uint8_t>(offset_ >> 8);
    bytes[10] = static_cast<std::uint8_t>(attributes_);
    bytes[11] = static_cast<std::uint8_t>(low_);
    bytes[12] = static_cast<std::uint8_t>(high_);
    for (unsigned i = 0; i < fifo_.size(); ++i) {
        const auto pixel = i < count_ ? fifo_[(head_ + i) & 15u] : Pixel{};
        bytes[13 + 2 * i] = static_cast<std::uint8_t>(pixel.index);
        bytes[14 + 2 * i] = static_cast<std::uint8_t>(pixel.attributes);
    }
    return true;
}

bool BgFetcher::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1 ||
        bytes[1] > static_cast<std::uint8_t>(Stage::sleep) || bytes[2] > 1 ||
        bytes[3] > fifo_.size()) return false;
    const auto stage = static_cast<Stage>(bytes[1]);
    if (stage == Stage::push && bytes[2] != 0) return false;
    const auto offset = static_cast<unsigned>(bytes[8]) | (static_cast<unsigned>(bytes[9]) << 8);
    if (offset > 0x17fe || (offset & 1u) != 0) return false;
    std::array<Pixel, 16> fifo{};
    for (unsigned i = 0; i < fifo.size(); ++i) {
        const auto index = bytes[13 + 2 * i], attributes = bytes[14 + 2 * i];
        if (index > 3 || (i >= bytes[3] && (index != 0 || attributes != 0))) return false;
        fifo[i] = {index, attributes};
    }
    std::uint32_t tile{};
    for (unsigned i = 0; i < 4; ++i)
        tile |= static_cast<std::uint32_t>(bytes[4 + i]) << (8u * i);
    // Le placement physique dans l'anneau est dérivé, la FIFO logique reste identique.
    fifo_ = fifo;
    head_ = 0; count_ = bytes[3]; tile_number_ = tile;
    offset_ = offset; attributes_ = bytes[10]; low_ = bytes[11]; high_ = bytes[12];
    phase_ = bytes[2]; stage_ = stage;
    return true;
}

void BgFetcher::reset() noexcept {
    head_ = count_ = phase_ = 0;
    tile_number_ = 0;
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
