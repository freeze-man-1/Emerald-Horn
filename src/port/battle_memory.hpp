// Where the original game keeps the values the battle rules need.
#pragma once
#include "../rules/battle.hpp"
#include "../rules/turns.hpp"
#include <cstdint>
#include <span>

namespace ed::memory {

inline constexpr std::uint32_t stats_bank = 0x87 << 13;      // mapped at $E000
inline constexpr std::uint32_t work_ram = 0xF8 << 13;        // mapped at $2000
constexpr std::uint32_t stats(std::uint16_t address) { return stats_bank | (address & 0x1FFF); }
constexpr std::uint32_t work(std::uint16_t address) { return work_ram | (address & 0x1FFF); }

// One byte per combatant.
inline constexpr std::uint16_t type = 0xE80A, x = 0xE817, y = 0xE824, action_points = 0xE8B3,
    initiative = 0xE935, status = 0xE95C, width = 0xE983, height = 0xE990, weapon_range = 0xEB09;
inline constexpr std::uint8_t status_defeated = 0x80;

inline constexpr std::uint32_t
    attacker = work(0x20AE), target = work(0x20AF),
    marching_order = work(0x3226), party_turn = work(0x35B0), points_left = work(0x35B1),
    actor_type = work(0x35B4), actor_range = work(0x35B5), outcome = work(0x35B6),
    damage_low = work(0x35B8), damage_high = work(0x35B9), was_critical = work(0x35BA),
    random_low = work(0x2249), random_high = work(0x224A), random_entropy = work(0x224B),
    // The game keeps this inside the damage routine itself.
    critical_charge = 0x6B << 13 | 0x0F9C;

// Reads the game's memory as the types the rules use.
struct View {
    std::span<const std::uint8_t> ram;   // all 2 MB of physical memory

    std::uint8_t byte(std::uint16_t table, int who) const { return ram[stats(std::uint16_t(table + who))]; }
    std::uint16_t word(std::uint16_t low, std::uint16_t high, int who) const {
        return std::uint16_t(byte(low, who) | byte(high, who) << 8);
    }
    std::uint16_t hp(int who) const { return word(0xE87F, 0xE88C, who); }
    std::uint16_t agility(int who) const { return word(0xE899, 0xE8A6, who); }
    std::uint16_t damage() const { return std::uint16_t(ram[damage_low] | ram[damage_high] << 8); }

    Attacker read_attacker() const {
        const int who = ram[attacker];
        return {word(0xE84B, 0xE858, who), agility(who), who < party_slots};
    }
    Defender read_defender() const { return {word(0xE865, 0xE872, ram[target]), agility(ram[target])}; }
    Random read_random() const { return {ram[random_low], ram[random_high], ram[random_entropy]}; }
    Battlefield read_field() const {
        Battlefield field;
        for (int who = 0; who < combatant_count; ++who)
            field.combatants[who] = {byte(type, who), (byte(status, who) & status_defeated) != 0, agility(who), hp(who),
                byte(action_points, who), byte(initiative, who), byte(x, who), byte(y, who), byte(width, who), byte(height, who)};
        for (int i = 0; i < party_slots; ++i) field.marching_order[i] = ram[marching_order + i];
        field.party_turn = ram[party_turn];
        return field;
    }
};

} // namespace ed::memory
