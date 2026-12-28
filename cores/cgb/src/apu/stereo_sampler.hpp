#pragma once

#include "apu/high_pass_filter.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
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

    [[nodiscard]] bool matches_dots(std::uint64_t dots) const noexcept {
        constexpr auto clock = static_cast<std::uint64_t>(dot_rate);
        return static_cast<std::uint64_t>(phase_) == (dots % clock) * static_cast<std::uint64_t>(sample_rate) % clock;
    }

    static constexpr std::size_t snapshot_size = 31 + 16 * capacity;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept {
        if (bytes.size() != snapshot_size) return false;
        bytes[0] = 1;
        encode(bytes.subspan(1, 4), static_cast<std::uint64_t>(phase_));
        encode_level(bytes.subspan(5, 16), sum_);
        encode(bytes.subspan(21, 2), size_);
        encode(bytes.subspan(23, 8), dropped_);
        for (std::size_t i = 0; i < capacity; ++i) {
            const auto sample = i < size_ ? buffer_[(head_ + i) % capacity] : FilteredStereoLevel{};
            encode_level(bytes.subspan(31 + 16 * i, 16), sample);
        }
        return true;
    }

    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept {
        if (bytes.size() != snapshot_size || bytes[0] != 1) return false;
        const auto phase = static_cast<std::int64_t>(decode(bytes.subspan(1, 4)));
        const auto sum = decode_level(bytes.subspan(5, 16));
        const auto size = static_cast<std::size_t>(decode(bytes.subspan(21, 2)));
        if (phase >= dot_rate || phase % phase_unit != 0 || size > capacity ||
            !bounded(sum, level_limit * phase) ||
            sum.left % phase_unit != 0 || sum.right % phase_unit != 0) return false;

        std::array<FilteredStereoLevel, capacity> buffer{};
        for (std::size_t i = 0; i < capacity; ++i) {
            const auto sample = decode_level(bytes.subspan(31 + 16 * i, 16));
            if (i < size ? !bounded(sample, level_limit) : sample != FilteredStereoLevel{}) return false;
            buffer[i] = sample;
        }
        // La FIFO est sérialisée en ordre logique, sans position physique ni données périmées.
        buffer_ = buffer;
        head_ = 0;
        size_ = size;
        dropped_ = decode(bytes.subspan(23, 8));
        phase_ = phase;
        sum_ = sum;
        return true;
    }

private:
    static constexpr auto phase_unit = std::gcd(dot_rate, sample_rate);
    static constexpr auto level_limit = 960 * FilteredStereoLevel::scale;

    [[nodiscard]] static bool bounded(FilteredStereoLevel value, std::int64_t limit) noexcept {
        return value.left >= -limit && value.left <= limit &&
               value.right >= -limit && value.right <= limit;
    }

    static void encode(std::span<std::uint8_t> bytes, std::uint64_t value) noexcept {
        for (std::size_t i = 0; i < bytes.size(); ++i)
            bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
    }

    [[nodiscard]] static std::uint64_t decode(std::span<const std::uint8_t> bytes) noexcept {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            value |= static_cast<std::uint64_t>(bytes[i]) << (8 * i);
        return value;
    }

    static void encode_level(std::span<std::uint8_t> bytes, FilteredStereoLevel level) noexcept {
        encode(bytes.first(8), static_cast<std::uint64_t>(level.left));
        encode(bytes.subspan(8), static_cast<std::uint64_t>(level.right));
    }

    [[nodiscard]] static FilteredStereoLevel decode_level(std::span<const std::uint8_t> bytes) noexcept {
        return {static_cast<std::int64_t>(decode(bytes.first(8))),
                static_cast<std::int64_t>(decode(bytes.subspan(8)))};
    }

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
