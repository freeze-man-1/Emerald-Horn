// The original routines that now have a C++ version, and how each one's inputs
// and results map onto the game's memory and registers.
//
// A routine never writes to the game directly. It returns every effect it has,
// so the live game can apply them, or compare them with what the original did.
#pragma once
#include "battle_memory.hpp"
#include <algorithm>
#include <optional>
#include <vector>

namespace ed {

struct Registers { std::uint8_t a = 0, x = 0, y = 0; };

struct Effects {
    struct Write { std::uint32_t address; std::uint8_t value; };
    std::vector<Write> writes;
    std::optional<bool> carry;               // results returned in registers
    std::optional<std::uint8_t> a, x, y;
    std::optional<bool> zero;
    std::uint16_t go_on = 0;                 // where the original continues; 0 = as the routine says
};

struct Routine {
    const char* name;
    std::uint8_t bank;                       // of the page it runs in; other banks share these addresses
    std::uint16_t address;
    std::uint8_t code[8];                    // first bytes, checked before replacing
    std::optional<Effects> (*run)(std::span<const std::uint8_t> ram, Registers, const Tuning&);
    std::uint16_t exit = 0;                  // where it goes on; 0 = returns to its caller
};

namespace routines {
using Ram = std::span<const std::uint8_t>;

inline bool fighters_valid(const BattleState& s) { return s.actor < combatant_count && s.target < combatant_count; }

// Everything that differs between two states.
inline Effects changes(Ram ram, const BattleState& after) {
    Effects out;
    memory::write(after, [&](std::uint32_t at, std::uint8_t value) { if (ram[at] != value) out.writes.push_back({at, value}); });
    return out;
}

inline std::optional<Effects> hit_check(Ram ram, Registers, const Tuning& tuning) {
    auto s = memory::read(ram);
    if (!fighters_valid(s)) return std::nullopt;
    const auto& a = s.field.combatants[s.actor]; const auto& t = s.field.combatants[s.target];
    const bool hit = attack_hits({a.attack, a.agility, is_party(s.actor)}, {t.defense, t.agility}, s.random, tuning.battle);
    auto out = changes(ram, s); out.carry = hit;
    return out;
}

inline std::optional<Effects> magic_check(Ram ram, Registers, const Tuning&) {
    auto s = memory::read(ram);
    if (!fighters_valid(s)) return std::nullopt;
    const bool hit = magic_hits(s.field.combatants[s.actor].intelligence, s.field.combatants[s.target].intelligence, s.random);
    auto out = changes(ram, s); out.carry = hit;
    return out;
}

inline std::optional<Effects> physical_damage(Ram ram, Registers, const Tuning& tuning) {
    auto s = memory::read(ram);
    if (!fighters_valid(s)) return std::nullopt;
    const auto& a = s.field.combatants[s.actor]; const auto& t = s.field.combatants[s.target];
    const auto hit = physical_hit({a.attack, a.agility, is_party(s.actor)}, {t.defense, t.agility}, s.critical_charge, s.random, tuning.battle);
    s.amount = hit.damage; s.critical = hit.critical;
    return changes(ram, s);
}

inline std::optional<Effects> take_damage(Ram ram, Registers, const Tuning&) {
    auto s = memory::read(ram);
    if (s.target >= combatant_count) return std::nullopt;
    auto& hp = s.field.combatants[s.target].hp; hp = subtract_hp(hp, s.amount);
    auto out = changes(ram, s); out.a = std::uint8_t(hp | hp >> 8); out.y = s.target;
    return out;
}

inline std::optional<Effects> round_start(Ram ram, Registers, const Tuning& tuning) {
    auto s = memory::read(ram);
    start_round(s.field, tuning.turns);
    return changes(ram, s);
}

inline std::optional<Effects> pick_next_actor(Ram ram, Registers, const Tuning& tuning) {
    auto s = memory::read(ram);
    if (s.field.party_turn >= party_slots) return std::nullopt;
    for (const auto who : s.field.marching_order) if (who >= party_slots) return std::nullopt;
    const auto actor = next_actor(s.field, tuning.turns);
    if (!actor) return std::nullopt;
    const auto& c = s.field.combatants[*actor];
    s.actor = std::uint8_t(*actor); s.points = action_points_for(s.field, *actor, tuning.turns);
    s.actor_type = c.type; s.actor_range = c.weapon_range;
    auto out = changes(ram, s); out.a = c.weapon_range; out.x = s.actor;
    return out;
}

inline std::optional<Effects> spend_points(Ram ram, Registers in, const Tuning&) {
    auto s = memory::read(ram);
    const bool paid = spend_action_points(s.points, in.a);
    auto out = changes(ram, s); out.carry = !paid;           // carry set = could not pay
    return out;
}

inline std::optional<Effects> step_blocked(Ram ram, Registers in, const Tuning&) {
    if (in.y >= combatant_count || in.a > static_cast<int>(Direction::none)) return std::nullopt;
    const auto step = try_step(memory::read(ram).field, in.y, Direction(in.a));
    Effects out; out.carry = step.kind != StepResult::clear;
    if (step.kind == StepResult::edge) out.y = 0xFF;
    if (step.kind == StepResult::occupied) out.y = std::uint8_t(step.blocker);
    return out;
}

inline std::optional<Effects> check_battle_over(Ram ram, Registers, const Tuning&) {
    auto s = memory::read(ram); const auto result = battle_outcome(s.field);
    if (result != Outcome::fighting) { s.outcome = result; s.points = 0; }
    return changes(ram, s);
}

} // namespace routines

inline constexpr Routine rewritten[] = {
    {"hit check",         0x6B, 0x6F65, {0xA4,0xAE,0xA9,0xA0,0x18,0x79,0x99,0xE8}, routines::hit_check},
    {"physical damage",   0x6B, 0x6F95, {0x20,0xFD,0x6F,0x20,0x46,0x70,0xA9,0x00}, routines::physical_damage},
    {"magic check",       0x6B, 0x6F35, {0xA4,0xAE,0xA9,0x64,0x18,0x79,0x31,0xE8}, routines::magic_check},
    {"take damage",       0x6B, 0x7087, {0xA4,0xAF,0xB9,0x7F,0xE8,0x38,0xED,0xB8}, routines::take_damage},
    {"start round",       0x70, 0x6912, {0x82,0xBD,0x0A,0xE8,0xF0,0x20,0xB3,0x80}, routines::round_start},
    {"next actor",        0x70, 0x6976, {0x44,0xDB,0xA2,0x05,0xBD,0x0A,0xE8,0xF0}, routines::pick_next_actor},
    {"spend points",      0x6F, 0x7D76, {0x49,0xFF,0x1A,0x18,0x6D,0xB1,0x35,0x90}, routines::spend_points},
    {"give points",       0x6B, 0x70A6, {0x49,0xFF,0x1A,0x18,0x6D,0xB1,0x35,0x90}, routines::spend_points},
    {"step check",        0x6F, 0x6C3B, {0x9C,0x66,0x6C,0x9C,0x82,0x6C,0x8C,0x87}, routines::step_blocked},
    {"battle over check", 0x70, 0x67D4, {0x82,0xAD,0x0A,0xE8,0xD0,0x01,0xE8,0xBD}, routines::check_battle_over},
};
inline constexpr std::size_t rewritten_count = std::size(rewritten);

// Byte 7 of "physical damage" is the critical charge, a variable stored in the
// code; it is skipped when matching.
inline bool code_matches(const Routine& routine, std::span<const std::uint8_t> ram) {
    const auto at = memory::in_code(routine.bank, routine.address);
    for (int i = 0; i < 8; ++i)
        if (at + i != memory::in_code(0x6B, 0x6F9C) && ram[at + i] != routine.code[i]) return false;
    return true;
}

} // namespace ed
