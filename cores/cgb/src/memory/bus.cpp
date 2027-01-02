#include "memory/bus.hpp"

#include <algorithm>
#include <stdexcept>

namespace corvuscore::cgb {

namespace {
constexpr std::size_t irq_offset = 10;
constexpr std::size_t memory_offset = irq_offset + InterruptController::snapshot_size;
constexpr std::size_t clock_offset = memory_offset + Bus::memory_snapshot_size;
constexpr std::size_t dma_offset = clock_offset + Bus::clock_snapshot_size;
constexpr std::size_t joypad_offset = dma_offset + Bus::dma_snapshot_size;
constexpr std::size_t ppu_offset = joypad_offset + Bus::joypad_snapshot_size;
constexpr std::size_t apu_offset = ppu_offset + Bus::ppu_snapshot_size;
constexpr std::size_t serial_offset = apu_offset + Bus::apu_snapshot_size;
static_assert(serial_offset + Bus::serial_snapshot_size == Bus::fixed_snapshot_size);

std::uint64_t read_u64(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(bytes[i]) << (8u * i);
    return value;
}

bool valid_memory(std::span<const std::uint8_t> bytes) noexcept {
    return bytes.size() == Bus::memory_snapshot_size && bytes[0] == 1 && bytes[1] <= 7 && bytes[2] <= 1;
}

bool decode_dma(std::span<const std::uint8_t> bytes, OamDma& oam, VramDma& vram) noexcept {
    return bytes.size() == Bus::dma_snapshot_size && bytes[0] == 1 &&
           oam.import_state(bytes.subspan(1, OamDma::snapshot_size)) &&
           vram.import_state(bytes.subspan(1 + OamDma::snapshot_size));
}

bool decode_display(std::span<const std::uint8_t> bytes, Lcd& lcd, PaletteRam& bg, PaletteRam& obj) noexcept {
    return bytes.size() == Bus::lcd_palette_snapshot_size && bytes[0] == 1 &&
           bg.import_state(bytes.subspan(1 + Lcd::snapshot_size, PaletteRam::snapshot_size)) &&
           obj.import_state(bytes.last(PaletteRam::snapshot_size)) &&
           lcd.import_state(bytes.subspan(1, Lcd::snapshot_size));
}

bool decode_ppu(std::span<const std::uint8_t> bytes, Lcd& lcd, PaletteRam& bg, PaletteRam& obj,
                ScanlineRenderer& renderer) noexcept {
    return bytes.size() == Bus::ppu_snapshot_size && bytes[0] == 1 &&
           decode_display(bytes.subspan(1, Bus::lcd_palette_snapshot_size), lcd, bg, obj) &&
           renderer.import_state(bytes.last(Bus::renderer_snapshot_size)) && renderer.matches_lcd(lcd);
}

unsigned switch_remaining(std::span<const std::uint8_t> bytes) noexcept {
    return static_cast<unsigned>(bytes[17]) | (static_cast<unsigned>(bytes[18]) << 8);
}

bool valid_clock(std::span<const std::uint8_t> bytes, unsigned max_switch_periods, Timer& timer) noexcept {
    if (bytes.size() != Bus::clock_snapshot_size || bytes[0] != 1 || bytes[19] > 3 ||
        (bytes[9] & 1u) != 0) return false;
    const auto remaining = switch_remaining(bytes);
    return remaining <= max_switch_periods && (remaining == 0 || (bytes[19] & 2u) == 0) &&
           timer.import_state(bytes.subspan(20));
}
} // namespace

Bus::Bus(std::span<const std::uint8_t> rom, InterruptController& interrupts, Cartridge::ImageKind kind,
         BootProfile profile)
    : cartridge_(rom, kind), boot_profile_(profile), interrupts_(interrupts), joypad_(interrupts), serial_(interrupts),
      timer_(interrupts, profile == BootProfile::cgb_post_boot ? post_boot_divider : 0),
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
    if (!valid_memory(bytes)) return false;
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
    OamDma oam;
    VramDma vram;
    if (!decode_dma(bytes, oam, vram)) return false;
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
    PaletteRam bg, obj;
    if (!decode_display(bytes, lcd_, bg, obj)) return false;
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
    Lcd lcd(interrupts_);
    PaletteRam bg, obj;
    ScanlineRenderer renderer;
    if (!decode_ppu(bytes, lcd, bg, obj, renderer)) return false;
    // Le LCD détient une référence vers le contrôleur d'IRQ, conservée à l'import.
    (void)lcd_.import_state(bytes.subspan(2, Lcd::snapshot_size));
    bg_palette_ = bg;
    obj_palette_ = obj;
    renderer_ = renderer;
    return true;
}

