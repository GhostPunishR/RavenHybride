#include "cartridge_fixture.hpp"
#include "cpu/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace ravenhybride::cgb;

namespace {
using test::banked_rom;
constexpr auto validated = Cartridge::ImageKind::validated;
constexpr auto post_boot = Bus::BootProfile::cgb_post_boot;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void profiles() {
    const auto rom = banked_rom(0, 0, 0);
    InterruptController irq;
    Bus test_bus(rom, irq);
    Cpu test_cpu(test_bus, irq);
    check(test_cpu.state() == CpuState{} && test_bus.peek(0xff40) == 0 &&
          test_bus.peek(0xff04) == 0 && test_bus.peek(0xff26) == 0x70 &&
          test_bus.peek(0xff46) == 0xff && test_bus.peek(0xff70) == 0xf9,
          "Profil de test historique inchangé");
    bool rejected = false;
    try {
        Bus invalid(rom, irq, Cartridge::ImageKind::synthetic, post_boot);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "Le profil post-boot exige un en-tête CGB validé");
}

void registers() {
    for (auto flag : std::array<std::uint8_t, 2>{0x80,0xc0}) {
        auto rom = banked_rom(0, 0, 0);
        rom[0x143] = flag;
        test::seal_header(rom);
        InterruptController irq;
        irq.set_enable(0xff); irq.set_flags(0xff);
        Bus bus(rom, irq, validated, post_boot);
        Cpu cpu(bus, irq);
        const CpuState expected{.a=0x11,.f=0x80,.d=0xff,.e=0x56,.l=0x0d,.sp=0xfffe};
        check(cpu.state() == expected && bus.mcycles() == 0 && bus.dots() == 0,
              "Registres CGB natif, PC 0100 et temps initial nul");
        constexpr std::array<std::array<std::uint16_t, 2>, 30> ports{{
            {0xff00,0xcf},{0xff01,0},{0xff02,0x7c},{0xff04,0x26},{0xff05,0},{0xff06,0},{0xff07,0xf8},{0xff0f,0xe1},
            {0xff10,0x80},{0xff11,0xbf},{0xff12,0xf3},{0xff14,0xbf},{0xff16,0x3f},{0xff17,0},
            {0xff24,0x77},{0xff25,0xf3},{0xff26,0xf1},{0xff40,0x91},{0xff41,0x86},
            {0xff42,0},{0xff43,0},{0xff44,0},{0xff45,0},{0xff46,0},{0xff4a,0},{0xff4b,0},
            {0xff4d,0x7e},{0xff4f,0xfe},{0xff55,0xff},{0xff70,0xf8}}};
        for (const auto& port : ports) check(bus.peek(port[0]) == port[1], "Registre matériel post-boot");
        check(bus.peek(0xffff) == 0 && !bus.dma_blocked() && !bus.double_speed() &&
              !bus.speed_switching() && !bus.joypad_active(), "Périphériques au repos");
        check(bus.peek(0xff76) == 0 && bus.peek(0xff77) == 0 &&
              bus.filtered_audio_level() == FilteredStereoLevel{}, "Canal 1 actif mais silencieux");
        check(bus.peek(0xff69) == 0xff && bus.peek(0xff6b) == 0 &&
              bus.peek(0xc000) == 0 && bus.peek(0xfe00) == 0 && bus.peek(0xff80) == 0,
              "Palette BG blanche et mémoire déterministe");
        std::array<FilteredStereoLevel, 1> samples{};
        check(bus.frames() == 0 && bus.read_audio_samples(samples) == 0, "Aucune trame ni audio préproduit");
        // DIV démarre à 2674 : le prochain changement d'octet est après 35 M-cycles.
        for (unsigned i = 0; i < 34; ++i) bus.idle_mcycle();
        check(bus.peek(0xff04) == 0x26 && bus.peek(0xff46) == 0, "Phase DIV et DMA non déclenché");
        bus.idle_mcycle();
        check(bus.peek(0xff04) == 0x27, "Limite du DIV post-boot");
    }
}

void program() {
    auto rom = banked_rom(0, 0, 0);
    constexpr std::array<std::uint8_t, 6> code{0xea,0x00,0xc0,0xf5,0xd1,0x76};
    std::copy(code.begin(), code.end(), rom.begin() + 0x100);
    InterruptController irq1, irq2;
    Bus first(rom, irq1, validated, post_boot), second(rom, irq2, validated, post_boot);
    Cpu a(first, irq1), b(second, irq2);
    for (unsigned i = 0; i < 4; ++i) {
        static_cast<void>(a.step()); static_cast<void>(b.step());
    }
    check(a.state() == b.state() && a.state().halted && a.state().pc == 0x106 &&
          a.state().d == 0x11 && a.state().e == 0x80 && a.state().sp == 0xfffe &&
          first.peek(0xc000) == 0x11 && first.peek(0xfffc) == 0x80 &&
          first.mcycles() == 12 && first.dots() == 48, "Programme original : A, pile et cycles");
    for (unsigned i = 0; i < 16404; ++i) {
        static_cast<void>(a.step()); static_cast<void>(b.step());
    }
    check(first.frames() == 1 && second.frames() == 1 && first.framebuffer() == second.framebuffer() &&
          first.dots() == second.dots() && a.state() == b.state() &&
          first.peek(0xff44) == 144, "Première trame post-boot reproductible");
    check(std::all_of(first.framebuffer().begin(), first.framebuffer().end(),
                      [](auto pixel) { return pixel == 0x7fff; }), "Fond blanc sans logo");
    std::array<FilteredStereoLevel, 800> samples{};
    const auto count = first.read_audio_samples(samples);
    check(count > 0 && std::all_of(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(count),
          [](const auto& sample) { return sample == FilteredStereoLevel{}; }), "Pas de carillon ni transitoire initial");
}
} // namespace

int main() {
    profiles();
    registers();
    program();
    std::cout << "CGB: profil post-boot, CPU, matériel, vidéo et audio OK\n";
}
