#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

using namespace corvuscore::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;
using DmaState = std::array<std::uint8_t, Bus::dma_snapshot_size>;
using VramState = std::array<std::uint8_t, VramDma::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

DmaState snapshot(const Bus& bus) {
    DmaState bytes{};
    check(bus.export_dma_state(bytes), "Export DMA");
    return bytes;
}

VramState snapshot(const VramDma& dma) {
    VramState bytes{};
    check(dma.export_state(bytes), "Export VDMA");
    return bytes;
}

void tick(Bus& bus, unsigned count) {
    for (unsigned i=0; i<count; ++i) bus.idle_mcycle();
}

void setup(Bus& bus, std::uint8_t type) {
    for (unsigned i=0;i<48;++i)
        bus.write_mcycle(static_cast<std::uint16_t>(0xc000+i),static_cast<std::uint8_t>(i+1));
    bus.write_mcycle(0xff51,0xc0);
    bus.write_mcycle(0xff52,0);
    bus.write_mcycle(0xff53,0);
    bus.write_mcycle(0xff54,0);
    bus.write_mcycle(0xff55,type);
}

void restore(Bus& a, Bus& b) {
    std::vector<std::uint8_t> memory(Bus::memory_snapshot_size);
    std::array<std::uint8_t, Bus::clock_snapshot_size> clock{};
    check(a.export_memory_state(memory) && a.export_clock_state(clock) &&
          b.import_memory_state(memory) && b.import_clock_state(clock) &&
          b.import_dma_state(snapshot(a)), "Restauration mémoire/horloges/DMA");
}

void same(Bus& a, Bus& b) {
    check(snapshot(a) == snapshot(b) && a.mcycles() == b.mcycles() && a.dots() == b.dots() &&
          a.dma_blocked() == b.dma_blocked() && a.peek(0xff55) == b.peek(0xff55),
          "DMA, horloges et blocage identiques");
}

void format_and_rejections() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom,irq,Cartridge::ImageKind::synthetic);
    const DmaState initial{1,1,0xff,0,0,0,0,1,0,0,0,0,0,0,0,0,0};
    check(snapshot(bus) == initial, "Format initial exact");
    bus.write_mcycle(0xff46,0xc0);
    tick(bus,2);
    const auto active = snapshot(bus);
    check(active[2] == 0xc0 && active[4] == 0xc0 && active[5] == 1 && active[6] == 4,
          "OAM source et index");
    std::array<std::uint8_t,Bus::dma_snapshot_size+1> over{};
    over.fill(0xa5);
    auto under = std::span{over}.first(Bus::dma_snapshot_size-1);
    const auto sentinel = over;
    check(!bus.export_dma_state(over) && !bus.export_dma_state(under) && over == sentinel &&
          !bus.import_dma_state(over) && !bus.import_dma_state(under) &&
          !bus.import_dma_state({}), "Tailles exactes");
    const auto cycles=bus.mcycles(), dots=bus.dots();
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,9>{{
        {0,2},{1,2},{2,0xff},{3,1},{4,0xe0},{5,160},{6,2},{7,2},{16,8}}}) {
        auto bad=active;
        bad[index]=value;
        if (index >= 7) bad[5]=12; // Le premier bloc est valide, mais différent.
        check(!bus.import_dma_state(bad) && snapshot(bus)==active &&
              bus.mcycles()==cycles && bus.dots()==dots, "Refus des deux DMA atomique");
    }
}

void oam_restart() {
    Rom rom{};
    for (unsigned i=0;i<160;++i) rom[0x200+i]=static_cast<std::uint8_t>(0x50+i);
    InterruptController irq_a, irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
    for (unsigned i=0;i<160;++i)
        a.write_mcycle(static_cast<std::uint16_t>(0xc000+i),static_cast<std::uint8_t>(1+i));
    a.write_mcycle(0xff46,0xc0);
    tick(a,3);
    a.write_mcycle(0xff46,2);
    auto pending=snapshot(a);
    check(pending[2]==2 && pending[4]==0xc0 && pending[5]==3 && pending[6]==7,
          "Restart en attente et ancien DMA actif");
    restore(a,b);
    tick(a,1); tick(b,1);
    same(a,b);
    check(b.peek(0xfe03)==4 && snapshot(b)[6]==5, "Préparation du restart");
    check(a.read_mcycle(0xc000)==0xff && b.read_mcycle(0xc000)==0xff &&
          b.peek(0xfe00)==0x50, "Conflit ancien bus puis nouvelle source");
    check(a.read_mcycle(0x200)==0x51 && b.read_mcycle(0x200)==0x51, "Conflit cartouche");
    check(a.read_mcycle(0xc000)==1 && b.read_mcycle(0xc000)==1, "WRAM libérée");
    for (unsigned i=0;i<157;++i) { tick(a,1); tick(b,1); same(a,b); }
    for (unsigned i=0;i<160;++i)
        check(b.peek(static_cast<std::uint16_t>(0xfe00+i))==0x50+i, "OAM complète");
    check(snapshot(b)[5]==160 && snapshot(b)[6]==0, "Fin OAM DMA");
}

