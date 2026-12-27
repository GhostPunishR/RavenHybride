#include "memory/bus.hpp"

#include <algorithm>
#include <stdexcept>

namespace ravenhybride::cgb {

Bus::Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts)
    : interrupts_(interrupts) {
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
    } else if (address == 0xff0f) {
        interrupts_.set_flags(value);
    } else if (address == 0xffff) {
        interrupts_.set_enable(value);
    } else {
        throw std::runtime_error("Écriture CGB non implémentée");
    }
}

} // namespace ravenhybride::cgb
