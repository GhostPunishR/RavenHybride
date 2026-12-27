#include "memory/bus.hpp"
#include "cartridge_fixture.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using LcdState = std::array<std::uint8_t,Lcd::snapshot_size>;
using PaletteState = std::array<std::uint8_t,PaletteRam::snapshot_size>;
using DisplayState = std::array<std::uint8_t,Bus::lcd_palette_snapshot_size>;
using Rom = std::array<std::uint8_t,Bus::rom_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

LcdState snapshot(const Lcd& lcd) {
    LcdState bytes{};
    check(lcd.export_state(bytes), "Export LCD");
    return bytes;
}

PaletteState snapshot(const PaletteRam& palette) {
    PaletteState bytes{};
    check(palette.export_state(bytes), "Export palette");
    return bytes;
}

DisplayState snapshot(const Bus& bus) {
    DisplayState bytes{};
    check(bus.export_lcd_palette_state(bytes), "Export LCD/palettes");
    return bytes;
}

void lcd_format() {
    InterruptController irq;
    Lcd lcd(irq);
    check(snapshot(lcd)==LcdState{1,0,0,0,0,0,0,0}, "LCD initial");
    lcd.write_status(0x20);
    lcd.write_compare(0x83);
    lcd.write_control(0x91);
    for (unsigned i=0;i<17;++i) static_cast<void>(lcd.tick_dot(false));
    constexpr LcdState mode2{1,0x91,0x20,0x83,0,17,0,2};
    check(snapshot(lcd)==mode2 && lcd.status()==0xa2 && irq.flags()==0xe2, "Mode 2 et STAT haut");
    irq.set_flags(0);
    std::array<std::uint8_t,9> over{};
    over.fill(0xa5);
    const auto sentinel=over;
    auto under=std::span{over}.first(7);
    check(!lcd.export_state(over) && !lcd.export_state(under) && over==sentinel &&
          !lcd.import_state(over) && !lcd.import_state(under) && !lcd.import_state({}), "Tailles LCD");
    for (auto [index,value] : std::array<std::array<std::uint8_t,2>,8>{{
        {0,2},{1,0},{2,0x21},{4,154},{5,0xff},{6,2},{7,3},{7,0}}}) {
        auto bad=mode2;
        // FF seul reste un dot valide, mais change le niveau STAT attendu.
        bad[index]=value;
        check(!lcd.import_state(bad) && snapshot(lcd)==mode2 && irq.flags()==0xe0, "Refus LCD atomique");
    }
    check(lcd.import_state(mode2) && irq.flags()==0xe0 && !lcd.tick_dot(false) &&
          irq.flags()==0xe0 && lcd.dot()==18, "STAT haut restauré sans nouveau front");
}

void same_dot(Lcd& a,Lcd& b,InterruptController& ia,InterruptController& ib) {
    const bool complete=a.dot()==250; // Fin mode 3 au dot impair 251.
    check(a.tick_dot(complete)==b.tick_dot(complete) && snapshot(a)==snapshot(b) &&
          a.status()==b.status() && ia.flags()==ib.flags(), "Balayage déterministe au dot près");
}

void line_replay() {
    InterruptController ia,ib;
    Lcd a(ia),b(ib);
    a.write_status(0x68); // LYC, mode 2, mode 0.
    a.write_control(0x80);
    ia.set_flags(0);
    for (unsigned i=0;i<80;++i) static_cast<void>(a.tick_dot(false));
    check(a.mode()==Lcd::Mode::drawing && a.blocks(0x8000) &&
          b.import_state(snapshot(a)) && ib.flags()==0xe0, "Mode 3 restauré");
    for (unsigned i=80;i<251;++i) same_dot(a,b,ia,ib);
    check(b.dot()==251 && b.mode()==Lcd::Mode::hblank && !b.blocks(0x8000), "HBlank impair");
    for (unsigned i=251;i<456;++i) same_dot(a,b,ia,ib);
    check(b.ly()==1 && b.mode()==Lcd::Mode::oam && ib.flags()==0xe0, "STAT haut sans doublon");
    for (unsigned i=0;i<143*456;++i) same_dot(a,b,ia,ib);
    check(b.ly()==144 && b.mode()==Lcd::Mode::vblank && (ib.flags()&1u)!=0, "IRQ VBlank");
    ia.set_flags(0); ib.set_flags(0);
    for (unsigned i=0;i<9*456;++i) same_dot(a,b,ia,ib);
    for (unsigned i=0;i<3;++i) same_dot(a,b,ia,ib);
    const auto late=snapshot(a);
    check(late[4]==153 && a.ly()==153 && b.import_state(late), "Dernière ligne à dot 3");
    same_dot(a,b,ia,ib);
    check(b.ly()==0 && b.mode()==Lcd::Mode::vblank && ib.flags()==0xe2, "LY zéro à dot 4 et IRQ LYC");
    for (unsigned i=4;i<456;++i) same_dot(a,b,ia,ib);
    check(b.ly()==0 && b.mode()==Lcd::Mode::oam && b.dot()==0, "Retour ligne 0");
}

