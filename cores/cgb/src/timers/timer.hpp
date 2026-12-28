#pragma once

#include "interrupts/interrupt_controller.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Le bus ne réalise actuellement ses accès qu'aux frontières de M-cycle.
class Timer {
public:
    explicit Timer(InterruptController& interrupts, std::uint16_t initial_divider = 0) noexcept
        : interrupts_(interrupts), divider_(initial_divider) {}

    void tick_mcycle() noexcept {
        reload_cycle_ = reload_pending_;
        if (reload_pending_) {
            reload_pending_ = false;
            tima_ = tma_;
            interrupts_.request(0x04);
        }
        // Quatre T-cycles, y compris à double vitesse. Les bits sources
        // ne changent pas plus d'une fois durant ce pas aligné.
        set_divider(static_cast<std::uint16_t>(divider_ + 4));
    }

    [[nodiscard]] bool divider_is_zero() const noexcept { return divider_ == 0; }
    [[nodiscard]] std::uint8_t read_div() const noexcept { return static_cast<std::uint8_t>(divider_ >> 8); }
    [[nodiscard]] std::uint8_t read_tima() const noexcept { return tima_; }
    [[nodiscard]] std::uint8_t read_tma() const noexcept { return tma_; }
    [[nodiscard]] std::uint8_t read_tac() const noexcept { return static_cast<std::uint8_t>(0xf8 | tac_); }

    void reset_div() noexcept { set_divider(0); }
    void write_tima(std::uint8_t value) noexcept {
        if (reload_cycle_) return;
        reload_pending_ = false;
        tima_ = value;
    }
    void write_tma(std::uint8_t value) noexcept {
        tma_ = value;
        if (reload_cycle_) tima_ = value;
    }
    void write_tac(std::uint8_t value) noexcept {
        const auto old = tac_;
        tac_ = value & 7;
        const bool old_enabled = (old & 4) != 0;
        const bool new_enabled = (tac_ & 4) != 0;
        if (!new_enabled) return; // Pas de tick de désactivation sur CGB.
        if (old_enabled && selected_bit(old) && !selected_bit(tac_)) increment();
        // RavenCore représente une variante CGB qui déclenche un tick
        // à l'activation lorsque la nouvelle entrée est déjà haute.
        else if (!old_enabled && selected_bit(tac_)) increment();
    }

    static constexpr std::size_t snapshot_size = 7;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = static_cast<std::uint8_t>(divider_);
        bytes[2] = static_cast<std::uint8_t>(divider_ >> 8);
        bytes[3] = tima_;
        bytes[4] = tma_;
        bytes[5] = tac_;
        bytes[6] = static_cast<std::uint8_t>((reload_pending_ ? 1u : 0u) | (reload_cycle_ ? 2u : 0u));
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || bytes[5] > 7 || bytes[6] > 2)
            return false;
        // Cycle A : TIMA vaut zéro. Cycle B : TIMA contient TMA, écritures TIMA ignorées.
        if ((bytes[6] == 1 && bytes[3] != 0) || (bytes[6] == 2 && bytes[3] != bytes[4]))
            return false;
        divider_ = static_cast<std::uint16_t>(bytes[1] | (bytes[2] << 8));
        tima_ = bytes[3]; tma_ = bytes[4]; tac_ = bytes[5];
        reload_pending_ = bytes[6] == 1;
        reload_cycle_ = bytes[6] == 2;
        return true;
    }

private:
    [[nodiscard]] bool selected_bit(std::uint8_t tac) const noexcept {
        constexpr std::array<unsigned, 4> bits{9, 3, 5, 7};
        return (divider_ & (1u << bits[tac & 3u])) != 0;
    }
    void increment() noexcept {
        if (reload_pending_ || reload_cycle_) return;
        ++tima_;
        if (tima_ == 0) reload_pending_ = true;
    }
    void set_divider(std::uint16_t value) noexcept {
        const bool before = selected_bit(tac_);
        divider_ = value;
        if ((tac_ & 4) != 0 && before && !selected_bit(tac_)) increment();
    }

    InterruptController& interrupts_;
    std::uint16_t divider_{};
    std::uint8_t tima_{};
    std::uint8_t tma_{};
    std::uint8_t tac_{};
    bool reload_pending_{};
    bool reload_cycle_{};
};

} // namespace ravenhybride::cgb
