#pragma once

#include <cstdint>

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

private:
    std::uint8_t enable_{};
    std::uint8_t flags_{};
};

} // namespace ravenhybride::cgb
