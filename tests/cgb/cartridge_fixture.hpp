#pragma once

#include "cartridge/cartridge.hpp"

#include <algorithm>
#include <vector>

namespace ravenhybride::cgb::test {

using Rom = std::vector<std::uint8_t>;

inline void seal_header(Rom& rom) {
    unsigned sum = 0;
    for (std::size_t i = 0x134; i <= 0x14c; ++i) sum += rom[i] + 1u;
    rom[0x14d] = static_cast<std::uint8_t>(0u - sum);
}

// Chaque banque contient son numéro, sauf les champs nécessaires de l'en-tête.
inline Rom banked_rom(unsigned code, std::uint8_t type, std::uint8_t ram_code) {
    Rom rom(Cartridge::rom_size << code);
    for (std::size_t bank = 0; bank < rom.size() / 0x4000; ++bank)
        std::fill_n(rom.data() + bank * 0x4000, 0x4000, static_cast<std::uint8_t>(bank));
    rom[0x143] = 0x80;
    rom[0x147] = type;
    rom[0x148] = static_cast<std::uint8_t>(code);
    rom[0x149] = ram_code;
    seal_header(rom);
    return rom;
}

} // namespace ravenhybride::cgb::test
