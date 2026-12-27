#pragma once

#include "interrupts/interrupt_controller.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Carte minimale de la tranche de test. Chaque accès CPU consomme un M-cycle
// en vitesse normale. Les régions non implémentées sont refusées.
class Bus {
public:
    static constexpr std::size_t rom_size = 0x8000;

    Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts);

    [[nodiscard]] std::uint8_t read_mcycle(std::uint16_t address);
    void write_mcycle(std::uint16_t address, std::uint8_t value);
    void idle_mcycle() noexcept { ++mcycles_; }
    [[nodiscard]] std::uint64_t mcycles() const noexcept { return mcycles_; }

    // Lecture d'observation sans faire avancer le temps.
    [[nodiscard]] std::uint8_t peek(std::uint16_t address) const;

private:
    std::array<std::uint8_t, rom_size> rom_{};
    std::array<std::uint8_t, 0x2000> wram_{};
    std::array<std::uint8_t, 0x7f> hram_{};
    InterruptController& interrupts_;
    std::uint64_t mcycles_{};
};

} // namespace ravenhybride::cgb
