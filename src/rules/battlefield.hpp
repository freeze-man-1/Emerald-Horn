// Everything the battle rules know about a fight.
#pragma once
#include "random.hpp"
#include <array>
#include <cstdint>

namespace ed {

inline constexpr int party_slots = 5;       // combatants 0-4 are the party
inline constexpr int combatant_count = 13;  // combatants 5-12 are enemies
inline constexpr int field_width = 20, field_height = 18;   // in cells
inline constexpr int bag_size = 8;

inline constexpr std::uint8_t ignored_enemy_type = 0x7F;    // alive ones don't stop a win
inline constexpr std::uint8_t atrushan = 1, tamrin = 2;     // party member types
inline constexpr std::uint8_t nobody = 0xFF;

namespace status {                          // Combatant::status bits
inline constexpr std::uint8_t defeated = 0x80, frozen = 0x40, asleep = 0x20, sealed = 0x10,
    confused = 0x08, invisible = 0x04, guarding = 0x02, curable = 0x78;
}
namespace marks {                           // Combatant::marks bits
inline constexpr std::uint8_t back_off = 0x40, missed = 0x02, touched_by_beam = 0x01;
}
namespace habit {                           // enemy behaviour, Combatant::habits bits
inline constexpr std::uint8_t keeps_distance = 0x20, picks_random_target = 0x10, first_picks_victim = 0x08,
    first_closes_in = 0x04, caster = 0x02, hit_and_run = 0x01;
}

struct Combatant {
    std::uint8_t type = 0;               // 0 = empty slot
    std::uint8_t status = 0, marks = 0, habits = 0;
    std::uint8_t status_turns = 0;       // turns until sleep, freeze and so on end
    std::uint8_t slowed = 0;
    std::uint16_t intelligence = 0, attack = 0, defense = 0, agility = 0, hp = 0, max_hp = 0;
    std::uint16_t base_attack = 0, base_defense = 0;     // before buffs
    std::uint8_t action_points = 0;      // given at the start of each turn
    std::uint8_t initiative = 0;         // 0 = has already acted this round
    std::uint8_t level = 0, weapon = 0, weapon_range = 0, attack_cost = 0;
    std::uint8_t victim = nobody;        // who they keep going after
    std::array<std::uint8_t, 4> actions{};
    std::array<std::uint8_t, bag_size> bag{};
    std::uint8_t x = 0, y = 0, width = 0, height = 0;

    bool present() const { return type != 0; }
    bool has(std::uint8_t bits) const { return (status & bits) != 0; }
    bool standing() const { return present() && !has(status::defeated); }
    bool operator==(const Combatant&) const = default;
};

struct Battlefield {
    std::array<Combatant, combatant_count> combatants{};
    std::array<std::uint8_t, party_slots> marching_order{0, 1, 2, 3, 4};
    std::uint8_t party_turn = 0;         // place in the marching order
    bool operator==(const Battlefield&) const = default;
};

enum class Direction : std::uint8_t { right, down_right, down, down_left, left, up_left, up, up_right, none };
struct Offset { int x, y; };
inline constexpr Offset offsets[] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1},{0,0}};

struct Box { int x, y, width, height; };
// Positions are signed: copies and summons can arrive just outside the field.
inline Box box_of(const Combatant& c) { return {std::int8_t(c.x), std::int8_t(c.y), c.width, c.height}; }
inline bool overlaps(const Box& a, const Box& b) {
    return a.x < b.x + b.width && a.x + a.width > b.x && a.y < b.y + b.height && a.y + a.height > b.y;
}
inline bool is_party(int who) { return who < party_slots; }

} // namespace ed
