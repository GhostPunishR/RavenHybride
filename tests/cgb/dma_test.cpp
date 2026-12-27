#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}
using Rom = std::array<std::uint8_t, Bus::rom_size>;

void tick(Bus& bus, unsigned count) {
    for (unsigned i = 0; i < count; ++i) bus.idle_mcycle();
}

void next_hblank(Bus& bus) {
    for (unsigned i = 0; i < 114 && (bus.peek(0xff41) & 3) == 0; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < 114 && (bus.peek(0xff41) & 3) != 0; ++i) bus.idle_mcycle();
    check((bus.peek(0xff41) & 3) == 0, "HBlank réel attendu");
}

void fill_wram(Bus& bus, std::uint16_t address, unsigned length, std::uint8_t base) {
    for (unsigned i = 0; i < length; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(address + i), static_cast<std::uint8_t>(base + i));
}

void set_vdma(Bus& bus, std::uint16_t source, std::uint16_t dest) {
    bus.write_mcycle(0xff51, static_cast<std::uint8_t>(source >> 8));
    bus.write_mcycle(0xff52, static_cast<std::uint8_t>(source));
    bus.write_mcycle(0xff53, static_cast<std::uint8_t>(dest >> 8));
    bus.write_mcycle(0xff54, static_cast<std::uint8_t>(dest));
}

void enter_double_speed(Bus& bus) {
    bus.write_mcycle(0xff4d, 1);
    check(bus.begin_stop(), "Préparation double vitesse");
    for (unsigned i = 0; i < 2050; ++i) bus.advance_speed_switch();
    check(bus.double_speed(), "Double vitesse");
}

void oam_copy() {
    Rom rom{};
    rom[0x100] = 0x7a;
    for (const bool doubled : {false, true}) {
        InterruptController irq;
        Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
        if (doubled) enter_double_speed(bus);
        fill_wram(bus, 0xc000, 160, 1);
        bus.write_mcycle(0xfe00, 0xaa);
        bus.write_mcycle(0xfe9f, 0xbb);
        bus.write_mcycle(0xff46, 0xc0);
        const auto start = bus.dots();
        check(bus.peek(0xff46) == 0xc0 && bus.peek(0xfe00) == 0xaa, "FF46 lancement sans copie");
        tick(bus, 1);
        check(bus.peek(0xfe00) == 0xaa, "OAM DMA M-cycle de préparation");
        check(bus.read_mcycle(0x100) == 0x7a && bus.peek(0xfe00) == 1, "OAM DMA premier octet et ROM libre");
        check(bus.read_mcycle(0xc000) == 0xff && bus.peek(0xc000) == 1, "Conflit bus WRAM");
        bus.write_mcycle(0xc001, 0xff);
        check(bus.peek(0xc001) == 2, "Écriture WRAM bloquée");
        check(bus.read_mcycle(0xfe00) == 0xff && bus.peek(0xfe00) == 1, "OAM CPU bloqué");
        bus.write_mcycle(0xff80, 0x42);
        check(bus.peek(0xff80) == 0x42, "HRAM accessible");
        tick(bus, 154);
        check(bus.peek(0xfe9f) == 0xbb, "OAM dernier octet pas encore copié");
        check(bus.read_mcycle(0xfe9f) == 0xff && bus.peek(0xfe9f) == 160, "Dernier cycle encore bloqué");
        check(bus.dots() - start == (doubled ? 322u : 644u), "OAM DMA 160 cycles et préparation");
        check(bus.read_mcycle(0xfe9f) == 160, "OAM accessible à la fin");
        for (unsigned i = 0; i < 160; ++i)
            check(bus.peek(static_cast<std::uint16_t>(0xfe00 + i)) == i + 1, "OAM intégralité du transfert");
    }
}

