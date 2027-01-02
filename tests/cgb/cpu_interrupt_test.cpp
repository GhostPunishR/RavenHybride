#include "cpu/cpu.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;
using CpuBytes = std::array<std::uint8_t, Cpu::snapshot_size>;
using Clock = std::array<std::uint8_t, Bus::clock_snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

struct Fixture {
    InterruptController irq;
    Bus bus;
    Cpu cpu;

    explicit Fixture(const Rom& rom)
        : bus(rom, irq, Cartridge::ImageKind::synthetic), cpu(bus, irq) {}

    void prepare(std::uint16_t pc, std::uint16_t sp, std::uint8_t ie, std::uint8_t flags,
                 bool doubled, std::uint8_t divider = 0, bool timer = false,
                 std::uint8_t cpu_flags = 1) {
        CpuBytes state{};
        check(cpu.export_state(state), "Export CPU");
        state[9] = static_cast<std::uint8_t>(sp);
        state[10] = static_cast<std::uint8_t>(sp >> 8);
        state[11] = static_cast<std::uint8_t>(pc);
        state[12] = static_cast<std::uint8_t>(pc >> 8);
        state[13] = cpu_flags;
        check(cpu.import_state(state), "Préparation CPU");
        Clock clock{};
        check(bus.export_clock_state(clock), "Export horloges");
        clock[19] = doubled ? 1 : 0;
        clock[21] = divider;
        clock[23] = timer ? 0xff : 0;
        clock[24] = 0x42;
        clock[25] = timer ? 5 : 0;
        check(bus.import_clock_state(clock), "Préparation horloges");
        irq.set_enable(ie);
        irq.set_flags(flags);
    }

    void dispatch(bool doubled, std::uint16_t vector, std::uint16_t sp,
                  std::uint8_t ie, std::uint8_t flags) {
        std::optional<std::uint8_t> opcode = 0x40;
        check(cpu.step(&opcode) == 5 && !opcode && bus.mcycles() == 5 &&
              bus.dots() == (doubled ? 10u : 20u), "Entrée IRQ cinq M-cycles sans opcode");
        check(cpu.state().pc == vector && cpu.state().sp == sp &&
              !cpu.state().ime && !cpu.state().ei_pending, "Vecteur et pile IRQ");
        check(irq.enable() == ie && irq.flags() == static_cast<std::uint8_t>(0xe0 | flags),
              "IE/IF après arbitrage");
    }
};

void stack_registers(bool doubled) {
    const Rom rom{};
    Fixture f(rom);
    // SP=0 : le premier octet est écrit dans IE, pas dans HRAM.
    f.prepare(0x0246, 0, 1, 1, doubled);
    f.dispatch(doubled, 0, 0xfffe, 2, 1);
    check(f.bus.peek(0xfffe) == 0x46, "Pile conservée malgré annulation");

    Fixture redirect(rom);
    redirect.prepare(0x0246, 0, 1, 3, doubled);
    redirect.dispatch(doubled, 0x48, 0xfffe, 2, 1);
    check(redirect.bus.peek(0xfffe) == 0x46, "Nouvelle IRQ sélectionnée");

    Fixture low_ie(rom);
    // SP=1 : IE est écrasé par l'octet bas, après l'échantillonnage.
    low_ie.prepare(0x0401, 1, 2, 3, doubled);
    low_ie.dispatch(doubled, 0x48, 0xffff, 1, 1);

    Fixture low_if(rom);
    // Pile dans I/O : IF est réécrit au quatrième cycle, puis acquitté.
    low_if.prepare(0x0105, 0xff11, 1, 1, doubled);
    low_if.dispatch(doubled, 0x40, 0xff0f, 1, 4);
}

