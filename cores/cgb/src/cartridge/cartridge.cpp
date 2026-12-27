#include "cartridge/cartridge.hpp"

#include <stdexcept>

namespace ravenhybride::cgb {

namespace {
constexpr std::size_t rom_bank_size = 0x4000;
constexpr std::size_t ram_bank_size = 0x2000;

struct Layout {
    bool mbc1{};
    std::size_t ram_size{};
};

Layout validate_header(std::span<const std::uint8_t> image) {
    const auto type = image[0x147];
    const auto rom_code = image[0x148];
    const auto ram_code = image[0x149];
    if (type > 0x03)
        throw std::invalid_argument("Type de cartouche non pris en charge : ROM-only ou MBC1 exigé");
    if (rom_code > 6 || (type == 0 && rom_code != 0) ||
        image.size() != (Cartridge::rom_size << rom_code))
        throw std::invalid_argument("Taille ROM déclarée incompatible avec le fichier ou le contrôleur");
    std::size_t ram_size = 0;
    if (type < 2) {
        if (ram_code != 0) throw std::invalid_argument("RAM déclarée pour une cartouche sans RAM");
    } else {
        if (ram_code == 2) ram_size = ram_bank_size;
        else if (ram_code == 3 && rom_code <= 4) ram_size = 4 * ram_bank_size;
        else throw std::invalid_argument("Taille RAM incompatible avec le MBC1 standard");
    }
    if (image[0x143] != 0x80 && image[0x143] != 0xc0)
        throw std::invalid_argument("En-tête CGB natif exigé (indicateur 80 ou C0)");

    unsigned checksum = 0;
    for (std::size_t address = 0x134; address <= 0x14c; ++address)
        checksum = (checksum - image[address] - 1u) & 0xffu;
    if (checksum != image[0x14d])
        throw std::invalid_argument("Checksum d'en-tête ROM invalide");
    return {type != 0, ram_size};
}
} // namespace

Cartridge::Cartridge(std::span<const std::uint8_t> image, ImageKind kind) {
    if (image.size() < rom_size || image.size() > max_rom_size)
        throw std::invalid_argument("Taille ROM hors limites (32 Kio à 2 Mio)");
    if (kind == ImageKind::synthetic) {
        if (image.size() != rom_size)
            throw std::invalid_argument("Une ROM synthétique de 32 Kio est exigée");
    } else {
        const auto layout = validate_header(image);
        if (layout.mbc1) mbc1_.emplace();
        ram_.resize(layout.ram_size);
    }
    rom_.assign(image.begin(), image.end());
}

bool Cartridge::ram_accessible(std::uint16_t address) const noexcept {
    return address >= 0xa000 && address < 0xc000 && mbc1_ && mbc1_->ram_enabled() && !ram_.empty();
}

std::size_t Cartridge::ram_offset(std::uint16_t address) const noexcept {
    return mbc1_->ram_bank(ram_.size() / ram_bank_size) * ram_bank_size + (address & 0x1fffu);
}

std::uint8_t Cartridge::read(std::uint16_t address) const noexcept {
    if (address < 0x8000) {
        if (!mbc1_) return rom_[address];
        const auto bank = mbc1_->rom_bank(address, rom_.size() / rom_bank_size);
        return rom_[bank * rom_bank_size + (address & 0x3fffu)];
    }
    return ram_accessible(address) ? ram_[ram_offset(address)] : 0xff;
}

void Cartridge::write(std::uint16_t address, std::uint8_t value) noexcept {
    if (mbc1_ && address < 0x8000) mbc1_->write(address, value);
    else if (ram_accessible(address)) ram_[ram_offset(address)] = value;
}

} // namespace ravenhybride::cgb
