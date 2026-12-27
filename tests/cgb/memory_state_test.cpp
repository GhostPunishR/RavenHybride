#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::array<std::uint8_t, Bus::rom_size>;
using IrqState = std::array<std::uint8_t, InterruptController::snapshot_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

std::vector<std::uint8_t> memory(const Bus& bus) {
    std::vector<std::uint8_t> bytes(Bus::memory_snapshot_size);
    check(bus.export_memory_state(bytes), "Export mémoire");
    return bytes;
}

IrqState interrupts(const InterruptController& irq) {
    IrqState bytes{};
    check(irq.export_state(bytes), "Export IRQ");
    return bytes;
}

void irq_state() {
    InterruptController irq;
    check(interrupts(irq) == IrqState{1,0,0}, "IRQ initial");
    irq.set_enable(0xff);
    irq.set_flags(0xf5);
    check(interrupts(irq) == IrqState{1,0xff,0x15}, "IE complet et IF brut");
    constexpr IrqState valid{1,0xa5,0x15};
    check(irq.import_state(valid) && irq.enable() == 0xa5 &&
          irq.flags() == 0xf5 && irq.pending() == 5, "IRQ restaurées");
    std::array<std::uint8_t,4> oversized{0xaa,0xaa,0xaa,0xaa};
    auto short_bytes = std::span{oversized}.first(2);
    check(!irq.export_state(oversized) && !irq.export_state(short_bytes) &&
          oversized == std::array<std::uint8_t,4>{0xaa,0xaa,0xaa,0xaa}, "Export IRQ refusé");
    check(!irq.import_state(oversized) && !irq.import_state(short_bytes) &&
          !irq.import_state({}) && !irq.import_state(IrqState{2,0,0}) &&
          !irq.import_state(IrqState{1,0,0xe0}) && interrupts(irq) == valid, "Refus IRQ atomique");
    irq.acknowledge(1);
    check(irq.pending() == 4 && irq.flags() == 0xf4, "Acquittement après reprise");
}

void fill_memory(Bus& bus, std::vector<std::uint8_t>& expected) {
    bus.write_mcycle(0xc000,0x90);
    bus.write_mcycle(0xefff,0x91);
    expected[3] = 0x90;
    expected[3 + 0xfff] = 0x91;
    for (unsigned bank = 1; bank <= 7; ++bank) {
        bus.write_mcycle(0xff70,static_cast<std::uint8_t>(bank));
        bus.write_mcycle(0xd000,static_cast<std::uint8_t>(bank));
        bus.write_mcycle(0xfdff,static_cast<std::uint8_t>(bank + 0x10));
        bus.write_mcycle(0xdfff,static_cast<std::uint8_t>(bank + 0x20));
        expected[3 + bank * 0x1000] = static_cast<std::uint8_t>(bank);
        expected[3 + bank * 0x1000 + 0xdff] = static_cast<std::uint8_t>(bank + 0x10);
        expected[3 + bank * 0x1000 + 0xfff] = static_cast<std::uint8_t>(bank + 0x20);
    }
    for (unsigned bank = 0; bank < 2; ++bank) {
        bus.write_mcycle(0xff4f,static_cast<std::uint8_t>(bank));
        bus.write_mcycle(0x8000,static_cast<std::uint8_t>(0xf0 + bank));
        bus.write_mcycle(0x9fff,static_cast<std::uint8_t>(0xf2 + bank));
        expected[3 + 0x8000 + bank * 0x2000] = static_cast<std::uint8_t>(0xf0 + bank);
        expected[3 + 0x8000 + bank * 0x2000 + 0x1fff] = static_cast<std::uint8_t>(0xf2 + bank);
    }
    bus.write_mcycle(0xfe00,0x42);
    bus.write_mcycle(0xfe9f,0x43);
    bus.write_mcycle(0xff80,0x44);
    bus.write_mcycle(0xfffe,0x45);
    expected[3 + 0xc000] = 0x42;
    expected[3 + 0xc000 + 159] = 0x43;
    expected[3 + 0xc000 + 160] = 0x44;
    expected.back() = 0x45;
    bus.write_mcycle(0xff70,0);
    expected[1] = 0;
    expected[2] = 1;
}

