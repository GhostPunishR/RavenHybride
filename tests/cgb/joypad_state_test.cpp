#include "cpu/cpu.hpp"
#include "cartridge_fixture.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using JoypadState = std::array<std::uint8_t, Joypad::snapshot_size>;
using Rom = std::array<std::uint8_t, Bus::rom_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

JoypadState snapshot(const Joypad& joypad) {
    JoypadState bytes{};
    check(joypad.export_state(bytes), "Export joypad");
    return bytes;
}

JoypadState snapshot(const Bus& bus) {
    JoypadState bytes{};
    check(bus.export_joypad_state(bytes), "Export JOYP bus");
    return bytes;
}

void format_and_rejections() {
    InterruptController irq;
    Joypad joypad(irq);
    check(snapshot(joypad) == JoypadState{1,0x30,0,0}, "Format initial");
    joypad.write(0x20);
    joypad.set_buttons(0x91);
    joypad.set_buttons(0);
    constexpr JoypadState pending{1,0x20,0,1};
    check(snapshot(joypad) == pending && irq.flags() == 0xf0, "Réveil conservé après relâchement");
    irq.set_flags(0);
    irq.set_enable(0x1f);
    std::array<std::uint8_t,5> over{};
    over.fill(0xa5);
    const auto sentinel = over;
    auto under = std::span{over}.first(3);
    check(!joypad.export_state(over) && !joypad.export_state(under) &&
          !joypad.export_state({}) && over == sentinel, "Export de taille incorrecte");
    check(!joypad.import_state(over) && !joypad.import_state(under) &&
          !joypad.import_state({}) && snapshot(joypad) == pending, "Import de taille incorrecte");
    for (auto invalid : std::array<JoypadState,4>{{
        {2,0x20,0,0},{1,0x21,0xff,0},{1,0xe0,0xff,0},{1,0,0xff,2}}}) {
        check(!joypad.import_state(invalid) && snapshot(joypad) == pending &&
              irq.flags() == 0xe0 && irq.enable() == 0x1f, "Refus atomique");
    }
    check(joypad.take_wake() && !joypad.take_wake(), "Réveil consommé une seule fois");
}

void all_line_states() {
    InterruptController irq;
    Joypad joypad(irq);
    irq.set_flags(0x05);
    irq.set_enable(0xff);
    for (unsigned select : {0u,0x10u,0x20u,0x30u}) {
        for (unsigned buttons=0; buttons<256; ++buttons) {
            unsigned low=15;
            if ((select & 0x10u)==0) low &= ~(buttons & 15u);
            if ((select & 0x20u)==0) low &= ~(buttons >> 4u);
            for (unsigned wake : {0u,1u}) {
                const JoypadState bytes{1,static_cast<std::uint8_t>(select),
                    static_cast<std::uint8_t>(buttons),static_cast<std::uint8_t>(wake)};
                check(joypad.import_state(bytes) && snapshot(joypad)==bytes &&
                      joypad.read()==(0xc0u|select|low) && joypad.active()==(low!=15u) &&
                      irq.flags()==0xe5 && irq.enable()==0xff, "Tous états JOYP sans IRQ parasite");
                check(joypad.take_wake()==(wake!=0) && !joypad.take_wake(), "Wake indépendant des lignes");
            }
        }
    }
}

void edges_after_restore() {
    InterruptController irq;
    Joypad joypad(irq);
    check(joypad.import_state(JoypadState{1,0x20,1,0}) && joypad.read()==0xee &&
          irq.flags()==0xe0, "Touche tenue restaurée sans front");
    joypad.set_buttons(1);
    check(!joypad.take_wake() && irq.flags()==0xe0, "Pas de répétition sur ligne basse");
    joypad.set_buttons(0);
    check(!joypad.take_wake() && irq.flags()==0xe0, "Relâchement sans front descendant");
    joypad.set_buttons(1);
    check(joypad.take_wake() && irq.flags()==0xf0, "Nouvel appui déclenche IRQ");
    irq.set_flags(0);
    check(joypad.import_state(JoypadState{1,0x30,0x10,0}), "Touche masquée restaurée");
    joypad.write(0x10);
    check(joypad.read()==0xde && irq.flags()==0xf0 && joypad.take_wake(),
          "Sélection d'une rangée avec touche tenue");
}

