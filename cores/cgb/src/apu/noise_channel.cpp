#include "apu/noise_channel.hpp"

namespace ravenhybride::cgb {

std::uint8_t NoiseChannel::read(std::uint16_t address) const noexcept {
    switch (address) {
    case 0xff20: return 0xff;
    case 0xff21: return envelope_.read();
    case 0xff22: return polynomial_;
    case 0xff23: return static_cast<std::uint8_t>(0xbfu | (length_.enabled() ? 0x40u : 0u));
    default: return 0xff;
    }
}

void NoiseChannel::write(std::uint16_t address, std::uint8_t value, unsigned next_step) noexcept {
    switch (address) {
    case 0xff20: length_.load(64u - (value & 0x3fu)); break;
    case 0xff21:
        envelope_.write(value);
        if (!envelope_.dac_enabled()) active_ = false;
        break;
    case 0xff22: polynomial_ = value; break;
    case 0xff23:
        if (length_.set_enabled((value & 0x40u) != 0, next_step) && (value & 0x80u) == 0) active_ = false;
        if ((value & 0x80u) != 0) trigger(next_step);
        break;
    default: break;
    }
}

unsigned NoiseChannel::period() const noexcept {
    const unsigned divisor = polynomial_ & 7u;
    return (divisor == 0 ? 8u : 16u * divisor) << (polynomial_ >> 4u);
}

void NoiseChannel::trigger(unsigned next_step) noexcept {
    const bool playing = active_;
    active_ = envelope_.dac_enabled();
    length_.reload_if_empty(64, next_step);
    envelope_.trigger(next_step);
    lfsr_ = 0;
    // Délais de référence RavenCore : un M-cycle au départ, deux au retrigger.
    timer_ = period() + (playing ? 8u : 4u);
}

void NoiseChannel::shift_lfsr() noexcept {
    // Représentation directe XNOR : les quinze bits partent de zéro.
    const unsigned feedback = ((lfsr_ ^ (lfsr_ >> 1u)) & 1u) ^ 1u;
    unsigned next = (lfsr_ >> 1u) | (feedback << 14u);
    if ((polynomial_ & 8u) != 0) next = (next & ~(1u << 6u)) | (feedback << 6u);
    lfsr_ = static_cast<std::uint16_t>(next);
}

void NoiseChannel::tick(unsigned dots) noexcept {
    if (!active_) return;
    while (dots >= timer_) {
        dots -= timer_;
        timer_ = period();
        // Décalages 14 et 15 : compteur actif, horloge du LFSR coupée.
        if ((polynomial_ >> 4u) < 14) shift_lfsr();
    }
    timer_ -= dots;
}

std::uint8_t NoiseChannel::output() const noexcept {
    return active_ && (lfsr_ & 1u) != 0 ? envelope_.volume() : 0;
}

bool NoiseChannel::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = active_ ? 1 : 0;
    bytes[2] = polynomial_;
    bytes[3] = static_cast<std::uint8_t>(lfsr_);
    bytes[4] = static_cast<std::uint8_t>(lfsr_ >> 8);
    for (unsigned i = 0; i < 4; ++i)
        bytes[5 + i] = static_cast<std::uint8_t>(static_cast<std::uint32_t>(timer_) >> (8u * i));
    return length_.export_state(bytes.subspan(9, LengthCounter::snapshot_size)) &&
           envelope_.export_state(bytes.last(VolumeEnvelope::snapshot_size));
}

bool NoiseChannel::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size || bytes[0] != 1 || bytes[1] > 1 || bytes[4] > 0x7f)
        return false;
    const bool active = bytes[1] != 0;
    std::uint32_t timer = 0;
    for (unsigned i = 0; i < 4; ++i)
        timer |= static_cast<std::uint32_t>(bytes[5 + i]) << (8u * i);
    // La période maximale est 112 << 15, augmentée de huit dots au retrigger.
    // NR43 peut changer sans recharger le timer ni modifier les quinze bits du LFSR.
    if (timer == 0 || timer > (112u << 15u) + 8u) return false;
    LengthCounter length;
    VolumeEnvelope envelope;
    if (!length.import_state(bytes.subspan(9, LengthCounter::snapshot_size), 64) ||
        !envelope.import_state(bytes.last(VolumeEnvelope::snapshot_size)) ||
        (active && (!envelope.dac_enabled() || !envelope.started() || length.remaining() == 0)))
        return false;
    length_ = length;
    envelope_ = envelope;
    active_ = active;
    polynomial_ = bytes[2];
    lfsr_ = static_cast<std::uint16_t>(bytes[3] | (static_cast<unsigned>(bytes[4]) << 8u));
    timer_ = timer;
    return true;
}

} // namespace ravenhybride::cgb
