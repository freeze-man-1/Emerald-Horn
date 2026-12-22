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

struct Tuning { BattleTuning battle; TurnTuning turns; };

struct Registers { std::uint8_t a = 0, x = 0, y = 0; };

struct Effects {
    struct Write { std::uint32_t address; std::uint8_t value; };
    std::vector<Write> writes;
    std::optional<bool> carry;               // results returned in registers
    std::optional<std::uint8_t> a, x, y;
    void put(std::uint32_t address, unsigned value) { writes.push_back({address, std::uint8_t(value)}); }
    void put(const Random& r) { put(memory::random_low, r.low); put(memory::random_high, r.high); }
};

struct Routine {
    const char* name;
    std::uint8_t bank;                       // routines in other banks share these addresses
    std::uint16_t address;
    std::uint8_t code[8];                    // first bytes, checked before replacing
    std::optional<Effects> (*run)(const memory::View&, Registers, const Tuning&);
};

namespace routines {

inline bool fighters_valid(const memory::View& game) {
    return game.ram[memory::attacker] < combatant_count && game.ram[memory::target] < combatant_count;
}

inline std::optional<Effects> hit_check(const memory::View& game, Registers, const Tuning& tuning) {
    if (!fighters_valid(game)) return std::nullopt;
    Effects out; auto random = game.read_random();
    out.carry = attack_hits(game.read_attacker(), game.read_defender(), random, tuning.battle);
    out.put(random);
    return out;
}

inline std::optional<Effects> physical_damage(const memory::View& game, Registers, const Tuning& tuning) {
    if (!fighters_valid(game)) return std::nullopt;
    Effects out; auto random = game.read_random(); auto charge = game.ram[memory::critical_charge];
    const auto hit = physical_hit(game.read_attacker(), game.read_defender(), charge, random, tuning.battle);
    out.put(random);
    out.put(memory::critical_charge, charge);
    out.put(memory::damage_low, hit.damage & 0xFF); out.put(memory::damage_high, hit.damage >> 8);
    out.put(memory::was_critical, hit.critical);
    return out;
}

inline std::optional<Effects> take_damage(const memory::View& game, Registers, const Tuning&) {
    const int who = game.ram[memory::target];
    if (who >= combatant_count) return std::nullopt;
    Effects out; const auto hp = subtract_hp(game.hp(who), game.damage());
    out.put(memory::stats(std::uint16_t(0xE87F + who)), hp & 0xFF);
    out.put(memory::stats(std::uint16_t(0xE88C + who)), hp >> 8);
    out.a = std::uint8_t(hp | hp >> 8); out.y = std::uint8_t(who);
    return out;
}

inline void put_initiative(Effects& out, const Battlefield& field) {
    for (int who = 0; who < combatant_count; ++who)
        out.put(memory::stats(std::uint16_t(memory::initiative + who)), field.combatants[who].initiative);
    out.put(memory::party_turn, field.party_turn);
}

inline std::optional<Effects> round_start(const memory::View& game, Registers, const Tuning& tuning) {
    Effects out; auto field = game.read_field();
    start_round(field, tuning.turns);
    put_initiative(out, field);
    return out;
}

inline std::optional<Effects> pick_next_actor(const memory::View& game, Registers, const Tuning& tuning) {
    auto field = game.read_field();
    if (field.party_turn >= party_slots) return std::nullopt;
    for (const auto who : field.marching_order) if (who >= party_slots) return std::nullopt;
    const auto actor = next_actor(field, tuning.turns);
    if (!actor) return std::nullopt;
    Effects out; const auto range = game.byte(memory::weapon_range, *actor);
    put_initiative(out, field);
    out.put(memory::attacker, *actor);
    out.put(memory::points_left, action_points_for(field, *actor, tuning.turns));
    out.put(memory::actor_type, field.combatants[*actor].type);
    out.put(memory::actor_range, range);
    out.a = range; out.x = std::uint8_t(*actor);
    return out;
}

inline std::optional<Effects> spend_points(const memory::View& game, Registers in, const Tuning&) {
    Effects out; auto points = game.ram[memory::points_left];
    out.carry = !spend_action_points(points, in.a);      // carry set = could not pay
    out.put(memory::points_left, points);
    return out;
}

inline std::optional<Effects> step_blocked(const memory::View& game, Registers in, const Tuning&) {
    if (in.y >= combatant_count || in.a > static_cast<int>(Direction::none)) return std::nullopt;
    const auto step = try_step(game.read_field(), in.y, Direction(in.a));
    Effects out; out.carry = step.kind != StepResult::clear;
    if (step.kind == StepResult::edge) out.y = 0xFF;
    if (step.kind == StepResult::occupied) out.y = std::uint8_t(step.blocker);
    return out;
}

inline std::optional<Effects> check_battle_over(const memory::View& game, Registers, const Tuning&) {
    Effects out; const auto result = battle_outcome(game.read_field());
    if (result != Outcome::fighting) {
        out.put(memory::outcome, unsigned(result));
        out.put(memory::points_left, 0);
    }
    return out;
}

} // namespace routines

inline constexpr Routine rewritten[] = {
    {"hit check",         0x6B, 0x6F65, {0xA4,0xAE,0xA9,0xA0,0x18,0x79,0x99,0xE8}, routines::hit_check},
    {"physical damage",   0x6B, 0x6F95, {0x20,0xFD,0x6F,0x20,0x46,0x70,0xA9,0x00}, routines::physical_damage},
    {"take damage",       0x6B, 0x7087, {0xA4,0xAF,0xB9,0x7F,0xE8,0x38,0xED,0xB8}, routines::take_damage},
    {"start round",       0x70, 0x6912, {0x82,0xBD,0x0A,0xE8,0xF0,0x20,0xB3,0x80}, routines::round_start},
    {"next actor",        0x70, 0x6976, {0x44,0xDB,0xA2,0x05,0xBD,0x0A,0xE8,0xF0}, routines::pick_next_actor},
    {"spend points",      0x6F, 0x7D76, {0x49,0xFF,0x1A,0x18,0x6D,0xB1,0x35,0x90}, routines::spend_points},
    {"step check",        0x6F, 0x6C3B, {0x9C,0x66,0x6C,0x9C,0x82,0x6C,0x8C,0x87}, routines::step_blocked},
    {"battle over check", 0x70, 0x67D4, {0x82,0xAD,0x0A,0xE8,0xD0,0x01,0xE8,0xBD}, routines::check_battle_over},
};
inline constexpr std::size_t rewritten_count = std::size(rewritten);

// Byte 7 of "physical damage" is the critical charge, a variable stored in the
// code; it is skipped when matching.
inline bool code_matches(const Routine& routine, const memory::View& game) {
    const auto at = std::uint32_t(routine.bank) << 13 | (routine.address & 0x1FFF);
    for (int i = 0; i < 8; ++i)
        if (at + i != memory::critical_charge && game.ram[at + i] != routine.code[i]) return false;
    return true;
}

} // namespace ed
