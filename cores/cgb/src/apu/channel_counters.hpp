#pragma once

#include <cstdint>

namespace ravenhybride::cgb {

// Longueur commune aux quatre canaux, cadencée par DIV-APU.
// Le canal choisit la recharge (64 ou 256) et interprète l'expiration.
class LengthCounter {
public:
    void load(unsigned value) noexcept { remaining_ = value; }
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }

    [[nodiscard]] bool set_enabled(bool enabled, unsigned next_step) noexcept {
        // Révision CGB tardive : activation entre deux tops de longueur.
        const bool extra = !enabled_ && enabled && (next_step & 1u) != 0;
        enabled_ = enabled;
        return extra && clock();
    }

    void reload_if_empty(unsigned maximum, unsigned next_step) noexcept {
        if (remaining_ == 0) remaining_ = maximum - (enabled_ && (next_step & 1u) != 0 ? 1u : 0u);
    }

    [[nodiscard]] bool clock() noexcept {
        return enabled_ && remaining_ != 0 && --remaining_ == 0;
    }

private:
    unsigned remaining_{};
    bool enabled_{};
};

// Enveloppe numérique des canaux Pulse et Noise, sans modifier le registre écrit.
class VolumeEnvelope {
public:
    [[nodiscard]] std::uint8_t read() const noexcept { return reg_; }
    void write(std::uint8_t value) noexcept { reg_ = value; }
    [[nodiscard]] bool dac_enabled() const noexcept { return (reg_ & 0xf8u) != 0; }
    [[nodiscard]] std::uint8_t volume() const noexcept { return volume_; }

    void initialize_depleted(std::uint8_t value) noexcept {
        reg_ = value;
        volume_ = 0;
        timer_ = reload();
    }

    void trigger(unsigned next_step) noexcept {
        volume_ = static_cast<std::uint8_t>(reg_ >> 4u);
        timer_ = reload() + (next_step == 7 ? 1u : 0u);
    }

    void clock() noexcept {
        if (timer_ == 0 || --timer_ != 0) return;
        timer_ = reload();
        if ((reg_ & 7u) == 0) return;
        if ((reg_ & 8u) != 0) {
            if (volume_ < 15) ++volume_;
        } else if (volume_ != 0) {
            --volume_;
        }
    }

private:
    [[nodiscard]] unsigned reload() const noexcept {
        const unsigned pace = reg_ & 7u;
        return pace == 0 ? 8u : pace;
    }

    std::uint8_t reg_{}, volume_{};
    unsigned timer_{};
};

} // namespace ravenhybride::cgb
