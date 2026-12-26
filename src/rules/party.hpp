// The party between and after battles: levels, equipment, bags, storage, money.
#pragma once
#include "battlefield.hpp"
#include "random.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace ed {

// ---------------------------------------------------------------- the game's data
// None of this is in the source code: it is read from the player's own copy.

inline constexpr int item_count = 101, record_count = 25, curve_length = 148, skill_steps = 37;

namespace item_kind {                        // ItemInfo::kind bits, in equipment slot order
inline constexpr std::uint8_t weapon = 1, armor = 2, shield = 4, helmet = 8;
}
enum class ItemEffect : std::uint8_t { none, attack, defense, special };

struct ItemInfo {
    std::uint8_t kind = 0;
    std::uint8_t users_high = 0, users_low = 0;      // who can equip it, one bit per member type
    std::uint16_t price = 0;                         // 0 = can't be sold or thrown away
    ItemEffect effect = ItemEffect::none;
    std::int16_t amount = 0;                         // attack or defense, or which special effect
    std::int8_t intelligence = 0, agility = 0, action_points = 0;
    std::uint8_t attack_cost = 0, range = 0;         // weapons
    bool operator==(const ItemInfo&) const = default;
    bool usable_by(int member_type) const;
};

// How someone starts out. The story uses several records for the same person.
struct MemberRecord {
    std::uint8_t type = 0, intelligence = 0, agility = 0, action_points = 0;
    std::uint16_t attack = 0, defense = 0, max_hp = 0;
    std::array<std::uint8_t, 4> actions{}, equipment{};
};

struct GameTables {
    std::array<ItemInfo, item_count> items{};
    std::array<MemberRecord, record_count> records{};
    std::array<std::uint16_t, curve_length> exp_steps{};          // extra EXP each level needs over the last
    std::array<std::array<std::uint8_t, 4>, skill_steps> skills{};   // Tamrin's actions, every four levels
    struct Gains { std::uint8_t intelligence, attack, defense, max_hp, agility; };
    std::array<Gains, 2> gains{};                                 // each stat rises by 1 to this much per level
};

// ---------------------------------------------------------------- the party

inline constexpr int storage_size = 64, top_level = 140, equipment_slots = 4;
inline constexpr std::uint8_t sitting_out = 0x80;                 // Member::type bit
inline constexpr std::uint8_t roster_sitting_out = 0x20;          // roster bit

namespace boost {                            // Member::boosts: permanent boosts already eaten
inline constexpr std::uint8_t intelligence = 1, attack = 2, defense = 4, max_hp = 8, agility = 16, action_points = 32;
}

struct Stats {
    std::uint16_t intelligence = 0, attack = 0, defense = 0, agility = 0, max_hp = 0;
    std::uint8_t action_points = 0;
    bool operator==(const Stats&) const = default;
};

struct Member {
    std::uint8_t type = 0, status = 0, level = 0, boosts = 0;
    std::uint32_t exp = 0;                   // 24 bits
    std::uint16_t hp = 0;
    Stats stats, before_battle;              // battles may raise stats; they are put back afterwards
    std::array<std::uint8_t, 4> actions{}, equipment{};   // weapon, armor, shield, helmet
    std::array<std::uint8_t, bag_size> bag{};
    std::uint8_t attack_cost = 0, weapon_range = 0;
    bool active() const { return type != 0 && !(type & sitting_out); }
    bool operator==(const Member&) const = default;
};

// Same kinds together, empty places last. An extra: the original never sorts.
inline void sort_bag(std::array<std::uint8_t, bag_size>& bag) {
    std::sort(bag.begin(), bag.end(), [](int a, int b) { return (a ? a : 256) < (b ? b : 256); });
}

struct Rewards { std::uint16_t exp = 0, gold = 0; bool operator==(const Rewards&) const = default; };

struct Party {
    std::array<Member, party_slots> members{};
    std::array<std::uint8_t, party_slots> roster{};              // record number of each member, 0 = nobody
    std::array<std::uint8_t, party_slots> order{0, 1, 2, 3, 4};  // marching order: place -> slot
    std::uint32_t gold = 0;                                      // 24 bits
    std::array<std::uint8_t, storage_size> storage{};
    Rewards rewards;                                             // waiting to be handed out after a battle
    bool operator==(const Party&) const = default;
};

struct PartyTuning {
    unsigned exp_percent = 100, gold_percent = 100;
    unsigned level_gain_bonus = 0;           // added to every stat gain
    unsigned allies_grow = 0;                // 1 = the others get stronger too once Atrushan has passed them
};

// What a level-up gave.
struct LevelGains { std::uint8_t intelligence = 0, attack = 0, defense = 0, max_hp = 0, agility = 0, action_points = 0; };

inline constexpr std::uint32_t most_money = 0xFFFFFF;
inline constexpr int nowhere = -1;

class PartyRules {
public:
    PartyRules(Party& party, const GameTables& tables, const PartyTuning& tuning = {}) : party(party), tables(tables), tuning(tuning) {}