void memory_state() {
    const Rom rom{};
    InterruptController irq, other_irq;
    Bus source(rom,irq,Cartridge::ImageKind::synthetic);
    Bus target(rom,other_irq,Cartridge::ImageKind::synthetic);
    std::vector<std::uint8_t> expected(49442);
    expected[0] = 1;
    expected[1] = 1;
    check(memory(source) == expected, "Format initial exact");
    fill_memory(source,expected);
    check(memory(source) == expected, "Ordre physique et positions exactes");
    target.write_mcycle(0xff06,0x99);
    target.write_mcycle(0xff4d,1);
    target.write_mcycle(0xff68,0x80);
    target.write_mcycle(0xff69,0x66);
    target.write_mcycle(0xff68,0);
    other_irq.set_enable(0xff);
    other_irq.set_flags(0x1f);
    const auto cycles = target.mcycles(), dots = target.dots();
    check(target.import_memory_state(expected) && memory(target) == expected, "Reprise mémoire");
    check(target.mcycles() == cycles && target.dots() == dots && target.peek(0xff06) == 0x99 &&
          target.peek(0xff4d) == 0x7f && target.peek(0xff69) == 0x66 &&
          interrupts(other_irq) == IrqState{1,0xff,0x1f}, "Périphériques indépendants");
    check(target.peek(0xff70) == 0xf8 && target.peek(0xd000) == 1 &&
          target.peek(0xff4f) == 0xff && target.peek(0x8000) == 0xf1 &&
          target.peek(0xfe9f) == 0x43 && target.peek(0xfffe) == 0x45, "Banques et extrémités restaurées");
    for (unsigned bank = 1; bank <= 7; ++bank) {
        target.write_mcycle(0xff70,static_cast<std::uint8_t>(bank));
        check(target.peek(0xf000) == bank && target.peek(0xddff) == bank + 0x10 &&
              target.peek(0xdfff) == bank + 0x20 && target.peek(0xe000) == 0x90, "Toutes banques WRAM");
    }
    target.write_mcycle(0xff4f,0);
    check(target.peek(0x8000) == 0xf0 && target.peek(0x9fff) == 0xf2, "VRAM non sélectionnée");
}

void rejection_and_full_payload() {
    const Rom rom{};
    InterruptController irq;
    Bus bus(rom,irq,Cartridge::ImageKind::synthetic);
    auto bytes = memory(bus);
    for (std::size_t i = 3; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>((i * 13 + i / 256) & 0xff);
    check(bus.import_memory_state(bytes) && memory(bus) == bytes, "Chaque octet préservé");
    std::vector<std::uint8_t> bad(bytes.size()+1,0xa5);
    const auto sentinel = bad;
    auto short_bytes = std::span{bad}.first(bytes.size()-1);
    check(!bus.export_memory_state(bad) && !bus.export_memory_state(short_bytes) &&
          bad == sentinel, "Export mémoire refusé sans écriture");
    check(!bus.import_memory_state(bad) && !bus.import_memory_state(short_bytes) &&
          !bus.import_memory_state({}), "Taille refusée");
    for (std::size_t i = 0; i < 3; ++i) {
        bad = bytes;
        bad[i] = 0xff;
        bad.back() ^= 0xff;
        check(!bus.import_memory_state(bad) && memory(bus) == bytes &&
              bus.mcycles() == 0 && bus.dots() == 0, "En-tête invalide sans mutation");
    }
}

void cpu_replay() {
    Rom rom{};
    rom[0x100] = 0xfb; // EI
    rom[0x101] = 0x00; // NOP
    rom[0x40] = 0x7e;  // LD A,[HL]
    InterruptController irq_a, irq_b;
    Bus a(rom,irq_a,Cartridge::ImageKind::synthetic);
    Bus b(rom,irq_b,Cartridge::ImageKind::synthetic);
    Cpu cpu_a(a,irq_a), cpu_b(b,irq_b);
    std::array<std::uint8_t,Cpu::snapshot_size> state{};
    check(cpu_a.export_state(state), "CPU initial");
    state[7] = 0xd0;
    state[9] = 0xfe; state[10] = 0xff;
    check(cpu_a.import_state(state), "HL et SP source");
    a.write_mcycle(0xff70,3); b.idle_mcycle();
    a.write_mcycle(0xd000,0x9c); b.idle_mcycle();
    irq_a.set_enable(1); irq_a.request(1);
    check(cpu_a.step() == 1 && cpu_a.step() == 1, "Activation IME");
    b.idle_mcycle(); b.idle_mcycle();
    check(cpu_a.export_state(state) && cpu_b.import_state(state) &&
          b.import_memory_state(memory(a)) && irq_b.import_state(interrupts(irq_a)), "Trois blocs restaurés");
    check(cpu_a.step() == 5 && cpu_b.step() == 5 && cpu_a.step() == 2 && cpu_b.step() == 2 &&
          cpu_a.state() == cpu_b.state() && cpu_b.state().a == 0x9c &&
          b.peek(0xfffc) == 2 && b.peek(0xfffd) == 1 &&
          memory(a) == memory(b) && interrupts(irq_a) == interrupts(irq_b) &&
          a.dots() == b.dots() && a.mcycles() == b.mcycles(), "IRQ, pile et lecture banque après reprise");
}
}

int main() {
    irq_state();
    memory_state();
    rejection_and_full_payload();
    cpu_replay();
}
