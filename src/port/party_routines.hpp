// The original's routines for levels, money, equipment, bags and storage that
// now have a C++ version, and how their registers and variables map onto it.
#pragma once
#include "party_memory.hpp"
#include "../rules/companions.hpp"
#include "rewritten_routines.hpp"

namespace ed::routines {
using memory::work; using memory::stats; using memory::in_code;

struct PartyCall {
    Ram ram; Registers in;
    Party party; GameTables tables; PartyRules rules; Effects out; const Tuning& tuning;
    PartyCall(Ram ram, Registers in, const Tuning& tuning)
        : ram(ram), in(in), party(memory::read_party(ram)), tables(memory::read_tables(ram)), rules(party, tables, tuning.party), tuning(tuning) { apply_changes(tables, tuning.data); }

    int slot() const { return ram[memory::current_slot]; }       // the original's "current member"
    int place() const { return ram[memory::current_place]; }     // in marching order
    bool slot_ok() const { return slot() < party_slots; }
    bool order_ok() const { for (const auto s : party.order) if (s >= party_slots) return false; return true; }
    int slot_at(int place) const { return party.order[place]; }
    void put(std::uint32_t at, unsigned value) { out.writes.push_back({at, std::uint8_t(value)}); }
    void put_slot(int slot) { put(memory::current_slot, unsigned(slot)); }
    ItemInfo info() const {                                      // the item looked up last
        ItemInfo i; const auto* v = &ram[memory::item_info];
        i.kind = v[0]; i.users_high = v[1]; i.users_low = v[2]; i.price = std::uint16_t(v[3] | v[4] << 8); i.effect = ItemEffect(v[5]);
        i.amount = std::int16_t(v[6] | v[7] << 8); i.intelligence = std::int8_t(v[8]); i.agility = std::int8_t(v[9]); i.action_points = std::int8_t(v[10]);
        i.attack_cost = v[11]; i.range = v[12];
        return i;
    }
    std::uint32_t price() const { return ram[memory::price] | ram[memory::price + 1] << 8 | std::uint32_t(ram[memory::price + 2]) << 16; }
    void show_number(std::uint32_t number, int digits) {          // set up for the next message
        for (int i = 0; i < 3; ++i) put(stats(0xEDBA + 9 * i), number >> 8 * i);
        put(stats(0xEDD5), unsigned(digits));
    }
    Effects done() {
        memory::write_party(party, [&](std::uint32_t at, std::uint8_t value) { if (ram[at] != value) out.writes.push_back({at, value}); });
        const bool bare_hands = rules.bare_hands;
        if (rules.last_looked_up != nowhere) memory::write_item_info(rules.item(rules.last_looked_up), [&](std::uint32_t at, std::uint8_t value) { put(at, value); });
        if (bare_hands) { put(memory::item_info + 11, 3); put(memory::item_info + 12, 1); }
        return std::move(out);
    }
};

template <void (*Body)(PartyCall&), bool (*Valid)(const PartyCall&)>
std::optional<Effects> party_routine(Ram ram, Registers in, const Tuning& tuning) {
    PartyCall c(ram, in, tuning);
    if (!Valid(c)) return std::nullopt;
    Body(c);
    return c.done();
}
inline bool always(const PartyCall&) { return true; }
inline bool with_slot(const PartyCall& c) { return c.slot_ok(); }
inline bool with_order(const PartyCall& c) { return c.order_ok(); }
inline bool with_place(const PartyCall& c) { return c.order_ok() && c.place() < party_slots; }
inline bool with_x(const PartyCall& c) { return c.in.x < party_slots; }
inline bool with_y(const PartyCall& c) { return c.in.y < party_slots; }

#define ED_ROUTINE(name, valid) \
    inline void name##_body(PartyCall& c); \
    inline constexpr auto name = &party_routine<&name##_body, &valid>; \
    inline void name##_body(PartyCall& c)

// ---- levels
inline void leave_curve(PartyCall& c, int slot, int level) {     // the original's working numbers, read by its callers
    const auto need = c.rules.exp_for_next(slot, level);
    for (int i = 0; i < 3; ++i) c.put(work(0x2004 + i), need >> 8 * i);
    c.put(work(0x2007), unsigned(level));
}
inline bool sane_level(const PartyCall& c) { return c.slot_ok() && c.in.a <= top_level; }
ED_ROUTINE(exp_for_level, sane_level) { const int level = std::max<int>(c.in.a, 1); leave_curve(c, c.slot(), level); c.out.a = std::uint8_t(level); }
ED_ROUTINE(allies_follow, always) { c.rules.allies_follow(c.in.a); }      // an extra, never called by the original
ED_ROUTINE(level_from_exp, with_slot) { const int level = c.rules.level_for(c.slot()); leave_curve(c, c.slot(), level); c.out.a = std::uint8_t(level); c.out.x = std::uint8_t(level - 1); c.out.y = std::uint8_t(c.slot()); }
ED_ROUTINE(refresh_levels, always) { c.rules.refresh_levels(); c.put_slot(1); leave_curve(c, 1, c.party.members[1].level); c.out.y = 2; }
ED_ROUTINE(learn, always) { c.rules.learn_actions(); }
ED_ROUTINE(exp_to_go, with_x) { c.show_number(c.rules.exp_to_go(c.in.x), 5); c.put(stats(0xEDCC), 0); c.put_slot(c.in.x); c.out.a = c.in.a;
    c.out.y = c.in.x && c.party.members[c.in.x].level > 1 ? 0 : c.in.y; }

template <std::uint8_t (PartyRules::*Gain)(int, Random&)> void level_segment(PartyCall& c) {
    Random random{c.ram[memory::random_low], c.ram[memory::random_high], c.ram[memory::random_entropy]};
    c.show_number((c.rules.*Gain)(c.slot(), random), 0);
    c.put(memory::random_low, random.low); c.put(memory::random_high, random.high);
}
inline bool grower(const PartyCall& c) { return c.slot() < 2; }
inline constexpr auto level_intelligence = &party_routine<&level_segment<&PartyRules::gain_intelligence>, &grower>;
inline constexpr auto level_attack = &party_routine<&level_segment<&PartyRules::gain_attack>, &grower>;
inline constexpr auto level_defense = &party_routine<&level_segment<&PartyRules::gain_defense>, &grower>;
inline constexpr auto level_max_hp = &party_routine<&level_segment<&PartyRules::gain_max_hp>, &grower>;
inline constexpr auto level_agility = &party_routine<&level_segment<&PartyRules::gain_agility>, &grower>;
ED_ROUTINE(level_action_point, with_slot) { ++c.party.members[c.slot()].stats.action_points; c.out.x = std::uint8_t(c.slot()); }

// ---- after a battle
ED_ROUTINE(hand_out_gold, always) { c.rules.hand_out_gold(); }
ED_ROUTINE(hand_out_exp, always) { c.rules.hand_out_exp(); }
ED_ROUTINE(remember_stats, always) { c.rules.remember_stats(); c.out.x = 0xFF; }
ED_ROUTINE(restore_stats, always) { c.rules.put_stats_back(); c.out.x = 0xFF; }

// ---- who is in the party
inline bool valid_record(int number) { return number >= 1 && number <= record_count; }
inline bool roster_ok(const PartyCall& c) { for (const auto r : c.party.roster) if (r && !valid_record(r & ~roster_sitting_out)) return false; return true; }
inline bool record_in_a(const PartyCall& c) { return valid_record(c.in.a); }
ED_ROUTINE(reload, roster_ok) { c.put_slot(party_slots - 1); c.rules.reload(); }
ED_ROUTINE(leave, always) { c.rules.leave(c.in.a); }
// Somebody the player has invited (../rules/companions.hpp); set by the menu's page.
inline companions::People invited = 0;
ED_ROUTINE(join, record_in_a) {
    if (c.in.a >= 3 && invited) companions::make_room(c.party, c.tables, c.tuning.party, invited);
    int slot = c.in.a < 3 ? c.in.a - 1 : 2;
    if (c.in.a >= 3) while (slot < party_slots && c.party.members[slot].type) ++slot;
    if (slot < party_slots) c.put_slot(slot);
    c.rules.join(c.in.a);
}
ED_ROUTINE(join_first, record_in_a) { c.put_slot(0); c.rules.join_first(c.in.a); }
inline bool record_and_slot(const PartyCall& c) { return valid_record(c.in.a) && c.in.y < party_slots; }
ED_ROUTINE(change_record, record_and_slot) { c.put_slot(c.in.y); c.rules.change_record(c.in.y, c.in.a); }
inline bool typed_x(const PartyCall& c) { return c.in.x < party_slots && valid_record(c.party.members[c.in.x].type); }
ED_ROUTINE(default_actions, typed_x) { c.rules.default_actions(c.in.x); }
ED_ROUTINE(slot_of_record, always) { c.out.a = c.out.x = std::uint8_t(c.rules.slot_of_record(c.in.a)); }
ED_ROUTINE(find_in_order, with_order) {
    int place = 0; while (place < party_slots && c.party.members[c.slot_at(place)].type != c.in.a) ++place;
    c.out.carry = place == party_slots; c.out.y = std::uint8_t(place); c.out.x = std::uint8_t(c.slot_at(std::min(place, party_slots - 1)));
}
ED_ROUTINE(find_member, always) {                                // from the last slot down
    int slot = party_slots - 1; while (slot >= 0 && c.party.members[slot].type != c.in.a) --slot;
    c.out.y = std::uint8_t(slot); c.out.zero = slot >= 0;
}
ED_ROUTINE(sit_out, with_x) { c.rules.sit_out(c.in.x, true); }
ED_ROUTINE(come_back, with_x) { c.rules.sit_out(c.in.x, false); }

// ---- equipment
ED_ROUTINE(weapon_details, with_slot) { c.rules.refresh_weapon(c.slot()); }
ED_ROUTINE(weapon_details_of, with_y) { c.rules.refresh_weapon(c.in.y); }
inline bool real_item(const PartyCall& c) { return c.in.a < item_count; }
ED_ROUTINE(item_details, real_item) { (void)c.rules.item(c.in.a); c.out.y = c.in.a; c.out.x = c.in.x; }
inline bool valid_info(const PartyCall& c) { return c.ram[memory::item_info + 5] <= 3; }
inline bool info_and_place(const PartyCall& c) { return valid_info(c) && c.order_ok() && c.in.y < party_slots; }
inline bool info_and_slot(const PartyCall& c) { return valid_info(c) && c.in.y < party_slots; }
ED_ROUTINE(add_bonus_by_place, info_and_place) { c.rules.add_bonus(c.slot_at(c.in.y), c.info()); }
ED_ROUTINE(add_bonus, info_and_slot) { c.rules.add_bonus(c.in.y, c.info()); }
ED_ROUTINE(remove_bonus_by_place, info_and_place) { c.rules.remove_bonus(c.slot_at(c.in.y), c.info()); }
ED_ROUTINE(remove_bonus, info_and_slot) { c.rules.remove_bonus(c.in.y, c.info()); }
inline bool slot_in_a(const PartyCall& c) { return c.in.a < party_slots; }
ED_ROUTINE(usable_by_slot, slot_in_a) { c.out.carry = c.info().usable_by(c.party.members[c.in.a].type); }
ED_ROUTINE(usable_by_type, always) { c.out.carry = c.info().usable_by(c.in.a); }
ED_ROUTINE(equipment_slot, real_item) { c.out.a = c.out.x = std::uint8_t(PartyRules::equipment_slot(c.rules.item(c.in.a))); }
inline bool wearable(const PartyCall& c, int item) { return item > 0 && item < item_count && PartyRules::equipment_slot(c.tables.items[item]) < equipment_slots; }
inline bool bag_item(const PartyCall& c) { return with_place(c) && c.in.a < bag_size && wearable(c, c.party.members[c.slot_at(c.place())].bag[c.in.a]); }
inline bool wearable_in_a(const PartyCall& c) { return with_place(c) && wearable(c, c.in.a); }
inline bool part_in_a(const PartyCall& c) { return with_place(c) && c.in.a < equipment_slots; }
ED_ROUTINE(equip_from_bag, bag_item) { c.rules.equip_from_bag(c.slot_at(c.place()), c.in.a); c.out.carry = false; }
ED_ROUTINE(equip_new, wearable_in_a) { c.rules.equip_new(c.slot_at(c.place()), c.in.a); c.out.carry = false; }
ED_ROUTINE(unequip, part_in_a) { c.out.carry = !c.rules.unequip(c.slot_at(c.place()), c.in.a); }
ED_ROUTINE(discard_equipped, wearable_in_a) {
    const int where = PartyRules::equipment_slot(c.rules.item(c.in.a));
    c.out.carry = !c.rules.discard_equipped(c.slot_at(c.place()), where);
}

// "One bag for everybody": what a member is asked for may lie elsewhere.
inline auto stock(Party& p) {
    const auto place = [&p](int at) -> std::uint8_t& { return at < 40 ? p.members[std::size_t(at / 8)].bag[std::size_t(at % 8)] : p.storage[std::size_t(at - 40)]; };
    return SharedBag([place](int at) { return int(place(at)); }, [place](int at, int item) { place(at) = std::uint8_t(item); }, [&p](int slot) { return p.members[std::size_t(slot)].type != 0; });
}
inline void fetch(Party& p, int slot, int item) { stock(p).bring(item, slot); }

// ---- bags. Some routines count positions across all bags, eight to a member.
inline bool bag_position(const PartyCall& c) { return with_place(c); }
ED_ROUTINE(take_from_bag, bag_position) { c.rules.take(c.slot_at(c.place()), c.in.a & 7); }
inline bool flat_a(const PartyCall& c) { return c.in.a < party_slots * bag_size; }
inline bool flat_y(const PartyCall& c) { return c.in.y < party_slots * bag_size; }
ED_ROUTINE(take_from_any_bag, flat_a) { c.rules.take(c.in.a / bag_size, c.in.a % bag_size); }
ED_ROUTINE(remove_item, flat_y) { c.rules.take(c.in.y / bag_size, c.in.y % bag_size); c.out.a = 0; c.out.y = std::uint8_t(c.in.y | 7); }
inline bool place_in_a(const PartyCall& c) { return c.order_ok() && c.in.a < party_slots; }
ED_ROUTINE(space_in_bag, place_in_a) {
    const int slot = c.slot_at(c.in.a), space = c.rules.find(slot, 0);
    c.out.carry = space == nowhere; c.out.y = std::uint8_t(slot * bag_size + (space == nowhere ? bag_size : space));
}
ED_ROUTINE(count_bag_space, with_slot) { c.out.a = std::uint8_t(c.rules.free_in_bag(c.slot())); c.put(work(0x2000), *c.out.a); }
ED_ROUTINE(give_item, with_slot) {
    const int space = c.rules.find(c.slot(), 0);
    c.rules.give(c.slot(), c.in.a);
    c.out.carry = space == nowhere; c.out.y = std::uint8_t(c.slot() * bag_size + (space == nowhere ? bag_size : space)); c.out.a = c.in.a;
}
ED_ROUTINE(find_item, with_slot) {
    if (extras().shared_bag) fetch(c.party, c.slot(), c.in.a);
    const int where = c.rules.find(c.slot(), c.in.a);
    c.out.carry = where == nowhere; c.out.a = c.in.a;
    if (where != nowhere) c.put(memory::position, *(c.out.y = std::uint8_t(c.slot() * bag_size + where)));
}
inline bool gift_ok(const PartyCall& c) { return c.order_ok() && wearable(c, c.ram[memory::gift]); }
ED_ROUTINE(give_and_equip, gift_ok) {
    const int slot = c.rules.slot_of_type(c.ram[memory::whose]);
    if (slot == nowhere) {                                       // whoever it is meant for was left out on the "Party..." page. The original has no such party: it would
        const int last = c.slot_at(party_slots - 1), gift = c.ram[memory::gift];     // give it to the last in line as well, and then put on whatever stray memory says
        bool given = c.party.members[std::size_t(last)].type && c.rules.give(last, gift);
        for (int place = 0; place < party_slots && !given; ++place) given = c.party.members[std::size_t(c.slot_at(place))].type && c.rules.give(c.slot_at(place), gift);
        if (!given) c.rules.store(gift);
        return;
    }
    c.put(memory::current_place, unsigned(std::find(c.party.order.begin(), c.party.order.end(), slot) - c.party.order.begin()));
    c.rules.give_and_equip(slot, c.ram[memory::gift]);
}

// ---- storage
ED_ROUTINE(storage_space, always) { c.out.a = std::uint8_t(c.rules.free_in_storage()); }
ED_ROUTINE(store_item, always) { c.out.a = c.out.x = std::uint8_t(c.rules.store(c.in.a)); }
inline bool storage_position(const PartyCall& c) { return c.in.x < storage_size; }
ED_ROUTINE(take_from_storage, storage_position) { c.rules.take_from_storage(c.in.x); }
inline bool stored_ok(const PartyCall& c) { for (const auto i : c.party.storage) if (i >= item_count) return false; return true; }
inline bool store_ok(const PartyCall& c) { return real_item(c) && stored_ok(c); }
ED_ROUTINE(store_or_replace, store_ok) { c.rules.store_or_replace(c.in.a); }
inline bool belongings_ok(const PartyCall& c) { return stored_ok(c) && place_in_a(c); }
ED_ROUTINE(store_belongings, belongings_ok) { c.rules.store_belongings(c.slot_at(c.in.a)); }
ED_ROUTINE(cheapest_stored, stored_ok) {
    const int best = c.rules.cheapest_stored(); const auto price = best == nowhere ? 0xFFFF : c.rules.item(c.party.storage[best]).price;
    c.out.a = std::uint8_t(best); c.out.x = std::uint8_t(price); c.out.y = std::uint8_t(price >> 8);
    int last = nowhere; for (const auto i : c.party.storage) if (i) last = i;
    c.rules.last_looked_up = last;
}
inline bool replace_ok(const PartyCall& c) { return c.order_ok() && c.in.a && c.in.a < item_count && c.in.y < item_count &&
    (!c.in.y || PartyRules::equipment_slot(c.tables.items[c.in.y]) < equipment_slots); }
ED_ROUTINE(replace_item, replace_ok) {
    for (const auto& m : c.party.members) for (const auto e : m.equipment) if (e == c.in.a)          // ends on the last one who wore it
        c.put(memory::current_place, unsigned(std::find(c.party.order.begin(), c.party.order.end(), &m - &c.party.members[0]) - c.party.order.begin()));
    c.rules.replace_everywhere(c.in.a, c.in.y); }

// ---- money
ED_ROUTINE(scale_price, always) { const auto scaled = PartyRules::scaled_price(c.price(), c.in.a); for (int i = 0; i < 3; ++i) c.put(memory::price + i, scaled >> 8 * i); }
ED_ROUTINE(can_pay, always) { c.out.carry = c.rules.can_pay(c.price()); c.out.y = c.in.y; }
ED_ROUTINE(pay, always) { c.rules.pay(c.price()); }
ED_ROUTINE(earn, always) { c.rules.earn(c.price()); }

// ---- using things
ED_ROUTINE(heal, with_x) { c.rules.heal(c.in.x, c.in.a); c.out.x = c.in.x; }
ED_ROUTINE(heal_fully, always) { c.rules.heal_fully(); }
ED_ROUTINE(heal_everyone, always) { c.rules.heal_everyone(std::uint16_t(c.in.a | c.in.y << 8)); }
ED_ROUTINE(hurt_everyone, always) { c.rules.hurt_everyone(std::uint16_t(c.in.a | c.in.y << 8)); }
template <std::uint8_t Which> void raise_body(PartyCall& c) { c.out.a = c.rules.raise(c.in.y, Which); c.out.y = c.in.y; }
template <std::uint8_t Which> inline constexpr auto raise = &party_routine<&raise_body<Which>, &with_y>;
ED_ROUTINE(apply_boosts, with_x) { c.rules.apply_boosts(c.in.x); }
ED_ROUTINE(apply_saved_boosts, with_x) {
    auto& m = c.party.members[c.in.x]; c.out.x = c.in.x;
    if (m.type == atrushan || m.type == tamrin) { if (m.boosts & boost::action_points) c.rules.raise(c.in.x, boost::action_points); }
    else if (m.active()) c.rules.apply_boosts(c.in.x);
}
ED_ROUTINE(boost_of_item, always) { const auto which = boost_from(c.in.a); c.out.carry = which != 0; if (which) c.out.a = which; }
ED_ROUTINE(usable_outside, real_item) { c.out.carry = PartyRules::usable(c.rules.item(c.in.a)); }

// ---- enemies arriving
inline std::optional<Effects> enemy_arrives(Ram ram, Registers, const Tuning& tuning) {
    const int slot = ram[memory::current_slot];
    if (slot >= combatant_count) return std::nullopt;
    const auto byte = [&](int address) { return ram[work(address)]; };
    const auto word = [&](int address) { return std::uint16_t(byte(address) | byte(address + 1) << 8); };
    EnemyRecord e;
    e.type = byte(0x322F); e.name = byte(0x348C); e.intelligence = byte(0x347A); e.attack = word(0x347B); e.defense = word(0x347D); e.hp = word(0x347F);
    e.agility = byte(0x3481); e.action_points = byte(0x3482); e.habits = byte(0x348B); e.exp = word(0x3487); e.gold = word(0x3489);
    for (int i = 0; i < 4; ++i) e.actions[i] = byte(0x3483 + i);
    apply_changes(e, tuning.data);
    e = tuned(other_enemy(e, tuning.random), tuning.enemies);
    auto s = memory::read(ram); auto& c = s.field.combatants[slot];
    c.type = e.type; c.weapon = e.name; c.intelligence = e.intelligence; c.attack = e.attack; c.defense = e.defense; c.hp = c.max_hp = e.hp;
    c.agility = e.agility; c.action_points = e.action_points; c.habits = e.habits; c.initiative = 0; c.actions = e.actions;
    auto out = changes(ram, s);
    Rewards total{word(0x35E0), word(0x35DE)}; add_reward(total, e);
    for (const auto& [at, value] : {std::pair{0x35E0, total.exp}, {0x35DE, total.gold}}) { out.writes.push_back({work(at), std::uint8_t(value)}); out.writes.push_back({work(at + 1), std::uint8_t(value >> 8)}); }
    return out;
}
template <class F> std::optional<Effects> rolled(Ram ram, F f) {
    Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    Effects out; f(out, random);
    out.writes.push_back({memory::random_low, random.low}); out.writes.push_back({memory::random_high, random.high});
    return out;
}
inline std::optional<Effects> enemy_count(Ram ram, Registers, const Tuning& tuning) {
    const auto party = memory::read_party(ram);
    const auto members = std::count_if(party.members.begin(), party.members.end(), [](const auto& m) { return m.type != 0; });
    if (!members) return std::nullopt;
    return rolled(ram, [&](Effects& out, Random& random) {
        out.writes.push_back({work(0x35AA), std::uint8_t(enemies_in_ambush(int(members), random, tuning.enemies))});
        for (int i = 0; i < combatant_count; ++i) out.writes.push_back({stats(0xEB4A + i), 0xFF});      // nobody has a sprite yet
        out.writes.push_back({work(0x35E2), 0}); out.writes.push_back({work(0x2FE5), ram[work(0x35AB)]});
    });
}
inline std::optional<Effects> enemy_position(Ram ram, Registers, const Tuning&) {
    const int slot = ram[memory::current_slot];
    if (slot >= combatant_count || slot == 0) return std::nullopt;
    return rolled(ram, [&](Effects& out, Random& random) {
        const auto spot = spot_for_enemy(memory::read(ram).field, slot, random);
        out.writes.push_back({work(0x3231), std::uint8_t(spot.x)}); out.writes.push_back({work(0x3233), std::uint8_t(spot.y)});
    });
}
#undef ED_ROUTINE

} // namespace ed::routines

