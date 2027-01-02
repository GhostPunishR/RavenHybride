#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>

using namespace corvuscore::cgb;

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
    const unsigned line_cycles = bus.double_speed() ? 228u : 114u;
    for (unsigned i = 0; i < line_cycles && (bus.peek(0xff41) & 3) == 0; ++i) bus.idle_mcycle();
    for (unsigned i = 0; i < line_cycles && (bus.peek(0xff41) & 3) != 0; ++i) bus.idle_mcycle();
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

void oam_cartridge_reads(bool doubled) {
    Rom rom{};
    rom[0x100] = 0x7a;
    for (unsigned i = 0; i < 160; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(0x20 + i);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0xc000, 0x99);
    bus.write_mcycle(0xff80, 0x42);
    bus.write_mcycle(0xff46, 2);
    const auto start = bus.dots();
    check(bus.read_mcycle(0x100) == 0x7a, "ROM libre pendant la préparation");
    check(bus.read_mcycle(0x100) == 0x20 && bus.peek(0xfe00) == 0x20, "Premier octet sur le bus cartouche");
    check(bus.read_mcycle(0xa000) == 0x21, "Lecture RAM externe sur le même bus");
    check(bus.read_mcycle(0xc000) == 0x99, "WRAM libre pendant DMA cartouche");
    check(bus.read_mcycle(0xfe00) == 0xff, "OAM toujours inaccessible au CPU");
    check(bus.read_mcycle(0xff80) == 0x42, "HRAM libre pendant DMA cartouche");
    tick(bus, 154);
    check(bus.peek(0xfe9f) == 0, "Dernier octet pas encore copié");
    check(bus.read_mcycle(0x100) == 0xbf && bus.peek(0xfe9f) == 0xbf, "Dernier octet du conflit cartouche");
    check(bus.dots() - start == (doubled ? 322u : 644u), "Cadence inchangée");
    check(bus.read_mcycle(0x100) == 0x7a, "ROM libre après DMA");
}

void oam_vram_bus(bool doubled, std::uint8_t page) {
    Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0x8100, 0x37);
    bus.write_mcycle(0xff46, page);
    const auto start = bus.dots();
    bus.idle_mcycle();
    const bool vram_source = page == 0x80;
    check(bus.read_mcycle(0x8100) == (vram_source ? 0xff : 0x37),
          "Séparation VRAM et bus source OAM DMA");
    bus.write_mcycle(0x8100, 0x68);
    check(bus.peek(0x8100) == (vram_source ? 0x37 : 0x68),
          "Écriture VRAM selon le bus source");
    check(bus.read_mcycle(0xfe00) == 0xff, "OAM reste inaccessible");
    tick(bus, 156);
    check(bus.read_mcycle(0x8100) == (vram_source ? 0xff : 0x68),
          "Dernier cycle du transfert");
    check(bus.dots() - start == (doubled ? 322u : 644u), "Durée OAM DMA inchangée");
    check(bus.read_mcycle(0x8100) == (vram_source ? 0x37 : 0x68),
          "VRAM disponible après DMA");
    bus.write_mcycle(0xff4f, 0);
    check(bus.peek(0x8100) == 0, "Autre banque VRAM intacte");
}

void oam_cartridge_vram_modes(bool doubled) {
    Rom rom{};
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0x8100, 0x37);
    bus.write_mcycle(0xff40, 0x80);
    bus.write_mcycle(0xff46, 2);
    bus.idle_mcycle();
    check((bus.peek(0xff41) & 3) == 2 && bus.read_mcycle(0x8100) == 0x37,
          "VRAM disponible en mode 2 pendant DMA cartouche");
    bus.write_mcycle(0x8100, 0x68);
    for (unsigned i = 0; i < 40 && (bus.peek(0xff41) & 3) == 2; ++i) bus.idle_mcycle();
    check((bus.peek(0xff41) & 3) == 3 && bus.read_mcycle(0x8100) == 0xff,
          "Mode 3 bloque toujours la lecture VRAM");
    bus.write_mcycle(0x8100, 0x99);
    check(bus.peek(0x8100) == 0x68, "Mode 3 bloque toujours l'écriture VRAM");
    next_hblank(bus);
    check(bus.read_mcycle(0x8100) == 0x68 && bus.read_mcycle(0xfe00) == 0xff,
          "VRAM disponible en HBlank alors que OAM reste bloquée");
    bus.write_mcycle(0x8100, 0x42);
    check(bus.peek(0x8100) == 0x42, "Écriture VRAM en HBlank");
}

