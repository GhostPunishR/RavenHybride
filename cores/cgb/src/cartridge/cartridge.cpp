#include "cartridge/cartridge.hpp"

#include <algorithm>
#include <stdexcept>

namespace ravenhybride::cgb {

namespace {
void validate_header(std::span<const std::uint8_t> image) {
    if (image[0x147] != 0x00)
        throw std::invalid_argument("Type de cartouche non pris en charge : ROM-only (00) exigé");
    if (image[0x148] != 0x00)
        throw std::invalid_argument("Taille ROM déclarée incompatible avec ROM-only (32 Kio)");
    if (image[0x149] != 0x00)
        throw std::invalid_argument("RAM de cartouche non prise en charge");
    if (image[0x143] != 0x80 && image[0x143] != 0xc0)
        throw std::invalid_argument("En-tête CGB natif exigé (indicateur 80 ou C0)");

    unsigned checksum = 0;
    for (std::size_t address = 0x134; address <= 0x14c; ++address)
        checksum = (checksum - image[address] - 1u) & 0xffu;
    if (checksum != image[0x14d])
        throw std::invalid_argument("Checksum d'en-tête ROM invalide");
}
} // namespace

Cartridge::Cartridge(std::span<const std::uint8_t> image, ImageKind kind) {
    if (image.size() != rom_size)
        throw std::invalid_argument("Une ROM de 32 Kio est exigée");
    if (kind != ImageKind::synthetic) validate_header(image);
    std::copy(image.begin(), image.end(), rom_.begin());
}

std::uint8_t Cartridge::read(std::uint16_t address) const noexcept {
    return address < rom_size ? rom_[address] : 0xff;
}

} // namespace ravenhybride::cgb