void oam_restart_and_sources() {
    Rom rom{};
    for (unsigned i = 0; i < 160; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(0x50 + i);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    fill_wram(bus, 0xc000, 160, 1);
    bus.write_mcycle(0xff46, 0xc0);
    tick(bus, 3);
    check(bus.peek(0xfe01) == 2, "OAM DMA ancien transfert");
    bus.write_mcycle(0xff46, 2);
    tick(bus, 1);
    check(bus.peek(0xfe03) == 4 && bus.peek(0xfe00) == 1, "OAM DMA restart ancien actif pendant préparation");
    check(bus.read_mcycle(0xc000) == 0xff && bus.peek(0xfe00) == 0x50,
          "OAM DMA transition de bus au redémarrage");
    check(bus.read_mcycle(0xc000) == 1, "OAM DMA source ROM libère WRAM");
    check(bus.read_mcycle(0x200) == 0xff, "OAM DMA source ROM bloque cartouche");
    tick(bus, 157);
    check(bus.peek(0xfe9f) == 0xef, "OAM DMA copie ROM complète");
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0x8000, 0xac);
    bus.write_mcycle(0xff46, 0x80);
    tick(bus, 161);
    check(bus.peek(0xfe00) == 0xac, "OAM DMA source VRAM banque active");
}

void gdma_cpu_stall() {
    Rom rom{};
    rom[0x100] = 0x04; // INC B : ne doit pas s'exécuter durant le DMA.
    InterruptController irq;
    for (const bool doubled : {false, true}) {
        Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
        Cpu cpu(bus, irq);
        if (doubled) enter_double_speed(bus);
        fill_wram(bus, 0xc000, 32, 0x21);
        bus.write_mcycle(0xff4f, 1);
        set_vdma(bus, 0xc00f, 0xa007); // Masques : C000 vers 8000.
        for (unsigned reg = 0xff51; reg <= 0xff54; ++reg)
            check(bus.peek(static_cast<std::uint16_t>(reg)) == 0xff, "VDMA adresse écriture seule");
        bus.write_mcycle(0xff55, 1);
        check(bus.peek(0xff55) == 1 && bus.dma_blocked(), "GDMA deux blocs");
        const auto start = bus.dots();
        const unsigned cycles = doubled ? 32u : 16u;
        for (unsigned i = 0; i < cycles; ++i)
            check(cpu.step() == 1 && cpu.state().pc == 0x100, "GDMA CPU suspendu");
        check(!bus.dma_blocked() && bus.peek(0xff55) == 0xff && bus.dots() - start == 64,
              "GDMA durée indépendante de la vitesse");
        for (unsigned i = 0; i < 32; ++i)
            check(bus.peek(static_cast<std::uint16_t>(0x8000 + i)) == 0x21 + i, "GDMA contenu");
        check(cpu.step() == 1 && cpu.state().b == 1, "GDMA reprise CPU");
        bus.write_mcycle(0xff4f, 0);
        check(bus.peek(0x8000) == 0, "GDMA banque VRAM isolée");
        fill_wram(bus, 0xc020, 16, 0x70);
        bus.write_mcycle(0xff55, 0); // Les adresses ont avancé de 32 octets.
        const auto before = bus.mcycles();
        check(bus.read_mcycle(0x8020) == 0x70 &&
              bus.mcycles() - before == (doubled ? 17u : 9u), "GDMA continuation et accès attend");
    }
}

