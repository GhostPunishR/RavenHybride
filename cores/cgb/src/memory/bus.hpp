#pragma once

#include "apu/apu.hpp"
#include "cartridge/cartridge.hpp"
#include "dma/oam_dma.hpp"
#include "dma/vram_dma.hpp"
#include "input/joypad.hpp"
#include "serial/serial_port.hpp"
#include "interrupts/interrupt_controller.hpp"
#include "timers/timer.hpp"
#include "ppu/palette_ram.hpp"
#include "ppu/lcd.hpp"
#include "ppu/scanline_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ravenhybride::cgb {

// Carte minimale CGB. Chaque accès CPU consomme un M-cycle, soit quatre
// dots à vitesse normale ou deux à double vitesse. Les régions non implémentées sont refusées.
class Bus {
public:
    static constexpr std::size_t rom_size = Cartridge::rom_size;
    enum class BootProfile { test_entry, cgb_post_boot };

    Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts,
        Cartridge::ImageKind kind = Cartridge::ImageKind::validated,
        BootProfile profile = BootProfile::test_entry);
    [[nodiscard]] BootProfile boot_profile() const noexcept { return boot_profile_; }

    [[nodiscard]] std::uint8_t read_mcycle(std::uint16_t address);
    void write_mcycle(std::uint16_t address, std::uint8_t value);
    void idle_mcycle();
    void cpu_idle_mcycle();
    void idle_halted_mcycle();
    [[nodiscard]] bool dma_blocked() const noexcept { return vram_dma_.blocked(); }
    [[nodiscard]] bool general_dma_blocked() const noexcept { return vram_dma_.general_blocked(); }
    [[nodiscard]] std::uint64_t mcycles() const noexcept { return mcycles_; }

    [[nodiscard]] std::uint64_t dots() const noexcept { return dots_; }
    [[nodiscard]] bool double_speed() const noexcept { return double_speed_; }
    [[nodiscard]] bool speed_switching() const noexcept { return switch_remaining_ != 0; }
    [[nodiscard]] bool begin_stop(bool interrupt_pending = false) noexcept;
    void advance_speed_switch();

    void set_buttons(std::uint8_t pressed) noexcept { joypad_.set_buttons(pressed); }
    [[nodiscard]] bool serial_outgoing_bit() const noexcept { return serial_.outgoing_bit_high(); }
    void clock_serial_external(bool incoming_high) noexcept { serial_.clock_external_bit(incoming_high); }
    [[nodiscard]] bool rumble_active() const noexcept { return cartridge_.rumble_active(); }
    [[nodiscard]] bool joypad_active() const noexcept { return joypad_.active(); }
    [[nodiscard]] bool take_stop_wake() noexcept { return joypad_.take_wake(); }

    [[nodiscard]] const ScanlineRenderer::Framebuffer& framebuffer() const noexcept { return renderer_.framebuffer(); }
    [[nodiscard]] std::uint64_t frames() const noexcept { return renderer_.frames(); }

    [[nodiscard]] StereoLevel audio_level() const noexcept { return apu_.audio_level(); }
    [[nodiscard]] FilteredStereoLevel filtered_audio_level() const noexcept { return apu_.filtered_audio_level(); }

    static constexpr auto audio_sample_rate = Apu::audio_sample_rate;
    [[nodiscard]] std::size_t read_audio_samples(std::span<FilteredStereoLevel> output) noexcept {
        return apu_.read_audio_samples(output);
    }
    [[nodiscard]] std::uint64_t dropped_audio_samples() const noexcept { return apu_.dropped_audio_samples(); }

    // Transferts de RAM batterie à une frontière d'exécution, sans cycle émulé.
    [[nodiscard]] std::size_t battery_ram_size() const noexcept { return cartridge_.battery_ram_size(); }
    [[nodiscard]] bool export_battery_ram(std::span<std::uint8_t> output) const noexcept {
        return cartridge_.export_battery_ram(output);
    }
    [[nodiscard]] bool import_battery_ram(std::span<const std::uint8_t> input) noexcept {
        return cartridge_.import_battery_ram(input);
    }

    [[nodiscard]] std::size_t battery_rtc_size() const noexcept { return cartridge_.battery_rtc_size(); }
    [[nodiscard]] bool export_battery_rtc(std::span<std::uint8_t> output) const noexcept {
        return cartridge_.export_battery_rtc(output);
    }
    [[nodiscard]] bool import_battery_rtc(std::span<const std::uint8_t> input) noexcept {
        return cartridge_.import_battery_rtc(input);
    }

    [[nodiscard]] std::size_t cartridge_snapshot_size() const noexcept { return cartridge_.snapshot_size(); }
    [[nodiscard]] bool export_cartridge_state(std::span<std::uint8_t> bytes) const noexcept {
        return cartridge_.export_state(bytes);
    }
    [[nodiscard]] bool import_cartridge_state(std::span<const std::uint8_t> bytes) noexcept {
        return cartridge_.import_state(bytes);
    }

    // RAM physiques et sélecteurs de banques uniquement, à une frontière de step().
    static constexpr std::size_t memory_snapshot_size = 3 + 0x8000 + 2 * 0x2000 + 160 + 0x7f;
    [[nodiscard]] bool export_memory_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_memory_state(std::span<const std::uint8_t> bytes) noexcept;

    // Horloges, KEY1 et timer, restaurés ensemble sans avance matérielle.
    static constexpr std::size_t clock_snapshot_size = 20 + Timer::snapshot_size;
    [[nodiscard]] bool export_clock_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_clock_state(std::span<const std::uint8_t> bytes) noexcept;

    // Contrôleurs DMA uniquement ; les octets déjà copiés appartiennent au bloc mémoire.
    static constexpr std::size_t dma_snapshot_size = 1 + OamDma::snapshot_size + VramDma::snapshot_size;
    [[nodiscard]] bool export_dma_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_dma_state(std::span<const std::uint8_t> bytes) noexcept;

    static constexpr std::size_t joypad_snapshot_size = Joypad::snapshot_size;
    [[nodiscard]] bool export_joypad_state(std::span<std::uint8_t> bytes) const noexcept {
        return joypad_.export_state(bytes);
    }
    [[nodiscard]] bool import_joypad_state(std::span<const std::uint8_t> bytes) noexcept {
        return joypad_.import_state(bytes);
    }

    static constexpr std::size_t serial_snapshot_size = SerialPort::snapshot_size;
    [[nodiscard]] bool export_serial_state(std::span<std::uint8_t> bytes) const noexcept {
        return serial_.export_state(bytes);
    }
    [[nodiscard]] bool import_serial_state(std::span<const std::uint8_t> bytes) noexcept {
        return serial_.import_state(bytes);
    }

    // LCD et palettes uniquement : le pipeline graphique reste dans le rendu.
    static constexpr std::size_t lcd_palette_snapshot_size = 1 + Lcd::snapshot_size + 2 * PaletteRam::snapshot_size;
    [[nodiscard]] bool export_lcd_palette_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_lcd_palette_state(std::span<const std::uint8_t> bytes) noexcept;

    static constexpr std::size_t renderer_snapshot_size = ScanlineRenderer::snapshot_size;
    [[nodiscard]] bool export_renderer_state(std::span<std::uint8_t> bytes) const noexcept {
        return renderer_.export_state(bytes);
    }
    [[nodiscard]] bool import_renderer_state(std::span<const std::uint8_t> bytes) noexcept {
        return renderer_.import_state(bytes);
    }

    // Composition atomique du PPU ; mémoire vidéo et DMA restent dans leurs propres blocs.
    static constexpr std::size_t ppu_snapshot_size = 1 + lcd_palette_snapshot_size + renderer_snapshot_size;
    [[nodiscard]] bool export_ppu_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_ppu_state(std::span<const std::uint8_t> bytes) noexcept;

    static constexpr std::size_t apu_digital_snapshot_size = Apu::digital_snapshot_size;
    [[nodiscard]] bool export_apu_digital_state(std::span<std::uint8_t> bytes) const noexcept {
        return apu_.export_digital_state(bytes);
    }
    [[nodiscard]] bool import_apu_digital_state(std::span<const std::uint8_t> bytes) noexcept {
        return apu_.import_digital_state(bytes);
    }

    static constexpr std::size_t apu_filter_snapshot_size = Apu::filter_snapshot_size;
    [[nodiscard]] bool export_apu_filter_state(std::span<std::uint8_t> bytes) const noexcept {
        return apu_.export_filter_state(bytes);
    }
    [[nodiscard]] bool import_apu_filter_state(std::span<const std::uint8_t> bytes) noexcept {
        return apu_.import_filter_state(bytes);
    }

    static constexpr std::size_t apu_sampler_snapshot_size = Apu::sampler_snapshot_size;
    [[nodiscard]] bool export_apu_sampler_state(std::span<std::uint8_t> bytes) const noexcept {
        return apu_.export_sampler_state(bytes);
    }
    [[nodiscard]] bool import_apu_sampler_state(std::span<const std::uint8_t> bytes) noexcept {
        return apu_.import_sampler_state(bytes);
    }

    static constexpr std::size_t apu_snapshot_size = Apu::snapshot_size;
    [[nodiscard]] bool export_apu_state(std::span<std::uint8_t> bytes) const noexcept {
        return apu_.export_state(bytes);
    }
    [[nodiscard]] bool import_apu_state(std::span<const std::uint8_t> bytes) noexcept {
        return apu_.import_state(bytes);
    }

    // État du bus et de ses périphériques, hors CPU. La ROM doit déjà être chargée.
    static constexpr std::size_t fixed_snapshot_size = 10 + InterruptController::snapshot_size +
        memory_snapshot_size + clock_snapshot_size + dma_snapshot_size + joypad_snapshot_size +
        ppu_snapshot_size + apu_snapshot_size + serial_snapshot_size;
    [[nodiscard]] std::size_t snapshot_size() const noexcept { return fixed_snapshot_size + cartridge_snapshot_size(); }
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

    // Lecture d'observation sans faire avancer le temps.
    [[nodiscard]] std::uint8_t peek(std::uint16_t address) const;

