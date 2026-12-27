#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

class InterruptController {
public:
    [[nodiscard]] std::uint8_t enable() const noexcept { return enable_; }
    [[nodiscard]] std::uint8_t flags() const noexcept { return flags_ | 0xe0; }
    void set_enable(std::uint8_t value) noexcept { enable_ = value; }
    void set_flags(std::uint8_t value) noexcept { flags_ = value & 0x1f; }
    void request(std::uint8_t mask) noexcept { flags_ |= mask & 0x1f; }
    [[nodiscard]] std::uint8_t pending() const noexcept { return enable_ & flags_ & 0x1f; }
    void acknowledge(std::uint8_t mask) noexcept {
        flags_ = static_cast<std::uint8_t>(flags_ & ~mask);
    }

    static constexpr std::size_t snapshot_size = 3;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = enable_;
        bytes[2] = flags_;
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || (bytes[2] & 0xe0) != 0)
            return false;
        enable_ = bytes[1];
        flags_ = bytes[2];
        return true;
    }

private:
    std::uint8_t enable_{};
    std::uint8_t flags_{};
};

} // namespace ravenhybride::cgb
