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

void ObjFetcher::latch_tile(std::uint16_t word, bool tall) noexcept {
    auto& row = rows_[next_];
    const unsigned size = tall ? 16u : 8u;
    // Taille LCDC supposée stable depuis la sélection : retrouver la ligne brute.
    const unsigned raw = ((row.offset / 2) & (size - 1)) ^
        ((row.attributes & 0x40) != 0 ? size - 1 : 0u);
    row.attributes = word >> 8;
    const unsigned tile = word & (tall ? 0xfeu : 0xffu);
    const unsigned flipped = raw ^ ((row.attributes & 0x40) != 0 ? size - 1 : 0u);
    row.offset = tile * 16 + flipped * 2;
}

ObjFetcher::BusUse ObjFetcher::tick(unsigned x, unsigned scx, unsigned wx, bool window,
    const BgFetcher::Vram& vram, std::optional<std::uint16_t> dma_word, bool tall) noexcept {
    if (!busy_) {
        if (next_ >= count_ || rows_[next_].x >= 168 || rows_[next_].x > x + 8) return BusUse::idle;
        begin(scx, wx, window);
    }
    if (alignment_ != 0) {
        --alignment_;
        return BusUse::align;
    }
    if (phase_ == 0 && dma_word) latch_tile(*dma_word, tall);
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

bool ObjFetcher::matches_scan(unsigned scanned, bool sorted, bool complete) const noexcept {
    if (count_ > scanned || (sorted && (next_ > count_ || (busy_ && next_ >= count_))) ||
        (complete && busy_)) return false;
    if (sorted && next_ != 0 && rows_[next_ - 1].x >= 168) return false;
    if (complete && next_ < count_ && rows_[next_].x < 168) return false;
    std::uint64_t seen = 0;
    for (unsigned i = 0; i < count_; ++i) {
        const auto& row = rows_[i];
        if (row.priority >= scanned || row.priority >= 40) return false;
        const auto bit = std::uint64_t{1} << row.priority;
        if ((seen & bit) != 0) return false;
        seen |= bit;
        if (i == 0) continue;
        const auto& previous = rows_[i - 1];
        // En mode 2, l'ordre est celui d'OAM ; en mode 3, celui du déclenchement par X.
        if (sorted && previous.x != row.x) {
            if (previous.x > row.x) return false;
        } else if (previous.priority >= row.priority) return false;
    }
    return true;
}

bool ObjFetcher::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = static_cast<std::uint8_t>(count_);
    bytes[2] = static_cast<std::uint8_t>(next_);
    bytes[3] = static_cast<std::uint8_t>(alignment_);
    bytes[4] = static_cast<std::uint8_t>(phase_);
    bytes[5] = static_cast<std::uint8_t>(low_);
    bytes[6] = static_cast<std::uint8_t>(high_);
    bytes[7] = static_cast<std::uint8_t>(previous_tile_);
    bytes[8] = static_cast<std::uint8_t>(previous_tile_ >> 8);
    bytes[9] = static_cast<std::uint8_t>((previous_window_ ? 1u : 0u) | (busy_ ? 2u : 0u));
    std::size_t pos = 10;
    for (const auto& row : rows_) {
        bytes[pos++] = static_cast<std::uint8_t>(row.x);
        bytes[pos++] = static_cast<std::uint8_t>(row.offset);
        bytes[pos++] = static_cast<std::uint8_t>(row.offset >> 8);
        bytes[pos++] = static_cast<std::uint8_t>(row.attributes);
        bytes[pos++] = static_cast<std::uint8_t>(row.priority);
    }
    for (std::size_t i = 0; i < fifo_.size(); ++i) {
        const auto& entry = fifo_[(head_ + i) & 7u];
        bytes[pos++] = static_cast<std::uint8_t>(entry.pixel.index);
        bytes[pos++] = static_cast<std::uint8_t>(entry.pixel.attributes);
        bytes[pos++] = static_cast<std::uint8_t>(entry.priority);
    }
    return true;
}

bool ObjFetcher::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1) return false;
    const unsigned count = bytes[1], next = bytes[2], alignment = bytes[3], phase = bytes[4];
    const unsigned previous_tile = bytes[7] | (static_cast<unsigned>(bytes[8]) << 8);
    const bool previous_window = (bytes[9] & 1u) != 0, busy = (bytes[9] & 2u) != 0;
    if (count > rows_.size() || next > rows_.size() || alignment > 4 || phase > 6 ||
        bytes[9] > 3 || (previous_tile > 63 && previous_tile != 0xffff) ||
        (previous_tile == 0xffff && previous_window)) return false;
    // Le mode 2 peut réinitialiser la sélection avant start(), sans effacer l'ancien fetch.
    if (busy ? (next >= rows_.size() || phase >= 6 || (alignment != 0 && phase != 0))
             : (alignment != 0 || (phase != 0 && phase != 6))) return false;
    decltype(rows_) rows{};
    decltype(fifo_) fifo{};
    std::size_t pos = 10;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const unsigned offset = bytes[pos + 1] | (static_cast<unsigned>(bytes[pos + 2]) << 8);
        const Row row{bytes[pos], offset, bytes[pos + 3], bytes[pos + 4]};
        pos += 5;
        if (offset > 0xffe || (offset & 1u) != 0) return false;
        if (i < count) {
            if (row.priority >= 40) return false;
        } else if (row.x != 255 || offset != 0 || row.attributes != 0 || row.priority != 255) {
            return false;
        }
        rows[i] = row;
    }
    for (auto& entry : fifo) {
        const unsigned index = bytes[pos++], attributes = bytes[pos++], priority = bytes[pos++];
        if (index > 3 || (index == 0 ? (attributes != 0 || priority != 255) : priority >= 40))
            return false;
        entry = {{index, attributes}, priority};
    }
    rows_ = rows;
    fifo_ = fifo;
    count_ = count;
    next_ = next;
    head_ = 0;
    alignment_ = alignment;
    phase_ = phase;
    low_ = bytes[5];
    high_ = bytes[6];
    previous_tile_ = previous_tile;
    previous_window_ = previous_window;
    busy_ = busy;
    return true;
}

} // namespace ravenhybride::cgb
