#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

Rom interrupt_program(bool doubled) {
    Rom rom{};
    // ISR VBlank et STAT : incrémenter deux compteurs HRAM, puis RETI.
    const std::array<std::uint8_t, 6> vblank{0xf0, 0x81, 0x3c, 0xe0, 0x81, 0xd9};
    const std::array<std::uint8_t, 6> stat{0xf0, 0x80, 0x3c, 0xe0, 0x80, 0xd9};
    std::ranges::copy(vblank, rom.begin() + 0x40);
    std::ranges::copy(stat, rom.begin() + 0x48);
    unsigned pc = 0x100;
    auto emit = [&](std::initializer_list<std::uint8_t> bytes) {
        for (const auto byte : bytes) rom[pc++] = byte;
    };
    auto ldh = [&](std::uint8_t reg, std::uint8_t value) {
        emit({0x3e, value, 0xe0, reg}); // LD A,n ; LDH (reg),A.
    };
    emit({0x31, 0xfe, 0xff}); // SP en HRAM.
    if (doubled) {
        ldh(0x4d, 1);
        emit({0x10, 0}); // STOP puis KEY1.
    }
    ldh(0x68, 0x80);
    ldh(0x69, 0x11); ldh(0x69, 0x11); // BG index 0.
    ldh(0x69, 0x22); ldh(0x69, 0x22); // BG index 1.
    ldh(0x43, 1); // HBlank au dot impair 253.
    ldh(0x51, 2); ldh(0x52, 0); ldh(0x53, 0); ldh(0x54, 0);
    ldh(0x41, 8); // IRQ HBlank.
    ldh(0x0f, 0);
    ldh(0xff, 3); // IE : STAT et VBlank.
    emit({0xfb, 0}); // EI puis NOP.
    ldh(0x40, 0x90);
    ldh(0x55, 0x80); // HDMA armé pendant mode 2, pas LCD éteint.
    emit({0x76, 0x18, 0xfd}); // HALT ; JR HALT.
    for (unsigned row = 0; row < 8; ++row) rom[0x200 + row * 2] = 0xff;
    return rom;
}

void cpu_ppu_irq_dma(bool doubled) {
    const auto rom = interrupt_program(doubled);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    std::uint64_t lcd_start = 0;
    std::uint16_t hblank_pc = 0;
    bool first_hblank = false;
    bool dma_completed = false;
    bool vblank_completed = false;
    for (unsigned i = 0; i < 90000; ++i) {
        const bool enabled = (bus.peek(0xff40) & 0x80) != 0;
        static_cast<void>(cpu.step());
        if (!enabled && (bus.peek(0xff40) & 0x80) != 0) lcd_start = bus.dots();
        if (!first_hblank && lcd_start != 0 && bus.dma_blocked()) {
            first_hblank = true;
            hblank_pc = cpu.state().pc;
            check((bus.peek(0xff41) & 3) == 0 && bus.peek(0xff44) == 0, "Premier HDMA en HBlank ligne 0");
            check(bus.dots() - lcd_start == (doubled ? 254u : 256u), "Front HBlank impair vu par CPU");
            check(cpu.state().halted && bus.peek(0xff80) == 0 && (irq.flags() & 2) != 0, "STAT réveille HALT après armement HDMA");
            check(bus.peek(0x8000) == 0 && bus.framebuffer()[0] == 0x1111, "Ligne 0 précède le HDMA");
        }
        if (first_hblank && !dma_completed && bus.peek(0xff55) == 0xff) {
            dma_completed = true;
            check(bus.peek(0x800e) == 0xff && bus.peek(0xff80) == 0, "Copie terminée avant ISR STAT");
            check(cpu.state().ime && cpu.state().sp == 0xfffe && cpu.state().pc == hblank_pc,
                  "Aucune entrée ISR avant la fin du HDMA");
        }
        if (bus.peek(0xff81) == 1 && cpu.state().ime && cpu.state().sp == 0xfffe) {
            vblank_completed = true;
            break;
        }
    }
    check(first_hblank && dma_completed && vblank_completed, "Programme synthétique termine ses IRQ dans le budget");
    check(bus.double_speed() == doubled && bus.frames() == 1 && bus.peek(0xff44) == 144, "IRQ VBlank à la première trame");
    check(bus.peek(0xff80) == 144 && bus.peek(0xff81) == 1, "Une IRQ STAT par ligne visible");
    check(std::ranges::all_of(bus.framebuffer().begin(), bus.framebuffer().begin() + 160,
                              [](auto p) { return p == 0x1111; }), "Première ligne avant HDMA");
    check(std::ranges::all_of(bus.framebuffer().begin() + 160, bus.framebuffer().end(),
                              [](auto p) { return p == 0x2222; }), "Toutes les lignes suivantes après HDMA");
}

void lcd_restart() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff41, 0x28); // Mode 2 + mode 0.
    bus.write_mcycle(0xff40, 0x90);
    check((irq.flags() & 2) != 0, "Front STAT mode 2 initial");
    irq.set_flags(0);
    for (unsigned i = 0; i < 32; ++i) bus.idle_mcycle(); // Partie d'une ligne.
    check((bus.peek(0xff41) & 3) == 3 && bus.framebuffer()[0] == 0, "Pixels partiels avant extinction");
    bus.write_mcycle(0xff40, 0);
    check(bus.peek(0xff44) == 0 && (bus.peek(0xff41) & 3) == 0 && (irq.flags() & 2) == 0, "LCD éteint réinitialise LY sans front STAT mode 0");
    check(std::ranges::all_of(bus.framebuffer(), [](auto p) { return p == 0x7fff; }), "Tampon blanc à l'extinction");
    bus.write_mcycle(0x8000, 0xff);
    bus.write_mcycle(0xff68, 0x82);
    bus.write_mcycle(0xff69, 0x34);
    bus.write_mcycle(0xff69, 0x12);
    bus.write_mcycle(0xff40, 0x90);
    check((irq.flags() & 2) != 0 && bus.frames() == 0, "Nouveau front après rallumage");
    irq.set_flags(0);
    for (unsigned i = 0; i < 63; ++i) bus.idle_mcycle();
    check((bus.peek(0xff41) & 3) == 0 && bus.framebuffer()[0] == 0x1234 && (irq.flags() & 2) != 0, "Nouvelle FIFO et nouveau HBlank");
}
} // namespace

int main() {
    cpu_ppu_irq_dma(false);
    cpu_ppu_irq_dma(true);
    lcd_restart();
    std::cout << "CGB: intégration CPU, HALT/IRQ STAT et VBlank, HDMA, framebuffer et redémarrage LCD OK\n";
}
