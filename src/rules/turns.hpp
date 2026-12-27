// Turn order, action points, steps and the end of a battle.
// Plain C++ with no console code. Defaults match the original game exactly.
#pragma once
#include "battle.hpp"
#include "party.hpp"
#include "randomizer.hpp"
#include "walking.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ed {

// Modding knobs. The defaults are the original game.
struct TurnTuning {
    unsigned party_action_points_percent = 100;
    unsigned enemy_action_points_percent = 100;
    unsigned party_initiative_bonus = 0;
    unsigned control_allies = 0;         // 1 = you move everyone in the party
    unsigned dragon_attacks = 0;         // see dragon.hpp
};

struct ActionTuning {
    unsigned party_magic_damage_percent = 100;
    unsigned enemy_magic_damage_percent = 100;
    unsigned escape_bonus = 0;           // added to a chance out of 25
    unsigned fix_confuse_spell = 0;      // 1 = works when the magic check succeeds, not when it fails
    unsigned fix_bow_beam = 0;           // 1 = the piercing arrow widens as it flies, as was meant
};

// One value of one item, enemy or battle action, replaced by a mod.
struct DataChange {
    enum Kind : std::uint8_t { item, enemy, action } kind;
    enum Field : std::uint8_t { price, attack, defense, intelligence, agility, action_points, attack_cost, range, hp, exp, gold, habits, cost, amount } field;
    int number; long value;
};

struct Tuning {
    BattleTuning battle; TurnTuning turns; ActionTuning actions; PartyTuning party; EnemyTuning enemies; WalkTuning walking; RandomizerTuning random;
    std::vector<DataChange> data;
};

void apply_changes(GameTables&, const std::vector<DataChange>&);
void apply_changes(EnemyRecord&, const std::vector<DataChange>&);

// Agility plus about a tenth, at most 255. Turn order has no randomness.
std::uint8_t initiative_for(std::uint16_t agility);
void start_round(Battlefield&, const TurnTuning& = {});

// Chooses who acts next and marks them as having acted. The party goes in
// marching order, not by speed; an enemy cuts in only when strictly faster than
// the next party member. Starts a new round when everyone has acted.
// Empty only if nobody is standing.
std::optional<int> next_actor(Battlefield&, const TurnTuning& = {});
std::uint8_t action_points_for(const Battlefield&, int who, const TurnTuning& = {});

// Pays for an action. If it costs more than is left, the action fails and the
// points are lost anyway. A cost of 0 means "everything that is left".
bool spend_action_points(std::uint8_t& points, std::uint8_t cost);

struct StepResult {
    enum Kind : std::uint8_t { clear, edge, occupied } kind = clear;
    int blocker = -1;                    // who is in the way, when occupied
    bool operator==(const StepResult&) const = default;
};
StepResult try_step(const Battlefield&, int who, Direction);

enum class Outcome : std::uint8_t { fighting = 0, won = 1, lost = 2, escaped = 3 };
// Lost when the leader falls: slot 0, or slot 1 when slot 0 is empty.
Outcome battle_outcome(const Battlefield&);

} // namespace ed
