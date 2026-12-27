#pragma once

#include "input/joypad.hpp"
#include "interrupts/interrupt_controller.hpp"
#include "timers/timer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Carte minimale CGB. Chaque accès CPU consomme un M-cycle, soit quatre
// dots à vitesse normale ou deux à double vitesse. Les régions non implémentées sont refusées.
class Bus {
public:
    static constexpr std::size_t rom_size = 0x8000;

    Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts);

    [[nodiscard]] std::uint8_t read_mcycle(std::uint16_t address);
    void write_mcycle(std::uint16_t address, std::uint8_t value);
    void idle_mcycle() noexcept {
        ++mcycles_;
        dots_ += dots_per_mcycle();
        timer_.tick_mcycle();
    }
    [[nodiscard]] std::uint64_t mcycles() const noexcept { return mcycles_; }

    [[nodiscard]] std::uint64_t dots() const noexcept { return dots_; }
    [[nodiscard]] bool double_speed() const noexcept { return double_speed_; }
    [[nodiscard]] bool speed_switching() const noexcept { return switch_remaining_ != 0; }
    [[nodiscard]] bool begin_stop() noexcept;
    void advance_speed_switch() noexcept;

    void set_buttons(std::uint8_t pressed) noexcept { joypad_.set_buttons(pressed); }
    [[nodiscard]] bool joypad_active() const noexcept { return joypad_.active(); }
    [[nodiscard]] bool take_stop_wake() noexcept { return joypad_.take_wake(); }

    // Lecture d'observation sans faire avancer le temps.
    [[nodiscard]] std::uint8_t peek(std::uint16_t address) const;

private:
    [[nodiscard]] unsigned dots_per_mcycle() const noexcept { return double_speed_ ? 2u : 4u; }
    [[nodiscard]] std::uint8_t key1() const noexcept;
    [[nodiscard]] std::size_t wram_offset(std::uint16_t address) const noexcept;

    std::array<std::uint8_t, rom_size> rom_{};
    std::array<std::uint8_t, 0x8000> wram_{};
    std::array<std::array<std::uint8_t, 0x2000>, 2> vram_{};
    std::array<std::uint8_t, 0x7f> hram_{};
    InterruptController& interrupts_;
    Joypad joypad_;
    Timer timer_;
    std::uint8_t svbk_{1};
    std::uint8_t vbk_{};
    std::uint64_t mcycles_{};
    std::uint64_t dots_{};
    unsigned switch_remaining_{};
    bool double_speed_{};
    bool speed_armed_{};
};

} // namespace ravenhybride::cgb
