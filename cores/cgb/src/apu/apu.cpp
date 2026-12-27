#include "apu/apu.hpp"

namespace ravenhybride::cgb {

std::uint8_t Apu::read(std::uint16_t address) const noexcept {
    switch (address) {
    case 0xff24: return nr50_;
    case 0xff25: return nr51_;
    case 0xff26: return static_cast<std::uint8_t>(0x70u | (powered_ ? 0x80u : 0u) |
                                                (pulse_.active() ? 1u : 0u));
    case 0xff76: return pulse_.output();
    default: return pulse_.read(address);
    }
}

void Apu::write(std::uint16_t address, std::uint8_t value, bool divider_high) noexcept {
    if (address == 0xff26) {
        const bool on = (value & 0x80u) != 0;
        if (powered_ && !on) *this = Apu{};
        else if (!powered_ && on) {
            powered_ = true;
            skip_edge_ = divider_high;
        }
        return;
    }
    if (!powered_) return;
    switch (address) {
    case 0xff24: nr50_ = value; break;
    case 0xff25: nr51_ = value; break;
    case 0xff76: break; // PCM12 en lecture seule.
    default: pulse_.write(address, value, next_step_); break;
    }
}

void Apu::clock_divider_falling_edge() noexcept {
    if (!powered_) return;
    if (skip_edge_) {
        skip_edge_ = false;
        return;
    }
    if ((next_step_ & 1u) == 0) pulse_.clock_length();
    if (next_step_ == 2 || next_step_ == 6) pulse_.clock_sweep();
    if (next_step_ == 7) pulse_.clock_envelope();
    next_step_ = (next_step_ + 1u) & 7u;
}

} // namespace ravenhybride::cgb
