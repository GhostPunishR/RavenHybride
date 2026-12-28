#include "cartridge/cartridge.hpp"

#include <algorithm>
#include <stdexcept>
#include <type_traits>

namespace ravenhybride::cgb {

namespace {
constexpr std::size_t rom_bank_size = 0x4000;
constexpr std::size_t ram_bank_size = 0x2000;

enum class Mapper { rom_only, mbc1, mbc2, mbc3, mbc5 };

struct Layout {
    Mapper mapper{};
    std::size_t ram_size{};
    bool rtc{};
    bool rumble{};
    bool battery{};
};

Layout validate_header(std::span<const std::uint8_t> image) {
    const auto type = image[0x147];
    const auto rom_code = image[0x148];
    const auto ram_code = image[0x149];
    Mapper mapper{};
    switch (type) {
    case 0x00: mapper = Mapper::rom_only; break;
    case 0x01: case 0x02: case 0x03: mapper = Mapper::mbc1; break;
    case 0x05: case 0x06: mapper = Mapper::mbc2; break;
    case 0x0f: case 0x10: case 0x11: case 0x12: case 0x13: mapper = Mapper::mbc3; break;
    case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e:
        mapper = Mapper::mbc5; break;
    default:
        throw std::invalid_argument("Type de cartouche non pris en charge");
    }
    const bool rumble = type >= 0x1c && type <= 0x1e;
    const unsigned max_code = mapper == Mapper::mbc5 ? 8u :
        (mapper == Mapper::rom_only ? 0u : (mapper == Mapper::mbc2 ? 3u : 6u));
    if (rom_code > max_code ||
        image.size() != (Cartridge::rom_size << rom_code))
        throw std::invalid_argument("Taille ROM déclarée incompatible avec le fichier ou le contrôleur");
    std::size_t ram_size = 0;
    if (mapper == Mapper::mbc2) {
        if (ram_code != 0) throw std::invalid_argument("Le MBC2 possède sa propre RAM interne (code RAM 00 exigé)");
    } else if (type == 0x00 || type == 0x01 || type == 0x0f || type == 0x11 || type == 0x19 || type == 0x1c) {
        if (ram_code != 0) throw std::invalid_argument("RAM déclarée pour une cartouche sans RAM");
    } else {
        if (ram_code == 2) ram_size = ram_bank_size;
        else if (ram_code == 3 && (mapper != Mapper::mbc1 || rom_code <= 4)) ram_size = 4 * ram_bank_size;
        else if (mapper == Mapper::mbc5 && !rumble && ram_code == 4) ram_size = 16 * ram_bank_size;
        else if (mapper == Mapper::mbc5 && ram_code == 5) ram_size = 8 * ram_bank_size;
        else throw std::invalid_argument("Taille RAM incompatible avec le contrôleur standard");
    }
    if (image[0x143] != 0x80 && image[0x143] != 0xc0)
        throw std::invalid_argument("En-tête CGB natif exigé (indicateur 80 ou C0)");

    unsigned checksum = 0;
    for (std::size_t address = 0x134; address <= 0x14c; ++address)
        checksum = (checksum - image[address] - 1u) & 0xffu;
    if (checksum != image[0x14d])
        throw std::invalid_argument("Checksum d'en-tête ROM invalide");
    const bool battery = type == 0x03 || type == 0x06 || type == 0x0f || type == 0x10 ||
        type == 0x13 || type == 0x1b || type == 0x1e;
    return {mapper, ram_size, type == 0x0f || type == 0x10, rumble, battery};
}
} // namespace

Cartridge::Cartridge(std::span<const std::uint8_t> image, ImageKind kind) : image_kind_(kind) {
    if (image.size() < rom_size || image.size() > max_rom_size)
        throw std::invalid_argument("Taille ROM hors limites (32 Kio à 8 Mio)");
    if (kind == ImageKind::synthetic) {
        if (image.size() != rom_size)
            throw std::invalid_argument("Une ROM synthétique de 32 Kio est exigée");
    } else {
        const auto layout = validate_header(image);
        if (layout.mapper == Mapper::mbc1) controller_.emplace<Mbc1>();
        else if (layout.mapper == Mapper::mbc2) controller_.emplace<Mbc2>();
        else if (layout.mapper == Mapper::mbc3) controller_.emplace<Mbc3>(layout.rtc);
        else if (layout.mapper == Mapper::mbc5) controller_.emplace<Mbc5>(layout.rumble);
        ram_.resize(layout.ram_size);
        battery_ = layout.battery;
    }
    rom_.assign(image.begin(), image.end());
    for (const auto byte : rom_) rom_fingerprint_ = (rom_fingerprint_ ^ byte) * 1099511628211ull;
}

std::optional<std::size_t> Cartridge::ram_offset(std::uint16_t address) const noexcept {
    if (address < 0xa000 || address >= 0xc000 || ram_.empty()) return std::nullopt;
    std::size_t bank;
    if (const auto* mbc1 = std::get_if<Mbc1>(&controller_); mbc1 && mbc1->ram_enabled())
        bank = mbc1->ram_bank(ram_.size() / ram_bank_size);
    else if (const auto* mbc3 = std::get_if<Mbc3>(&controller_); mbc3 && mbc3->ram_enabled())
        bank = mbc3->ram_selection();
    else if (const auto* mbc5 = std::get_if<Mbc5>(&controller_); mbc5 && mbc5->ram_enabled())
        bank = mbc5->ram_selection();
    else return std::nullopt;
    const auto offset = bank * ram_bank_size + (address & 0x1fffu);
    if (offset >= ram_.size()) return std::nullopt;
    return offset;
}

std::uint8_t Cartridge::read(std::uint16_t address) const noexcept {
    if (address < 0x8000) {
        const auto count = rom_.size() / rom_bank_size;
        std::size_t bank = address / rom_bank_size;
        if (const auto* mbc1 = std::get_if<Mbc1>(&controller_)) bank = mbc1->rom_bank(address, count);
        else if (const auto* mbc2 = std::get_if<Mbc2>(&controller_)) bank = mbc2->rom_bank(address, count);
        else if (const auto* mbc3 = std::get_if<Mbc3>(&controller_)) bank = mbc3->rom_bank(address, count);
        else if (const auto* mbc5 = std::get_if<Mbc5>(&controller_)) bank = mbc5->rom_bank(address, count);
        return rom_[bank * rom_bank_size + (address & 0x3fffu)];
    }
    if (const auto* mbc2 = std::get_if<Mbc2>(&controller_)) return mbc2->read_ram(address);
    if (const auto offset = ram_offset(address)) return ram_[*offset];
    if (address >= 0xa000 && address < 0xc000) {
        if (const auto* mbc3 = std::get_if<Mbc3>(&controller_)) return mbc3->read_rtc();
    }
    return 0xff;
}

void Cartridge::write(std::uint16_t address, std::uint8_t value) noexcept {
    if (auto* mbc2 = std::get_if<Mbc2>(&controller_)) mbc2->write(address, value);
    else if (address < 0x8000) {
        if (auto* mbc1 = std::get_if<Mbc1>(&controller_)) mbc1->write(address, value);
        else if (auto* mbc3 = std::get_if<Mbc3>(&controller_)) mbc3->write(address, value);
        else if (auto* mbc5 = std::get_if<Mbc5>(&controller_)) mbc5->write(address, value);
    } else if (const auto offset = ram_offset(address)) ram_[*offset] = value;
    else if (address >= 0xa000 && address < 0xc000) {
        if (auto* mbc3 = std::get_if<Mbc3>(&controller_)) mbc3->write_rtc(value);
    }
}

void Cartridge::tick(unsigned dots) noexcept {
    if (auto* mbc3 = std::get_if<Mbc3>(&controller_)) mbc3->tick(dots);
}

bool Cartridge::rumble_active() const noexcept {
    const auto* mbc5 = std::get_if<Mbc5>(&controller_);
    return mbc5 && mbc5->rumble_active();
}

std::size_t Cartridge::battery_ram_size() const noexcept {
    if (!battery_) return 0;
    return std::holds_alternative<Mbc2>(controller_) ? Mbc2::ram_size : ram_.size();
}

bool Cartridge::export_battery_ram(std::span<std::uint8_t> output) const noexcept {
    const auto size = battery_ram_size();
    if (size == 0 || output.size() != size) return false;
    if (const auto* mbc2 = std::get_if<Mbc2>(&controller_)) {
        const auto cells = mbc2->ram_cells();
        std::copy(cells.begin(), cells.end(), output.begin());
    } else std::copy(ram_.begin(), ram_.end(), output.begin());
    return true;
}

bool Cartridge::import_battery_ram(std::span<const std::uint8_t> input) noexcept {
    const auto size = battery_ram_size();
    if (size == 0 || input.size() != size) return false;
    if (auto* mbc2 = std::get_if<Mbc2>(&controller_)) mbc2->restore_ram(input.first<Mbc2::ram_size>());
    else std::copy(input.begin(), input.end(), ram_.begin());
    return true;
}

std::size_t Cartridge::battery_rtc_size() const noexcept {
    const auto* mbc3 = std::get_if<Mbc3>(&controller_);
    return battery_ && mbc3 ? mbc3->battery_rtc_size() : 0;
}

bool Cartridge::export_battery_rtc(std::span<std::uint8_t> output) const noexcept {
    const auto* mbc3 = std::get_if<Mbc3>(&controller_);
    return battery_ && mbc3 && mbc3->export_battery_rtc(output);
}

bool Cartridge::import_battery_rtc(std::span<const std::uint8_t> input) noexcept {
    auto* mbc3 = std::get_if<Mbc3>(&controller_);
    return battery_ && mbc3 && mbc3->import_battery_rtc(input);
}

std::array<std::uint8_t, 4> Cartridge::snapshot_header() const noexcept {
    if (image_kind_ == ImageKind::synthetic) return {1, 0xff, 0, 0};
    return {1, rom_[0x147], rom_[0x148], rom_[0x149]};
}

std::size_t Cartridge::snapshot_size() const noexcept {
    const auto mapper_size = std::visit([](const auto& mapper) -> std::size_t {
        if constexpr (std::is_same_v<std::decay_t<decltype(mapper)>, std::monostate>) return 0;
        else return mapper.snapshot_size();
    }, controller_);
    return snapshot_header().size() + mapper_size + ram_.size();
}

bool Cartridge::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size()) return false;
    const auto header = snapshot_header();
    std::copy(header.begin(), header.end(), bytes.begin());
    const auto mapper_bytes = bytes.subspan(header.size(), bytes.size() - header.size() - ram_.size());
    const bool exported = std::visit([mapper_bytes](const auto& mapper) {
        if constexpr (std::is_same_v<std::decay_t<decltype(mapper)>, std::monostate>) return true;
        else return mapper.export_state(mapper_bytes);
    }, controller_);
    if (!exported) return false;
    std::copy(ram_.begin(), ram_.end(), bytes.last(ram_.size()).begin());
    return true;
}

bool Cartridge::import_state(std::span<const std::uint8_t> bytes) noexcept {
    const auto header = snapshot_header();
    if (bytes.size() != snapshot_size() || !std::equal(header.begin(), header.end(), bytes.begin()))
        return false;
    const auto mapper_bytes = bytes.subspan(header.size(), bytes.size() - header.size() - ram_.size());
    const bool imported = std::visit([mapper_bytes](auto& mapper) {
        if constexpr (std::is_same_v<std::decay_t<decltype(mapper)>, std::monostate>) return true;
        else return mapper.import_state(mapper_bytes);
    }, controller_);
    if (!imported) return false;
    const auto ram_bytes = bytes.last(ram_.size());
    std::copy(ram_bytes.begin(), ram_bytes.end(), ram_.begin());
    return true;
}

} // namespace ravenhybride::cgb