    // --- levels. Only the first two slots ever gain experience.
    std::uint32_t exp_for_next(int slot, int level) const;       // total EXP that ends this level
    int level_for(int slot) const;
    std::uint32_t exp_to_go(int slot) const;
    void refresh_levels();
    void learn_actions();                                        // Tamrin's
    std::uint8_t gain_intelligence(int slot, Random&);
    std::uint8_t gain_attack(int slot, Random&);
    std::uint8_t gain_defense(int slot, Random&);
    std::uint8_t gain_max_hp(int slot, Random&);
    std::uint8_t gain_agility(int slot, Random&);
    bool gain_action_point(int slot);                            // every fourth level
    LevelGains level_up(int slot, Random&);
    // The others have fixed strength in the original. As an extra they keep growing at the pace that
    // would have made them what they are, from the level at which Atrushan is as strong as they are.
    int equal_level(const MemberRecord&) const;
    Stats growth(const MemberRecord&, int level) const;
    void allies_follow(int old_level);                           // after Atrushan's level has risen

    // --- after a battle
    void hand_out_exp();
    void hand_out_gold();
    void remember_stats();
    void put_stats_back();

    // --- money
    bool can_pay(std::uint32_t price) const { return party.gold >= price; }
    void pay(std::uint32_t price) { party.gold = party.gold >= price ? party.gold - price : 0; }
    void earn(std::uint32_t amount) { party.gold = std::min(party.gold + amount, most_money); }
    static std::uint32_t scaled_price(std::uint32_t price, std::uint8_t part) { return price * part >> 8 & 0xFFFFFF; }

    // --- who is in the party
    void join(int record);                                       // Atrushan and Tamrin have fixed places
    void join_first(int record) { enter(0, record); }
    void change_record(int slot, int record);                    // same person, new stats; keeps their things
    void leave(int record);
    void sit_out(int slot, bool out);
    void reload();                                               // after loading a save
    void default_actions(int slot);
    int slot_of_record(int record) const;                        // 2 if they aren't here
    int slot_of_type(int type) const;                            // or nowhere

    // --- equipment. `place` counts in marching order.
    void add_bonus(int slot, const ItemInfo&);
    void remove_bonus(int slot, const ItemInfo&);
    void refresh_weapon(int slot);
    static int equipment_slot(const ItemInfo&);                  // 0-3, or 0 if it isn't equipment
    void equip_from_bag(int slot, int position);
    void equip_new(int slot, int item);                          // whatever was there goes in the bag
    void try_on(int slot, int item);                             // for a look at the numbers: the old thing just goes, full bag or not
    bool unequip(int slot, int where);                           // into the bag; false if there's no room
    bool discard_equipped(int slot, int where);

    // --- bags and storage
    int free_in_bag(int slot) const;
    bool give(int slot, int item);
    int find(int slot, int item) const;                          // position or nowhere
    void take(int slot, int position);
    void give_and_equip(int slot, int item);
    int free_in_storage() const;
    int store(int item);                                         // position or nowhere
    void take_from_storage(int position);
    int cheapest_stored() const;
    void store_or_replace(int item);                             // pushes out the cheapest thing if full
    void store_belongings(int slot);
    void replace_everywhere(int old_item, int new_item);

    // --- using things outside battle
    static bool usable(const ItemInfo&);
    bool use_item(int owner, int position, int target);
    void heal(int slot, std::uint16_t amount);
    void heal_fully();
    void heal_everyone(std::uint16_t amount);
    void hurt_everyone(std::uint16_t amount);                    // never below 1 HP
    std::uint8_t raise(int slot, std::uint8_t which);            // a permanent boost
    void apply_boosts(int slot);

    const ItemInfo& item(int number) const { last_looked_up = number; bare_hands = false; return tables.items[number < item_count ? number : 0]; }
    mutable bool bare_hands = false;
    mutable int last_looked_up = nowhere;                        // the original leaves this item's details lying around

private:
    Party& party;
    const GameTables& tables;
    PartyTuning tuning;
    Member& at(int slot) { return party.members[slot]; }
    const Member& at(int slot) const { return party.members[slot]; }
    std::uint8_t roll_gain(std::uint8_t most, Random& random) const { return std::uint8_t(random.below(most) + 1 + tuning.level_gain_bonus); }
    void enter(int slot, int record);
    void start_as(int slot, int record);
    void base_stats(int slot, const MemberRecord&);
    void swap_equipment(int slot, int item, int where);
};

// Which boost a special item gives, 0 for none.
std::uint8_t boost_from(int item);

// ---------------------------------------------------------------- enemies arriving

// What an event script says about an enemy before it appears.
struct EnemyRecord {
    std::uint8_t type = 0, name = 0, intelligence = 0, agility = 0, action_points = 0, habits = 0;
    std::uint16_t attack = 0, defense = 0, hp = 0, exp = 0, gold = 0;
    std::array<std::uint8_t, 4> actions{};
};

struct EnemyTuning { unsigned hp_percent = 100, attack_percent = 100, defense_percent = 100, most_enemies = 8; };

EnemyRecord tuned(EnemyRecord, const EnemyTuning&);
// Their reward counts as soon as they appear, not when they fall.
void add_reward(Rewards&, const EnemyRecord&);
int enemies_in_ambush(int party_members, Random&, const EnemyTuning& = {});
// A free 2 x 2 spot in the upper part of the field.
Offset spot_for_enemy(const Battlefield&, int slot, Random&);

} // namespace ed
