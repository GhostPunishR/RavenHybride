#pragma once

#include "cartridge/mbc1.hpp"
#include "cartridge/mbc2.hpp"
#include "cartridge/mbc3.hpp"
#include "cartridge/mbc5.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace ravenhybride::cgb {

class Cartridge {
public:
    static constexpr std::size_t rom_size = 0x8000; // ROM-only et taille minimale.
    static constexpr std::size_t max_rom_size = 0x800000; // MBC5.
    enum class ImageKind { validated, synthetic };

    // Les programmes synthétiques sans en-tête doivent être explicitement identifiés.
    explicit Cartridge(std::span<const std::uint8_t> image, ImageKind kind = ImageKind::validated);

    [[nodiscard]] static constexpr bool handles(std::uint16_t address) noexcept {
        return address < 0x8000 || (address >= 0xa000 && address < 0xc000);
    }

    [[nodiscard]] std::uint8_t read(std::uint16_t address) const noexcept;
    void write(std::uint16_t address, std::uint8_t value) noexcept;
    void tick(unsigned dots) noexcept;
    [[nodiscard]] bool rumble_active() const noexcept;

    // RAM batterie uniquement, sans registre ni RTC. Tampons de taille exacte.
    [[nodiscard]] std::size_t battery_ram_size() const noexcept;
    [[nodiscard]] bool export_battery_ram(std::span<std::uint8_t> output) const noexcept;
    [[nodiscard]] bool import_battery_ram(std::span<const std::uint8_t> input) noexcept;

    // Horloge batterie, distincte de la RAM physique et du latch volatile.
    [[nodiscard]] std::size_t battery_rtc_size() const noexcept;
    [[nodiscard]] bool export_battery_rtc(std::span<std::uint8_t> output) const noexcept;
    [[nodiscard]] bool import_battery_rtc(std::span<const std::uint8_t> input) noexcept;

    // Etat instantané v1, distinct de la persistance batterie. Même géométrie exigée.
    [[nodiscard]] std::uint64_t rom_fingerprint() const noexcept { return rom_fingerprint_; }
    [[nodiscard]] std::size_t snapshot_size() const noexcept;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    [[nodiscard]] std::array<std::uint8_t, 4> snapshot_header() const noexcept;
    [[nodiscard]] std::optional<std::size_t> ram_offset(std::uint16_t address) const noexcept;

    std::vector<std::uint8_t> rom_;
    std::vector<std::uint8_t> ram_;
    std::variant<std::monostate, Mbc1, Mbc2, Mbc3, Mbc5> controller_;
    ImageKind image_kind_;
    bool battery_{};
    std::uint64_t rom_fingerprint_{14695981039346656037ull};
};

} // namespace ravenhybride::cgb