void gdma_cpu_replay() {
    Rom rom{}; rom[0x100]=0x04;
    for (bool doubled : {false,true}) {
        InterruptController irq_a, irq_b;
        Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
        Cpu ca(a,irq_a), cb(b,irq_b);
        if (doubled) {
            a.write_mcycle(0xff4d,1);
            check(a.begin_stop(), "Armement");
            for (unsigned i=0;i<2050;++i) a.advance_speed_switch();
        }
        setup(a,1);
        for (int i=0;i<5;++i) check(ca.step()==1, "GDMA partiel");
        restore(a,b);
        check(b.general_dma_blocked() && b.double_speed()==doubled, "GDMA bloqué après import");
        while (a.dma_blocked()) {
            check(ca.step()==1 && cb.step()==1 && ca.state()==cb.state() &&
                  ca.state().pc==0x100, "CPU bloqué jusqu'à la fin");
            same(a,b);
        }
        check(ca.step()==1 && cb.step()==1 && cb.state().b==1, "CPU libéré");
        for (unsigned i=0;i<32;++i)
            check(b.peek(static_cast<std::uint16_t>(0x8000+i))==i+1, "VRAM complète");
    }
}

void hdma_half_dot_and_cancel() {
    VramDma a,b;
    a.write_address(0xff51,0xc0);
    a.start(0x81,false);
    const auto waiting=snapshot(a);
    check(waiting==VramState{1,0,0xc0,0,0,32,0,0,0,3} && b.import_state(waiting) &&
          !b.blocked(), "HDMA attend HBlank");
    unsigned writes_a=0,writes_b=0;
    auto read=[](std::uint16_t addr) { return static_cast<std::uint8_t>(addr); };
    auto write_a=[&](unsigned dest,std::uint8_t value) { check(dest==value,"Source/destination A"); ++writes_a; };
    auto write_b=[&](unsigned dest,std::uint8_t value) { check(dest==value,"Source/destination B"); ++writes_b; };
    a.notify_hblank();
    a.tick_dot(read,write_a);
    const auto half=snapshot(a);
    check(half[7]==16 && half[9]==7 && b.import_state(half) && b.blocked(), "Premier dot de copie en cours");
    for (int i=0;i<31;++i) {
        a.tick_dot(read,write_a); b.tick_dot(read,write_b);
        check(snapshot(a)==snapshot(b), "Reprise au dot près");
    }
    check(writes_a==16 && writes_b==16 && !b.blocked() && b.status()==0, "Fin premier bloc");
    b.start(0,false);
    auto cancelled=snapshot(b);
    check(a.import_state(cancelled) && !a.blocked() && a.status()==0x80, "Annulation conservée");
    a.notify_hblank();
    a.tick_dot(read,write_a);
    check(writes_a==16, "Pas de copie après annulation");
    // Une annulation directe entre les deux dots ne copie pas l'octet suivant.
    check(b.import_state(half), "Retour au premier dot");
    b.start(0,false);
    const auto cancelled_half = snapshot(b);
    check(cancelled_half[9] == 6 && cancelled_half[7] == 0 &&
          a.import_state(cancelled_half) && !a.blocked(), "Annulation au premier dot");
    a.tick_dot(read,write_a);
    check(writes_a == 16 && snapshot(a) == cancelled_half, "Aucun octet fantôme");

    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,7>{{
        {0,2},{2,0x80},{4,0x20},{6,9},{7,17},{8,1},{9,0x87}}}) {
        auto bad=half;
        bad[index]=value;
        check(!a.import_state(bad) && snapshot(a)==cancelled_half, "VDMA invalide atomique");
    }
}

