// Emerald Dragon battle rules in readable C++.
// Nothing here knows about the console: no registers, memory banks or addresses.
// With default BattleTuning every function matches the original game exactly
// (see tests/verify_battle.cpp, which runs the original code beside it).
#pragma once
#include "battlefield.hpp"
#include <cstdint>

namespace ed {

inline constexpr std::uint16_t max_damage = 0xFFFF;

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

// Same idea for hostile magic and statuses, using intelligence. Equal
// intelligence gives an even chance.
bool magic_hits(std::uint16_t caster_intelligence, std::uint16_t target_intelligence, Random&);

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
