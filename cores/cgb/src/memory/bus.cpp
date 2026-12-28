#include "memory/bus.hpp"

#include <algorithm>
#include <stdexcept>

namespace ravenhybride::cgb {

Bus::Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts, Cartridge::ImageKind kind,
         BootProfile profile)
    : cartridge_(rom, kind), boot_profile_(profile), interrupts_(interrupts), joypad_(interrupts),
      timer_(interrupts, profile == BootProfile::cgb_post_boot ? 0x2674 : 0),
      oam_dma_(profile == BootProfile::cgb_post_boot ? 0 : 0xff), lcd_(interrupts) {
    if (profile != BootProfile::cgb_post_boot) return;
    if (kind != Cartridge::ImageKind::validated)
        throw std::invalid_argument("Le profil CGB post-boot exige une ROM validée");

    // État de référence au point d'entrée ; aucun temps de démarrage n'est facturé.
    interrupts_.set_enable(0);
    interrupts_.set_flags(1);
    joypad_.write(0);
    svbk_ = 0;
    bg_palette_.write_index(0x80);
    for (unsigned i = 0; i < 64; ++i) bg_palette_.write_data(0xff, true);
    bg_palette_.write_index(0);
    renderer_.control_changed(lcd_.control(), 0x91);
    lcd_.write_control(0x91);
    apu_.initialize_post_boot();
}

bool Bus::export_memory_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != memory_snapshot_size) return false;
    bytes[0] = 1;
    bytes[1] = svbk_;
    bytes[2] = vbk_;
    auto out = std::copy(wram_.begin(), wram_.end(), bytes.begin() + 3);
    for (const auto& bank : vram_) out = std::copy(bank.begin(), bank.end(), out);
    out = std::copy(oam_.begin(), oam_.end(), out);
    std::copy(hram_.begin(), hram_.end(), out);
    return true;
}

bool Bus::import_memory_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != memory_snapshot_size || bytes[0] != 1 ||
        bytes[1] > 7 || bytes[2] > 1) return false;
    svbk_ = bytes[1];
    vbk_ = bytes[2];
    auto in = bytes.subspan(3);
    std::copy_n(in.begin(), wram_.size(), wram_.begin());
    in = in.subspan(wram_.size());
    for (auto& bank : vram_) {
        std::copy_n(in.begin(), bank.size(), bank.begin());
        in = in.subspan(bank.size());
    }
    std::copy_n(in.begin(), oam_.size(), oam_.begin());
    in = in.subspan(oam_.size());
    std::copy_n(in.begin(), hram_.size(), hram_.begin());
    return true;
}

bool Bus::export_dma_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != dma_snapshot_size) return false;
    bytes[0] = 1;
    return oam_dma_.export_state(bytes.subspan(1, OamDma::snapshot_size)) &&
           vram_dma_.export_state(bytes.subspan(1 + OamDma::snapshot_size));
}

bool Bus::import_dma_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != dma_snapshot_size || bytes[0] != 1) return false;
    // Deux petits états temporaires garantissent un refus atomique des deux DMA.
    auto oam = oam_dma_;
    auto vram = vram_dma_;
    if (!oam.import_state(bytes.subspan(1, OamDma::snapshot_size)) ||
        !vram.import_state(bytes.subspan(1 + OamDma::snapshot_size))) return false;
    oam_dma_ = oam;
    vram_dma_ = vram;
    return true;
}

bool Bus::export_lcd_palette_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != lcd_palette_snapshot_size) return false;
    bytes[0] = 1;
    return lcd_.export_state(bytes.subspan(1, Lcd::snapshot_size)) &&
           bg_palette_.export_state(bytes.subspan(1 + Lcd::snapshot_size, PaletteRam::snapshot_size)) &&
           obj_palette_.export_state(bytes.last(PaletteRam::snapshot_size));
}

