#pragma once

#include <cstdint>
#include <stdexcept>

namespace ravenhybride::cgb {

class OamDma {
public:
    explicit OamDma(std::uint8_t initial_page = 0xff) noexcept : page_(initial_page) {}

    [[nodiscard]] std::uint8_t read_register() const noexcept { return page_; }
    [[nodiscard]] bool active() const noexcept { return active_; }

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

    [[nodiscard]] bool blocks(std::uint16_t address) const noexcept {
        if (!active_ || address >= 0xff00) return false;
        if (address >= 0xfe00) return true;
        if (source_ < 0x8000 || (source_ >= 0xa000 && source_ < 0xc000)) return address < 0xc000;
        if (source_ < 0xa000) return address >= 0x8000 && address < 0xa000;
        return address >= 0xc000;
    }

private:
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

} // namespace ravenhybride::cgb