void stop_replay() {
    Rom rom{};
    rom[0x100]=0x10; rom[0x102]=0x04; // STOP puis INC B.
    InterruptController irq_a,irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic), b(rom,irq_b,Cartridge::ImageKind::synthetic);
    Cpu ca(a,irq_a), cb(b,irq_b);
    a.write_mcycle(0xff00,0x20);
    check(ca.step()==1 && ca.state().stopped, "Entrée STOP");
    std::array<std::uint8_t,Cpu::snapshot_size> cpu_bytes{};
    std::array<std::uint8_t,Bus::clock_snapshot_size> clock_bytes{};
    std::array<std::uint8_t,InterruptController::snapshot_size> irq_bytes{};
    check(ca.export_state(cpu_bytes) && a.export_clock_state(clock_bytes) &&
          irq_a.export_state(irq_bytes) && cb.import_state(cpu_bytes) &&
          b.import_clock_state(clock_bytes) && irq_b.import_state(irq_bytes) &&
          b.import_joypad_state(snapshot(a)), "Restauration STOP sans appui");
    const auto dots=b.dots(), cycles=b.mcycles();
    a.set_buttons(0x10); b.set_buttons(0x10);
    check(ca.step()==0 && cb.step()==0 && b.dots()==dots && b.mcycles()==cycles &&
          cb.state().stopped, "Rangée masquée ne réveille pas");
    a.set_buttons(0x11); a.set_buttons(0x10);
    irq_a.set_flags(0); // L'IRQ IF est indépendante du latch de réveil.
    check(snapshot(a)==JoypadState{1,0x20,0x10,1} &&
          irq_a.export_state(irq_bytes) && irq_b.import_state(irq_bytes) &&
          b.import_joypad_state(snapshot(a)) && b.dots()==dots && b.mcycles()==cycles &&
          irq_b.flags()==0xe0 && !b.joypad_active(), "Réveil fugitif restauré sans effet voisin");
    check(ca.step()==1 && cb.step()==1 && ca.state()==cb.state() &&
          !cb.state().stopped && cb.state().b==1 && cb.state().pc==0x103 &&
          a.dots()==b.dots() && a.mcycles()==b.mcycles() && snapshot(a)==snapshot(b) &&
          !b.take_stop_wake() && irq_b.flags()==0xe0, "Réveil STOP et reprise déterministe");
}

void bus_boundary() {
    auto rom=test::banked_rom(0,0,0);
    InterruptController irq;
    Bus bus(rom,irq,Cartridge::ImageKind::validated,Bus::BootProfile::cgb_post_boot);
    check(snapshot(bus)==JoypadState{1,0,0,0} && Bus::joypad_snapshot_size==4, "Profil post-boot");
    bus.write_mcycle(0xc000,0x42);
    const auto dots=bus.dots(),cycles=bus.mcycles();
    const auto before=irq.flags();
    check(bus.import_joypad_state(JoypadState{1,0,0xff,0}) &&
          bus.peek(0xff00)==0xc0 && bus.peek(0xc000)==0x42 &&
          bus.dots()==dots && bus.mcycles()==cycles && irq.flags()==before,
          "Bus sans cycles, écriture mémoire ni IRQ");
    check(!bus.import_joypad_state(JoypadState{1,0x40,0,1}) &&
          snapshot(bus)==JoypadState{1,0,0xff,0}, "Refus bus atomique");
}
}

int main() {
    format_and_rejections();
    all_line_states();
    edges_after_restore();
    stop_replay();
    bus_boundary();
}
