#include "party.hpp"
#include <algorithm>
#include <utility>

namespace ed {
namespace {

std::uint16_t plus(std::uint16_t value, int change) { return std::uint16_t(value + change); }
std::uint16_t percent_of(std::uint16_t value, unsigned percent) {
    return std::uint16_t(std::min<std::uint64_t>(std::uint64_t(value) * percent / 100, 0xFFFF));
}

} // namespace

bool ItemInfo::usable_by(int type) const {
    if (type == 0 || type & 0x80) return false;
    const int index = type - 1;
    return ((index < 8 ? users_low : users_high) & (0x80 >> (index & 7))) != 0;
}

// ---------------------------------------------------------------- levels

// Atrushan needs 20, then more by the table each level. Tamrin needs a further
// five times the new level on top each time.
std::uint32_t PartyRules::exp_for_next(int slot, int level) const {
    std::uint32_t need = 20;
    for (int reached = 2; reached <= level; ++reached) {
        need += tables.exp_steps[std::min(reached - 2, curve_length - 1)];
        if (slot != 0) need += 5 * reached;
    }
    return need & 0xFFFFFF;
}

int PartyRules::level_for(int slot) const {
    int level = 1;
    while (level < top_level && at(slot).exp >= exp_for_next(slot, level)) ++level;
    return level;
}

std::uint32_t PartyRules::exp_to_go(int slot) const {
    const auto need = exp_for_next(slot, at(slot).level);
    return need > at(slot).exp ? need - at(slot).exp : 0;
}

void PartyRules::refresh_levels() {
    for (int slot = 0; slot < 2; ++slot) at(slot).level = std::uint8_t(level_for(slot));
}

void PartyRules::learn_actions() {
    auto& tamrin = at(1);
    if (tamrin.level >= 2) tamrin.actions = tables.skills[std::min(tamrin.level / 4, skill_steps - 1)];
}

std::uint8_t PartyRules::gain_intelligence(int slot, Random& random) {
    const auto gain = roll_gain(tables.gains[slot].intelligence, random);
    at(slot).stats.intelligence += gain;
    return gain;
}
std::uint8_t PartyRules::gain_attack(int slot, Random& random) {
    const auto gain = roll_gain(tables.gains[slot].attack, random);
    at(slot).stats.attack += gain;
    return gain;
}
std::uint8_t PartyRules::gain_defense(int slot, Random& random) {
    const auto gain = roll_gain(tables.gains[slot].defense, random);
    at(slot).stats.defense += gain;
    return gain;
}
std::uint8_t PartyRules::gain_agility(int slot, Random& random) {
    const auto gain = roll_gain(tables.gains[slot].agility, random);
    at(slot).stats.agility += gain;
    return gain;
}

// Stops at 999. Current HP rises by the same amount.
std::uint8_t PartyRules::gain_max_hp(int slot, Random& random) {
    auto& m = at(slot);
    const auto before = m.stats.max_hp;
    m.stats.max_hp = std::min<std::uint16_t>(plus(before, roll_gain(tables.gains[slot].max_hp, random)), 999);
    const auto difference = std::uint16_t(m.stats.max_hp - before);
    const auto gain = std::uint8_t(std::min<int>(difference, 255));
    m.hp += gain;
    return gain;
}

bool PartyRules::gain_action_point(int slot) {
    if (at(slot).level % 4) return false;
    ++at(slot).stats.action_points;
    return true;
}

LevelGains PartyRules::level_up(int slot, Random& random) {
    ++at(slot).level;
    LevelGains g;
    g.intelligence = gain_intelligence(slot, random);
    g.attack = gain_attack(slot, random);
    g.defense = gain_defense(slot, random);
    g.max_hp = gain_max_hp(slot, random);
    g.agility = gain_agility(slot, random);
    g.action_points = gain_action_point(slot);
    return g;
}

int PartyRules::equal_level(const MemberRecord& who) const {
    const auto& hero = tables.records[0]; const auto& gains = tables.gains[0];
    // Half levels, twice: a gain of 1 to n is (n + 1) / 2 on average.
    const auto like = [](int stat, int start, int most) { return std::max(0, stat - start) * 2 / (most + 1); };
    return 1 + std::max(1, (like(who.attack, hero.attack, gains.attack) + like(who.defense, hero.defense, gains.defense) + like(who.max_hp, hero.max_hp, gains.max_hp)) / 3);
}

Stats PartyRules::growth(const MemberRecord& who, int level) const {
    Stats more; const int equal = equal_level(who), levels = level - equal;
    if (!tuning.allies_grow || levels <= 0 || who.type == atrushan || who.type == tamrin) return more;
    const auto& hero = tables.records[0]; const auto& gains = tables.gains[0];
    // Never faster than Atrushan, whose gains are (most + 1) / 2 on average. Intelligence may be twice as fast.
    const auto gain = [&](int stat, int start, int most) { return std::uint16_t(std::min(std::max(0, stat - start) * levels / (equal - 1), levels * (most + 1) / 2)); };
    more.intelligence = gain(who.intelligence, hero.intelligence, 2 * gains.intelligence + 1);
    more.attack = gain(who.attack, hero.attack, gains.attack); more.defense = gain(who.defense, hero.defense, gains.defense);
    more.agility = gain(who.agility, hero.agility, gains.agility);
    more.max_hp = std::uint16_t(std::min<int>(gain(who.max_hp, hero.max_hp, gains.max_hp), std::max(0, 999 - who.max_hp)));
    return more;
}

void PartyRules::allies_follow(int old_level) {
    for (int slot = 2; slot < party_slots; ++slot) {
        auto& m = at(slot); const int number = party.roster[slot] & ~roster_sitting_out;
        if (!m.type || !number || number > record_count) continue;
        const auto before = growth(tables.records[number - 1], old_level), now = growth(tables.records[number - 1], at(0).level);
        m.stats.intelligence += now.intelligence - before.intelligence; m.stats.attack += now.attack - before.attack;
        m.stats.defense += now.defense - before.defense; m.stats.agility += now.agility - before.agility;
        const int hp = now.max_hp - before.max_hp; m.stats.max_hp = plus(m.stats.max_hp, hp); if (m.hp) m.hp = plus(m.hp, hp);
    }
}

// ---------------------------------------------------------------- after a battle

// Not shared: the first two members each get all of it, unless they fell.
void PartyRules::hand_out_exp() {
    const auto amount = percent_of(party.rewards.exp, tuning.exp_percent);
    for (int slot = 0; slot < 2; ++slot)
        if (auto& m = at(slot); m.type && !(m.status & status::defeated)) m.exp = std::min(m.exp + amount, 0xFFFFFFu);
}

void PartyRules::hand_out_gold() { earn(percent_of(party.rewards.gold, tuning.gold_percent)); }

void PartyRules::remember_stats() { for (auto& m : party.members) m.before_battle = m.stats; }

void PartyRules::put_stats_back() {
    for (auto& m : party.members) { m.stats = m.before_battle; m.hp = std::min(m.hp, m.stats.max_hp); }
}

// ---------------------------------------------------------------- who is in the party

void PartyRules::base_stats(int slot, const MemberRecord& record) {
    at(slot).stats = {record.intelligence, record.attack, record.defense, record.agility, record.max_hp, record.action_points};
    if (slot < 2) return;
    auto& s = at(slot).stats; const auto more = growth(record, at(0).level);
    s.intelligence += more.intelligence; s.attack += more.attack; s.defense += more.defense; s.agility += more.agility; s.max_hp += more.max_hp;
}

void PartyRules::start_as(int slot, int number) {
    const auto& record = tables.records[number - 1];
    party.roster[slot] = std::uint8_t(number);
    auto& m = at(slot);
    m.type = record.type; m.level = 1; m.exp = 0;
    const bool is_tamrin = record.type == tamrin;
    if (is_tamrin) {                                          // she has as much experience as Atrushan
        at(1).exp = party.members[0].exp;
        at(1).level = std::uint8_t(level_for(slot));
    }
    base_stats(slot, record);
    m.actions = record.actions;
    if (!is_tamrin) return;
    const int levels = m.level - 1;
    m.stats.intelligence += levels + levels / 2;
    m.stats.attack += 2 * levels;
    m.stats.defense += 3 * levels;
    m.stats.max_hp += 4 * levels;
    m.stats.agility += levels;
    m.stats.action_points += m.level / 4;
}

void PartyRules::enter(int slot, int number) {
    start_as(slot, number);
    auto& m = at(slot);
    m.boosts = 0;
    m.equipment = tables.records[number - 1].equipment;
    m.hp = m.stats.max_hp;
    m.bag = {};
    for (const auto item_number : m.equipment) add_bonus(slot, item(item_number));
    refresh_weapon(slot);
}

void PartyRules::join(int number) {
    if (number < 3) return enter(number - 1, number);
    for (int slot = 2; slot < party_slots; ++slot) if (!at(slot).type) return enter(slot, number);
}

void PartyRules::change_record(int slot, int number) {
    start_as(slot, number);
    for (const auto item_number : at(slot).equipment) add_bonus(slot, item(item_number));
    refresh_weapon(slot);
    apply_boosts(slot);
    at(slot).hp = std::min(at(slot).hp, at(slot).stats.max_hp);
}

void PartyRules::leave(int number) {
    const auto who = std::find(party.roster.begin(), party.roster.end(), number);
    if (who == party.roster.end()) return;
    at(int(who - party.roster.begin())).type = 0;
    *who = 0;
}

void PartyRules::sit_out(int slot, bool out) {
    auto& type = at(slot).type; auto& number = party.roster[slot];
    if (out) { type |= sitting_out; number |= roster_sitting_out; }
    else { type &= ~sitting_out; number &= ~roster_sitting_out; }
}

// A save only holds the real stats of the first two members. Everyone else is
// rebuilt from their record, equipment and boosts.
void PartyRules::reload() {
    for (int slot = 0; slot < party_slots; ++slot) {
        auto& m = at(slot);
        const int number = party.roster[slot] & ~roster_sitting_out;
        if (!party.roster[slot]) { m.type = 0; continue; }
        const auto& record = tables.records[(number - 1) & 0xFF];
        m.type = record.type;
        const bool grows = slot < 2;
        if (grows) {
            m.level = std::uint8_t(level_for(slot));
            m.stats.action_points = std::uint8_t(m.level / 4 + record.action_points);
        } else base_stats(slot, record);
        if (m.type == atrushan || m.type == tamrin) { if (m.boosts & boost::action_points) raise(slot, boost::action_points); }
        else if (m.active()) apply_boosts(slot);
        m.actions = record.actions;
        for (const auto item_number : m.equipment) {
            if (grows) m.stats.action_points += item(item_number).action_points;
            else add_bonus(slot, item(item_number));
        }
        refresh_weapon(slot);
        if (party.roster[slot] & roster_sitting_out) m.type |= sitting_out;
    }
    learn_actions();
}

void PartyRules::default_actions(int slot) {
    if (at(slot).type == tamrin) learn_actions();
    else at(slot).actions = tables.records[(at(slot).type - 1) & 0xFF].actions;
}

int PartyRules::slot_of_record(int number) const {
    const auto who = std::find(party.roster.begin(), party.roster.end(), number);
    return who == party.roster.end() ? 2 : int(who - party.roster.begin());
}

int PartyRules::slot_of_type(int type) const {
    for (const auto slot : party.order) if (at(slot).type == type) return slot;
    return nowhere;
}

// ---------------------------------------------------------------- equipment

void PartyRules::add_bonus(int slot, const ItemInfo& info) {
    auto& s = at(slot).stats;
    if (info.effect == ItemEffect::attack) s.attack = plus(s.attack, info.amount);
    if (info.effect == ItemEffect::defense) s.defense = plus(s.defense, info.amount);
    s.intelligence = plus(s.intelligence, info.intelligence);
    s.agility = plus(s.agility, info.agility);
    if (s.agility & 0x8000) s.agility = 0;                    // heavy armor can't make it negative
    s.action_points += info.action_points;
}

void PartyRules::remove_bonus(int slot, const ItemInfo& info) {
    auto undo = info;
    undo.amount = std::int16_t(-info.amount);
    undo.intelligence = std::int8_t(-info.intelligence);
    undo.agility = std::int8_t(-info.agility);
    undo.action_points = std::int8_t(-info.action_points);
    add_bonus(slot, undo);
}

void PartyRules::refresh_weapon(int slot) {
    auto& m = at(slot);
    const auto weapon = m.equipment[0];
    m.attack_cost = weapon ? item(weapon).attack_cost : 3;    // bare hands
    m.weapon_range = weapon ? item(weapon).range : 1;
    bare_hands = !weapon;
}

int PartyRules::equipment_slot(const ItemInfo& info) {
    for (int where = 0; where < 8; ++where) if (info.kind >> where & 1) return where;
    return 0;
}

void PartyRules::equip_new(int slot, int number) {
    const int where = equipment_slot(item(number));
    if (at(slot).equipment[where]) unequip(slot, where);
    add_bonus(slot, item(number));
    at(slot).equipment[where] = std::uint8_t(number);
    refresh_weapon(slot);
}

// With a full bag, equip_new() would leave the bonus of the old thing on top of the new one's.
void PartyRules::try_on(int slot, int number) { discard_equipped(slot, equipment_slot(item(number))); equip_new(slot, number); }

void PartyRules::equip_from_bag(int slot, int position) {
    equip_new(slot, std::exchange(at(slot).bag[position], std::uint8_t(0)));
}

bool PartyRules::unequip(int slot, int where) {
    auto& m = at(slot);
    const auto space = std::find(m.bag.begin(), m.bag.end(), 0);
    if (space == m.bag.end()) return false;
    const auto number = m.equipment[where];
    if (!discard_equipped(slot, where)) return false;
    *space = number;
    return true;
}

bool PartyRules::discard_equipped(int slot, int where) {
    const auto number = std::exchange(at(slot).equipment[where], std::uint8_t(0));
    if (!number) return false;
    remove_bonus(slot, item(number));
    refresh_weapon(slot);
    return true;
}

// ---------------------------------------------------------------- bags and storage

int PartyRules::free_in_bag(int slot) const {
    return int(std::count(at(slot).bag.begin(), at(slot).bag.end(), 0));
}

int PartyRules::find(int slot, int number) const {
    const auto& bag = at(slot).bag;
    const auto where = std::find(bag.begin(), bag.end(), number);
    return where == bag.end() ? nowhere : int(where - bag.begin());
}

bool PartyRules::give(int slot, int number) {
    const int space = find(slot, 0);
    if (space == nowhere) return false;
    at(slot).bag[space] = std::uint8_t(number);
    return true;
}

void PartyRules::take(int slot, int position) {
    auto& bag = at(slot).bag;
    std::copy(bag.begin() + position + 1, bag.end(), bag.begin() + position);
    bag.back() = 0;
}

// With a full bag, the old equipment is thrown away to make room.
void PartyRules::give_and_equip(int slot, int number) {
    const int space = find(slot, 0);
    if (space != nowhere) {
        at(slot).bag[space] = std::uint8_t(number);
        return equip_from_bag(slot, space);
    }
    const int where = equipment_slot(item(number));
    if (where < equipment_slots) discard_equipped(slot, where);
    equip_new(slot, number);
}

int PartyRules::free_in_storage() const { return int(std::count(party.storage.begin(), party.storage.end(), 0)); }

int PartyRules::store(int number) {
    const auto space = std::find(party.storage.begin(), party.storage.end(), 0);
    if (space == party.storage.end()) return nowhere;
    *space = std::uint8_t(number);
    return int(space - party.storage.begin());
}

void PartyRules::take_from_storage(int position) {
    std::copy(party.storage.begin() + position + 1, party.storage.end(), party.storage.begin() + position);
    party.storage.back() = 0;
}

// Priceless things don't count.
int PartyRules::cheapest_stored() const {
    int best = nowhere; unsigned lowest = 0xFFFF;
    for (int i = 0; i < storage_size; ++i) {
        const auto number = party.storage[i];
        if (!number) continue;
        const auto price = item(number).price;
        if (price && price < lowest) { lowest = price; best = i; }
    }
    return best;
}

void PartyRules::store_or_replace(int number) {
    if (store(number) != nowhere) return;
    const int cheapest = cheapest_stored();
    if (cheapest == nowhere) return;
    const auto price = item(number).price;
    // "Nothing" is priceless too, so with full storage an empty equipment slot
    // wipes out the cheapest thing stored. The original does this.
    if (price && tables.items[party.storage[cheapest]].price >= price) return;
    party.storage[cheapest] = std::uint8_t(number);
}

void PartyRules::store_belongings(int slot) {
    for (const auto number : at(slot).equipment) store_or_replace(number);
    for (const auto number : at(slot).bag) if (number) store_or_replace(number);
}

// For quest items that change, and for upgrades.
void PartyRules::replace_everywhere(int old_item, int new_item) {
    for (auto& m : party.members) std::replace(m.bag.begin(), m.bag.end(), std::uint8_t(old_item), std::uint8_t(new_item));
    std::replace(party.storage.begin(), party.storage.end(), std::uint8_t(old_item), std::uint8_t(new_item));
    for (int slot = 0; slot < party_slots; ++slot) for (int where = 0; where < equipment_slots; ++where) {
        if (at(slot).equipment[where] != old_item) continue;
        discard_equipped(slot, equipment_slot(item(old_item)));
        if (new_item) equip_new(slot, new_item);
    }
}

// ---------------------------------------------------------------- using things

namespace {
constexpr std::uint8_t boost_items[] = {0x5D, 0x5E, 0x5F, 0x60, 0x61, 0x62};   // in the order of the boost bits
}

std::uint8_t boost_from(int number) {
    for (int i = 0; i < 6; ++i) if (boost_items[i] == number) return std::uint8_t(1 << i);
    return 0;
}

bool PartyRules::usable(const ItemInfo& info) {
    return info.effect == ItemEffect::special && ((info.amount & 0xFF) >= 2 && (info.amount & 0xFF) != 0xFE);
}

void PartyRules::heal(int slot, std::uint16_t amount) {
    auto& m = at(slot);
    m.hp = std::uint16_t(std::min<unsigned>(m.hp + amount, m.stats.max_hp));
}

void PartyRules::heal_fully() { for (auto& m : party.members) if (m.active()) m.hp = m.stats.max_hp; }

void PartyRules::heal_everyone(std::uint16_t amount) {
    for (int slot = 0; slot < party_slots; ++slot) if (at(slot).active()) heal(slot, amount);
}

void PartyRules::hurt_everyone(std::uint16_t amount) {
    for (auto& m : party.members) if (m.active()) m.hp = m.hp > amount ? std::uint16_t(m.hp - amount) : 1;
}

std::uint8_t PartyRules::raise(int slot, std::uint8_t which) {
    auto& s = at(slot).stats;
    switch (which) {
    case boost::intelligence: s.intelligence += 50; return 50;
    case boost::attack: s.attack += 50; return 50;
    case boost::defense: s.defense += 200; return 200;
    case boost::max_hp: s.max_hp += 100; return 100;
    case boost::agility: s.agility += 50; return 50;
    case boost::action_points: s.action_points += 5; return 5;
    }
    return 0;
}

void PartyRules::apply_boosts(int slot) {
    for (int bit = 0; bit < 6; ++bit) if (at(slot).boosts >> bit & 1) raise(slot, std::uint8_t(1 << bit));
}

// ---------------------------------------------------------------- enemies arriving

EnemyRecord tuned(EnemyRecord e, const EnemyTuning& tuning) {
    e.hp = std::max<std::uint16_t>(percent_of(e.hp, tuning.hp_percent), e.hp ? 1 : 0);
    e.attack = percent_of(e.attack, tuning.attack_percent);
    e.defense = percent_of(e.defense, tuning.defense_percent);
    return e;
}

void add_reward(Rewards& total, const EnemyRecord& enemy) {
    total.exp = std::uint16_t(std::min(total.exp + enemy.exp, 0xFFFF));
    total.gold = std::uint16_t(std::min(total.gold + enemy.gold, 0xFFFF));
}

int enemies_in_ambush(int party_members, Random& random, const EnemyTuning& tuning) {
    constexpr std::uint8_t spread[] = {0, 2, 4, 8, 8, 8};
    const int count = random.below(spread[party_members]) + 1;
    return std::min({count, 8, int(tuning.most_enemies)});
}

Offset spot_for_enemy(const Battlefield& field, int slot, Random& random) {
    for (;;) {
        const int x = random.below(19), y = random.below(8);
        const Box spot{x, y, 2, 2};
        const bool taken = std::any_of(field.combatants.begin(), field.combatants.begin() + slot,
            [&](const auto& c) { return c.present() && overlaps(spot, box_of(c)); });
        if (!taken) return {x, y};
    }
}

} // namespace ed
