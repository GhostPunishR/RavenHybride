#include "ravenhybride/cgb.h"

#include "machine/machine.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <stdexcept>

using namespace ravenhybride::cgb;

struct raven_cgb_handle {
    explicit raven_cgb_handle(std::span<const uint8_t> rom) : machine(rom) {}
    Machine machine;
    bool faulted{};
};

namespace {
static_assert(RAVEN_CGB_WIDTH == ScanlineRenderer::width && RAVEN_CGB_HEIGHT == ScanlineRenderer::height);
static_assert(RAVEN_CGB_AUDIO_RATE == Bus::audio_sample_rate);

raven_cgb_status ready(const raven_cgb_handle* handle) noexcept {
    if (!handle) return RAVEN_CGB_INVALID_ARGUMENT;
    return handle->faulted ? RAVEN_CGB_FAULT : RAVEN_CGB_OK;
}

int16_t pcm16(std::int64_t sample) noexcept {
    // Réserver la marge des transitoires du filtre : ±960 unités DAC.
    constexpr auto peak = 960 * FilteredStereoLevel::scale;
    return static_cast<int16_t>(std::clamp(sample, -peak, peak) * 32767 / peak);
}

std::size_t blob_size(const raven_cgb_handle& handle, uint32_t kind) noexcept {
    switch (kind) {
    case RAVEN_CGB_STATE: return handle.machine.snapshot_size();
    case RAVEN_CGB_BATTERY_RAM: return handle.machine.bus().battery_ram_size();
    case RAVEN_CGB_BATTERY_RTC: return handle.machine.bus().battery_rtc_size();
    default: return 0;
    }
}
}

uint32_t raven_cgb_abi_version(void) noexcept { return RAVEN_CGB_ABI_VERSION; }

raven_cgb_status raven_cgb_create(const uint8_t* rom, uint32_t size,
                                   raven_cgb_handle** out_handle) noexcept {
    if (!out_handle) return RAVEN_CGB_INVALID_ARGUMENT;
    *out_handle = nullptr;
    if (!rom) return RAVEN_CGB_INVALID_ARGUMENT;
    if (size < Cartridge::rom_size || size > Cartridge::max_rom_size) return RAVEN_CGB_INVALID_DATA;
    try {
        *out_handle = new raven_cgb_handle(std::span{rom, size});
        return RAVEN_CGB_OK;
    } catch (const std::invalid_argument&) {
        return RAVEN_CGB_INVALID_DATA;
    } catch (const std::bad_alloc&) {
        return RAVEN_CGB_NO_MEMORY;
    } catch (...) {
        return RAVEN_CGB_FAULT;
    }
}

void raven_cgb_destroy(raven_cgb_handle* handle) noexcept { delete handle; }

raven_cgb_status raven_cgb_run_frame(raven_cgb_handle* handle, uint32_t max_steps,
                                      uint32_t* out_steps) noexcept {
    if (!out_steps) return RAVEN_CGB_INVALID_ARGUMENT;
    *out_steps = 0;
    if (max_steps == 0 || max_steps > RAVEN_CGB_MAX_STEPS) return RAVEN_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != RAVEN_CGB_OK) return status;
    auto& machine = handle->machine;
    const auto frame = machine.bus().frames();
    try {
        while (*out_steps < max_steps) {
            const auto before = machine.bus().dots();
            (void)machine.step();
            ++*out_steps;
            if (machine.bus().frames() != frame) return RAVEN_CGB_OK;
            if (machine.cpu_state().stopped && machine.bus().dots() == before) return RAVEN_CGB_STOPPED;
        }
    } catch (...) {
        // Une instruction interrompue par une exception peut avoir avancé le matériel.
        handle->faulted = true;
        return RAVEN_CGB_FAULT;
    }
    return RAVEN_CGB_LIMIT_REACHED;
}

raven_cgb_status raven_cgb_set_buttons(raven_cgb_handle* handle, uint8_t pressed) noexcept {
    if (const auto status = ready(handle); status != RAVEN_CGB_OK) return status;
    handle->machine.bus().set_buttons(pressed);
    return RAVEN_CGB_OK;
}

raven_cgb_status raven_cgb_copy_video(const raven_cgb_handle* handle, uint16_t* pixels,
                                       uint32_t count) noexcept {
    if (!pixels || count != RAVEN_CGB_PIXELS) return RAVEN_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != RAVEN_CGB_OK) return status;
    const auto& framebuffer = handle->machine.bus().framebuffer();
    std::ranges::copy(framebuffer, pixels);
    return RAVEN_CGB_OK;
}

raven_cgb_status raven_cgb_read_audio(raven_cgb_handle* handle, int16_t* stereo,
                                       uint32_t capacity_frames, uint32_t* out_frames) noexcept {
    if (!out_frames) return RAVEN_CGB_INVALID_ARGUMENT;
    *out_frames = 0;
    if (!stereo && capacity_frames != 0) return RAVEN_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != RAVEN_CGB_OK) return status;
    std::array<FilteredStereoLevel, 128> batch{};
    while (*out_frames < capacity_frames) {
        const auto count = handle->machine.bus().read_audio_samples(
            std::span{batch}.first(std::min<std::size_t>(batch.size(), capacity_frames - *out_frames)));
        if (count == 0) break;
        for (std::size_t i = 0; i < count; ++i) {
            *stereo++ = pcm16(batch[i].left);
            *stereo++ = pcm16(batch[i].right);
        }
        *out_frames += static_cast<uint32_t>(count);
    }
    return RAVEN_CGB_OK;
}

uint32_t raven_cgb_blob_size(const raven_cgb_handle* handle, uint32_t kind) noexcept {
    return handle ? static_cast<uint32_t>(blob_size(*handle, kind)) : 0;
}

raven_cgb_status raven_cgb_read_blob(const raven_cgb_handle* handle, uint32_t kind,
                                      uint8_t* bytes, uint32_t size) noexcept {
    if (!bytes || size == 0 || size != raven_cgb_blob_size(handle, kind)) return RAVEN_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != RAVEN_CGB_OK) return status;
    const std::span output{bytes, size};
    bool ok = false;
    switch (kind) {
    case RAVEN_CGB_STATE: ok = handle->machine.export_state(output); break;
    case RAVEN_CGB_BATTERY_RAM: ok = handle->machine.bus().export_battery_ram(output); break;
    case RAVEN_CGB_BATTERY_RTC: ok = handle->machine.bus().export_battery_rtc(output); break;
    }
    return ok ? RAVEN_CGB_OK : RAVEN_CGB_INVALID_DATA;
}

raven_cgb_status raven_cgb_write_blob(raven_cgb_handle* handle, uint32_t kind,
                                       const uint8_t* bytes, uint32_t size) noexcept {
    if (!bytes || size == 0 || size != raven_cgb_blob_size(handle, kind)) return RAVEN_CGB_INVALID_ARGUMENT;
    if (handle->faulted && kind != RAVEN_CGB_STATE) return RAVEN_CGB_FAULT;
    const std::span input{bytes, size};
    bool ok = false;
    switch (kind) {
    case RAVEN_CGB_STATE:
        ok = handle->machine.import_state(input);
        if (ok) handle->faulted = false;
        break;
    case RAVEN_CGB_BATTERY_RAM: ok = handle->machine.bus().import_battery_ram(input); break;
    case RAVEN_CGB_BATTERY_RTC: ok = handle->machine.bus().import_battery_rtc(input); break;
    }
    return ok ? RAVEN_CGB_OK : RAVEN_CGB_INVALID_DATA;
}