bool Bus::import_lcd_palette_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != lcd_palette_snapshot_size || bytes[0] != 1) return false;
    auto bg = bg_palette_;
    auto obj = obj_palette_;
    // Valider les deux palettes avant l'import atomique du LCD.
    if (!bg.import_state(bytes.subspan(1 + Lcd::snapshot_size, PaletteRam::snapshot_size)) ||
        !obj.import_state(bytes.last(PaletteRam::snapshot_size)) ||
        !lcd_.import_state(bytes.subspan(1, Lcd::snapshot_size))) return false;
    bg_palette_ = bg;
    obj_palette_ = obj;
    return true;
}

bool Bus::export_ppu_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != ppu_snapshot_size || !renderer_.matches_lcd(lcd_)) return false;
    bytes[0] = 1;
    return export_lcd_palette_state(bytes.subspan(1, lcd_palette_snapshot_size)) &&
           export_renderer_state(bytes.last(renderer_snapshot_size));
}

bool Bus::import_ppu_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != ppu_snapshot_size || bytes[0] != 1) return false;
    const auto display = bytes.subspan(1, lcd_palette_snapshot_size);
    Lcd lcd(interrupts_);
    ScanlineRenderer renderer;
    if (display[0] != 1 || !lcd.import_state(display.subspan(1, Lcd::snapshot_size)) ||
        !renderer.import_state(bytes.last(renderer_snapshot_size)) || !renderer.matches_lcd(lcd))
        return false;
    // Le sous-bloc LCD/palettes valide les deux palettes avant toute mutation.
    if (!import_lcd_palette_state(display)) return false;
    renderer_ = renderer;
    return true;
}

std::size_t Bus::wram_offset(std::uint16_t address) const noexcept {
    const auto offset = static_cast<unsigned>(address & 0x1fff);
    if (offset < 0x1000) return offset;
    const unsigned bank = svbk_ == 0 ? 1u : svbk_;
    return bank * 0x1000u + (offset & 0x0fffu);
}

std::uint8_t Bus::peek(std::uint16_t address) const {
    if (Cartridge::handles(address)) return cartridge_.read(address);
    if (address < 0xa000) return vram_[vbk_][address - 0x8000];
    if (address >= 0xc000 && address < 0xfe00) return wram_[wram_offset(address)];
    if (address >= 0xfe00 && address < 0xfea0) return oam_[address - 0xfe00];
    if (address >= 0xff80 && address < 0xffff) return hram_[address - 0xff80];
    if (address == 0xff00) return joypad_.read();
    if (address == 0xff04) return timer_.read_div();
    if (address == 0xff05) return timer_.read_tima();
    if (address == 0xff06) return timer_.read_tma();
    if (address == 0xff07) return timer_.read_tac();
    if (Apu::handles(address)) return apu_.read(address);
    if (address == 0xff40) return lcd_.control();
    if (address == 0xff41) return lcd_.status();
    if (address == 0xff42 || address == 0xff43 || address == 0xff4a || address == 0xff4b)
        return renderer_.read(address);
    if (address == 0xff44) return lcd_.ly();
    if (address == 0xff45) return lcd_.compare();
    if (address == 0xff46) return oam_dma_.read_register();
    if (address >= 0xff51 && address <= 0xff54) return 0xff;
    if (address == 0xff55) return vram_dma_.status();
    if (address == 0xff68) return bg_palette_.read_index();
    if (address == 0xff69) return bg_palette_.read_data();
    if (address == 0xff6a) return obj_palette_.read_index();
    if (address == 0xff6b) return obj_palette_.read_data();
    if (address == 0xff4d) return key1();
    if (address == 0xff4f) return static_cast<std::uint8_t>(0xfe | vbk_);
    if (address == 0xff70) return static_cast<std::uint8_t>(0xf8 | svbk_);
    if (address == 0xff0f) return interrupts_.flags();
    if (address == 0xffff) return interrupts_.enable();
    throw std::runtime_error("Lecture CGB non implémentée");
}

