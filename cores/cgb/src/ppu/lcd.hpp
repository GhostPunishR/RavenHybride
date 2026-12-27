#pragma once

#include "interrupts/interrupt_controller.hpp"

#include <cstdint>

namespace ravenhybride::cgb {

// Balayage de référence avec fin du mode 3 lorsque le dernier pixel est produit.
class Lcd {
public:
    enum class Mode : std::uint8_t { hblank, vblank, oam, drawing };

    explicit Lcd(InterruptController& interrupts) noexcept : interrupts_(interrupts) {}

    [[nodiscard]] bool enabled() const noexcept { return (control_ & 0x80) != 0; }
    [[nodiscard]] Mode mode() const noexcept {
        if (!enabled()) return Mode::hblank;
        if (line_ >= 144) return Mode::vblank;
        if (dot_ < 80) return Mode::oam;
        return drawing_done_ ? Mode::hblank : Mode::drawing;
    }
    [[nodiscard]] unsigned dot() const noexcept { return dot_; }
    [[nodiscard]] std::uint8_t ly() const noexcept {
        return line_ == 153 && dot_ >= 4 ? 0 : line_;
    }
    [[nodiscard]] std::uint8_t control() const noexcept { return control_; }
    [[nodiscard]] std::uint8_t compare() const noexcept { return compare_; }
    [[nodiscard]] std::uint8_t status() const noexcept {
        return static_cast<std::uint8_t>(0x80u | selects_ | (ly() == compare_ ? 4u : 0u) |
                                         static_cast<unsigned>(mode()));
    }
    void write_control(std::uint8_t value) noexcept {
        const bool was_enabled = enabled();
        control_ = value;
        if (was_enabled != enabled()) {
            dot_ = 0;
            line_ = 0;
            drawing_done_ = false;
        }
        update_stat();
    }
    void write_status(std::uint8_t value) noexcept {
        selects_ = value & 0x78;
        update_stat();
    }
    void write_compare(std::uint8_t value) noexcept {
        compare_ = value;
        update_stat();
    }

    // Le HBlank peut commencer à un dot impair, indépendamment du M-cycle CPU.
    [[nodiscard]] bool tick_dot(bool drawing_complete) noexcept {
        if (!enabled()) return false;
        const bool hblank = mode() == Mode::drawing && drawing_complete;
        if (hblank) drawing_done_ = true;
        ++dot_;
        if (dot_ == 456) {
            dot_ = 0;
            drawing_done_ = false;
            if (++line_ == 154) line_ = 0;
            if (line_ == 144) interrupts_.request(1);
        }
        update_stat();
        return hblank;
    }

    [[nodiscard]] bool blocks(std::uint16_t address) const noexcept {
        const auto current = mode();
        if (address >= 0xfe00 && address < 0xfea0)
            return current == Mode::oam || current == Mode::drawing;
        if ((address >= 0x8000 && address < 0xa000) || address == 0xff69 || address == 0xff6b)
            return current == Mode::drawing;
        return false;
    }

private:
    void update_stat() noexcept {
        const auto current = mode();
        const bool mode_source = current != Mode::drawing &&
            (selects_ & (8u << static_cast<unsigned>(current))) != 0;
        const bool next = enabled() && (mode_source || ((selects_ & 0x40) != 0 && ly() == compare_));
        if (next && !stat_line_) interrupts_.request(2);
        stat_line_ = next;
    }

    InterruptController& interrupts_;
    unsigned dot_{};
    bool drawing_done_{};
    std::uint8_t line_{};
    std::uint8_t control_{};
    std::uint8_t selects_{};
    std::uint8_t compare_{};
    bool stat_line_{};
};

} // namespace ravenhybride::cgb
