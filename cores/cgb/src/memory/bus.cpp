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
    if (address >= 0xfe00 && address < 0xfea0) return oam_[address - 0xfe00];
    if (address >= 0xff80 && address < 0xffff) return hram_[address - 0xff80];
    if (address == 0xff00) return joypad_.read();
    if (address == 0xff04) return timer_.read_div();
    if (address == 0xff05) return timer_.read_tima();
    if (address == 0xff06) return timer_.read_tma();
    if (address == 0xff07) return timer_.read_tac();
    if (address == 0xff46) return oam_dma_.read_register();
    if (address >= 0xff51 && address <= 0xff54) return 0xff;
    if (address == 0xff55) return vram_dma_.status();
    if (address == 0xff68) return bg_palette_.read_index();
    if (address == 0xff69) return bg_palette_.read_data();
    if (address == 0xff6a) return obj_palette_.read_index();
    if (address == 0xff6b) return obj_palette_.read_data();
    if (address == 0xff4d) return key1();
    if (address == 0xff4f) return static_cast<std::uint8_t>(0xfe | vbk_);
    if (address == 0xff70) return static_cast<std::uint8_t>(0xf8 | svbk_);
    if (address == 0xff0f) return interrupts_.flags();
    if (address == 0xffff) return interrupts_.enable();
    throw std::runtime_error("Lecture CGB non implémentée");
}

void Bus::tick_vram_dma(unsigned dots) {
    vram_dma_.tick(dots, [this](std::uint16_t address) { return peek(address); },
        [this](unsigned offset, std::uint8_t value) { vram_[vbk_][offset] = value; });
}

void Bus::tick_mcycle(bool halted) {
    ++mcycles_;
    const auto dots = dots_per_mcycle();
    dots_ += dots;
    timer_.tick_mcycle();
    oam_dma_.tick_mcycle([this](std::uint16_t address) { return peek(address); },
        [this](unsigned index, std::uint8_t value) { oam_[index] = value; });
    if (!halted || general_dma_blocked()) tick_vram_dma(dots);
}

void Bus::idle_mcycle() { tick_mcycle(false); }
void Bus::idle_halted_mcycle() { tick_mcycle(true); }

void Bus::wait_for_dma() {
    while (dma_blocked()) idle_mcycle();
}

std::uint8_t Bus::read_mcycle(std::uint16_t address) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    if (blocked || oam_dma_.blocks(address)) return 0xff;
    return peek(address);
}

void Bus::write_mcycle(std::uint16_t address, std::uint8_t value) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    if (blocked || oam_dma_.blocks(address)) return;
    if (address >= 0x8000 && address < 0xa000) {
        vram_[vbk_][address - 0x8000] = value;
    } else if (address >= 0xc000 && address < 0xfe00) {
        wram_[wram_offset(address)] = value;
    } else if (address >= 0xfe00 && address < 0xfea0) {
        oam_[address - 0xfe00] = value;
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
    } else if (address == 0xff46) {
        oam_dma_.start(value);
    } else if (address >= 0xff51 && address <= 0xff54) {
        vram_dma_.write_address(address, value);
    } else if (address == 0xff55) {
        vram_dma_.start(value);
    } else if (address == 0xff68) {
        bg_palette_.write_index(value);
    } else if (address == 0xff69) {
        bg_palette_.write_data(value);
    } else if (address == 0xff6a) {
        obj_palette_.write_index(value);
    } else if (address == 0xff6b) {
        obj_palette_.write_data(value);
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

void Bus::advance_speed_switch() {
    if (!speed_switching()) return;
    const auto dots = dots_per_mcycle();
    dots_ += dots;
    tick_vram_dma(dots);
    if (--switch_remaining_ == 0) double_speed_ = !double_speed_;
}

} // namespace ravenhybride::cgb
