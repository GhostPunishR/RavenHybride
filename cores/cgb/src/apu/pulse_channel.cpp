#include "apu/pulse_channel.hpp"

#include <array>

namespace ravenhybride::cgb {

namespace {
constexpr unsigned timer_pace(unsigned pace) noexcept { return pace == 0 ? 8u : pace; }
}

void PulseChannel::initialize_post_boot() noexcept {
    duty_ = 2;
    sample_duty_ = 2;
    length_.load(1);
    envelope_.initialize_depleted(0xf3);
    active_ = true;
    first_sample_ = false;
}

std::uint8_t PulseChannel::read(Register reg) const noexcept {
    switch (reg) {
    case Register::sweep: return has_sweep_ ? static_cast<std::uint8_t>(0x80u | sweep_) : 0xff;
    case Register::duty: return static_cast<std::uint8_t>(0x3fu | (duty_ << 6u));
    case Register::envelope: return envelope_.read();
    case Register::period_low: return 0xff;
    case Register::control: return static_cast<std::uint8_t>(0xbfu | (length_.enabled() ? 0x40u : 0u));
    default: return 0xff;
    }
}

void PulseChannel::write(Register reg, std::uint8_t value, unsigned next_step) noexcept {
    switch (reg) {
    case Register::sweep:
        if (!has_sweep_) break;
        if (negate_used_ && (sweep_ & 8u) != 0 && (value & 8u) == 0) active_ = false;
        sweep_ = value & 0x7fu;
        break;
    case Register::duty:
        duty_ = static_cast<std::uint8_t>(value >> 6u);
        length_.load(64u - (value & 0x3fu));
        break;
    case Register::envelope:
        envelope_.write(value);
        if (!envelope_.dac_enabled()) active_ = false;
        break;
    case Register::period_low:
        frequency_ = (frequency_ & 0x700u) | value;
        break;
    case Register::control: {
        frequency_ = (frequency_ & 0xffu) | ((value & 7u) << 8u);
        if (length_.set_enabled((value & 0x40u) != 0, next_step) && (value & 0x80u) == 0) active_ = false;
        if ((value & 0x80u) != 0) trigger(next_step);
        break;
    }
    default: break;
    }
}

void PulseChannel::trigger(unsigned next_step) noexcept {
    const bool playing = active_;
    active_ = envelope_.dac_enabled();
    length_.reload_if_empty(64, next_step);
    // Délais de référence de RavenCore, position conservée au redéclenchement.
    timer_ = (period() + (playing ? 4u : 8u)) | (timer_ & 3u);
    envelope_.trigger(next_step);
    if (!has_sweep_) return;
    shadow_ = frequency_;
    sweep_timer_ = timer_pace(sweep_ >> 4u);
    sweep_enabled_ = (sweep_ & 0x77u) != 0;
    negate_used_ = false;
    if ((sweep_ & 7u) != 0) static_cast<void>(sweep_frequency());
}

void PulseChannel::tick(unsigned dots) noexcept {
    if (!active_) return;
    while (dots >= timer_) {
        dots -= timer_;
        timer_ = period();
        position_ = (position_ + 1u) & 7u;
        sample_duty_ = duty_;
        first_sample_ = false;
    }
    timer_ -= dots;
}

std::uint8_t PulseChannel::output() const noexcept {
    // Bit n : niveau du pas n pour les quatre rapports cycliques.
    constexpr std::array<unsigned, 4> patterns{0x80, 0x81, 0xe1, 0x7e};
    return active_ && !first_sample_ && (patterns[sample_duty_] & (1u << position_)) != 0
        ? envelope_.volume() : 0;
}

void PulseChannel::clock_length() noexcept {
    if (length_.clock()) active_ = false;
}

void PulseChannel::clock_envelope() noexcept {
    if (active_) envelope_.clock();
}

unsigned PulseChannel::sweep_frequency() noexcept {
    const unsigned delta = shadow_ >> (sweep_ & 7u);
    const bool subtract = (sweep_ & 8u) != 0;
    if (subtract) negate_used_ = true;
    const unsigned next = subtract ? shadow_ - delta : shadow_ + delta;
    if (next > 2047) active_ = false;
    return next;
}

void PulseChannel::clock_sweep() noexcept {
    if (!has_sweep_ || !sweep_enabled_ || --sweep_timer_ != 0) return;
    const unsigned pace = sweep_ >> 4u;
    sweep_timer_ = timer_pace(pace);
    if (pace == 0) return;
    const auto next = sweep_frequency();
    if (next <= 2047 && (sweep_ & 7u) != 0) {
        shadow_ = frequency_ = next;
        static_cast<void>(sweep_frequency());
    }
}

} // namespace ravenhybride::cgb
