// Where the original game keeps everything the battle rules use.
#pragma once
#include "../rules/engine.hpp"
#include "language.hpp"
#include <cstdint>
#include <span>

namespace ed::memory {

inline int decides_alone = -1;                                // the ally who was told to decide this turn (Select), when you move them yourself
inline const std::vector<DataChange>* changes = nullptr;      // of the player's rules file
inline bool allies_are_yours = false;                         // whether you do
// Who decides alone in every fight although you move your allies: one bit for each kind of person,
// Atrushan too. "Control" on the Party menu and in fights changes it; it is kept with the player's choices.
inline unsigned on_their_own = 0;
inline bool on_auto(int type) { return allies_are_yours && !language::is_japanese() && type > 0 && type < 32 && on_their_own >> type & 1; }
inline unsigned dragon_attacks = 0;                          // the setting; see ../rules/dragon.hpp
inline int ordered = 0, ordered_target = 0xFF;                // what the ally whose turn it is was told in the menu (ally_orders.hpp)
inline constexpr std::uint32_t stats_bank = 0x87 << 13;      // mapped at $E000
inline constexpr std::uint32_t work_ram = 0xF8 << 13;        // mapped at $2000
constexpr std::uint32_t stats(std::uint32_t address) { return stats_bank | (address & 0x1FFF); }
constexpr std::uint32_t work(std::uint32_t address) { return work_ram | (address & 0x1FFF); }
// Many variables are stored inside the code that uses them.
constexpr std::uint32_t in_code(std::uint32_t bank, std::uint32_t address) { return bank << 13 | (address & 0x1FFF); }

inline constexpr std::uint32_t
    attacker = work(0x20AE), target = work(0x20AF),
    marching_order = work(0x3226), party_turn = work(0x35B0), points_left = work(0x35B1),
    actor_type = work(0x35B4), actor_range = work(0x35B5), outcome = work(0x35B6),
    amount = work(0x35B8), was_critical = work(0x35BA),
    random_low = work(0x2249), random_high = work(0x224A), random_entropy = work(0x224B);
inline constexpr std::uint16_t type = 0xE80A, initiative = 0xE935, weapon_range = 0xEB09;

// Calls visit(address, value) for every byte of the battle state. Used in both
// directions, so reading and writing can't disagree.
template <class State, class Visit>
void each_byte(State& s, Visit visit) {
    for (int who = 0; who < combatant_count; ++who) {
        auto& c = s.field.combatants[who];
        const auto byte = [&](std::uint32_t table, auto& value) { visit(stats(table + who), value); };
        const auto word = [&](std::uint32_t low, std::uint32_t high, auto& value) { visit(stats(low + who), stats(high + who), value); };
        byte(0xE80A, c.type); byte(0xE817, c.x); byte(0xE824, c.y);
        word(0xE831, 0xE83E, c.intelligence); word(0xE84B, 0xE858, c.attack); word(0xE865, 0xE872, c.defense);
        word(0xE87F, 0xE88C, c.hp); word(0xE899, 0xE8A6, c.agility);
        byte(0xE8B3, c.action_points);
        byte(0xE8C0, c.actions[0]); byte(0xE8CD, c.actions[1]); byte(0xE8DA, c.actions[2]); byte(0xE8E7, c.actions[3]);
        byte(0xE928, c.habits); byte(0xE935, c.initiative); byte(0xE942, c.victim); byte(0xE94F, c.marks);
        byte(0xE95C, c.status); byte(0xE969, c.status_turns); byte(0xE976, c.slowed);
        byte(0xE983, c.width); byte(0xE990, c.height); byte(0xE99D, c.level); byte(0xE9D1, c.weapon);
        for (int i = 0; i < bag_size; ++i) visit(stats(0xEA05 + who * bag_size + i), c.bag[i]);
        word(0xEA87, 0xEA94, c.base_attack); word(0xEAA1, 0xEAAE, c.base_defense); word(0xEABB, 0xEAC8, c.max_hp);
        byte(0xEAFC, c.attack_cost); byte(0xEB09, c.weapon_range);
    }
    for (int i = 0; i < party_slots; ++i) visit(marching_order + i, s.field.marching_order[i]);
    visit(party_turn, s.field.party_turn);
    visit(random_low, s.random.low); visit(random_high, s.random.high);
    visit(in_code(0x6B, 0x6F9C), s.critical_charge);
    visit(outcome, s.outcome);
    visit(attacker, s.actor); visit(target, s.target); visit(points_left, s.points);
    visit(actor_type, s.actor_type); visit(actor_range, s.actor_range);
    visit(work(0x35A8), s.area_rank);
    visit(work(0x35BC), s.action); visit(work(0x35B2), s.action_cost); visit(work(0x35B3), s.action_message);
    visit(amount, amount + 1, s.amount); visit(was_critical, s.critical);
    visit(in_code(0x6F, 0x6E2D), s.item_uses); visit(in_code(0x6F, 0x6AA5), s.item_user); visit(in_code(0x6F, 0x6AA6), s.item);
    visit(in_code(0x6F, 0x66A1), s.points_last_pass); visit(in_code(0x6F, 0x66A8), s.idle_passes);
    visit(in_code(0x70, 0x740A), s.best_cell.x); visit(in_code(0x70, 0x740B), s.best_cell.y);
}

struct Reader {
    std::span<const std::uint8_t> ram;
    template <class T> void operator()(std::uint32_t at, T& value) const { value = T(ram[at]); }
    void operator()(std::uint32_t low, std::uint32_t high, std::uint16_t& value) const { value = std::uint16_t(ram[low] | ram[high] << 8); }
};
template <class Put> struct Writer {
    Put put;
    template <class T> void operator()(std::uint32_t at, const T& value) const { put(at, std::uint8_t(value)); }
    void operator()(std::uint32_t low, std::uint32_t high, const std::uint16_t& value) const { put(low, std::uint8_t(value)); put(high, std::uint8_t(value >> 8)); }
};

inline BattleState read(std::span<const std::uint8_t> ram) {
    BattleState s;
    each_byte(s, Reader{ram});
    s.random.entropy = ram[random_entropy];
    s.you_decide = false;                                        // see turn_player.hpp
    s.auto_battle = ram[work(0x35B7)] != 0;
    s.piercing_beam = ram[stats(0xECFF)] & 2;                // story flags
    s.second_sprite = ram[work(0x2CC2)];
    return s;
}
template <class Put> void write(const BattleState& s, Put put) { each_byte(s, Writer<Put>{put}); }

} // namespace ed::memory