void timer_races(bool doubled) {
    const Rom rom{};
    // DIV=8 : débordement au cycle 2, TIMA rechargé et IF.2 au cycle 3.
    Fixture before(rom);
    before.prepare(0x2345, 0xfffe, 0x0c, 8, doubled, 8, true);
    before.dispatch(doubled, 0x50, 0xfffc, 0x0c, 8);
    check(before.bus.peek(0xfffc) == 0x45 && before.bus.peek(0xfffd) == 0x23,
          "Pile de retour intacte");
    check(before.bus.peek(0xff05) == 0x42, "Reload timer pendant dispatch");

    // DIV=4 : reload au cycle 4, trop tard pour changer le vecteur.
    Fixture after(rom);
    after.prepare(0x2345, 0xfffe, 0x0c, 8, doubled, 4, true);
    after.dispatch(doubled, 0x58, 0xfffc, 0x0c, 4);

    // L'IRQ timer est déjà sélectionnée ; une réassertion au cycle 4
    // est effacée par l'acquittement de cette entrée, pas un second handler.
    Fixture repeated(rom);
    repeated.prepare(0x2345, 0xfffe, 4, 4, doubled, 4, true);
    repeated.dispatch(doubled, 0x50, 0xfffc, 4, 0);
}
void late_requests(bool doubled) {
    const Rom rom{};
    // IE devient 4 au troisième cycle, mais IF.2 ne monte qu'au quatrième.
    // Le dispatch déjà annulé ne doit ni redémarrer ni effacer cette demande.
    Fixture cancelled(rom);
    cancelled.prepare(0x0446, 0, 1, 1, doubled, 4, true);
    cancelled.dispatch(doubled, 0, 0xfffe, 4, 5);

    // DIV=0 : la réassertion timer a lieu pendant le cinquième cycle.
    Fixture last(rom);
    last.prepare(0x2345, 0xfffe, 4, 4, doubled, 0, true);
    last.dispatch(doubled, 0x50, 0xfffc, 4, 0);
}

void fetch_races(bool doubled) {
    // Overflow au cycle de préparation, reload et IF.2 pendant le fetch.
    for (const std::uint8_t instruction : std::array<std::uint8_t, 6>{
             0x00, 0x3c, 0xf3, 0xcb, 0x76, 0x10}) {
        Rom rom{};
        rom[0x100] = instruction;
        rom[0x101] = 0x07;
        rom[0x50] = 0xd9; // RETI
        Fixture f(rom);
        f.prepare(0x100, 0xfffe, 4, 0, doubled, 12, true);
        f.bus.idle_mcycle();
        check(f.irq.pending() == 0 && f.bus.peek(0xff05) == 0,
              "IRQ absente avant fetch");
        const auto dots = f.bus.dots();
        std::optional<std::uint8_t> opcode = 0x40;
        check(f.cpu.step(&opcode) == 6 && !opcode &&
              f.bus.dots() - dots == (doubled ? 12u : 24u),
              "Fetch annulé, puis cinq cycles IRQ");
        check(f.cpu.state().pc == 0x50 && f.cpu.state().sp == 0xfffc &&
              f.cpu.state().a == 0 && !f.cpu.state().ime && !f.cpu.state().halted &&
              !f.cpu.state().stopped && !f.cpu.state().halt_bug &&
              f.bus.peek(0xfffc) == 0 && f.bus.peek(0xfffd) == 1 &&
              f.irq.pending() == 0, "Opcode non exécuté, adresse de fetch empilée");
        check(f.cpu.step() == 4 && f.cpu.state().pc == 0x100 && f.cpu.state().ime,
              "RETI revient sur opcode annulé");
    }
}

void fetch_guards(bool doubled) {
    Rom rom{};
    rom[0x100] = 0x3e; // LD A,$42
    rom[0x101] = 0x42;
    for (const std::uint8_t flags : std::array<std::uint8_t, 3>{0, 1, 2}) {
        Fixture f(rom);
        // IME=0, IE masqué, ou EI en attente : l'instruction doit s'exécuter.
        f.prepare(0x100, 0xfffe, flags == 1 ? 0 : 4, 0, doubled, 12, true, flags);
        f.bus.idle_mcycle();
        std::optional<std::uint8_t> opcode;
        check(f.cpu.step(&opcode) == 2 && opcode == 0x3e &&
              f.cpu.state().a == 0x42 && f.cpu.state().pc == 0x102 &&
              f.cpu.state().ime == (flags != 0) && !f.cpu.state().ei_pending &&
              f.irq.flags() == 0xe4, "Masques et EI protègent le fetch");
        if (flags == 2)
            check(f.cpu.step() == 5 && f.cpu.state().pc == 0x50,
                  "IRQ au step suivant après EI différé");
    }

    Fixture late(rom);
    // Overflow pendant fetch, reload pendant lecture de l'opérande.
    late.prepare(0x100, 0xfffe, 4, 0, doubled, 12, true);
    std::optional<std::uint8_t> opcode;
    check(late.cpu.step(&opcode) == 2 && opcode == 0x3e &&
          late.cpu.state().a == 0x42 && late.cpu.state().pc == 0x102 &&
          late.irq.pending() == 4, "IRQ pendant opérande ne coupe pas instruction");
    check(late.cpu.step() == 5 && late.cpu.state().pc == 0x50 &&
          late.bus.peek(0xfffc) == 2, "Retour après instruction terminée");
}

