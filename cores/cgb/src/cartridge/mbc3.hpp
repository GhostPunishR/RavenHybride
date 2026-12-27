#pragma once

#include "cartridge/rtc.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ravenhybride::cgb {

// MBC3 standard, horloge présente uniquement pour les cartouches TIMER.
class Mbc3 {
public:
    explicit Mbc3(bool has_rtc = false) noexcept { if (has_rtc) rtc_.emplace(); }

    void write(std::uint16_t address, std::uint8_t value) noexcept {
        if (address < 0x2000) ram_enabled_ = (value & 0x0fu) == 0x0au;
        else if (address < 0x4000) rom_bank_ = value & 0x7fu;
        else if (address < 0x6000) ram_selection_ = value & 0x0fu;
        else if (address < 0x8000 && rtc_) rtc_->latch(value);
    }

    [[nodiscard]] std::size_t rom_bank(std::uint16_t address, std::size_t bank_count) const noexcept {
        if (address < 0x4000) return 0;
        return (rom_bank_ == 0 ? 1u : rom_bank_) & (bank_count - 1);
    }

    [[nodiscard]] unsigned ram_selection() const noexcept { return ram_selection_; }
    [[nodiscard]] bool ram_enabled() const noexcept { return ram_enabled_; }

    [[nodiscard]] bool rtc_selected() const noexcept {
        return rtc_ && ram_enabled_ && ram_selection_ >= 8 && ram_selection_ <= 12;
    }
    [[nodiscard]] std::uint8_t read_rtc() const noexcept {
        return rtc_selected() ? rtc_->read(ram_selection_) : 0xff;
    }
    void write_rtc(std::uint8_t value) noexcept {
        if (rtc_selected()) rtc_->write(ram_selection_, value);
    }
    void tick(unsigned dots) noexcept {
        if (rtc_) rtc_->tick(dots);
    }

    [[nodiscard]] std::size_t battery_rtc_size() const noexcept { return rtc_ ? Rtc::battery_size : 0; }
    [[nodiscard]] bool export_battery_rtc(std::span<std::uint8_t> output) const noexcept {
        return rtc_ && rtc_->export_battery(output);
    }
    [[nodiscard]] bool import_battery_rtc(std::span<const std::uint8_t> input) noexcept {
        return rtc_ && rtc_->import_battery(input);
    }

private:
    std::optional<Rtc> rtc_;
    unsigned rom_bank_{1}, ram_selection_{};
    bool ram_enabled_{};
};

} // namespace ravenhybride::cgb
