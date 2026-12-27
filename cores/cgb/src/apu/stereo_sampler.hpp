#pragma once

#include "apu/high_pass_filter.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace ravenhybride::cgb {

class StereoSampler {
public:
    static constexpr std::int64_t dot_rate = 4194304;
    static constexpr std::int64_t sample_rate = 48000;
    static constexpr std::size_t capacity = 1024;

    // Un dot vaut sample_rate unités de phase ; un échantillon dure dot_rate unités.
    // Fractionner le dot qui traverse une frontière évite toute dérive temporelle.
    void advance(FilteredStereoLevel level, unsigned dots) noexcept {
        auto remaining = static_cast<std::int64_t>(dots) * sample_rate;
        while (remaining > 0) {
            const auto part = std::min(remaining, dot_rate - phase_);
            sum_.left += level.left * part;
            sum_.right += level.right * part;
            phase_ += part;
            remaining -= part;
            if (phase_ == dot_rate) {
                push({sum_.left / dot_rate, sum_.right / dot_rate});
                sum_ = {};
                phase_ = 0;
            }
        }
    }

    // Retire les échantillons complets dans l'ordre chronologique, sans avancer le temps.
    [[nodiscard]] std::size_t read(std::span<FilteredStereoLevel> output) noexcept {
        const auto count = std::min(output.size(), size_);
        for (std::size_t i = 0; i < count; ++i) {
            output[i] = buffer_[head_];
            head_ = (head_ + 1) % capacity;
        }
        size_ -= count;
        return count;
    }

    [[nodiscard]] std::uint64_t dropped() const noexcept { return dropped_; }

private:
    void push(FilteredStereoLevel sample) noexcept {
        if (size_ == capacity) {
            head_ = (head_ + 1) % capacity;
            --size_;
            ++dropped_;
        }
        buffer_[(head_ + size_) % capacity] = sample;
        ++size_;
    }

    std::array<FilteredStereoLevel, capacity> buffer_{};
    std::size_t head_{}, size_{};
    std::uint64_t dropped_{};
    std::int64_t phase_{};
    FilteredStereoLevel sum_{};
};

} // namespace ravenhybride::cgb