void oam_cartridge_fetch(bool doubled) {
    Rom rom{};
    rom[0x100] = 0x04; // INC B : instruction remplacée par le bus DMA.
    rom[0x200] = 0x3e; // LD A,d8
    rom[0x201] = 0x42;
    rom[0x202] = 0x3c; // INC A
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0xff46, 2);
    bus.idle_mcycle();
    std::optional<std::uint8_t> opcode;
    check(cpu.step(&opcode) == 2 && opcode == 0x3e && cpu.state().a == 0x42 &&
          cpu.state().b == 0 && cpu.state().pc == 0x102, "Fetch et opérande sur le bus DMA");
    check(cpu.step(&opcode) == 1 && opcode == 0x3c && cpu.state().a == 0x43 &&
          cpu.state().pc == 0x103, "Fetch DMA suivant");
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
    check(bus.read_mcycle(0x200) == 0x52, "OAM DMA source ROM expose le troisième octet");
    tick(bus, 157);
    check(bus.peek(0xfe9f) == 0xef, "OAM DMA copie ROM complète");
    bus.write_mcycle(0xff4f, 1);
    bus.write_mcycle(0x8000, 0xac);
    bus.write_mcycle(0xff46, 0x80);
    tick(bus, 161);
    check(bus.peek(0xfe00) == 0xac, "OAM DMA source VRAM banque active");
}

void independent_dma_buses(bool doubled, bool hblank, bool cart_oam, unsigned copied) {
    Rom rom{};
    rom[0x100] = 0x7a;
    for (unsigned i = 0; i < 160; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(0x20 + i);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    if (doubled) enter_double_speed(bus);
    fill_wram(bus, 0xc000, 160, 0x40);
    bus.write_mcycle(0xff4f, 1);
    set_vdma(bus, cart_oam ? 0xc000 : 0x200, 0x8000);
    if (hblank) {
        bus.write_mcycle(0xff40, 0x80);
        bus.write_mcycle(0xff55, 0x80);
        tick(bus, copied);
        bus.write_mcycle(0xff46, cart_oam ? 2 : 0xc0);
        const auto start = bus.mcycles();
        next_hblank(bus);
        // Le premier M-cycle après FF46 prépare le transfert.
        copied = static_cast<unsigned>(bus.mcycles() - start - 1);
    } else {
        bus.write_mcycle(0xff46, cart_oam ? 2 : 0xc0);
        tick(bus, copied);
        bus.write_mcycle(0xff55, 0);
    }
    check(bus.dma_blocked() && bus.general_dma_blocked() == !hblank &&
          bus.peek(0x8000) == 0, "VDMA armé sans copie anticipée");
    const auto dots = bus.dots();
    const auto cycles = bus.mcycles();
    const unsigned step = doubled ? 2u : 4u;
    const unsigned stalls = 32 / step;
    const unsigned total = copied + stalls + 1;
    const auto expected = cart_oam && copied + stalls < 160
        ? static_cast<std::uint8_t>(0x20 + total - 1) : std::uint8_t{0x7a};
    check(bus.read_mcycle(0x100) == expected, "Lecture CPU après attente VDMA et éventuel conflit OAM");
    check(bus.dots() - dots == 32 + step && bus.mcycles() - cycles == stalls + 1 &&
          !bus.dma_blocked() && bus.peek(0xff55) == 0xff, "Un bloc VDMA avant lecture CPU");
    const unsigned completed = total < 160 ? total : 160;
    const unsigned oam_base = cart_oam ? 0x20 : 0x40;
    for (unsigned i = 0; i < 160; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0xfe00 + i)) ==
              (i < completed ? oam_base + i : 0), "OAM avance pendant attente VDMA");
    for (unsigned i = 0; i < 16; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0x8000 + i)) ==
              (cart_oam ? 0x40u : 0x20u) + i, "VDMA depuis le bus distinct");
    tick(bus, 160 - completed);
    check(bus.read_mcycle(0x100) == 0x7a && bus.peek(0xfe9f) == oam_base + 159,
          "OAM complet et bus CPU libéré");
    bus.write_mcycle(0xff4f, 0);
    check(bus.peek(0x8000) == 0, "Banque VRAM non sélectionnée intacte");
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