void hdma_blocks() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    bus.write_mcycle(0xff70, 2);
    fill_wram(bus, 0xd000, 48, 0x10);
    bus.write_mcycle(0xff70, 3);
    fill_wram(bus, 0xd000, 48, 0x60);
    bus.write_mcycle(0xff70, 2);
    set_vdma(bus, 0xd000, 0x8000);
    bus.write_mcycle(0xff40, 0x80);
    bus.write_mcycle(0xff55, 0x82);
    tick(bus, 50);
    check(!bus.dma_blocked() && bus.peek(0xff55) == 2 && bus.peek(0x8000) == 0, "HDMA attend HBlank");
    next_hblank(bus);
    tick(bus, 7);
    check(bus.dma_blocked() && bus.peek(0x800d) == 0x1d && bus.peek(0x800e) == 0, "HDMA copie progressive");
    tick(bus, 1);
    check(!bus.dma_blocked() && bus.peek(0x800f) == 0x1f && bus.peek(0xff55) == 1, "HDMA premier bloc");
    bus.write_mcycle(0xff70, 3);
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0xff55, 0xff); // Ne relance pas le transfert actif.
    next_hblank(bus);
    tick(bus, 8);
    check(bus.peek(0x8010) == 0x70 && bus.peek(0x801f) == 0x7f && bus.peek(0xff55) == 0,
          "HDMA banques lues au moment de la copie");
    bus.write_mcycle(0xff55, 0x7f);
    check(bus.peek(0xff55) == 0x80 && !bus.dma_blocked(), "HDMA annulation conserve longueur restante");
    next_hblank(bus);
    tick(bus, 8);
    check(bus.peek(0x8020) == 0, "HDMA annulé ne copie plus");
    bus.write_mcycle(0xff55, 0x80);
    tick(bus, 8);
    check(bus.peek(0x8020) == 0x80 && bus.peek(0xff55) == 0xff, "HDMA achèvement après relance");
}

void hdma_halt() {
    Rom rom{};
    rom[0x100] = 0x76;
    rom[0x101] = 0x04;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    fill_wram(bus, 0xc000, 16, 1);
    set_vdma(bus, 0xc000, 0x8000);
    bus.write_mcycle(0xff40, 0x80);
    bus.write_mcycle(0xff55, 0x80);
    check(cpu.step() == 1 && cpu.state().halted, "HALT avant HBlank");
    for (int i = 0; i < 61; ++i) check(cpu.step() == 1 && cpu.state().halted, "HALT jusqu’au HBlank");
    for (int i = 0; i < 8; ++i) check(cpu.step() == 1 && cpu.state().halted, "HALT suspend HDMA");
    check(bus.peek(0x8000) == 0 && bus.peek(0xff55) == 0, "HDMA sans copie pendant HALT");
    irq.set_enable(1);
    irq.request(1);
    for (int i = 0; i < 8; ++i) check(cpu.step() == 1 && cpu.state().pc == 0x101, "HDMA reprise après HALT");
    check(bus.peek(0x800f) == 16 && cpu.step() == 1 && cpu.state().b == 1, "HDMA terminé après réveil");
}

void hdma_internal_cpu_cycles() {
    Rom rom{};
    rom[0x100] = 0xe8; // ADD SP,e8 : deux cycles internes après les lectures.
    rom[0x101] = 1;
    rom[0] = 0x42;
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    bus.write_mcycle(0xff40, 0x80);
    bus.write_mcycle(0xff55, 0x80);
    tick(bus, 60); // Dot 244 : HBlank commence après lecture de l'opérande.
    check(cpu.step() == 12 && cpu.state().sp == 1 && cpu.state().pc == 0x102,
          "HDMA suspend aussi les cycles internes CPU");
    check(bus.peek(0x8000) == 0x42 && bus.peek(0xff55) == 0xff, "HDMA terminé avant retraite CPU");
}

void vdma_limits() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    fill_wram(bus, 0xc000, 32, 0x10);
    set_vdma(bus, 0xc000, 0x9fff);
    bus.write_mcycle(0xff55, 1);
    tick(bus, 8);
    check(!bus.dma_blocked() && bus.peek(0x9fff) == 0x1f && bus.peek(0x8000) == 0,
          "VDMA fin de banque sans dépassement");
    set_vdma(bus, 0x8000, 0x8000);
    bool rejected = false;
    try {
        bus.write_mcycle(0xff55, 0);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    check(rejected && !bus.dma_blocked(), "VDMA source non modélisée refusée");
}
} // namespace

int main() {
    oam_copy();
    oam_restart_and_sources();
    gdma_cpu_stall();
    hdma_blocks();
    hdma_halt();
    hdma_internal_cpu_cycles();
    vdma_limits();
    std::cout << "CGB: OAM DMA, restart, conflits, GDMA, HDMA, limites OK\n";
}
