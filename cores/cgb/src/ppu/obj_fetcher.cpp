#include "ppu/obj_fetcher.hpp"

#include <algorithm>

namespace ravenhybride::cgb {

void ObjFetcher::reset_line() noexcept {
    rows_.fill({});
    count_ = 0;
}

void ObjFetcher::add(Row row) noexcept {
    if (count_ < rows_.size()) rows_[count_++] = row;
}

void ObjFetcher::start() noexcept {
    // Les entrées non sélectionnées ont X=255 et ne déclenchent aucun fetch.
    std::ranges::sort(rows_, [](const Row& a, const Row& b) {
        return a.x != b.x ? a.x < b.x : a.priority < b.priority;
    });
    fifo_.fill({});
    next_ = head_ = alignment_ = phase_ = 0;
    previous_tile_ = 0xffff;
    previous_window_ = busy_ = false;
}

void ObjFetcher::begin(unsigned scx, unsigned wx, bool window) noexcept {
    const unsigned x = rows_[next_].x;
    alignment_ = 0;
    if (x == 0) alignment_ = 5;
    else {
        const bool in_window = window && x > wx;
        const unsigned coordinate = in_window ? x - wx + 7 : x + scx;
        const unsigned tile = coordinate / 8;
        const unsigned within = coordinate & 7u;
        if (tile != previous_tile_ || in_window != previous_window_) {
            if (within < 5) alignment_ = 5 - within;
            previous_tile_ = tile;
            previous_window_ = in_window;
        }
    }
    phase_ = 0;
    busy_ = true;
}

ObjFetcher::BusUse ObjFetcher::tick(unsigned x, unsigned scx, unsigned wx, bool window,
    const BgFetcher::Vram& vram) noexcept {
    if (!busy_) {
        if (next_ >= count_ || rows_[next_].x >= 168 || rows_[next_].x > x + 8) return BusUse::idle;
        begin(scx, wx, window);
    }
    if (alignment_ != 0) {
        --alignment_;
        return BusUse::align;
    }
    const auto& row = rows_[next_];
    const unsigned bank = (row.attributes >> 3) & 1u;
    ++phase_;
    if (phase_ == 4) low_ = vram[bank][row.offset];
    if (phase_ == 6) {
        high_ = vram[bank][row.offset + 1];
        merge(x);
        ++next_;
        busy_ = false;
    }
    return BusUse::fetch;
}

void ObjFetcher::merge(unsigned x) noexcept {
    const auto& row = rows_[next_];
    for (unsigned col = 0; col < 8; ++col) {
        const unsigned target = row.x + col;
        if (target < x + 8 || target >= x + 16) continue;
        const unsigned bit = (row.attributes & 0x20) != 0 ? col : 7 - col;
        const unsigned index = ((low_ >> bit) & 1u) | (((high_ >> bit) & 1u) << 1);
        auto& entry = fifo_[(head_ + target - (x + 8)) & 7u];
        if (index != 0 && row.priority < entry.priority)
            entry = {{index, row.attributes}, row.priority};
    }
}

BgFetcher::Pixel ObjFetcher::pop() noexcept {
    const auto pixel = fifo_[head_].pixel;
    fifo_[head_] = {};
    head_ = (head_ + 1) & 7u;
    return pixel;
}

} // namespace ravenhybride::cgb
