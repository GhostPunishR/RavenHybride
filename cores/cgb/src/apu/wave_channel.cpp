#include "apu/wave_channel.hpp"

namespace ravenhybride::cgb {

std::size_t WaveChannel::ram_index(std::uint16_t address) const noexcept {
    // Pendant la lecture CGB, CH3 impose l'octet adressé par le CPU.
    return active_ ? position_ / 2u : address - 0xff30u;
}

std::uint8_t WaveChannel::read(std::uint16_t address) const noexcept {
    if (ram_address(address)) return ram_[ram_index(address)];
    switch (address) {
    case 0xff1a: return static_cast<std::uint8_t>(0x7fu | (dac_enabled_ ? 0x80u : 0u));
    case 0xff1b: return 0xff;
    case 0xff1c: return static_cast<std::uint8_t>(0x9fu | (volume_code_ << 5u));
    case 0xff1d: return 0xff;
    case 0xff1e: return static_cast<std::uint8_t>(0xbfu | (length_.enabled() ? 0x40u : 0u));
    default: return 0xff;
    }
}

void WaveChannel::write(std::uint16_t address, std::uint8_t value, unsigned next_step) noexcept {
    if (ram_address(address)) {
        ram_[ram_index(address)] = value;
        return;
    }
    switch (address) {
    case 0xff1a:
        dac_enabled_ = (value & 0x80u) != 0;
        if (!dac_enabled_) {
            active_ = false;
            sample_ = 0;
        }
        break;
    case 0xff1b: length_.load(256u - value); break;
    case 0xff1c: volume_code_ = (value >> 5u) & 3u; break;
    case 0xff1d: frequency_ = (frequency_ & 0x700u) | value; break;
    case 0xff1e: {
        frequency_ = (frequency_ & 0xffu) | ((value & 7u) << 8u);
        if (length_.set_enabled((value & 0x40u) != 0, next_step) && (value & 0x80u) == 0) active_ = false;
        if ((value & 0x80u) != 0) trigger(next_step);
        break;
    }
    default: break;
    }
}

void WaveChannel::trigger(unsigned next_step) noexcept {
    active_ = dac_enabled_;
    length_.reload_if_empty(256, next_step);
    position_ = 0;
    // Le premier échantillon lu est le pas 1, après le délai de référence de RavenCore.
    timer_ = period() + 6u;
}

void WaveChannel::tick(unsigned dots) noexcept {
    if (!active_) return;
    while (dots >= timer_) {
        dots -= timer_;
        timer_ = period();
        position_ = (position_ + 1u) & 31u;
        const auto byte = ram_[position_ / 2u];
        sample_ = static_cast<std::uint8_t>((position_ & 1u) == 0 ? byte >> 4u : byte & 15u);
    }
    timer_ -= dots;
}

void WaveChannel::clock_length() noexcept {
    if (length_.clock()) active_ = false;
}

std::uint8_t WaveChannel::output() const noexcept {
    if (!active_ || volume_code_ == 0) return 0;
    return static_cast<std::uint8_t>(sample_ >> (volume_code_ - 1u));
}

void WaveChannel::reset() noexcept {
    const auto ram = ram_;
    *this = WaveChannel{};
    ram_ = ram; // NR52 n'efface pas la RAM d'onde.
}

} // namespace ravenhybride::cgb