bool Bus::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size() || !renderer_.matches_lcd(lcd_) ||
        (speed_switching() && !timer_.divider_is_zero()) || !apu_.matches_clock(dots_, apu_divider_high())) return false;
    bytes[0] = 2;
    bytes[1] = static_cast<std::uint8_t>(boot_profile_ == BootProfile::cgb_post_boot ? 1 : 0);
    for (unsigned i = 0; i < 8; ++i)
        bytes[2 + i] = static_cast<std::uint8_t>(cartridge_.rom_fingerprint() >> (8u * i));
    return interrupts_.export_state(bytes.subspan(irq_offset, InterruptController::snapshot_size)) &&
           export_memory_state(bytes.subspan(memory_offset, memory_snapshot_size)) &&
           export_clock_state(bytes.subspan(clock_offset, clock_snapshot_size)) &&
           export_dma_state(bytes.subspan(dma_offset, dma_snapshot_size)) &&
           export_joypad_state(bytes.subspan(joypad_offset, joypad_snapshot_size)) &&
           export_ppu_state(bytes.subspan(ppu_offset, ppu_snapshot_size)) &&
           export_apu_state(bytes.subspan(apu_offset, apu_snapshot_size)) &&
           export_serial_state(bytes.subspan(serial_offset, serial_snapshot_size)) &&
           export_cartridge_state(bytes.subspan(fixed_snapshot_size));
}

bool Bus::import_state(std::span<const std::uint8_t> bytes) noexcept {
    return import_state(bytes, true);
}