void oam_stack_dispatch(bool doubled, std::uint8_t page, std::uint16_t sp, unsigned copied) {
    Rom rom{};
    rom[0x50] = 0x04; // INC B dans le handler timer.
    Fixture f(rom);
    const auto high = static_cast<std::uint16_t>(sp - 1);
    const auto low = static_cast<std::uint16_t>(sp - 2);
    f.bus.write_mcycle(high, 0x77);
    f.bus.write_mcycle(low, 0x88);
    const unsigned after = copied + 5 < 160 ? copied + 5 : 160;
    const auto last = static_cast<std::uint16_t>(0xfe00 + after - 1);
    f.bus.write_mcycle(last, 0xa5);
    if (after < 160) f.bus.write_mcycle(static_cast<std::uint16_t>(last + 1), 0xa5);
    f.prepare(0x2345, sp, 4, 4, doubled);
    f.bus.write_mcycle(0xff46, page);
    for (unsigned i = 0; i <= copied; ++i) f.bus.idle_mcycle();
    check(f.bus.peek(last) == 0xa5, "Octet DMA pas encore copié avant IRQ");
    const auto cycles = f.bus.mcycles(), dots = f.bus.dots();
    std::optional<std::uint8_t> opcode = 0x04;
    check(f.cpu.step(&opcode) == 5 && !opcode && f.bus.mcycles() - cycles == 5 &&
          f.bus.dots() - dots == (doubled ? 10u : 20u), "OAM DMA ne suspend pas le dispatch IRQ");
    check(f.cpu.state().pc == 0x50 && f.cpu.state().sp == low && !f.cpu.state().ime &&
          f.irq.enable() == 4 && f.irq.pending() == 0, "Vecteur et acquittement IRQ pendant OAM DMA");
    const bool wram_conflict = page == 0xc0 && sp == 0xc202;
    check(f.bus.peek(high) == (wram_conflict && copied <= 157 ? 0x77 : 0x23) &&
          f.bus.peek(low) == (wram_conflict && copied <= 156 ? 0x88 : 0x45),
          "Pile IRQ selon le bus et la fin de DMA, dernier cycle inclus");
    check(f.bus.peek(last) == 0 && (after == 160 ||
          f.bus.peek(static_cast<std::uint16_t>(last + 1)) == 0xa5),
          "DMA poursuit exactement cinq copies au maximum pendant IRQ");
    // Ne pas figer la valeur électrique du fetch en conflit : seule
    // l'impossibilité d'exécuter le handler ROM est vérifiée ici.
    if (page == 2 && after < 160) {
        (void)f.cpu.step(&opcode);
        check(opcode && *opcode != 0x04 && f.cpu.state().b == 0,
              "Fetch du handler en conflit avec le bus cartouche");
    } else {
        check(f.cpu.step(&opcode) == 1 && opcode == 0x04 && f.cpu.state().b == 1 &&
              f.cpu.state().pc == 0x51, "Handler ROM accessible hors conflit");
    }
}

