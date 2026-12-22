#include "turns.hpp"
#include <algorithm>

namespace ed {
std::uint8_t initiative_for(std::uint16_t agility) {
    if (agility > 255) return 255;
    return static_cast<std::uint8_t>(std::min(255, agility + 25 * agility / 256 + 1));
}

void start_round(Battlefield& field, const TurnTuning& tuning) {
    for (int who = 0; who < combatant_count; ++who) {
        auto& c = field.combatants[who];
        const unsigned bonus = who < party_slots ? tuning.party_initiative_bonus : 0;
        c.initiative = c.standing() ? std::uint8_t(std::min(255u, initiative_for(c.agility) + bonus)) : 0;
    }
    field.party_turn = 0;
}

std::optional<int> next_actor(Battlefield& field, const TurnTuning& tuning) {
    auto& all = field.combatants;
    if (std::none_of(all.begin(), all.end(), [](const auto& c) { return c.standing(); })) return std::nullopt;

    for (;;) {
        int actor = -1, fastest = 0;

        // The next party member in marching order who hasn't acted.
        for (;;) {
            const int who = field.marching_order[field.party_turn];
            if (!all[who].standing()) all[who].initiative = 0;
            if (all[who].initiative) { actor = who; fastest = all[who].initiative; break; }
            if (field.party_turn + 1 >= party_slots) break;
            ++field.party_turn;
        }
        // Any enemy who is faster than that; ties go to the lower slot.
        for (int who = party_slots; who < combatant_count; ++who) {
            if (!all[who].standing()) all[who].initiative = 0;
            if (all[who].initiative > fastest) { actor = who; fastest = all[who].initiative; }
        }
        if (actor >= 0) { all[actor].initiative = 0; return actor; }
        start_round(field, tuning);
    }
}

std::uint8_t action_points_for(const Battlefield& field, int who, const TurnTuning& tuning) {
    const unsigned percent = who < party_slots ? tuning.party_action_points_percent
                                               : tuning.enemy_action_points_percent;
    return static_cast<std::uint8_t>(std::min(255u, field.combatants[who].action_points * percent / 100));
}

bool spend_action_points(std::uint8_t& points, std::uint8_t cost) {
    if (cost == 0 || cost > points) { points = 0; return false; }
    points -= cost;
    return true;
}

StepResult try_step(const Battlefield& field, int who, Direction direction) {
    const auto& mover = field.combatants[who];
    const auto offset = offsets[static_cast<int>(direction)];
    const int x = std::uint8_t(mover.x + offset.x), y = std::uint8_t(mover.y + offset.y);
    if (x < 0 || y < 0 || x + mover.width > field_width || y + mover.height > field_height ||
        x >= field_width || y >= field_height)
        return {StepResult::edge, -1};
    for (int other = 0; other < combatant_count; ++other)
        if (other != who && field.combatants[other].standing() &&
            overlaps({x, y, mover.width, mover.height}, box_of(field.combatants[other])))
            return {StepResult::occupied, other};
    return {StepResult::clear, -1};
}

Outcome battle_outcome(const Battlefield& field) {
    const auto& all = field.combatants;
    const auto& leader = all[0].present() ? all[0] : all[1];
    if (leader.hp == 0) return Outcome::lost;
    const bool enemies_left = std::any_of(all.begin() + party_slots, all.end(), [](const auto& c) {
        return c.standing() && c.type != ignored_enemy_type; });
    return enemies_left ? Outcome::fighting : Outcome::won;
}

void apply_changes(GameTables& tables, const std::vector<DataChange>& changes) {
    for (const auto& c : changes) {
        if (c.kind != DataChange::item || c.number < 0 || c.number >= item_count) continue;
        auto& i = tables.items[c.number];
        switch (c.field) {
        case DataChange::price: i.price = std::uint16_t(c.value); break;
        case DataChange::attack: i.effect = ItemEffect::attack; i.amount = std::int16_t(c.value); break;
        case DataChange::defense: i.effect = ItemEffect::defense; i.amount = std::int16_t(c.value); break;
        case DataChange::intelligence: i.intelligence = std::int8_t(c.value); break;
        case DataChange::agility: i.agility = std::int8_t(c.value); break;
        case DataChange::action_points: i.action_points = std::int8_t(c.value); break;
        case DataChange::attack_cost: i.attack_cost = std::uint8_t(c.value); break;
        case DataChange::range: i.range = std::uint8_t(c.value); break;
        default: break;
        }
    }
}

void apply_changes(EnemyRecord& e, const std::vector<DataChange>& changes) {
    for (const auto& c : changes) {
        if (c.kind != DataChange::enemy || c.number != e.type) continue;
        switch (c.field) {
        case DataChange::hp: e.hp = std::uint16_t(c.value); break;
        case DataChange::attack: e.attack = std::uint16_t(c.value); break;
        case DataChange::defense: e.defense = std::uint16_t(c.value); break;
        case DataChange::exp: e.exp = std::uint16_t(c.value); break;
        case DataChange::gold: e.gold = std::uint16_t(c.value); break;
        case DataChange::intelligence: e.intelligence = std::uint8_t(c.value); break;
        case DataChange::agility: e.agility = std::uint8_t(c.value); break;
        case DataChange::action_points: e.action_points = std::uint8_t(c.value); break;
        case DataChange::habits: e.habits = std::uint8_t(c.value); break;
        default: break;
        }
    }
}

} // namespace ed