private:
    friend class Machine;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes, bool allow_speed_switch) noexcept;
    static constexpr std::uint16_t post_boot_divider = 0x2674;
    static constexpr unsigned speed_switch_periods = 2050;
    [[nodiscard]] unsigned dots_per_mcycle() const noexcept { return double_speed_ ? 2u : 4u; }
    [[nodiscard]] std::uint8_t key1() const noexcept;
    [[nodiscard]] bool apu_divider_high() const noexcept;
    void reset_divider() noexcept;
    void tick_mcycle(bool halted);
    void tick_video(unsigned dots, bool halted, bool oam_dma_blocked);
    void wait_for_dma();
    [[nodiscard]] std::size_t wram_offset(std::uint16_t address) const noexcept;

    Cartridge cartridge_;
    BootProfile boot_profile_;
    std::array<std::uint8_t, 0x8000> wram_{};
    ScanlineRenderer::Vram vram_{};
    ScanlineRenderer::Oam oam_{};
    std::array<std::uint8_t, 0x7f> hram_{};
    InterruptController& interrupts_;
    Joypad joypad_;
    SerialPort serial_;
    Timer timer_;
    Apu apu_;
    OamDma oam_dma_;
    VramDma vram_dma_;
    Lcd lcd_;
    PaletteRam bg_palette_;
    PaletteRam obj_palette_;
    ScanlineRenderer renderer_;
    std::uint8_t svbk_{1};
    std::uint8_t vbk_{};
    std::uint64_t mcycles_{};
    std::uint64_t dots_{};
    unsigned switch_remaining_{};
    bool double_speed_{};
    bool speed_armed_{};
};

} // namespace ravenhybride::cgb
