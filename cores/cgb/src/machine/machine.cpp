#include "machine/machine.hpp"

namespace ravenhybride::cgb {

namespace {
constexpr std::size_t bus_offset = 1 + Cpu::snapshot_size;

bool allows_speed_switch(const CpuState& cpu) noexcept {
    return !cpu.ei_pending && !cpu.halted && !cpu.halt_bug && !cpu.stopped;
}
}

bool Machine::export_state(std::span<std::uint8_t> bytes) const noexcept {
    if (bytes.size() != snapshot_size() ||
        (bus_.speed_switching() && !allows_speed_switch(cpu_.state())) ||
        !bus_.export_state(bytes.subspan(bus_offset))) return false;
    bytes[0] = 2;
    return cpu_.export_state(bytes.subspan(1, Cpu::snapshot_size));
}

bool Machine::import_state(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != snapshot_size() || bytes[0] != 2) return false;
    auto candidate = cpu_;
    const auto cpu = bytes.subspan(1, Cpu::snapshot_size);
    // Le candidat conserve les références mais le codec CPU ne les utilise pas.
    if (!candidate.import_state(cpu) ||
        !bus_.import_state(bytes.subspan(bus_offset), allows_speed_switch(candidate.state()))) return false;
    // Le bus est atomique ; le dernier import CPU est déjà validé.
    return cpu_.import_state(cpu);
}

} // namespace ravenhybride::cgb