void oam_timer_fetch(bool doubled, std::uint8_t page) {
    Rom rom{};
    rom[0x100] = 0x3c; // INC A doit être annulé, même si le bus cartouche est bloqué.
    rom[0x50] = 0x04;
    Fixture f(rom);
    f.bus.write_mcycle(0xfe06, 0xa5);
    f.bus.write_mcycle(0xfe07, 0xa5);
    f.bus.write_mcycle(0xff46, page);
    f.bus.idle_mcycle(); // Préparation DMA.
    f.prepare(0x100, 0xfffe, 4, 0, doubled, 12, true);
    f.bus.idle_mcycle(); // Première copie et débordement TIMA.
    check(f.irq.pending() == 0 && f.bus.peek(0xff05) == 0, "IRQ absente avant fetch avec DMA");
    const auto dots = f.bus.dots();
    std::optional<std::uint8_t> opcode = 0x3c;
    check(f.cpu.step(&opcode) == 6 && !opcode &&
          f.bus.dots() - dots == (doubled ? 12u : 24u),
          "IRQ timer annule le fetch durant DMA, sans attente supplémentaire");
    check(f.cpu.state().pc == 0x50 && f.cpu.state().sp == 0xfffc && !f.cpu.state().ime &&
          f.cpu.state().a == 0 && f.bus.peek(0xfffc) == 0 && f.bus.peek(0xfffd) == 1 &&
          f.irq.pending() == 0 && f.bus.peek(0xff05) == 0x43,
          "Adresse de retour et acquittement IRQ timer pendant DMA");
    check(f.bus.peek(0xfe06) == 0 && f.bus.peek(0xfe07) == 0xa5,
          "Six copies DMA pendant fetch annulé et dispatch");
}

void oam_irq_restart(bool doubled) {
    Rom rom{};
    rom[0x200] = 0x9a;
    Fixture f(rom);
    f.bus.write_mcycle(0xc004, 0x55);
    f.bus.write_mcycle(0xc005, 0x66);
    f.prepare(0x0246, 0xff47, 4, 4, doubled);
    f.bus.write_mcycle(0xff46, 0xc0);
    f.bus.idle_mcycle();
    f.bus.idle_mcycle(); // Première copie de WRAM.
    const auto dots = f.bus.dots();
    // L'écriture du PC haut dans FF46 redémarre le DMA au cycle 3.
    check(f.cpu.step() == 5 && f.bus.dots() - dots == (doubled ? 10u : 20u) &&
          f.cpu.state().pc == 0x50 && f.cpu.state().sp == 0xff45 &&
          f.irq.pending() == 0, "Dispatch IRQ avec pile sur FF46");
    check(f.bus.peek(0xff46) == 2 && f.bus.peek(0xff45) == 0x46 &&
          f.bus.peek(0xfe00) == 0x9a && f.bus.peek(0xfe04) == 0x55 &&
          f.bus.peek(0xfe05) == 0, "Dernière copie WRAM puis première copie ROM pendant IRQ");
}

void programmed_cancellation() {
    Rom rom{};
    constexpr std::array<std::uint8_t, 11> program{
        0x31, 0x00, 0x00, 0x3e, 0x04, 0xe0, 0xff, 0xe0, 0x0f, 0xfb, 0x00
    };
    for (std::size_t i = 0; i < program.size(); ++i) rom[0x100 + i] = program[i];
    rom[0] = 0x3c; // INC A sur le vecteur annulé.
    Fixture f(rom);
    check(f.cpu.step() == 3 && f.cpu.step() == 2 && f.cpu.step() == 3 &&
          f.cpu.step() == 3 && f.cpu.step() == 1 && f.cpu.step() == 1 &&
          f.cpu.state().pc == 0x10b && f.cpu.state().ime, "Programme original prépare IE/SP/EI");
    check(f.cpu.step() == 5 && f.cpu.state().pc == 0 && f.cpu.state().sp == 0xfffe &&
          f.bus.peek(0xfffe) == 0x0b && f.irq.enable() == 1 && f.irq.flags() == 0xe4,
          "Annulation depuis un programme exécuté");
    check(f.cpu.step() == 1 && f.cpu.state().pc == 1 && f.cpu.state().a == 5,
          "Exécution au vecteur zéro");
}

}

int main() {
    programmed_cancellation();
    for (bool doubled : {false, true}) {
        stack_registers(doubled);
        timer_races(doubled);
        late_requests(doubled);
        fetch_races(doubled);
        fetch_guards(doubled);
        oam_irq_restart(doubled);
        for (const std::uint8_t page : {std::uint8_t{2}, std::uint8_t{0x80}, std::uint8_t{0xc0}}) {
            for (const std::uint16_t sp : {std::uint16_t{0xc202}, std::uint16_t{0xfffe}})
                for (const unsigned copied : {1u, 156u, 157u, 158u})
                    oam_stack_dispatch(doubled, page, sp, copied);
            oam_timer_fetch(doubled, page);
        }
    }
}
