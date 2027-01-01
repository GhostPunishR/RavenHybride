#pragma once

#include "interrupts/interrupt_controller.hpp"
#include "memory/bus.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ravenhybride::cgb {

struct CpuState {
    std::uint8_t a{}, f{}, b{}, c{}, d{}, e{}, h{}, l{};
    std::uint16_t sp{};
    std::uint16_t pc{0x0100};
    bool ime{};
    bool ei_pending{};
    bool halted{};
    bool halt_bug{};
    bool stopped{};

    bool operator==(const CpuState&) const = default;
};

// Interpréteur de référence SM83. Le profil de démarrage est porté par le bus.
class Cpu {
public:
    Cpu(Bus& bus, InterruptController& interrupts) noexcept
        : bus_(bus), interrupts_(interrupts) {
        if (bus.boot_profile() == Bus::BootProfile::cgb_post_boot) {
            state_.a = 0x11;
            state_.f = 0x80;
            state_.d = 0xff;
            state_.e = 0x56;
            state_.l = 0x0d;
            state_.sp = 0xfffe;
        }
    }

    [[nodiscard]] const CpuState& state() const noexcept { return state_; }
    // Opcode principal exécuté, absent si le step ne termine aucune instruction.
    [[nodiscard]] std::uint64_t step(std::optional<std::uint8_t>* executed_opcode = nullptr);

    // Bloc CPU v1 uniquement, à une frontière de step(). Aucun cycle ajouté.
    static constexpr std::size_t snapshot_size = 14;
    [[nodiscard]] bool export_state(std::span<std::uint8_t> bytes) const noexcept;
    [[nodiscard]] bool import_state(std::span<const std::uint8_t> bytes) noexcept;

private:
    [[nodiscard]] std::uint8_t fetch_opcode();
    [[nodiscard]] std::uint8_t fetch8();
    [[nodiscard]] std::uint16_t fetch16();
    [[nodiscard]] std::uint16_t hl() const noexcept;
    [[nodiscard]] std::uint16_t read_r16(unsigned index) const noexcept;
    void write_r16(unsigned index, std::uint16_t value) noexcept;
    [[nodiscard]] bool condition(unsigned index) const noexcept;
    [[nodiscard]] std::uint16_t sp_plus_offset();
    void push(std::uint16_t value);
    [[nodiscard]] std::uint16_t pop();
    void call(std::uint16_t address);
    void ret();
    void daa() noexcept;
    [[nodiscard]] std::uint8_t read_r8(unsigned index);
    void write_r8(unsigned index, std::uint8_t value);
    void alu(unsigned operation, std::uint8_t value) noexcept;
    [[nodiscard]] std::uint8_t rotate_shift(unsigned operation, std::uint8_t value) noexcept;
    void execute(std::uint8_t opcode);
    void halt() noexcept;
    void stop();
    void execute_low(std::uint8_t opcode);
    void execute_high(std::uint8_t opcode);
    void execute_cb();
    void service_interrupt(std::uint8_t pending);

    Bus& bus_;
    InterruptController& interrupts_;
    CpuState state_{};
};

} // namespace ravenhybride::cgb