bool Bus::import_state(std::span<const std::uint8_t> bytes, bool allow_speed_switch) noexcept {
    if (bytes.size() != snapshot_size() || bytes[0] != 2 ||
        bytes[1] != (boot_profile_ == BootProfile::cgb_post_boot ? 1 : 0) ||
        read_u64(bytes.subspan(2, 8)) != cartridge_.rom_fingerprint()) return false;
    const auto memory = bytes.subspan(memory_offset, memory_snapshot_size);
    const auto clock = bytes.subspan(clock_offset, clock_snapshot_size);
    const auto joy = bytes.subspan(joypad_offset, joypad_snapshot_size);
    const auto ppu = bytes.subspan(ppu_offset, ppu_snapshot_size);

    InterruptController irq;
    Timer timer(irq);
    Joypad joypad(irq);
    SerialPort serial(irq);
    Lcd lcd(irq);
    OamDma oam;
    VramDma vram;
    PaletteRam bg, obj;
    ScanlineRenderer renderer;
    Apu apu;
    if (!irq.import_state(bytes.subspan(irq_offset, InterruptController::snapshot_size)) ||
        !valid_memory(memory) || !valid_clock(clock, speed_switch_periods, timer) ||
        !decode_dma(bytes.subspan(dma_offset, dma_snapshot_size), oam, vram) ||
        !joypad.import_state(joy) || !decode_ppu(ppu, lcd, bg, obj, renderer) ||
        !apu.import_state(bytes.subspan(apu_offset, apu_snapshot_size)) ||
        !serial.import_state(bytes.subspan(serial_offset, serial_snapshot_size))) return false;
    const auto dots = read_u64(clock.subspan(9, 8));
    const bool divider_high = (timer.read_div() & ((clock[19] & 1u) != 0 ? 0x20u : 0x10u)) != 0;
    if ((switch_remaining(clock) != 0 && (!allow_speed_switch || !timer.divider_is_zero())) ||
        !apu.matches_clock(dots, divider_high)) return false;

    // Dernière opération faillible : le codec cartouche valide son contrôleur avant la RAM.
    // Les autres blocs sont déjà validés ; aucun import ne déclenche de front ou de cycle.
    if (!import_cartridge_state(bytes.subspan(fixed_snapshot_size))) return false;
    (void)import_memory_state(memory);
    (void)import_clock_state(clock);
    (void)joypad_.import_state(joy);
    (void)import_serial_state(bytes.subspan(serial_offset, serial_snapshot_size));
    (void)lcd_.import_state(ppu.subspan(2, Lcd::snapshot_size));
    oam_dma_ = oam;
    vram_dma_ = vram;
    bg_palette_ = bg;
    obj_palette_ = obj;
    renderer_ = renderer;
    apu_ = apu;
    interrupts_ = irq;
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
    if (address == 0xff01) return serial_.read_data();
    if (address == 0xff02) return serial_.read_control();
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

void Bus::tick_video(unsigned dots, bool halted, bool oam_dma_blocked) {
    std::optional<std::uint16_t> dma_word;
    if (oam_dma_blocked) {
        // Le PPU voit le mot aligné de la dernière copie, dernier M-cycle inclus.
        const unsigned offset = (oam_dma_.transferred_bytes() - 1u) & ~1u;
        dma_word = static_cast<std::uint16_t>(oam_[offset] |
            (static_cast<unsigned>(oam_[offset + 1]) << 8));
    }
    for (unsigned elapsed = 0; elapsed < dots; ++elapsed) {
        if (!halted || general_dma_blocked()) {
            vram_dma_.tick_dot([this](std::uint16_t address) { return peek(address); },
                [this](unsigned offset, std::uint8_t value) {
                    // GDMA poursuit son transfert même si le PPU interdit l'écriture VRAM.
                    if (!general_dma_blocked() || lcd_.mode() != Lcd::Mode::drawing)
                        vram_[vbk_][offset] = value;
                });
        }
        const auto previous_mode = lcd_.mode();
        // Le DMA OAM masque les entrées examinées, sans arrêter le scan.
        if (previous_mode == Lcd::Mode::oam && (lcd_.dot() & 1u) != 0 && !oam_dma_blocked) {
            renderer_.scan_object(lcd_.dot() / 2, lcd_.ly(), lcd_.control(), oam_);
        }
        const bool drawing_complete = previous_mode == Lcd::Mode::drawing &&
            renderer_.tick_pixel(lcd_.ly(), lcd_.control(), vram_, bg_palette_, obj_palette_, dma_word);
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
    serial_.tick_mcycle(mcycles_ + (boot_profile_ == BootProfile::cgb_post_boot ? post_boot_divider / 4u : 0u));
    if (divider_high && !apu_divider_high()) apu_.clock_divider_falling_edge();
    const bool oam_active_before = oam_dma_.active();
    oam_dma_.tick_mcycle([this](std::uint16_t address) { return peek(address); },
        [this](unsigned index, std::uint8_t value) { oam_[index] = value; });
    // Le port reste occupé pendant le M-cycle de la dernière copie.
    tick_video(dots, halted, oam_active_before || oam_dma_.active());
}

void Bus::idle_mcycle() { tick_mcycle(false); }
void Bus::cpu_idle_mcycle() {
    wait_for_dma();
    idle_mcycle();
    // HBlank peut armer un bloc pendant ce cycle, avant sa validation CPU.
    wait_for_dma();
}
void Bus::idle_halted_mcycle() { tick_mcycle(true); }

void Bus::wait_for_dma() {
    while (dma_blocked()) idle_mcycle();
}

std::uint8_t Bus::read_mcycle(std::uint16_t address) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    // Le bus cartouche expose l'octet copié durant ce M-cycle.
    // Les conflits simultanés avec VDMA restent à modéliser.
    if ((blocked || oam_dma_.blocks(address)) && Cartridge::handles(address) &&
        oam_dma_.source_on_cartridge_bus() && !dma_blocked())
        return oam_[oam_dma_.transferred_bytes() - 1];
    wait_for_dma();
    if (blocked || oam_dma_.blocks(address) || lcd_.blocks(address)) return 0xff;
    return peek(address);
}

void Bus::write_mcycle(std::uint16_t address, std::uint8_t value) {
    wait_for_dma();
    const bool blocked = oam_dma_.blocks(address);
    idle_mcycle();
    wait_for_dma();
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
    } else if (address == 0xff01) {
        serial_.write_data(value);
    } else if (address == 0xff02) {
        serial_.write_control(value);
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
        const bool was_enabled = lcd_.enabled();
        renderer_.control_changed(lcd_.control(), value);
        lcd_.write_control(value);
        // L'extinction déclenche un dernier bloc HDMA, sans front STAT fictif.
        if (was_enabled && !lcd_.enabled()) vram_dma_.notify_hblank();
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
    } else if (address >= 0xff47 && address <= 0xff49) {
        // Les palettes monochromes ne pilotent pas le rendu CGB natif.
        // Leur lecture et leur état DMG restent à implémenter.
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
    if (!valid_clock(bytes, speed_switch_periods, timer_)) return false;
    mcycles_ = read_u64(bytes.subspan(1, 8));
    dots_ = read_u64(bytes.subspan(9, 8));
    switch_remaining_ = switch_remaining(bytes);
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

bool Bus::begin_stop(bool interrupt_pending) noexcept {
    joypad_.clear_wake();
    reset_divider();
    if (!speed_armed_) return false;
    speed_armed_ = false;
    // IRQ en attente avec IME désactivé : pas de pause HALT.
    if (interrupt_pending) double_speed_ = !double_speed_;
    // Sinon, 2050 périodes de M-cycle à la vitesse de départ.
    else switch_remaining_ = speed_switch_periods;
    return true;
}

void Bus::advance_speed_switch() {
    if (!speed_switching()) return;
    const auto dots = dots_per_mcycle();
    dots_ += dots;
    cartridge_.tick(dots);
    apu_.tick(dots);
    tick_video(dots, false, oam_dma_.active());
    if (--switch_remaining_ == 0) double_speed_ = !double_speed_;
}

} // namespace corvuscore::cgb
