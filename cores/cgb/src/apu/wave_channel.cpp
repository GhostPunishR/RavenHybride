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
    case 0xff1e: return static_cast<std::uint8_t>(0xbfu | (length_enabled_ ? 0x40u : 0u));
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
    case 0xff1b: length_ = 256u - value; break;
    case 0xff1c: volume_code_ = (value >> 5u) & 3u; break;
    case 0xff1d: frequency_ = (frequency_ & 0x700u) | value; break;
    case 0xff1e: {
        frequency_ = (frequency_ & 0xffu) | ((value & 7u) << 8u);
        const bool enable_length = (value & 0x40u) != 0;
        const bool extra_length = !length_enabled_ && enable_length && (next_step & 1u) != 0;
        length_enabled_ = enable_length;
        if (extra_length) clock_length();
        if ((value & 0x80u) != 0) trigger(next_step);
        break;
    }
    default: break;
    }
}

void WaveChannel::trigger(unsigned next_step) noexcept {
    active_ = dac_enabled_;
    if (length_ == 0) length_ = length_enabled_ && (next_step & 1u) != 0 ? 255u : 256u;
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
    if (length_enabled_ && length_ != 0 && --length_ == 0) active_ = false;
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