void Bus::tick_video(unsigned dots, bool halted) {
    for (unsigned elapsed = 0; elapsed < dots; ++elapsed) {
        if (!halted || general_dma_blocked()) {
            vram_dma_.tick_dot([this](std::uint16_t address) { return peek(address); },
                [this](unsigned offset, std::uint8_t value) { vram_[vbk_][offset] = value; });
        }
        const auto previous_mode = lcd_.mode();
        if (previous_mode == Lcd::Mode::oam && (lcd_.dot() & 1u) != 0) {
            renderer_.scan_object(lcd_.dot() / 2, lcd_.ly(), lcd_.control(), oam_);
        }
        const bool drawing_complete = previous_mode == Lcd::Mode::drawing &&
            renderer_.tick_pixel(lcd_.ly(), lcd_.control(), vram_, bg_palette_, obj_palette_);
        if (lcd_.tick_dot(drawing_complete)) vram_dma_.notify_hblank();
        const auto mode = lcd_.mode();
        if (mode != previous_mode) {
            if (mode == Lcd::Mode::oam) renderer_.start_line(lcd_.ly());
            if (mode == Lcd::Mode::drawing) renderer_.start_drawing(lcd_.control());
            if (mode == Lcd::Mode::vblank) renderer_.finish_frame();
        }
    }
}

void Bus::tick_mcycle(bool halted) {
    ++mcycles_;
    const auto dots = dots_per_mcycle();
    dots_ += dots;
    cartridge_.tick(dots);
    apu_.tick(dots);
    const bool divider_high = apu_divider_high();
    timer_.tick_mcycle();
    if (divider_high && !apu_divider_high()) apu_.clock_divider_falling_edge();
    oam_dma_.tick_mcycle([this](std::uint16_t address) { return peek(address); },
        [this](unsigned index, std::uint8_t value) { oam_[index] = value; });
    tick_video(dots, halted);
}

void Bus::idle_mcycle() { tick_mcycle(false); }
void Bus::cpu_idle_mcycle() {
    wait_for_dma();
    idle_mcycle();
}
void Bus::idle_halted_mcycle() { tick_mcycle(true); }

void Bus::wait_for_dma() {
    while (dma_blocked()) idle_mcycle();
}

std::uint8_t Bus::read_mcycle(std::uint16_t address) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    if (blocked || oam_dma_.blocks(address) || lcd_.blocks(address)) return 0xff;
    return peek(address);
}

void Bus::write_mcycle(std::uint16_t address, std::uint8_t value) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    if (blocked || oam_dma_.blocks(address)) return;
    const bool video_blocked = lcd_.blocks(address);
    if (video_blocked && address != 0xff69 && address != 0xff6b) return;
    if (Cartridge::handles(address)) {
        cartridge_.write(address, value);
    } else if (address >= 0x8000 && address < 0xa000) {
        vram_[vbk_][address - 0x8000] = value;
    } else if (address >= 0xc000 && address < 0xfe00) {
        wram_[wram_offset(address)] = value;
    } else if (address >= 0xfe00 && address < 0xfea0) {
        oam_[address - 0xfe00] = value;
    } else if (address >= 0xff80 && address < 0xffff) {
        hram_[address - 0xff80] = value;
    } else if (address == 0xff00) {
        joypad_.write(value);
    } else if (address == 0xff04) {
        reset_divider();
    } else if (address == 0xff05) {
        timer_.write_tima(value);
    } else if (address == 0xff06) {
        timer_.write_tma(value);
    } else if (address == 0xff07) {
        timer_.write_tac(value);
    } else if (Apu::handles(address)) {
        apu_.write(address, value, apu_divider_high());
    } else if (address == 0xff40) {
        renderer_.control_changed(lcd_.control(), value);
        lcd_.write_control(value);
    } else if (address == 0xff41) {
        lcd_.write_status(value);
    } else if (address == 0xff42 || address == 0xff43 || address == 0xff4a || address == 0xff4b) {
        renderer_.write(address, value);
    } else if (address == 0xff44) {
        // LY est en lecture seule.
    } else if (address == 0xff45) {
        lcd_.write_compare(value);
    } else if (address == 0xff46) {
        oam_dma_.start(value);
    } else if (address >= 0xff51 && address <= 0xff54) {
        vram_dma_.write_address(address, value);
    } else if (address == 0xff55) {
        vram_dma_.start(value, lcd_.mode() == Lcd::Mode::hblank);
    } else if (address == 0xff68) {
        bg_palette_.write_index(value);
    } else if (address == 0xff69) {
        bg_palette_.write_data(value, !video_blocked);
    } else if (address == 0xff6a) {
        obj_palette_.write_index(value);
    } else if (address == 0xff6b) {
        obj_palette_.write_data(value, !video_blocked);
    } else if (address == 0xff4f) {
        vbk_ = value & 1;
    } else if (address == 0xff70) {
        svbk_ = value & 7;
    } else if (address == 0xff4d) {
        if (!speed_switching()) speed_armed_ = (value & 1) != 0;
    } else if (address == 0xff0f) {
        interrupts_.set_flags(value);
    } else if (address == 0xffff) {
        interrupts_.set_enable(value);
    } else {
        throw std::runtime_error("Écriture CGB non implémentée");
    }
}

