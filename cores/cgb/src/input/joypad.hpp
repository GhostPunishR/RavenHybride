#pragma once

#include "interrupts/interrupt_controller.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

class Joypad {
public:
    explicit Joypad(InterruptController& interrupts) noexcept : interrupts_(interrupts) {}

    [[nodiscard]] std::uint8_t read() const noexcept {
        return static_cast<std::uint8_t>(0xc0 | select_ | lines());
    }

    void write(std::uint8_t value) noexcept {
        const auto before = lines();
        select_ = value & 0x30;
        detect_fall(before);
    }

    // Bits 0-3 : droite, gauche, haut, bas. Bits 4-7 : A, B, Select, Start.
    void set_buttons(std::uint8_t pressed) noexcept {
        const auto before = lines();
        pressed_ = pressed;
        detect_fall(before);
    }

    [[nodiscard]] bool active() const noexcept { return lines() != 0x0f; }
    void clear_wake() noexcept { wake_ = false; }
    [[nodiscard]] bool take_wake() noexcept {
        const bool pending = wake_;
        wake_ = false;
        return pending;
    }

    static constexpr std::size_t snapshot_size = 4;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = select_;
        bytes[2] = pressed_;
        bytes[3] = static_cast<std::uint8_t>(wake_);
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 ||
            (bytes[1] & 0xcf) != 0 || bytes[3] > 1) return false;
        // Restaurer les lignes directement, sans simuler un front JOYP ni demander une IRQ.
        select_ = bytes[1];
        pressed_ = bytes[2];
        wake_ = bytes[3] != 0;
        return true;
    }

private:
    [[nodiscard]] std::uint8_t lines() const noexcept {
        unsigned low = 0x0f;
        if ((select_ & 0x10) == 0) low &= ~(static_cast<unsigned>(pressed_) & 0x0f);
        if ((select_ & 0x20) == 0) low &= ~(static_cast<unsigned>(pressed_) >> 4);
        return static_cast<std::uint8_t>(low);
    }

    void detect_fall(std::uint8_t before) noexcept {
        if ((before & ~lines()) != 0) {
            interrupts_.request(0x10);
            wake_ = true;
        }
    }

    InterruptController& interrupts_;
    std::uint8_t select_{0x30};
    std::uint8_t pressed_{};
    bool wake_{};
};

} // namespace ravenhybride::cgb
