#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using Snapshot = std::array<std::uint8_t, Cpu::snapshot_size>;
using Rom = std::array<std::uint8_t, Bus::rom_size>;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

Rom rom_with(std::span<const std::uint8_t> program) {
    Rom rom{};
    std::copy(program.begin(), program.end(), rom.begin() + 0x100);
    return rom;
}

Snapshot snapshot(const Cpu& cpu) {
    Snapshot bytes{};
    check(cpu.export_state(bytes), "Export du CPU");
    return bytes;
}

struct Fixture {
    InterruptController irq;
    Bus bus;
    Cpu cpu;

    explicit Fixture(const Rom& rom)
        : bus(rom, irq, Cartridge::ImageKind::synthetic), cpu(bus, irq) {}
};

void format_and_rejections() {
    Fixture f(Rom{});
    constexpr Snapshot initial{1,0,0,0,0,0,0,0,0,0,0,0,1,0};
    check(snapshot(f.cpu) == initial, "Format v1 initial");
    constexpr Snapshot sample{1,0x12,0xb0,0x34,0x56,0x78,0x9a,0xbc,0xde,
                              0x34,0x12,0x78,0x56,3};
    check(f.cpu.import_state(sample), "Import des registres");
    const CpuState expected{.a=0x12,.f=0xb0,.b=0x34,.c=0x56,.d=0x78,.e=0x9a,
                            .h=0xbc,.l=0xde,.sp=0x1234,.pc=0x5678,
                            .ime=true,.ei_pending=true};
    check(f.cpu.state() == expected && snapshot(f.cpu) == sample, "Encodage exact");
    f.irq.set_enable(0xff);
    f.irq.set_flags(0x15);
    std::array<std::uint8_t, Cpu::snapshot_size + 1> oversized{};
    oversized.fill(0xa5);
    const auto sentinel = oversized;
    auto short_bytes = std::span{oversized}.first(Cpu::snapshot_size - 1);
    check(!f.cpu.export_state(oversized) && !f.cpu.export_state(short_bytes) &&
          oversized == sentinel, "Export de taille incorrecte sans écriture");
    check(!f.cpu.import_state(oversized) && !f.cpu.import_state(short_bytes) &&
          !f.cpu.import_state({}), "Import de taille incorrecte");
    for (auto index : {0u,2u,13u}) {
        auto bad = sample;
        bad[index] |= index == 0 ? 2u : index == 2 ? 1u : 0x80u;
        check(!f.cpu.import_state(bad) && f.cpu.state() == expected,
              "Version ou bits réservés invalides");
    }
    for (auto flags : std::array<std::uint8_t, 4>{12,20,24,28}) {
        auto bad = sample;
        bad[13] = flags;
        check(!f.cpu.import_state(bad) && f.cpu.state() == expected,
              "Modes CPU incompatibles");
    }
    check(snapshot(f.cpu) == sample && f.bus.mcycles() == 0 && f.bus.dots() == 0 &&
          f.irq.enable() == 0xff && f.irq.flags() == 0xf5, "Refus atomique et aucun effet bus");
}

void restore(Fixture& source, Fixture& target) {
    auto cleared = snapshot(target.cpu);
    cleared[1] ^= 0xff;
    cleared[13] = 0;
    check(target.cpu.import_state(cleared), "Perturbation du CPU cible");
    const auto cycles = target.bus.mcycles();
    const auto dots = target.bus.dots();
    check(target.cpu.import_state(snapshot(source.cpu)) && target.cpu.state() == source.cpu.state() &&
          target.bus.mcycles() == cycles && target.bus.dots() == dots, "Restauration sans cycles");
}

void same_step(Fixture& a, Fixture& b, std::uint64_t cycles) {
    check(a.cpu.step() == cycles && b.cpu.step() == cycles, "M-cycles après restauration");
    check(a.cpu.state() == b.cpu.state() && a.bus.dots() == b.bus.dots() &&
          a.bus.mcycles() == b.bus.mcycles() &&
          a.irq.flags() == b.irq.flags(), "Réexécution déterministe");
}

void program_and_interrupt() {
    constexpr std::array<std::uint8_t, 15> program{
        0x31,0xfe,0xff,0x01,0x34,0x12,0x21,0x00,0xc0,0x3e,0x42,
        0xfb,0x77,0xc5,0xd1
    };
    auto rom = rom_with(program);
    rom[0x40] = 0xd9;
    Fixture a(rom), b(rom);
    for (auto cycles : std::array<std::uint64_t,5>{3,3,3,2,1}) same_step(a,b,cycles);
    check(snapshot(a.cpu)[13] == 2, "EI différé enregistré");
    restore(a,b);
    a.irq.set_enable(1); b.irq.set_enable(1);
    a.irq.request(1); b.irq.request(1);
    same_step(a,b,2);
    check(a.cpu.state().ime && a.bus.peek(0xc000) == 0x42 &&
          b.bus.peek(0xc000) == 0x42, "EI différé puis écriture WRAM");
    same_step(a,b,5);
    check(a.cpu.state().pc == 0x40 && b.bus.peek(0xfffc) == 0x0d &&
          b.bus.peek(0xfffd) == 1, "Pile IRQ après reprise");
    same_step(a,b,4);
    same_step(a,b,4);
    same_step(a,b,3);
    check(a.cpu.state().d == 0x12 && b.cpu.state().e == 0x34, "PUSH/POP après reprise");
}

void sleep_modes() {
    constexpr std::array<std::uint8_t,3> halt_program{0x76,0x3e,0x42};
    const auto halt_rom = rom_with(halt_program);
    Fixture a(halt_rom), b(halt_rom);
    same_step(a,b,1);
    check(snapshot(a.cpu)[13] == 4, "HALT enregistré");
    restore(a,b);
    same_step(a,b,1);
    a.irq.set_enable(1); b.irq.set_enable(1);
    a.irq.request(1); b.irq.request(1);
    same_step(a,b,2);
    check(a.cpu.state().a == 0x42, "Sortie HALT");
    Fixture c(halt_rom), d(halt_rom);
    c.irq.set_enable(1); d.irq.set_enable(1);
    c.irq.request(1); d.irq.request(1);
    same_step(c,d,1);
    check(snapshot(c.cpu)[13] == 8, "HALT bug enregistré");
    restore(c,d);
    same_step(c,d,2);
    check(c.cpu.state().a == 0x3e && c.cpu.state().pc == 0x102, "Fetch dupliqué après reprise");
    constexpr std::array<std::uint8_t,3> stop_program{0x10,0x00,0x00};
    const auto stop_rom = rom_with(stop_program);
    Fixture e(stop_rom), f(stop_rom);
    e.bus.write_mcycle(0xff00,0x10); f.bus.write_mcycle(0xff00,0x10);
    same_step(e,f,1);
    check(snapshot(e.cpu)[13] == 16, "STOP enregistré");
    restore(e,f);
    same_step(e,f,0);
    e.bus.set_buttons(0x10); f.bus.set_buttons(0x10);
    same_step(e,f,1);
    check(!e.cpu.state().stopped && e.cpu.state().pc == 0x103, "Réveil JOYP après reprise");
}
}

int main() {
    format_and_rejections();
    program_and_interrupt();
    sleep_modes();
}
