#include "memory/bus.hpp"

#include <algorithm>
#include <stdexcept>

namespace ravenhybride::cgb {

Bus::Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts)
    : interrupts_(interrupts), joypad_(interrupts), timer_(interrupts) {
    if (rom.size() != rom_.size()) {
        throw std::invalid_argument("La tranche CGB exige une ROM de test de 32 Kio");
    }
    std::copy(rom.begin(), rom.end(), rom_.begin());
}

std::size_t Bus::wram_offset(std::uint16_t address) const noexcept {
    const auto offset = static_cast<unsigned>(address & 0x1fff);
    if (offset < 0x1000) return offset;
    const unsigned bank = svbk_ == 0 ? 1u : svbk_;
    return bank * 0x1000u + (offset & 0x0fffu);
}

std::uint8_t Bus::peek(std::uint16_t address) const {
    if (address < 0x8000) return rom_[address];
    if (address < 0xa000) return vram_[vbk_][address - 0x8000];
    if (address >= 0xc000 && address < 0xfe00) return wram_[wram_offset(address)];
    if (address >= 0xff80 && address < 0xffff) return hram_[address - 0xff80];
    if (address == 0xff00) return joypad_.read();
    if (address == 0xff04) return timer_.read_div();
    if (address == 0xff05) return timer_.read_tima();
    if (address == 0xff06) return timer_.read_tma();
    if (address == 0xff07) return timer_.read_tac();
    if (address == 0xff4d) return key1();
    if (address == 0xff4f) return static_cast<std::uint8_t>(0xfe | vbk_);
    if (address == 0xff70) return static_cast<std::uint8_t>(0xf8 | svbk_);
    if (address == 0xff0f) return interrupts_.flags();
    if (address == 0xffff) return interrupts_.enable();
    throw std::runtime_error("Lecture CGB non implémentée");
}

std::uint8_t Bus::read_mcycle(std::uint16_t address) {
    idle_mcycle();
    return peek(address);
}

void Bus::write_mcycle(std::uint16_t address, std::uint8_t value) {
    idle_mcycle();
    if (address >= 0x8000 && address < 0xa000) {
        vram_[vbk_][address - 0x8000] = value;
    } else if (address >= 0xc000 && address < 0xfe00) {
        wram_[wram_offset(address)] = value;
    } else if (address >= 0xff80 && address < 0xffff) {
        hram_[address - 0xff80] = value;
    } else if (address == 0xff00) {
        joypad_.write(value);
    } else if (address == 0xff04) {
        timer_.reset_div();
    } else if (address == 0xff05) {
        timer_.write_tima(value);
    } else if (address == 0xff06) {
        timer_.write_tma(value);
    } else if (address == 0xff07) {
        timer_.write_tac(value);
    } else if (address == 0xff4f) {
        vbk_ = value & 1;
    } else if (address == 0xff70) {
        svbk_ = value & 7;
    } else if (address == 0xff4d) {
        if (!speed_switching()) speed_armed_ = (value & 1) != 0;
    } else if (address == 0xff0f) {
        interrupts_.set_flags(value);
    } else if (address == 0xffff) {
        interrupts_.set_enable(value);
    } else {
        throw std::runtime_error("Écriture CGB non implémentée");
    }
}

std::uint8_t Bus::key1() const noexcept {
    return static_cast<std::uint8_t>(0x7e | (double_speed_ ? 0x80 : 0) | (speed_armed_ ? 1 : 0));
}

bool Bus::begin_stop() noexcept {
    joypad_.clear_wake();
    timer_.reset_div();
    if (!speed_armed_) return false;
    speed_armed_ = false;
    // 2050 périodes de M-cycle à la vitesse de départ, sans horloge CPU.
    switch_remaining_ = 2050;
    return true;
}

void Bus::advance_speed_switch() noexcept {
    if (!speed_switching()) return;
    dots_ += dots_per_mcycle();
    if (--switch_remaining_ == 0) double_speed_ = !double_speed_;
}

} // namespace ravenhybride::cgb
