#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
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
        if (!valid_source(source_, length))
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

    static constexpr std::size_t snapshot_size = 10;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        const std::array values{source_, destination_, remaining_, block_remaining_};
        for (std::size_t i = 0; i < values.size(); ++i) {
            bytes[1 + 2 * i] = static_cast<std::uint8_t>(values[i]);
            bytes[2 + 2 * i] = static_cast<std::uint8_t>(values[i] >> 8);
        }
        bytes[9] = static_cast<std::uint8_t>((active_ ? 1u : 0u) |
            (hblank_ ? 2u : 0u) | (byte_halfway_ ? 4u : 0u));
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || bytes[9] > 7) return false;
        const auto word = [bytes](std::size_t offset) {
            return static_cast<unsigned>(bytes[offset]) | (static_cast<unsigned>(bytes[offset + 1]) << 8);
        };
        const auto source = word(1), destination = word(3), remaining = word(5), block = word(7);
        const bool active = (bytes[9] & 1u) != 0;
        const bool hblank = (bytes[9] & 2u) != 0;
        const bool halfway = (bytes[9] & 4u) != 0;
        // Une écriture FF54 après la fin de banque conserve le bit 13 de destination.
        if (destination > 0x20f0 || (destination >= 0x2000 && (destination & 15u) != 0) ||
            remaining > 0x800 || block > remaining) return false;
        if (active) {
            if (remaining == 0 || destination >= 0x2000 || !valid_source(source, remaining))
                return false;
            if (hblank) {
                if (block > 16 || remaining % 16 != block % 16 || (block == 0 && halfway))
                    return false;
            } else if (block != remaining) return false;
        } else if (block != 0 || (halfway && (!hblank || remaining == 0))) return false;
        source_ = source; destination_ = destination;
        remaining_ = remaining; block_remaining_ = block;
        active_ = active; hblank_ = hblank; byte_halfway_ = halfway;
        return true;
    }

private:
    [[nodiscard]] static constexpr bool valid_source(unsigned source, unsigned length) noexcept {
        return (source < 0x8000 && source + length <= 0x8000) ||
               (source >= 0xa000 && source + length <= 0xe000);
    }

    unsigned source_{};
    unsigned destination_{};
    unsigned remaining_{};
    unsigned block_remaining_{};
    bool active_{};
    bool hblank_{};
    bool byte_halfway_{};
};

} // namespace ravenhybride::cgb
