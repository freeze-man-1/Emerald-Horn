// Where the original game keeps the values the battle rules need.
#pragma once
#include "../rules/battle.hpp"
#include <cstdint>
#include <span>

namespace ed::memory {

inline constexpr std::uint32_t rules_bank = 0x6B << 13;      // battle code, mapped at $6000
inline constexpr std::uint32_t stats_bank = 0x87 << 13;      // mapped at $E000
inline constexpr std::uint32_t work_ram = 0xF8 << 13;        // mapped at $2000

constexpr std::uint32_t stats(std::uint16_t address) { return stats_bank | (address & 0x1FFF); }
constexpr std::uint32_t work(std::uint16_t address) { return work_ram | (address & 0x1FFF); }

inline constexpr std::uint16_t hit_check = 0x6F65, physical_damage = 0x6F95, take_damage = 0x7087;

// Routine entry bytes, checked so other code loaded at the same address is left alone.
inline constexpr std::uint8_t hit_check_code[] = {0xA4,0xAE,0xA9,0xA0,0x18,0x79,0x99,0xE8};
inline constexpr std::uint8_t physical_damage_code[] = {0x20,0xFD,0x6F,0x20,0x46,0x70,0xA9};

struct View {
    std::span<std::uint8_t> ram;   // all 2 MB of physical memory

    std::uint8_t attacker() const { return ram[work(0x20AE)]; }
    std::uint8_t target() const { return ram[work(0x20AF)]; }
    std::uint16_t stat(std::uint16_t low, std::uint16_t high, int who) const {
        return static_cast<std::uint16_t>(ram[stats(low + who)] | ram[stats(high + who)] << 8);
    }
    std::uint16_t hp(int who) const { return stat(0xE87F, 0xE88C, who); }
    Attacker read_attacker() const {
        const int who = attacker();
        return {stat(0xE84B, 0xE858, who), stat(0xE899, 0xE8A6, who), who < party_slots};
    }
    Defender read_defender() const {
        return {stat(0xE865, 0xE872, target()), stat(0xE899, 0xE8A6, target())};
    }
    Random read_random() const { return {ram[work(0x2249)], ram[work(0x224A)], ram[work(0x224B)]}; }
    void write_random(const Random& r) { ram[work(0x2249)] = r.low; ram[work(0x224A)] = r.high; }
    // The game keeps this inside the damage routine itself.
    std::uint8_t& critical_charge() { return ram[rules_bank | 0x0F9C]; }
    Hit read_hit() const {
        return {static_cast<std::uint16_t>(ram[work(0x35B8)] | ram[work(0x35B9)] << 8), ram[work(0x35BA)] != 0};
    }
    void write_hit(const Hit& h) {
        ram[work(0x35B8)] = h.damage & 0xFF; ram[work(0x35B9)] = h.damage >> 8; ram[work(0x35BA)] = h.critical;
    }
};

} // namespace ed::memory
