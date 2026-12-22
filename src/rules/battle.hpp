// Emerald Dragon battle rules in readable C++.
// Nothing here knows about the console: no registers, memory banks or addresses.
// With default BattleTuning every function matches the original game exactly
// (see tests/verify_battle.cpp, which runs the original code beside it).
#pragma once
#include <cstdint>

namespace ed {

inline constexpr int party_slots = 5;       // combatants 0-4 are the party
inline constexpr int combatant_count = 13;  // combatants 5-12 are enemies
inline constexpr std::uint16_t max_damage = 0xFFFF;

// The game's random number generator. `entropy` is changed by other code
// between calls; the generator only reads it.
struct Random {
    std::uint8_t low = 0, high = 0, entropy = 0;

    std::uint8_t byte();                      // 0-255
    std::uint8_t below(std::uint8_t limit);   // 0 to limit-1
};

struct Attacker {
    std::uint16_t attack = 0;
    std::uint16_t agility = 0;
    bool in_party = false;
};

struct Defender {
    std::uint16_t defense = 0;
    std::uint16_t agility = 0;
};

// Modding knobs. The defaults are the original game.
struct BattleTuning {
    unsigned party_damage_percent = 100;
    unsigned enemy_damage_percent = 100;
    unsigned critical_start = 50;      // charge needed before criticals can happen
    unsigned hit_bonus = 160;          // added to the attacker's agility
    unsigned hit_roll = 200;           // size of the hit roll
    bool operator==(const BattleTuning&) const = default;
};

struct Hit {
    std::uint16_t damage = 0;
    bool critical = false;
    bool operator==(const Hit&) const = default;
};

// Does a physical attack connect?
bool attack_hits(const Attacker&, const Defender&, Random&, const BattleTuning& = {});

// attack x attack / defense, before any randomness.
std::uint16_t base_damage(std::uint16_t attack, std::uint16_t defense);

// Adds up to about half as much again. Very weak hits get a fixed bonus.
std::uint16_t vary_damage(std::uint16_t damage, Random&);

// A complete physical hit. `critical_charge` is shared by every combatant: it
// grows a little with each ordinary hit and is spent by a critical.
Hit physical_hit(const Attacker&, const Defender&, std::uint8_t& critical_charge,
                 Random&, const BattleTuning& = {});

// HP never goes below zero.
std::uint16_t subtract_hp(std::uint16_t hp, std::uint16_t damage);

} // namespace ed
