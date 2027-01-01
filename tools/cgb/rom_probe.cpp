#include "machine/machine.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <string_view>
#include <system_error>
#include <vector>

using namespace ravenhybride::cgb;

namespace {
using Rom = std::vector<std::uint8_t>;

bool read_rom(const char* path, Rom& rom) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto length = static_cast<std::streamoff>(input.tellg());
    if (length < static_cast<std::streamoff>(Cartridge::rom_size) ||
        length > static_cast<std::streamoff>(Cartridge::max_rom_size)) return false;
    rom.resize(static_cast<std::size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(rom.data()), static_cast<std::streamsize>(rom.size())) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
    return true;
}

std::uint64_t framebuffer_hash(const Bus& bus) {
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto pixel : bus.framebuffer()) {
        hash = (hash ^ (pixel & 0xffu)) * 1099511628211ull;
        hash = (hash ^ (pixel >> 8u)) * 1099511628211ull;
    }
    return hash;
}

void report(const Machine& machine, std::uint64_t steps, std::string_view status) {
    const auto& s = machine.cpu_state();
    const auto& bus = machine.bus();
    std::cout << "status=" << status << "\nsteps=" << steps << "\ndots=" << bus.dots()
              << "\nframes=" << bus.frames() << "\n" << std::hex
              << "pc=0x" << s.pc << " sp=0x" << s.sp
              << " a=0x" << unsigned(s.a) << " f=0x" << unsigned(s.f)
              << " b=0x" << unsigned(s.b) << " c=0x" << unsigned(s.c)
              << " d=0x" << unsigned(s.d) << " e=0x" << unsigned(s.e)
              << " h=0x" << unsigned(s.h) << " l=0x" << unsigned(s.l)
              << "\nly=0x" << unsigned(bus.peek(0xff44)) << " stat=0x" << unsigned(bus.peek(0xff41))
              << " if=0x" << unsigned(bus.peek(0xff0f)) << " ie=0x" << unsigned(bus.peek(0xffff))
              << "\nframebuffer_fnv1a64=0x" << framebuffer_hash(bus) << '\n';
}
// Protocole public Mooneye : le résultat n'est interprété qu'après LD B,B.
std::string_view mooneye_result(const CpuState& s) {
    const std::array registers{s.b, s.c, s.d, s.e, s.h, s.l};
    if (registers == std::array<std::uint8_t, 6>{3, 5, 8, 13, 21, 34}) return "test_pass";
    if (registers == std::array<std::uint8_t, 6>{0x42, 0x42, 0x42, 0x42, 0x42, 0x42}) return "test_fail";
    return {};
}

int run_probe(const Rom& rom, std::uint64_t budget, Bus::BootProfile profile, bool mooneye) {
    Machine machine(rom, Cartridge::ImageKind::validated, profile);
    const auto& bus = machine.bus();
    std::uint64_t steps{};
    try {
        while (steps < budget) {
            const auto before = bus.dots();
            std::optional<std::uint8_t> opcode;
            static_cast<void>(machine.step(mooneye ? &opcode : nullptr));
            ++steps;
            if (opcode == 0x40) {
                const auto result = mooneye_result(machine.cpu_state());
                if (!result.empty()) {
                    report(machine, steps, result);
                    return result == "test_pass" ? EXIT_SUCCESS : EXIT_FAILURE;
                }
            }
            if (machine.cpu_state().stopped && bus.dots() == before) {
                report(machine, steps, "stopped");
                return mooneye ? EXIT_FAILURE : EXIT_SUCCESS;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        report(machine, steps, "error");
        return EXIT_FAILURE;
    }
    report(machine, steps, "budget_reached");
    return mooneye ? EXIT_FAILURE : EXIT_SUCCESS;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3 || argc > 5) {
        std::cerr << "Usage: cgb_rom_probe <ROM CGB ROM-only, MBC1, MBC2, MBC3 avec ou sans RTC, ou MBC5 avec ou sans vibration> <1..100000000 steps> [--test-entry] [--mooneye]\n";
        return EXIT_FAILURE;
    }
    auto profile = Bus::BootProfile::cgb_post_boot;
    bool mooneye = false;
    for (int i = 3; i < argc; ++i) {
        const std::string_view option(argv[i]);
        if (option == "--test-entry" && profile == Bus::BootProfile::cgb_post_boot)
            profile = Bus::BootProfile::test_entry;
        else if (option == "--mooneye" && !mooneye)
            mooneye = true;
        else {
            std::cerr << "Option inconnue ou dupliquée\n";
            return EXIT_FAILURE;
        }
    }
    std::uint64_t budget{};
    const std::string_view arg(argv[2]);
    const auto parsed = std::from_chars(arg.data(), arg.data() + arg.size(), budget);
    if (parsed.ec != std::errc{} || parsed.ptr != arg.data() + arg.size() || budget == 0 || budget > 100000000) {
        std::cerr << "Budget invalide\n";
        return EXIT_FAILURE;
    }
    try {
        Rom rom;
        if (!read_rom(argv[1], rom)) {
            std::cerr << "ROM illisible ou taille hors limites (32 Kio à 8 Mio)\n";
            return EXIT_FAILURE;
        }
        return run_probe(rom, budget, profile, mooneye);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