void hdma_lcd_disable_replay(bool doubled) {
    Rom rom{};
    rom[0x100] = 0xe0; rom[0x101] = 0x40; // LDH [LCDC], A (A=0).
    rom[0x102] = 0x04; // INC B après HDMA.
    InterruptController irq_a, irq_b;
    Bus a(rom, irq_a, Cartridge::ImageKind::synthetic), b(rom, irq_b, Cartridge::ImageKind::synthetic);
    Cpu ca(a, irq_a), cb(b, irq_b);
    if (doubled) {
        a.write_mcycle(0xff4d, 1);
        check(a.begin_stop(), "Préparation double vitesse LCD/HDMA");
        while (a.speed_switching()) a.advance_speed_switch();
    }
    a.write_mcycle(0xff40, 0x80);
    setup(a, 0x81);
    check(!a.dma_blocked() && ca.step() == 3 && ca.state().pc == 0x102 &&
          a.dma_blocked() && a.peek(0xff40) == 0, "Instruction LCDC arme HDMA");
    const auto dots = a.dots();
    for (unsigned i = 0; i < 3; ++i)
        check(ca.step() == 1 && ca.state().pc == 0x102, "CPU suspendu pendant bloc d'extinction");
    restore(a, b);
    std::array<std::uint8_t, Cpu::snapshot_size> cpu{};
    check(ca.export_state(cpu) && cb.import_state(cpu) && b.dma_blocked() &&
          !b.general_dma_blocked(), "Reprise du bloc HDMA LCD éteint");
    while (a.dma_blocked()) {
        check(ca.step() == 1 && cb.step() == 1 && ca.state() == cb.state() &&
              cb.state().pc == 0x102, "CPU suspendu jusqu'au dernier octet");
        same(a, b);
    }
    check(a.dots() - dots == 32 && b.peek(0x800f) == 16 &&
          b.peek(0x8010) == 0 && b.peek(0xff55) == 0,
          "Bloc partiel restauré, attente LCD éteint");
    for (unsigned i = 0; i < 16; ++i)
        check(b.peek(static_cast<std::uint16_t>(0x8000 + i)) == i + 1, "Octets restaurés");
    check(ca.step() == 1 && cb.step() == 1 && ca.state() == cb.state() &&
          cb.state().b == 1, "Première instruction après bloc d'extinction");
    same(a, b);
}

void hdma_bus_and_terminal() {
    const Rom rom{};
    InterruptController irq_a,irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
    // LCD actifs et phases identiques : le futur bloc PPU restaurera cette dépendance.
    a.write_mcycle(0xff40,0x80); b.write_mcycle(0xff40,0x80);
    setup(a,0x81); setup(b,0x81);
    for (unsigned i=0;i<114 && !a.dma_blocked();++i) { tick(a,1); tick(b,1); }
    check(a.dma_blocked(), "HBlank réel");
    tick(a,3); tick(b,3);
    const auto mid=snapshot(a);
    auto empty=DmaState{1,1,0xff,0,0,0,0,1,0,0,0,0,0,0,0,0,0};
    check(b.import_dma_state(empty) && !b.dma_blocked() && b.import_dma_state(mid), "HDMA bus restauré");
    for (unsigned i=0;i<120;++i) { tick(a,1); tick(b,1); same(a,b); }
    check(b.peek(0x801f)==32 && b.peek(0xff55)==0xff, "Second bloc via HBlank réel");
    VramDma dma;
    dma.write_address(0xff53,0x1f); dma.write_address(0xff54,0xf0);
    dma.start(1,false);
    for (int i=0;i<32;++i) dma.tick_dot([](auto){return std::uint8_t{};},[](auto,auto){});
    check(!dma.blocked() && dma.status()==0x80, "Fin de banque conserve restant");
    dma.write_address(0xff54,0xf0);
    const auto terminal=snapshot(dma);
    VramDma restored;
    check(terminal[3]==0xf0 && terminal[4]==0x20 && restored.import_state(terminal) &&
          snapshot(restored)==terminal, "Registre partiellement écrit après fin de banque");
}
}

int main() {
    format_and_rejections();
    oam_restart();
    gdma_cpu_replay();
    hdma_half_dot_and_cancel();
    hdma_lcd_disable_replay(false);
    hdma_lcd_disable_replay(true);
    hdma_bus_and_terminal();
}
