#pragma once

#include "cpu/cpu.hpp"

namespace ravenhybride::cgb {

// Une machine CGB possède le contrôleur IRQ partagé, le bus et le CPU.
class Machine {
public:
    explicit Machine(std::span<const std::uint8_t> rom,
                     Cartridge::ImageKind kind = Cartridge::ImageKind::validated,
                     Bus::BootProfile profile = Bus::BootProfile::cgb_post_boot)
        : bus_(rom, interrupts_, kind, profile), cpu_(bus_, interrupts_) {}

    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    [[nodiscard]] std::uint64_t step(std::optional<std::uint8_t>* executed_opcode = nullptr) {
        return cpu_.step(executed_opcode);
    }
    [[nodiscard]] const CpuState& cpu_state() const noexcept { return cpu_.state(); }
    [[nodiscard]] Bus& bus() noexcept { return bus_; }
    [[nodiscard]] const Bus& bus() const noexcept { return bus_; }

    static constexpr std::size_t fixed_snapshot_size = 1 + Cpu::snapshot_size + Bus::fixed_snapshot_size;
    [[nodiscard]] std::size_t snapshot_size() const noexcept { return 1 + Cpu::snapshot_size + bus_.snapshot_size(); }

    // À une frontière de step(), ROM et profil identiques, sans cycle émulé.
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    InterruptController interrupts_;
    Bus bus_;
    Cpu cpu_;
};

} // namespace ravenhybride::cgb
