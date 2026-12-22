// Turn order, action points, movement limits and the end of a battle.
// Plain C++ with no console code. Defaults match the original game exactly.
#pragma once
#include "battle.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace ed {

inline constexpr int field_width = 20, field_height = 18;   // in cells
inline constexpr std::uint8_t ignored_enemy_type = 0x7F;    // alive ones don't stop a win

struct Combatant {
    std::uint8_t type = 0;               // 0 = empty slot, 1 = Atrushan
    bool defeated = false;
    std::uint16_t agility = 0, hp = 0;
    std::uint8_t action_points = 0;      // given at the start of each turn
    std::uint8_t initiative = 0;         // 0 = has already acted this round
    std::uint8_t x = 0, y = 0, width = 0, height = 0;

    bool present() const { return type != 0; }
    bool standing() const { return present() && !defeated; }
};

struct Battlefield {
    std::array<Combatant, combatant_count> combatants{};
    std::array<std::uint8_t, party_slots> marching_order{0, 1, 2, 3, 4};
    std::uint8_t party_turn = 0;         // place in the marching order
};

// Modding knobs. The defaults are the original game.
struct TurnTuning {
    unsigned party_action_points_percent = 100;
    unsigned enemy_action_points_percent = 100;
    unsigned party_initiative_bonus = 0;
};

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

enum class Direction : std::uint8_t { right, down_right, down, down_left, left, up_left, up, up_right, none };
struct StepResult {
    enum Kind : std::uint8_t { clear, edge, occupied } kind = clear;
    int blocker = -1;                    // who is in the way, when occupied
    bool operator==(const StepResult&) const = default;
};
StepResult try_step(const Battlefield&, int who, Direction);

enum class Outcome : std::uint8_t { fighting = 0, won = 1, lost = 2 };
// Lost when the leader falls: slot 0, or slot 1 when slot 0 is empty.
Outcome battle_outcome(const Battlefield&);

} // namespace ed