void gdma_video_access(bool doubled, unsigned start_dot) {
    Rom rom{};
    rom[0x100] = 0x04; // INC B : seulement après la fin du transfert.
    for (unsigned i = 0; i < 32; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(i + 1);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0xff4f, 1);
    for (unsigned i = 0; i < 32; ++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0x8000 + i), 0xa5);
    set_vdma(bus, 0x200, 0x8000);
    bus.write_mcycle(0xff40, 0x80);
    const auto lcd_start = bus.dots();
    const unsigned dots_per_cycle = doubled ? 2u : 4u;
    tick(bus, start_dot / dots_per_cycle - 1);
    bus.write_mcycle(0xff55, 0);
    check(bus.dots() - lcd_start == start_dot && bus.general_dma_blocked(),
          "GDMA armé au dot voulu");
    std::optional<std::uint8_t> opcode = 0x04;
    for (unsigned i = 0; i < 32 / dots_per_cycle; ++i)
        check(cpu.step(&opcode) == 1 && !opcode && cpu.state().pc == 0x100 &&
              cpu.state().b == 0, "GDMA suspend CPU même si écriture VRAM refusée");
    check(bus.dots() - lcd_start == start_dot + 32 &&
          !bus.dma_blocked() && bus.peek(0xff55) == 0xff, "GDMA durée et compteur inchangés");

    for (unsigned i = 0; i < 16; ++i) {
        // Le bus écrit aux dots impairs du bloc, avant l'avancement LCD.
        // Sans OBJ ni défilement, le mode 3 couvre les dots 80 à 251.
        const unsigned write_dot = start_dot + 2 * i + 1;
        const bool blocked = write_dot >= 80 && write_dot < 252;
        check(bus.peek(static_cast<std::uint16_t>(0x8000 + i)) == (blocked ? 0xa5 : i + 1),
              "GDMA respecte le mode PPU au dot de chaque écriture");
    }
    check(cpu.step(&opcode) == 1 && opcode == 0x04 && cpu.state().b == 1,
          "CPU reprend après le GDMA");
    // Les adresses ont avancé même lorsque les écritures ont échoué.
    bus.write_mcycle(0xff40, 0);
    bus.write_mcycle(0xff55, 0);
    tick(bus, 32 / dots_per_cycle);
    for (unsigned i = 0; i < 16; ++i)
        check(bus.peek(static_cast<std::uint16_t>(0x8010 + i)) == 17 + i,
              "GDMA poursuit aux adresses suivantes");
    bus.write_mcycle(0xff4f, 0);
    check(bus.peek(0x8000) == 0 && bus.peek(0x8010) == 0, "GDMA autre banque intacte");
}

