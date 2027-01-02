#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace corvuscore::cgb {

class OamDma {
public:
    explicit OamDma(std::uint8_t initial_page = 0xff) noexcept : page_(initial_page) {}

    [[nodiscard]] std::uint8_t read_register() const noexcept { return page_; }
    [[nodiscard]] bool active() const noexcept { return active_; }

    [[nodiscard]] unsigned transferred_bytes() const noexcept { return index_; }

    void start(std::uint8_t page) {
        if (page >= 0xe0)
            throw std::runtime_error("Source OAM DMA CGB non implémentée");
        page_ = page;
        pending_ = true;
        startup_ = true;
    }

    // Le DMA précédent continue pendant le M-cycle de préparation du suivant.
    template<class Read, class Write>
    void tick_mcycle(Read read, Write write) {
        if (pending_) {
            if (startup_) {
                startup_ = false;
                copy_byte(read, write);
                return;
            }
            pending_ = false;
            active_ = true;
            source_ = static_cast<std::uint16_t>(static_cast<unsigned>(page_) << 8);
            index_ = 0;
        }
        copy_byte(read, write);
    }

    [[nodiscard]] bool source_on_cartridge_bus() const noexcept {
        return on_cartridge_bus(source_);
    }

    [[nodiscard]] bool blocks(std::uint16_t address) const noexcept {
        if (!active_ || address >= 0xff00) return false;
        if (address >= 0xfe00) return true;
        if (source_on_cartridge_bus()) return on_cartridge_bus(address);
        if (source_ < 0xa000) return address >= 0x8000 && address < 0xa000;
        return address >= 0xc000;
    }

    static constexpr std::size_t snapshot_size = 6;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = page_;
        bytes[2] = static_cast<std::uint8_t>(source_);
        bytes[3] = static_cast<std::uint8_t>(source_ >> 8);
        bytes[4] = static_cast<std::uint8_t>(index_);
        bytes[5] = static_cast<std::uint8_t>((pending_ ? 1u : 0u) |
            (startup_ ? 2u : 0u) | (active_ ? 4u : 0u));
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || bytes[2] != 0 ||
            bytes[3] >= 0xe0 || bytes[4] > 160 || bytes[5] > 7) return false;
        const bool pending = (bytes[5] & 1u) != 0;
        const bool startup = (bytes[5] & 2u) != 0;
        const bool active = (bytes[5] & 4u) != 0;
        if ((startup && !pending) || ((pending || active) && bytes[1] >= 0xe0) ||
            (active && (bytes[4] == 0 || bytes[4] == 160)) ||
            (!active && bytes[4] != 0 && bytes[4] != 160) ||
            (active && !pending && bytes[1] != bytes[3])) return false;
        page_ = bytes[1];
        source_ = static_cast<std::uint16_t>(static_cast<unsigned>(bytes[3]) << 8);
        index_ = bytes[4];
        pending_ = pending; startup_ = startup; active_ = active;
        return true;
    }

private:
    [[nodiscard]] static constexpr bool on_cartridge_bus(std::uint16_t address) noexcept {
        return address < 0x8000 || (address >= 0xa000 && address < 0xc000);
    }

    template<class Read, class Write>
    void copy_byte(Read read, Write write) {
        if (!active_) return;
        write(index_, read(static_cast<std::uint16_t>(source_ + index_)));
        if (++index_ == 160) active_ = false;
    }

    std::uint16_t source_{};
    unsigned index_{};
    std::uint8_t page_{0xff};
    bool pending_{};
    bool startup_{};
    bool active_{};
};

} // namespace corvuscore::cgb
