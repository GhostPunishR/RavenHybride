#pragma once

#include <cstdint>
#include <stdexcept>

namespace ravenhybride::cgb {

// Le bus fournit les octets source et destination. Un octet tous les deux dots.
class VramDma {
public:
    [[nodiscard]] bool blocked() const noexcept { return active_ && block_remaining_ != 0; }
    [[nodiscard]] bool general_blocked() const noexcept { return blocked() && !hblank_; }
    [[nodiscard]] std::uint8_t status() const noexcept {
        if (remaining_ == 0) return 0xff;
        const unsigned blocks = (remaining_ + 15) / 16;
        return static_cast<std::uint8_t>((active_ ? 0u : 0x80u) | (blocks - 1));
    }

    void write_address(std::uint16_t address, std::uint8_t value) {
        if (active_) throw std::runtime_error("Modification des adresses VDMA en cours non implémentée");
        switch (address) {
        case 0xff51: source_ = (source_ & 0x00ffu) | (static_cast<unsigned>(value) << 8); break;
        case 0xff52: source_ = (source_ & 0xff00u) | (value & 0xf0u); break;
        case 0xff53: destination_ = (destination_ & 0x00ffu) | ((value & 0x1fu) << 8); break;
        case 0xff54: destination_ = (destination_ & 0xff00u) | (value & 0xf0u); break;
        }
    }

    void start(std::uint8_t value, bool immediate_hblank) {
        if (active_) {
            if (hblank_ && (value & 0x80) == 0) {
                active_ = false;
                block_remaining_ = 0;
            }
            return;
        }
        const unsigned length = ((value & 0x7fu) + 1) * 16;
        if (!(source_ < 0x8000 && source_ + length <= 0x8000) &&
            !(source_ >= 0xa000 && source_ + length <= 0xe000))
            throw std::runtime_error("Source VDMA CGB non implémentée");
        if (destination_ >= 0x2000)
            throw std::runtime_error("Destination VDMA hors banque");
        remaining_ = length;
        byte_halfway_ = false;
        hblank_ = (value & 0x80) != 0;
        active_ = true;
        block_remaining_ = hblank_ ? (immediate_hblank ? 16u : 0u) : length;
    }

    void notify_hblank() noexcept {
        if (active_ && hblank_ && !blocked()) {
            block_remaining_ = 16;
            byte_halfway_ = false;
        }
    }

    template<class Read, class Write>
    void tick_dot(Read read, Write write) {
        if (!blocked()) return;
        byte_halfway_ = !byte_halfway_;
        if (byte_halfway_) return;
        write(destination_, read(static_cast<std::uint16_t>(source_)));
        ++source_;
        ++destination_;
        --remaining_;
        --block_remaining_;
        if (remaining_ == 0 || destination_ == 0x2000) {
            active_ = false;
            block_remaining_ = 0;
        }
    }

private:
    unsigned source_{};
    unsigned destination_{};
    unsigned remaining_{};
    unsigned block_remaining_{};
    bool active_{};
    bool hblank_{};
    bool byte_halfway_{};
};

} // namespace ravenhybride::cgb