bool Bus::export_clock_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != clock_snapshot_size) return false;
    bytes[0] = 1;
    for (unsigned i = 0; i < 8; ++i) {
        bytes[1 + i] = static_cast<std::uint8_t>(mcycles_ >> (8u * i));
        bytes[9 + i] = static_cast<std::uint8_t>(dots_ >> (8u * i));
    }
    bytes[17] = static_cast<std::uint8_t>(switch_remaining_);
    bytes[18] = static_cast<std::uint8_t>(switch_remaining_ >> 8);
    bytes[19] = static_cast<std::uint8_t>((double_speed_ ? 1u : 0u) | (speed_armed_ ? 2u : 0u));
    return timer_.export_state(bytes.subspan(20));
}

bool Bus::import_clock_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != clock_snapshot_size || bytes[0] != 1 || bytes[19] > 3 ||
        (bytes[9] & 1u) != 0) return false;
    const auto remaining = static_cast<unsigned>(bytes[17]) | (static_cast<unsigned>(bytes[18]) << 8);
    if (remaining > speed_switch_periods || (remaining != 0 && (bytes[19] & 2u) != 0))
        return false;
    std::uint64_t mcycles{}, dots{};
    for (unsigned i = 0; i < 8; ++i) {
        mcycles |= static_cast<std::uint64_t>(bytes[1 + i]) << (8u * i);
        dots |= static_cast<std::uint64_t>(bytes[9 + i]) << (8u * i);
    }
    // Après validation du bloc timer, aucune opération ne peut échouer.
    if (!timer_.import_state(bytes.subspan(20))) return false;
    mcycles_ = mcycles;
    dots_ = dots;
    switch_remaining_ = remaining;
    double_speed_ = (bytes[19] & 1u) != 0;
    speed_armed_ = (bytes[19] & 2u) != 0;
    return true;
}

std::uint8_t Bus::key1() const noexcept {
    return static_cast<std::uint8_t>(0x7e | (double_speed_ ? 0x80 : 0) | (speed_armed_ ? 1 : 0));
}

bool Bus::apu_divider_high() const noexcept {
    return (timer_.read_div() & (double_speed_ ? 0x20u : 0x10u)) != 0;
}

void Bus::reset_divider() noexcept {
    const bool divider_high = apu_divider_high();
    timer_.reset_div();
    if (divider_high) apu_.clock_divider_falling_edge();
}

bool Bus::begin_stop() noexcept {
    joypad_.clear_wake();
    reset_divider();
    if (!speed_armed_) return false;
    speed_armed_ = false;
    // 2050 périodes de M-cycle à la vitesse de départ, sans horloge CPU.
    switch_remaining_ = speed_switch_periods;
    return true;
}

void Bus::advance_speed_switch() {
    if (!speed_switching()) return;
    const auto dots = dots_per_mcycle();
    dots_ += dots;
    cartridge_.tick(dots);
    apu_.tick(dots);
    tick_video(dots, false);
    if (--switch_remaining_ == 0) double_speed_ = !double_speed_;
}

} // namespace ravenhybride::cgb