namespace ed {

inline constexpr Routine party_table[] = {
    {"exp for a level",         0x70, 0x6093, {0x8D,0xA2,0x60,0x44,0xBE,0x82,0x80,0x04}, routines::exp_for_level},
    {"level from exp",          0x70, 0x6030, {0x44,0x24,0x82,0x80,0x04,0xE6,0x07,0x44}, routines::level_from_exp},
    {"refresh levels",          0x70, 0x636D, {0xC2,0x8C,0x25,0x32,0x20,0x81,0x48,0x2C}, routines::refresh_levels},
    {"rebuild party",           0x70, 0x6383, {0xC2,0x8C,0x25,0x32,0x44,0x0C,0xAC,0x25}, routines::reload},
    {"leave party",             0x70, 0x61CE, {0xC2,0xD9,0xFD,0xE7,0xF0,0x06,0xC8,0xC0}, routines::leave},
    {"join party",              0x70, 0x61E5, {0xC9,0x03,0x90,0x0D,0xA0,0x02,0xBE,0x0A}, routines::join},
    {"join first",              0x70, 0x61E2, {0xC2,0x80,0x13,0xC9,0x03,0x90,0x0D,0xA0}, routines::join_first},
    {"change record",           0x70, 0x6204, {0x44,0x2E,0x20,0xC0,0x62,0xAE,0x25,0x32}, routines::change_record},
    {"learn actions",           0x70, 0x668E, {0xA0,0x01,0xB9,0x9D,0xE9,0xC9,0x02,0x90}, routines::learn},
    {"default actions",         0x70, 0x6451, {0xBD,0x0A,0xE8,0xC9,0x02,0xD0,0x03,0x4C}, routines::default_actions},
    {"weapon details",          0x70, 0x6405, {0xAC,0x25,0x32,0x8C,0x21,0x64,0xA9,0x03}, routines::weapon_details},
    {"weapon details of",       0x70, 0x6408, {0x8C,0x21,0x64,0xA9,0x03,0x8D,0x4C,0x32}, routines::weapon_details_of},
    {"hand out gold",           0x70, 0x6806, {0xAD,0xDE,0x35,0x18,0x6D,0xAE,0xE7,0x8D}, routines::hand_out_gold},
    {"hand out exp",            0x70, 0x682D, {0x82,0x44,0x02,0xA2,0x01,0xBD,0x0A,0xE8}, routines::hand_out_exp},
    {"remember stats",          0x70, 0x6864, {0xA2,0x04,0xBD,0x31,0xE8,0x9D,0x6D,0xEA}, routines::remember_stats},
    {"restore stats",           0x70, 0x68AC, {0xA2,0x04,0xBD,0x6D,0xEA,0x9D,0x31,0xE8}, routines::restore_stats},
    {"exp to go",               0x70, 0x6747, {0x48,0x8E,0x25,0x32,0xBD,0x9D,0xE9,0x20}, routines::exp_to_go},
    {"item details",            0x6B, 0x68D0, {0xA8,0xB9,0x14,0x6A,0x8D,0x41,0x32,0xB9}, routines::item_details},
    {"storage space",           0x6B, 0x674C, {0xA2,0x3F,0x62,0xBC,0xBD,0xE7,0xD0,0x01}, routines::storage_space},
    {"store item",              0x6B, 0x6759, {0x8D,0x6C,0x67,0x82,0xBD,0xBD,0xE7,0xF0}, routines::store_item},
    {"take from storage",       0x6B, 0x6772, {0xBD,0xBE,0xE7,0x9D,0xBD,0xE7,0xE8,0xE0}, routines::take_from_storage},
    {"store or replace",        0x6B, 0x67CC, {0x8D,0x02,0x68,0x44,0x88,0xC9,0xFF,0xD0}, routines::store_or_replace},
    {"store belongings",        0x6B, 0x6781, {0x48,0x44,0x04,0x68,0x44,0x25,0x60,0xA8}, routines::store_belongings},
    {"cheapest stored",         0x6B, 0x6807, {0xA9,0xFF,0x8D,0x35,0x68,0x8D,0x2F,0x68}, routines::cheapest_stored},
    {"replace item",            0x6B, 0x684F, {0x85,0x00,0x84,0x01,0x44,0x05,0x44,0x12}, routines::replace_item},
    {"add bonus by place",      0x6B, 0x6920, {0x02,0xBC,0x26,0x32,0x44,0x66,0xA5,0x8F}, routines::add_bonus_by_place},
    {"add bonus",               0x6B, 0x6924, {0x44,0x66,0xA5,0x8F,0xF0,0x14,0xAD,0x47}, routines::add_bonus},
    {"remove bonus by place",   0x6B, 0x694F, {0x02,0xBC,0x26,0x32,0x44,0x37,0xA5,0x8F}, routines::remove_bonus_by_place},
    {"remove bonus",            0x6B, 0x6953, {0x44,0x37,0xA5,0x8F,0xF0,0x14,0xB1,0x8F}, routines::remove_bonus},
    {"can use, by slot",        0x6B, 0x69E8, {0xAA,0xBD,0x0A,0xE8,0x09,0x00,0xF0,0x1A}, routines::usable_by_slot},
    {"can use, by type",        0x6B, 0x69EC, {0x09,0x00,0xF0,0x1A,0x30,0x18,0x3A,0xC9}, routines::usable_by_type},
    {"take from bag",           0x6A, 0x68C7, {0x29,0x07,0x8D,0xD7,0x68,0xAC,0x23,0x32}, routines::take_from_bag},
    {"take from any bag",       0x6A, 0x68D8, {0xA8,0x29,0xF8,0x18,0x69,0x08,0x8D,0xE9}, routines::take_from_any_bag},
    {"equip from bag",          0x6A, 0x68FD, {0x8D,0x0B,0x69,0xAE,0x23,0x32,0xBD,0x26}, routines::equip_from_bag},
    {"equip new",               0x6A, 0x6913, {0x8D,0x2A,0x69,0x44,0x20,0x8D,0x26,0x69}, routines::equip_new},
    {"unequip",                 0x6A, 0x6953, {0x8D,0x5F,0x69,0xAD,0x23,0x32,0x20,0xDF}, routines::unequip},
    {"discard equipped",        0x6A, 0x694D, {0x44,0xE9,0xA0,0x80,0x80,0x0D,0x8D,0x5F}, routines::discard_equipped},
    {"space in bag",            0x6A, 0x69DF, {0xA8,0xB9,0x26,0x32,0x0A,0x0A,0x0A,0xA8}, routines::space_in_bag},
    {"equipment slot",          0x6A, 0x6938, {0x20,0x63,0x48,0x2C,0xD0,0x68,0xAD,0x41}, routines::equipment_slot},
    {"count bag space",         0x6E, 0x6C1E, {0xAD,0x25,0x32,0x0A,0x0A,0x0A,0xA8,0x64}, routines::count_bag_space},
    {"find member",             0x6E, 0x6C37, {0xA0,0x04,0xD9,0x0A,0xE8,0xF0,0x03,0x88}, routines::find_member},
    {"give item",               0x6E, 0x6C87, {0x48,0xAD,0x25,0x32,0x0A,0x0A,0x0A,0xA8}, routines::give_item},
    {"find item",               0x6E, 0x6CE5, {0x48,0xAD,0x25,0x32,0x0A,0x0A,0x0A,0xA8}, routines::find_item},
    {"remove item",             0x6E, 0x6D28, {0x98,0x29,0x07,0xC9,0x07,0xF0,0x09,0xB9}, routines::remove_item},
    {"scale price",             0x6E, 0x6DC2, {0x64,0x00,0x64,0x01,0x64,0x02,0x85,0x03}, routines::scale_price},
    {"pay",                     0x6E, 0x6E2A, {0x82,0x38,0x44,0x10,0x44,0x0E,0x44,0x0C}, routines::pay},
    {"can pay",                 0x68, 0x490D, {0x38,0x82,0x44,0x02,0x44,0x00,0xBD,0xAE}, routines::can_pay},
    {"earn",                    0x68, 0x48EC, {0x82,0x18,0x44,0x12,0x44,0x10,0x44,0x0E}, routines::earn},
    {"slot of record",          0x6E, 0x7506, {0x82,0xDD,0xFD,0xE7,0xF0,0x07,0xE8,0xE0}, routines::slot_of_record},
    {"find in order",           0x6E, 0x7620, {0x8D,0x2B,0x76,0xC2,0xBE,0x26,0x32,0xBD}, routines::find_in_order},
    {"sit out",                 0x6E, 0x77FD, {0xBD,0x0A,0xE8,0x09,0x80,0xA8,0xBD,0xFD}, routines::sit_out, 0x781C},
    {"come back",               0x6E, 0x780A, {0xBD,0x0A,0xE8,0x29,0x7F,0xA8,0xBD,0xFD}, routines::come_back, 0x781C},
    {"give and equip",          0x6E, 0x78D9, {0xAD,0x80,0x32,0x20,0x20,0x76,0x8C,0x23}, routines::give_and_equip, 0x7924},
    {"heal",                    0x6C, 0x7BDE, {0xC2,0x18,0x7D,0x7F,0xE8,0x9D,0x7F,0xE8}, routines::heal},
    {"heal fully",              0x6C, 0x7BC4, {0xC2,0xB9,0x0A,0xE8,0xF0,0x0E,0x30,0x0C}, routines::heal_fully},
    {"heal everyone",           0x6C, 0x7C16, {0x8D,0x25,0x7C,0x8C,0x27,0x7C,0x82,0xBD}, routines::heal_everyone},
    {"hurt everyone",           0x6C, 0x7C30, {0x8D,0x43,0x7C,0x8C,0x4B,0x7C,0x82,0xBD}, routines::hurt_everyone},
    {"raise intelligence",      0x6C, 0x7C71, {0xA9,0x32,0x48,0x18,0x79,0x31,0xE8,0x99}, routines::raise<boost::intelligence>},
    {"raise attack",            0x6C, 0x7C8E, {0xA9,0x32,0x48,0x18,0x79,0x4B,0xE8,0x99}, routines::raise<boost::attack>},
    {"raise defense",           0x6C, 0x7CAB, {0xA9,0xC8,0x48,0x18,0x79,0x65,0xE8,0x99}, routines::raise<boost::defense>},
    {"raise max HP",            0x6C, 0x7CD9, {0xA9,0x64,0x48,0x18,0x79,0xBB,0xEA,0x99}, routines::raise<boost::max_hp>},
    {"raise agility",           0x6C, 0x7CF6, {0xA9,0x32,0x48,0x18,0x79,0x99,0xE8,0x99}, routines::raise<boost::agility>},
    {"raise action points",     0x6C, 0x7D13, {0xA9,0x05,0x48,0x18,0x79,0xB3,0xE8,0x99}, routines::raise<boost::action_points>},
    {"apply boosts",            0x6C, 0x7DA7, {0xBD,0x3D,0xEB,0x8D,0xA6,0x7D,0x02,0x82}, routines::apply_boosts},
    {"apply saved boosts",      0x6C, 0x7D88, {0xBD,0x0A,0xE8,0xF0,0x13,0x30,0x11,0xC9}, routines::apply_saved_boosts},
    {"boost of item",           0x6C, 0x7DDC, {0x82,0xDD,0xF5,0x7D,0xF0,0x07,0xE8,0xE0}, routines::boost_of_item},
    {"usable outside",          0x6C, 0x7D6C, {0x20,0x63,0x48,0x2C,0xD0,0x68,0xAD,0x46}, routines::usable_outside},
    {"enemy arrives",           0x70, 0x6C3E, {0xAE,0x25,0x32,0xAD,0x2F,0x32,0x9D,0x0A}, routines::enemy_arrives},
    {"enemy count",             0x6F, 0x6246, {0x20,0x74,0x62,0xA8,0xB9,0x69,0x62,0x20}, routines::enemy_count},
    {"enemy position",          0x6F, 0x6317, {0xA9,0x13,0x20,0x84,0x4A,0x8D,0x40,0x53}, routines::enemy_position},
    {"level up: intelligence",  0x70, 0x6A4F, {0xAC,0x25,0x32,0xB9,0x5B,0x6B,0x20,0x84}, routines::level_intelligence, 0x6A6B},
    {"level up: attack",        0x70, 0x6A70, {0xAC,0x25,0x32,0xB9,0x5D,0x6B,0x20,0x84}, routines::level_attack, 0x6A8C},
    {"level up: defense",       0x70, 0x6A91, {0xAC,0x25,0x32,0xB9,0x5F,0x6B,0x20,0x84}, routines::level_defense, 0x6AAD},
    {"level up: max HP",        0x70, 0x6AB2, {0xAC,0x25,0x32,0xB9,0xBB,0xEA,0x8D,0xF3}, routines::level_max_hp, 0x6B0F},
    {"level up: agility",       0x70, 0x6B14, {0xAC,0x25,0x32,0xB9,0x63,0x6B,0x20,0x84}, routines::level_agility, 0x6B30},
    {"level up: action point",  0x70, 0x6B45, {0xAE,0x25,0x32,0xFE,0xB3,0xE8,0xA9,0x0E}, routines::level_action_point, 0x6B4B},
};

} // namespace ed