void gdma_irq_during_block(bool doubled) {
    Rom rom{};
    constexpr std::array<std::uint8_t, 6> program{0x31, 0xfe, 0xff, 0xfb, 0x00, 0x04};
    for (std::size_t i = 0; i < program.size(); ++i) rom[0x100 + i] = program[i];
    rom[0x50] = 0xd9; // RETI
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    if (doubled) enter_double_speed(bus);
    check(cpu.step() == 3 && cpu.step() == 1 && cpu.step() == 1 && cpu.state().ime,
          "Préparation IME et pile GDMA");
    set_vdma(bus, 0x200, 0x8000);
    bus.write_mcycle(0xff40, 0x80);
    tick(bus, 96 / (doubled ? 2u : 4u) - 1);
    bus.write_mcycle(0xff55, 0);
    std::array<std::uint8_t, Bus::clock_snapshot_size> clock{};
    check(bus.export_clock_state(clock), "Export horloges GDMA");
    clock[21] = 12; clock[22] = 0; clock[23] = 0xff;
    clock[24] = 0x42; clock[25] = 5; clock[26] = 0;
    check(bus.import_clock_state(clock), "Préparation overflow TIMA durant GDMA");
    irq.set_enable(4);
    irq.set_flags(0);
    std::optional<std::uint8_t> opcode = 0x04;
    check(cpu.step(&opcode) == 1 && !opcode && irq.pending() == 0, "Overflow pendant GDMA");
    while (bus.dma_blocked()) {
        check(cpu.step(&opcode) == 1 && !opcode && irq.pending() == 4 &&
              cpu.state().pc == 0x105 && cpu.state().sp == 0xfffe && cpu.state().ime,
              "IRQ demandée mais non servie durant GDMA");
    }
    check(cpu.step(&opcode) == 5 && !opcode && cpu.state().pc == 0x50 &&
          bus.peek(0xfffc) == 5 && bus.peek(0xfffd) == 1 && irq.pending() == 0,
          "GDMA terminé, IRQ servie avant opcode");
    check(cpu.step() == 4 && cpu.state().pc == 0x105 &&
          cpu.step() == 1 && cpu.state().b == 1, "RETI puis reprise CPU");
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

enum class BoundaryOperation { read, write, halt, internal };

void hdma_cpu_boundary(bool doubled, BoundaryOperation operation) {
    Rom rom{};
    rom[0x100] = operation == BoundaryOperation::internal ? 0x03 : 0x76; // INC BC ou HALT.
    for (unsigned i = 0; i < 16; ++i) rom[0x200 + i] = static_cast<std::uint8_t>(i + 1);
    InterruptController irq;
    Bus bus(rom, irq, Cartridge::ImageKind::synthetic);
    Cpu cpu(bus, irq);
    if (doubled) enter_double_speed(bus);
    bus.write_mcycle(0xff43, 1); // HBlank au dot 253.
    set_vdma(bus, 0x200, 0x8000);
    bus.write_mcycle(0xff40, 0x80);
    const auto lcd_start = bus.dots();
    bus.write_mcycle(0xff55, 0x80);
    const unsigned step = doubled ? 2u : 4u;
    const unsigned lead = operation == BoundaryOperation::internal ? 2u : 1u;
    tick(bus, 252 / step - lead);
    check((bus.peek(0xff41) & 3) == 3 && !bus.dma_blocked() &&
          bus.peek(0x800f) == 0, "Avant frontière HDMA");
    const auto before = bus.mcycles();
    if (operation == BoundaryOperation::read) {
        check(bus.read_mcycle(0x800f) == 16, "Lecture CPU après dernier octet HDMA");
    } else if (operation == BoundaryOperation::write) {
        bus.write_mcycle(0x800f, 0x77);
        check(bus.peek(0x800f) == 0x77, "Écriture CPU après transfert HDMA");
    } else {
        std::optional<std::uint8_t> opcode;
        check(cpu.step(&opcode) == lead + 32 / step &&
              opcode == (operation == BoundaryOperation::internal ? 0x03 : 0x76) && cpu.state().pc == 0x101,
              "Dernier cycle CPU suspendu par HDMA");
        check(cpu.state().halted == (operation == BoundaryOperation::halt) && cpu.state().c == (operation == BoundaryOperation::internal ? 1 : 0),
              "HALT ou INC BC seulement après HDMA");
    }
    check(!bus.dma_blocked() && bus.peek(0xff55) == 0xff &&
          bus.peek(0x8000) == 1 && bus.peek(0x800f) == (operation == BoundaryOperation::write ? 0x77 : 16) &&
          bus.mcycles() - before == lead + 32 / step &&
          bus.dots() - lcd_start == 252 + step + 32, "Bloc HDMA complet avant validation CPU");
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
    for (const bool doubled : {false, true}) {
        oam_cartridge_reads(doubled);
        oam_cartridge_fetch(doubled);
        for (const auto page : std::array<std::uint8_t, 4>{2, 0xa0, 0xc0, 0x80})
            oam_vram_bus(doubled, page);
        oam_cartridge_vram_modes(doubled);
    }
    oam_restart_and_sources();
    for (const bool doubled : {false, true}) {
        const unsigned stalls = doubled ? 16u : 8u;
        for (const bool cart_oam : {false, true}) {
            for (const unsigned copied : {0u, 4u, 159u - stalls, 160u - stalls})
                independent_dma_buses(doubled, false, cart_oam, copied);
            independent_dma_buses(doubled, true, cart_oam, 0);
            independent_dma_buses(doubled, true, cart_oam, 4);
        }
    }
    gdma_cpu_stall();
    for (bool doubled : {false, true}) {
        for (const unsigned start_dot : {8u, 72u, 96u, 240u})
            gdma_video_access(doubled, start_dot);
        gdma_irq_during_block(doubled);
    }
    hdma_blocks();
    hdma_halt();
    for (bool doubled : {false, true})
        for (auto operation : {BoundaryOperation::read, BoundaryOperation::write,
                               BoundaryOperation::halt, BoundaryOperation::internal})
            hdma_cpu_boundary(doubled, operation);
    hdma_internal_cpu_cycles();
    vdma_limits();
    std::cout << "CGB: OAM DMA, restart, conflits, GDMA, HDMA, limites OK\n";
}
