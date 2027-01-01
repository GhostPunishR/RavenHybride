#pragma once

#include "interrupts/interrupt_controller.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Port CGB natif, sans câble connecté à l'horloge interne.
class SerialPort {
public:
    explicit SerialPort(InterruptController& interrupts) noexcept : interrupts_(interrupts) {}

    [[nodiscard]] std::uint8_t read_data() const noexcept { return data_; }
    [[nodiscard]] std::uint8_t read_control() const noexcept { return control_ | 0x7c; }
    void write_data(std::uint8_t value) noexcept { data_ = value; }
    void write_control(std::uint8_t value) noexcept {
        control_ = value & 0x83;
        remaining_ = (control_ & 0x80) != 0 ? 8 : 0;
    }

    // Horloge libre : 128 M-cycles ou 4 en mode rapide, quelle que soit KEY1.
    void tick_mcycle(std::uint64_t clock_mcycles) noexcept {
        if ((control_ & 0x81) != 0x81) return;
        const unsigned period = (control_ & 2) != 0 ? 4u : 128u;
        if ((clock_mcycles & (period - 1)) == 0) shift_bit(true);
    }

    [[nodiscard]] bool outgoing_bit_high() const noexcept { return (data_ & 0x80) != 0; }
    void clock_external_bit(bool incoming_high) noexcept {
        if ((control_ & 0x81) == 0x80) shift_bit(incoming_high);
    }

    // La phase d'horloge découle des M-cycles du bus, pas de DIV.
    static constexpr std::size_t snapshot_size = 4;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        bytes[1] = data_;
        bytes[2] = control_;
        bytes[3] = remaining_;
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1 || (bytes[2] & 0x7c) != 0 ||
            bytes[3] > 8 || ((bytes[2] & 0x80) != 0) != (bytes[3] != 0)) return false;
        data_ = bytes[1];
        control_ = bytes[2];
        remaining_ = bytes[3];
        return true;
    }

private:
    void shift_bit(bool incoming_high) noexcept {
        data_ = static_cast<std::uint8_t>((static_cast<unsigned>(data_) << 1) | (incoming_high ? 1u : 0u));
        if (--remaining_ == 0) {
            control_ &= 3;
            interrupts_.request(0x08);
        }
    }

    InterruptController& interrupts_;
    std::uint8_t data_{};
    std::uint8_t control_{};
    std::uint8_t remaining_{};
};

} // namespace ravenhybride::cgb
