#include "memory/bus.hpp"

#include <algorithm>
#include <stdexcept>

namespace ravenhybride::cgb {

Bus::Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts)
    : interrupts_(interrupts), joypad_(interrupts) {
    if (rom.size() != rom_.size()) {
        throw std::invalid_argument("La tranche CGB exige une ROM de test de 32 Kio");
    }
    std::copy(rom.begin(), rom.end(), rom_.begin());
}

std::uint8_t Bus::peek(std::uint16_t address) const {
    if (address < 0x8000) return rom_[address];
    if (address >= 0xc000 && address < 0xe000) return wram_[address - 0xc000];
    if (address >= 0xe000 && address < 0xfe00) return wram_[address - 0xe000];
    if (address >= 0xff80 && address < 0xffff) return hram_[address - 0xff80];
    if (address == 0xff00) return joypad_.read();
    if (address == 0xff4d) return key1();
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
    if (address >= 0xc000 && address < 0xe000) {
        wram_[address - 0xc000] = value;
    } else if (address >= 0xe000 && address < 0xfe00) {
        wram_[address - 0xe000] = value;
    } else if (address >= 0xff80 && address < 0xffff) {
        hram_[address - 0xff80] = value;
    } else if (address == 0xff00) {
        joypad_.write(value);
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
