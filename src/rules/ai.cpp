// How everyone who isn't under the player's control decides what to do.
#include "dragon.hpp"
#include "engine.hpp"
#include <algorithm>
#include <cstdlib>

namespace ed {

// ---------------------------------------------------------------- senses

// The area within `range` cells of someone. It doesn't extend past the top or left edge.
Box BattleEngine::reach(const Combatant& c, int range) {
    Box box = box_of(c);
    for (int i = 0; i < range; ++i) {
        if (box.x > 0) { --box.x; box.width += 2; } else { box.x = 0; box.width += 1; }
        if (box.y > 0) { --box.y; box.height += 2; } else { box.y = 0; box.height += 1; }
    }
    return box;
}

// The nearest opponent within range. Someone with a chosen victim sees only them.
BattleEngine::Found BattleEngine::look_around(int from, int range, Look look) {
    const auto& self = at(from);
    const bool party = look == Look::party;
    const int first = party ? 0 : party_slots, last = party ? party_slots : combatant_count;
    // Some enemies see the invisible. The party does too, but not from afar.
    const bool sees_all = party ? (self.type & 0x80) != 0 : range < 10;
    const std::uint8_t unseen = sees_all ? status::defeated : status::defeated | status::invisible;
    const int victim = self.victim;
    const bool fixed = victim >= first && victim < last;

    if (!party) aim_width_ = from;
    for (int distance = 1; distance <= range; ++distance) {
        const Box area = reach(self, distance);
        for (int who = fixed ? victim : first; who < (fixed ? victim + 1 : last); ++who) {
            const auto& c = at(who);
            if ((!fixed && who == from) || !c.present() || (!party && c.type == ignored_enemy_type)) continue;
            if (!party) aim_width_ = range;
            if (!c.has(unseen) && overlaps(area, box_of(c))) return {true, who};
        }
    }
    return {false, 0};
}

int BattleEngine::distance_to(int who) {
    return std::max(std::abs(me().x - at(who).x), std::abs(me().y - at(who).y));
}

void BattleEngine::validate_victim() {
    const int victim = me().victim;
    if (victim & 0x80) return;
    if (!at(victim).present() || at(victim).has(status::defeated | status::invisible)) me().victim = nobody;
}

// ---------------------------------------------------------------- walking

// Each step costs a point.
void BattleEngine::walk(const Path& path, int stop_short) {
    for (int i = 0; i < int(path.size()) - stop_short && s.points; ++i) {
        const auto way = offsets[static_cast<int>(path[i])];
        cue(Cue::step, static_cast<int>(path[i]), s.actor);
        --s.points;
        me().x = std::uint8_t(me().x + way.x);
        me().y = std::uint8_t(me().y + way.y);
    }
}

void BattleEngine::walk_free(int who, const Path& path) {
    for (const auto direction : path) {
        const auto way = offsets[static_cast<int>(direction)];
        cue(Cue::step, static_cast<int>(direction), who);
        at(who).x = std::uint8_t(at(who).x + way.x);
        at(who).y = std::uint8_t(at(who).y + way.y);
    }
}

Next BattleEngine::pass() { spend(1); return Next::again; }

Next BattleEngine::walk_or_pass(const std::optional<Path>& path) {
    if (!path) return pass();
    walk(*path);
    return Next::again;
}

// Enemies that keep their distance stop two cells short.
Next BattleEngine::approach(const std::optional<Path>& path) {
    if (path) walk(*path, (me().habits & habit::keeps_distance) && path->size() > 3 ? 2 : 0);
    return Next::again;
}

// ---------------------------------------------------------------- start of a turn

void BattleEngine::end_statuses() {
    if (is_party(s.actor)) {
        me().status &= ~status::curable;
        refresh_panel(s.actor);
        message(0x44, s.actor);
    } else {
        // Enemies only recover from sleep and invisibility: confusion lasts.
        const bool was_asleep = me().has(status::asleep);
        me().status &= ~(status::asleep | status::invisible);
        if (was_asleep) message(0x44, s.actor);
    }
}

Next BattleEngine::begin_turn() {
    if (is_party(s.actor)) {
        if (me().has(status::invisible) && s.random.byte() >= 0x20) {
            me().status &= ~status::invisible;
            refresh_panel(s.actor);
        }
    } else if (me().has(status::guarding)) {
        me().status &= ~status::guarding;
        me().defense /= 2;
    }
    if (me().status_turns && --me().status_turns == 0) end_statuses();

    if (me().has(status::asleep)) { message(0x32, s.actor); return Next::turn_over; }
    if (me().has(status::frozen)) { message(0x43, s.actor); return Next::turn_over; }
    if (!is_party(s.actor)) { s.points_last_pass = s.points; s.idle_passes = 0; }
    return Next::again;
}

// ---------------------------------------------------------------- party members

// Some members have something to say when they do nothing.
void BattleEngine::idle_line() {
    s.points = 0;
    int first = 0, count = 0;
    switch (s.actor_type) {
    case 2: first = 26; count = 8; break;
    case 4: first = 34; count = 8; break;
    case 6: first = 42; count = 4; break;
    default: return;
    }
    const int line = first + s.random.below(std::uint8_t(count));
    cue(Cue::speech);
    message(line, s.actor);
}

// An extra: the player moves this ally and has told them what to do. If it can't
// be done nothing is spent, and they wait for something else.
Next BattleEngine::follow_order() {
    const int action = s.ordered; aim_width_ = s.actor;
    const bool done = run_action(action);
    s.ordered = 0; s.ordered_target = 0xFF;
    if (!done) message(action == 1 ? 0x5E : action == 0x15 ? 0x5B : 0x5C, 0);        // nobody near, nobody unwell, can't be used
    return Next::again;
}

Next BattleEngine::party_pass() {
    if (s.points == 0) return Next::turn_over;
    validate_victim();
    if (me().has(status::confused)) {
        s.action_cost = 5;
        return walk_or_pass(path_wandering(s.field, s.actor, 5, true, s.random, s.best_cell));
    }
    if (s.actor_type == atrushan && s.ordered >= dragon::first_order) {
        const int which = s.ordered - dragon::first_order; s.ordered = 0;
        if (!dragon_attack(which)) message(0x5C, 0);
        return Next::again;
    }
    if (s.actor_type == atrushan ? !s.auto_battle : s.you_decide) return s.ordered ? follow_order() : Next::manual;

    // Healing comes first. Tamrin can always heal fully unless she is a fighter.
    int heals[4], heal_count = 0;
    for (const auto action : me().actions) if (action >= 2 && action < 5) heals[heal_count++] = action;
    if (!heal_count && s.actor_type == tamrin && me().actions[0] != 1) heals[heal_count++] = 4;
    if (heal_count) if (const auto who = neediest_member()) {
        s.target = std::uint8_t(*who);
        s.action = std::uint8_t(heals[s.random.below(std::uint8_t(heal_count))]);
        if (me().has(status::sealed)) spend(1);
        else if (run_action(s.action)) return Next::again;
    }

    const int quarter = hp_part(s.actor, 2);
    const auto retreat = [&](int limit) {
        s.action_cost = std::uint8_t(limit);
        return walk_or_pass(path_away_from_opponents(s.field, s.actor, limit, s.best_cell));
    };

    if (me().actions[0] >= 2) {                              // a caster
        const auto close = look_around(s.actor, 3, Look::opponents_of_party);
        if (close.yes) {
            s.target = std::uint8_t(close.who);
            const int distance = distance_to(close.who);
            aim_width_ = distance;
            // Wide enemies can be further than 5 away and still be close: the original
            // then reads past its table, which makes the caster nervous again.
            constexpr std::uint8_t nerves[] = {255, 250, 125, 63, 32, 16, 156, 177, 53, 173, 180};
            const int roll = s.random.byte();
            // The original reuses the roll as the search limit.
            if (roll < nerves[std::min(distance, 10)]) return retreat(roll);
        }
        if (s.random.byte() >= 0xFA) { idle_line(); return Next::again; }
        if (s.random.byte() < 0xC0 && try_random_action()) return Next::again;
        // Meant to flee at a quarter of their HP, but the search limit comes out
        // as 0 or so, and they usually just lose a point.
        if (me().hp <= quarter) return retreat(((quarter >> 8) - (me().hp >> 8) - ((quarter & 0xFF) < (me().hp & 0xFF))) & 0xFF);
        if (me().victim & 0x80) return retreat(1);
        // Probably meant to line up under the victim, but the original uses the
        // caster's own column, so they drift down to the bottom row.
        s.target = s.actor;
        s.action_cost = 255;
        return walk_or_pass(path_below_target(s.field, s.actor, s.target, s.random, s.best_cell));
    }

    aim_width_ = s.actor;                                    // a fighter
    if ((me().marks & marks::missed) && s.actor_range >= s.points) {
        me().marks &= ~marks::missed;
        return retreat(s.points);
    }
    if (try_random_action()) return Next::again;
    if (me().hp <= quarter) return retreat(3);
    if (look_around(s.actor, s.actor_range, Look::opponents_of_party).yes) return pass();
    const auto found = look_around(s.actor, 20, Look::opponents_of_party);
    if (!found.yes) return pass();
    s.target = std::uint8_t(found.who);
    s.action_cost = 255;
    const auto path = path_to_target(s.field, s.actor, s.target, s.random, s.best_cell);
    if (!path) return pass();
    walk(*path, s.actor_range < 2 ? 0 : std::min<int>(s.actor_range - 1, int(path->size()) - 1));
    return Next::again;
}

// ---------------------------------------------------------------- enemies

// Casters back away when someone is close and otherwise cast.
Next BattleEngine::caster_turn(std::optional<int> retreat_limit) {
    for (int attempts = 0;;) {
        if (retreat_limit) {
            s.action_cost = std::uint8_t(*retreat_limit);
            if (const auto path = path_away_from_opponents(s.field, s.actor, *retreat_limit, s.best_cell)) {
                walk(*path);
                return Next::again;
            }
        }
        if (s.random.byte() < 0x66) {
            if (try_random_action()) return Next::again;
            if (++attempts >= 8) { s.points /= 2; return Next::again; }
        }
        if (!look_around(s.actor, 6, Look::party).yes) return pass();
        retreat_limit = 3;
    }
}

Next BattleEngine::enemy_pass() {
    // Gives up after 32 passes without spending a point.
    if (s.points == s.points_last_pass) {
        if (++s.idle_passes >= 32) { s.points = 0; return Next::turn_over; }
    } else { s.idle_passes = 0; s.points_last_pass = s.points; }
    validate_victim();
    if (s.points == 0 || me().has(status::defeated)) return Next::turn_over;

    if (me().has(status::confused)) {                        // turns on its own side
        const auto beside = look_around(s.actor, 1, Look::opponents_of_party);
        if (beside.yes) {
            s.target = std::uint8_t(beside.who);
            spend(2);
            s.action_message = 0x10;
            message(0x0F, s.actor);
            resolve_attack();
            return Next::again;
        }
        std::optional<Path> path;
        const auto other = look_around(s.actor, 20, Look::opponents_of_party);
        if (other.yes) {
            s.target = std::uint8_t(other.who);
            s.action_cost = 255;
            path = path_to_target(s.field, s.actor, s.target, s.random, s.best_cell);
        }
        if (!path) {
            s.action_cost = s.points;
            path = path_wandering(s.field, s.actor, s.points, false, s.random, s.best_cell);
        }
        return path ? approach(path) : pass();
    }

    if (me().habits & habit::picks_random_target) {
        if (const auto who = random_party_member()) {
            me().victim = std::uint8_t(*who);
            if (!look_around(s.actor, 4, Look::party).yes) me().victim = nobody;
        }
    }
    if (me().habits & habit::caster)
        return caster_turn(look_around(s.actor, 3, Look::party).yes ? std::optional<int>(s.points) : std::nullopt);

    try_random_action();
    return arrival_ ? Next::arrival : finish_enemy_pass();
}

// Having acted, they may still move.
Next BattleEngine::finish_enemy_pass() {
    if (me().has(status::defeated) || s.random.byte() < 0x78) return Next::again;

    if (me().habits & habit::first_picks_victim) {
        const auto who = random_party_member();
        if (!who) return pass();
        me().victim = std::uint8_t(*who);
        me().habits &= ~habit::first_picks_victim;
        return Next::again;
    }
    if ((me().habits & habit::hit_and_run) && (me().marks & marks::back_off)) {
        me().marks &= ~marks::back_off;
        return caster_turn(s.points);
    }
    if (me().habits & habit::first_closes_in) {
        me().habits &= ~habit::first_closes_in;
        s.action_cost = s.points;
        return approach(path_toward_opponents(s.field, s.actor, s.points, s.best_cell));
    }
    const auto found = look_around(s.actor, 20, Look::party);
    if (!found.yes) return pass();
    s.target = std::uint8_t(found.who);
    s.action_cost = 255;
    return approach(path_to_target(s.field, s.actor, s.target, s.random, s.best_cell));
}

// ---------------------------------------------------------------- escaping

bool BattleEngine::try_escape() {
    s.points = 0;
    const int chance = std::max(0, at(0).level - (4 * s.area_rank + 12)) + int(tuning.actions.escape_bonus);
    const bool away = s.random.below(25) < chance;
    message(away ? 6 : 5, 0);
    if (away) s.outcome = Outcome::escaped;
    return away;
}

} // namespace ed