void palette_replay() {
    PaletteRam a,b;
    a.write_index(0x80);
    for (unsigned i=0;i<64;++i) a.write_data(static_cast<std::uint8_t>(0xc0+i),true);
    a.write_index(0xbf);
    const auto bytes=snapshot(a);
    check(bytes[0]==1 && bytes[1]==0xbf && bytes[2]==0xc0 && bytes.back()==0xff &&
          b.import_state(bytes) && snapshot(b)==bytes && b.read_data()==0xff, "64 octets et index brut");
    check(b.color(7,3)==0x7ffe, "Bit haut couleur ignoré mais conservé dans la RAM");
    b.write_data(0x55,false);
    check(b.read_index()==0xc0 && b.read_data()==0xc0, "Incrément bloqué et boucle");
    b.write_data(0x42,true);
    check(b.read_index()==0xc1 && snapshot(b)[2]==0x42 && snapshot(b).back()==0xff, "Écriture après reprise");
    const auto current=snapshot(b);
    std::array<std::uint8_t,67> over{};
    over.fill(0x55);
    auto under=std::span{over}.first(65);
    const auto sentinel=over;
    check(!b.export_state(over) && !b.export_state(under) && over==sentinel &&
          !b.import_state(over) && !b.import_state(under) && !b.import_state({}), "Tailles palette");
    auto invalid=current;
    invalid[1]=0x40; invalid.back()=0;
    check(!b.import_state(invalid) && snapshot(b)==current, "Index invalide avant copie");
    invalid[1]=0; invalid[0]=2;
    check(!b.import_state(invalid) && snapshot(b)==current, "Version palette invalide");
}

void combined_bus() {
    const Rom rom{};
    InterruptController ia,ib;
    Bus a(rom,ia,Cartridge::ImageKind::synthetic),b(rom,ib,Cartridge::ImageKind::synthetic);
    const DisplayState initial=[] {
        DisplayState bytes{};
        bytes[0]=1; bytes[1]=1; bytes[9]=1; bytes[75]=1;
        return bytes;
    }();
    check(snapshot(a)==initial && Bus::lcd_palette_snapshot_size==141, "Format bus initial");
    const auto validated=test::banked_rom(0,0,0);
    Bus boot(validated,ia,Cartridge::ImageKind::validated,Bus::BootProfile::cgb_post_boot);
    auto boot_expected=initial;
    boot_expected[2]=0x91;
    for (unsigned i=11;i<75;++i) boot_expected[i]=0xff;
    check(snapshot(boot)==boot_expected, "Profil LCD/palettes post-boot");
    for (auto* bus : {&a,&b}) {
        bus->write_mcycle(0xff68,0x80); bus->write_mcycle(0xff69,0x1f);
        bus->write_mcycle(0xff6a,0xbf); bus->write_mcycle(0xff6b,0x9a);
        bus->write_mcycle(0xff40,0x91);
        for (unsigned i=0;i<30;++i) bus->idle_mcycle();
    }
    const auto saved=snapshot(a);
    const auto cycles=b.mcycles(),dots=b.dots();
    ib.set_flags(0x15);
    check(b.import_lcd_palette_state(initial) && b.peek(0xff40)==0 &&
          b.import_lcd_palette_state(saved) && snapshot(b)==saved &&
          b.mcycles()==cycles && b.dots()==dots && ib.flags()==0xf5 &&
          (b.peek(0xff41)&3u)==3, "Import sans effets périphériques");
    std::array<std::uint8_t,142> over{};
    over.fill(0xa5);
    auto under=std::span{over}.first(140);
    const auto sentinel=over;
    check(!b.export_lcd_palette_state(over) && !b.export_lcd_palette_state(under) &&
          over==sentinel && !b.import_lcd_palette_state(over) && !b.import_lcd_palette_state(under),
          "Tailles du bloc combiné");
    for (unsigned index : {0u,1u,9u,10u,75u,76u}) {
        auto bad=saved;
        bad[index]=0xff;
        if (index>9) bad[11]^=0xff;
        check(!b.import_lcd_palette_state(bad) && snapshot(b)==saved &&
              b.dots()==dots && ib.flags()==0xf5, "Refus des trois sous-blocs atomique");
    }
    // Les deux pipelines ont reçu exactement les mêmes dots avant restauration.
    // Leurs états ne sont pas modifiés par l'import LCD/palettes.
    for (unsigned i=0;i<100;++i) {
        a.idle_mcycle(); b.idle_mcycle();
        check(snapshot(a)==snapshot(b) && a.framebuffer()==b.framebuffer() &&
              a.dots()==b.dots(), "Suite de ligne et pixels identiques");
    }
}
}

int main() {
    lcd_format();
    line_replay();
    palette_replay();
    combined_bus();
}
