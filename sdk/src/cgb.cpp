#include "corvuscore/cgb.h"

#include "machine/machine.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <stdexcept>

using namespace corvuscore::cgb;

struct corvus_cgb_handle {
    explicit corvus_cgb_handle(std::span<const uint8_t> rom) : machine(rom) {}
    Machine machine;
    bool faulted{};
};

namespace {
static_assert(CORVUS_CGB_WIDTH == ScanlineRenderer::width && CORVUS_CGB_HEIGHT == ScanlineRenderer::height);
static_assert(CORVUS_CGB_AUDIO_RATE == Bus::audio_sample_rate);

corvus_cgb_status ready(const corvus_cgb_handle* handle) noexcept {
    if (!handle) return CORVUS_CGB_INVALID_ARGUMENT;
    return handle->faulted ? CORVUS_CGB_FAULT : CORVUS_CGB_OK;
}

int16_t pcm16(std::int64_t sample) noexcept {
    // Réserver la marge des transitoires du filtre : ±960 unités DAC.
    constexpr auto peak = 960 * FilteredStereoLevel::scale;
    return static_cast<int16_t>(std::clamp(sample, -peak, peak) * 32767 / peak);
}

std::size_t blob_size(const corvus_cgb_handle& handle, uint32_t kind) noexcept {
    switch (kind) {
    case CORVUS_CGB_STATE: return handle.machine.snapshot_size();
    case CORVUS_CGB_BATTERY_RAM: return handle.machine.bus().battery_ram_size();
    case CORVUS_CGB_BATTERY_RTC: return handle.machine.bus().battery_rtc_size();
    default: return 0;
    }
}
}

uint32_t corvus_cgb_abi_version(void) noexcept { return CORVUS_CGB_ABI_VERSION; }

corvus_cgb_status corvus_cgb_create(const uint8_t* rom, uint32_t size,
                                   corvus_cgb_handle** out_handle) noexcept {
    if (!out_handle) return CORVUS_CGB_INVALID_ARGUMENT;
    *out_handle = nullptr;
    if (!rom) return CORVUS_CGB_INVALID_ARGUMENT;
    if (size < Cartridge::rom_size || size > Cartridge::max_rom_size) return CORVUS_CGB_INVALID_DATA;
    try {
        *out_handle = new corvus_cgb_handle(std::span{rom, size});
        return CORVUS_CGB_OK;
    } catch (const std::invalid_argument&) {
        return CORVUS_CGB_INVALID_DATA;
    } catch (const std::bad_alloc&) {
        return CORVUS_CGB_NO_MEMORY;
    } catch (...) {
        return CORVUS_CGB_FAULT;
    }
}

void corvus_cgb_destroy(corvus_cgb_handle* handle) noexcept { delete handle; }

corvus_cgb_status corvus_cgb_run_frame(corvus_cgb_handle* handle, uint32_t max_steps,
                                      uint32_t* out_steps) noexcept {
    if (!out_steps) return CORVUS_CGB_INVALID_ARGUMENT;
    *out_steps = 0;
    if (max_steps == 0 || max_steps > CORVUS_CGB_MAX_STEPS) return CORVUS_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != CORVUS_CGB_OK) return status;
    auto& machine = handle->machine;
    const auto frame = machine.bus().frames();
    try {
        while (*out_steps < max_steps) {
            const auto before = machine.bus().dots();
            (void)machine.step();
            ++*out_steps;
            if (machine.bus().frames() != frame) return CORVUS_CGB_OK;
            if (machine.cpu_state().stopped && machine.bus().dots() == before) return CORVUS_CGB_STOPPED;
        }
    } catch (...) {
        // Une instruction interrompue par une exception peut avoir avancé le matériel.
        handle->faulted = true;
        return CORVUS_CGB_FAULT;
    }
    return CORVUS_CGB_LIMIT_REACHED;
}

corvus_cgb_status corvus_cgb_set_buttons(corvus_cgb_handle* handle, uint8_t pressed) noexcept {
    if (const auto status = ready(handle); status != CORVUS_CGB_OK) return status;
    handle->machine.bus().set_buttons(pressed);
    return CORVUS_CGB_OK;
}

corvus_cgb_status corvus_cgb_copy_video(const corvus_cgb_handle* handle, uint16_t* pixels,
                                       uint32_t count) noexcept {
    if (!pixels || count != CORVUS_CGB_PIXELS) return CORVUS_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != CORVUS_CGB_OK) return status;
    const auto& framebuffer = handle->machine.bus().framebuffer();
    std::ranges::copy(framebuffer, pixels);
    return CORVUS_CGB_OK;
}

corvus_cgb_status corvus_cgb_read_audio(corvus_cgb_handle* handle, int16_t* stereo,
                                       uint32_t capacity_frames, uint32_t* out_frames) noexcept {
    if (!out_frames) return CORVUS_CGB_INVALID_ARGUMENT;
    *out_frames = 0;
    if (!stereo && capacity_frames != 0) return CORVUS_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != CORVUS_CGB_OK) return status;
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
    return CORVUS_CGB_OK;
}

uint32_t corvus_cgb_blob_size(const corvus_cgb_handle* handle, uint32_t kind) noexcept {
    return handle ? static_cast<uint32_t>(blob_size(*handle, kind)) : 0;
}

corvus_cgb_status corvus_cgb_read_blob(const corvus_cgb_handle* handle, uint32_t kind,
                                      uint8_t* bytes, uint32_t size) noexcept {
    if (!bytes || size == 0 || size != corvus_cgb_blob_size(handle, kind)) return CORVUS_CGB_INVALID_ARGUMENT;
    if (const auto status = ready(handle); status != CORVUS_CGB_OK) return status;
    const std::span output{bytes, size};
    bool ok = false;
    switch (kind) {
    case CORVUS_CGB_STATE: ok = handle->machine.export_state(output); break;
    case CORVUS_CGB_BATTERY_RAM: ok = handle->machine.bus().export_battery_ram(output); break;
    case CORVUS_CGB_BATTERY_RTC: ok = handle->machine.bus().export_battery_rtc(output); break;
    }
    return ok ? CORVUS_CGB_OK : CORVUS_CGB_INVALID_DATA;
}

corvus_cgb_status corvus_cgb_write_blob(corvus_cgb_handle* handle, uint32_t kind,
                                       const uint8_t* bytes, uint32_t size) noexcept {
    if (!bytes || size == 0 || size != corvus_cgb_blob_size(handle, kind)) return CORVUS_CGB_INVALID_ARGUMENT;
    if (handle->faulted && kind != CORVUS_CGB_STATE) return CORVUS_CGB_FAULT;
    const std::span input{bytes, size};
    bool ok = false;
    switch (kind) {
    case CORVUS_CGB_STATE:
        ok = handle->machine.import_state(input);
        if (ok) handle->faulted = false;
        break;
    case CORVUS_CGB_BATTERY_RAM: ok = handle->machine.bus().import_battery_ram(input); break;
    case CORVUS_CGB_BATTERY_RTC: ok = handle->machine.bus().import_battery_rtc(input); break;
    }
    return ok ? CORVUS_CGB_OK : CORVUS_CGB_INVALID_DATA;
}
