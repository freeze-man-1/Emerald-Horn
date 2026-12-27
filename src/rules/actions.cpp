// Attacks, magic, techniques and items.
#include "dragon.hpp"
#include "engine.hpp"
#include "mod_hooks.hpp"
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace ed {
namespace {

constexpr ActionInfo actions[action_count] = {
    {0,0x00,0}, {1,0x00,0}, {7,0x2F,50}, {12,0x2F,120}, {20,0x30,65535}, {5,0x00,100}, {10,0x00,120}, {8,0x00,350},          // 00
    {20,0x00,300}, {16,0x00,2000}, {8,0x3C,0}, {20,0x3D,0}, {4,0x3E,0}, {25,0x3F,0}, {6,0x40,0}, {30,0x41,0},                // 08
    {8,0x35,0}, {20,0x55,0}, {0,0x31,0}, {20,0x33,0}, {10,0x34,0}, {8,0x45,0}, {18,0x48,0}, {0,0x00,0},                      // 10
    {0,0x00,0}, {0,0x00,0}, {0,0x00,0}, {0,0x00,0}, {0,0x00,0}, {0,0x00,0}, {0,0x00,0}, {6,0x10,0},                          // 18
    {3,0x11,0}, {4,0x12,0}, {5,0x13,0}, {5,0x4A,25}, {7,0x4D,50}, {10,0x4B,100}, {10,0x59,25}, {20,0x4E,40},                 // 20
    {0,0x36,0}, {0,0x4F,0}, {0,0x50,0}, {10,0x4C,120}, {10,0x57,0}, {0,0x46,0}, {8,0x51,0}, {0,0x52,0},                      // 28
    {0,0x56,0}, {8,0x53,0}, {0,0x00,0}, {0,0x00,0}, {0,0x54,0}, {0,0x38,0}, {0,0x00,0}, {0,0x39,0}, {20,0x00,200},           // 30
};

void add_capped(std::uint16_t& stat, unsigned amount) {
    stat = static_cast<std::uint16_t>(std::min(stat + amount, 0xFFFFu));
}

// Projectiles and beams, as the numbers the animation code uses.
constexpr int shot_wide_beam = 0xFB, shot_widening_beam = 0xFC, shot_beam = 0xFD, shot_fast = 0xFE, shot_plain = 0xFF;

} // namespace

const ActionInfo& action_info(int action) { return actions[action]; }

std::vector<int> orders_for(const Combatant& c) {
    std::vector<int> all;
    const auto add = [&](int action) { if (std::find(all.begin(), all.end(), action) == all.end()) all.push_back(action); };
    if (c.weapon_range > 1 || std::find(c.actions.begin(), c.actions.end(), 1) != c.actions.end()) add(1);
    for (const int action : c.actions) if (action >= 2 && action < 0x17) add(action);
    if (c.type == tamrin && c.actions[0] != 1 && std::none_of(all.begin(), all.end(), [](int a) { return a >= 2 && a < 5; })) add(4);
    return all;
}
Aim aim_of(int action) {
    switch (action) {
    case 0x01: case 0x05: case 0x07: case 0x12: return Aim::enemy;
    case 0x02: case 0x03: case 0x04: case 0x0A: case 0x0C: case 0x0E: case 0x10: return Aim::member;
    default: return Aim::nobody;
    }
}

// ---------------------------------------------------------------- helpers

void BattleEngine::name_it() {
    if (s.item_uses) cue(Cue::name_item, s.item, s.item_user);
    else cue(Cue::name_action, s.action, s.actor);
}

void BattleEngine::cast_on_everyone() {
    cue(Cue::actor_glows);
    cue(Cue::name_action, s.action, s.actor);
    cue(Cue::finish_effects);
}

// An item costs no action points.
bool BattleEngine::finish_action() {
    if (!s.item_uses) { const int cost = s.action_cost; s.action_cost = 0; spend(cost); }
    s.item_uses = 0;
    return true;
}

// One try at random. Fails on an empty slot or someone who can't be targeted.
std::optional<int> BattleEngine::random_party_member() {
    if (s.ordered && s.ordered_target < party_slots) return at(s.ordered_target).standing() ? std::optional<int>(s.ordered_target) : std::nullopt;
    const int who = s.random.below(party_slots);
    if (!at(who).present() || at(who).has(status::defeated | status::invisible)) return std::nullopt;
    return who;
}

std::optional<int> BattleEngine::random_enemy() {
    const int who = party_slots + s.random.byte() % 8;
    const auto& c = at(who);
    if (!c.present() || c.type == ignored_enemy_type || c.has(status::defeated | status::invisible)) return std::nullopt;
    return who;
}

std::optional<int> BattleEngine::pick_enemy_for_spell() {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const int victim = me().victim;
        if (victim >= party_slots && victim < combatant_count) {
            const auto& c = at(victim);
            if (c.present() && c.type != ignored_enemy_type && !c.has(status::defeated | status::invisible)) return victim;
        } else if (const auto who = random_enemy()) return who;
    }
    return std::nullopt;
}

// The first member at a quarter of their HP or less, else a half, else three quarters.
std::optional<int> BattleEngine::neediest_member() {
    if (s.ordered && s.ordered_target < party_slots) return at(s.ordered_target).standing() ? std::optional<int>(s.ordered_target) : std::nullopt;
    const auto first_below = [&](auto limit) -> std::optional<int> {
        for (int who = 0; who < party_slots; ++who)
            if (at(who).standing() && at(who).hp <= limit(who)) return who;
        return std::nullopt;
    };
    if (const auto who = first_below([&](int i) { return hp_part(i, 2); })) return who;
    if (const auto who = first_below([&](int i) { return hp_part(i, 1); })) return who;
    return first_below([&](int i) { return at(i).max_hp - hp_part(i, 2); });
}

void BattleEngine::heal_target() {
    auto& c = target();
    const unsigned hp = c.hp + s.amount;
    c.hp = hp >= c.max_hp ? c.max_hp : std::uint16_t(hp);
}

// ---------------------------------------------------------------- damage

void BattleEngine::resolve_attack(bool apply_damage) {
    if (s.action_message) message_on_target(s.action_message);
    const Attacker attacker{me().attack, me().agility, is_party(s.actor)};
    const Defender defender{target().defense, target().agility};
    if (!attack_hits(attacker, defender, s.random, tuning.battle)) {
        me().marks |= marks::missed;
        message(0x67, s.actor);
        sound(0x13);
        cue(Cue::wait_for_reader);
        return;
    }
    const auto hit = physical_hit(attacker, defender, s.critical_charge, s.random, tuning.battle);
    s.amount = std::uint16_t(mod_hooks::damage(s.actor, s.target, hit.damage, false));
    s.critical = hit.critical;
    cue(Cue::show_number, s.amount);
    message_on_target(hit.critical ? 0x17 : 0x16);
    sound((is_party(s.target) ? 0x0E : 0x11) + hit.critical);
    if (apply_damage) finish_damage();
}

// Magic does exactly its listed damage: no variance, criticals or defense.
void BattleEngine::magic_damage() {
    if (!s.item_uses && !magic_check()) return;
    const auto listed = s.amount;
    const auto percent = is_party(s.target) ? tuning.actions.enemy_magic_damage_percent : tuning.actions.party_magic_damage_percent;
    s.amount = std::uint16_t(std::min<std::uint64_t>(std::uint64_t(listed) * percent / 100, 0xFFFF));
    s.amount = std::uint16_t(mod_hooks::damage(s.actor, s.target, s.amount, true));
    cue(Cue::show_number, s.amount);
    message_on_target(0x16);
    finish_damage();
    s.amount = listed;
}

void BattleEngine::finish_damage() {
    target().hp = subtract_hp(target().hp, s.amount);
    refresh_panel(s.target);
    flash(reaction::hurt);
    cue(Cue::wait_for_reader);
    cue(Cue::finish_effects);
    if (target().hp == 0 && !auto_revive()) defeat_target();
}

// One item $63 in anybody's bag saves a party member, even in an enemy's bag.
bool BattleEngine::auto_revive() {
    if (!is_party(s.target)) return false;
    for (int who = 0; who < combatant_count; ++who) {
        if (!at(who).present()) continue;
        auto& bag = at(who).bag;
        const auto slot = std::find(bag.begin(), bag.end(), 0x63);
        if (slot == bag.end()) continue;
        std::copy(slot + 1, bag.end(), slot);
        bag.back() = 0;
        target().hp = target().max_hp;
        target().initiative = 0;
        refresh_panel(s.target);
        // The original leaves the item flag set, so the next spell or action
        // this turn is treated like an item: it can't miss and costs nothing.
        ++s.item_uses;
        const auto action = std::exchange(s.action, 2);
        cue(Cue::target_glows, s.action, s.target);
        message_on_target(0x66);
        cue(Cue::wait_for_reader);
        cue(Cue::finish_effects);
        s.action = action;
        return true;
    }
    return false;
}

void BattleEngine::defeat_target() {
    target().status = status::defeated;
    refresh_panel(s.target);
    flash(reaction::falls);
    message_on_target(is_party(s.target) && s.target != 0 ? 0x19 : 0x18);
    cue(Cue::finish_effects);
    remove_target();
}

void BattleEngine::remove_target() {
    cue(Cue::remove, 0, s.target);
    const auto result = battle_outcome(s.field);
    if (result != Outcome::fighting) { s.outcome = result; s.points = 0; }
}

// ---------------------------------------------------------------- beams

// A beam starts at the caster and slides to the far edge, two pixels at a time,
// marking everyone it passes over. The party fires up, enemies down.
void BattleEngine::mark_beam_path() {
    for (auto& c : s.field.combatants) c.marks &= ~marks::touched_by_beam;
    const auto caster = box_of(me());
    const int width = s.action == 0x38 || s.action == shot_wide_beam ? 4 : 2, height = s.action == shot_widening_beam ? 1 : 2;
    const auto centre = [](int start, int size, int beam) { return start + ((size - beam) >> 1); };
    const int column = centre(caster.x, caster.width, width), start = centre(caster.y, caster.height, height);
    const int end = is_party(s.actor) ? 0 : field_height - 1;
    // Fired from the far edge itself, the original divides by a distance of zero:
    // the beam flies 64 cells backwards instead, drifting left in fits.
    // Everything is done in single bytes, so wide boxes wrap around too.
    const auto meets = [](int a, int a_size, int b, int b_size) {
        const int gap = std::uint8_t(a - b);
        return gap < 128 ? gap < b_size : gap + a_size > 256;
    };
    const bool backwards = start == end && !(tuning.actions.fix_bow_beam && s.action == shot_widening_beam);
    const int direction = end < start ? -1 : 1, moves = backwards ? 256 : std::abs(end - start) * 4;
    int drift = 0;
    std::int8_t pull = 0, sway = 0;
    for (int move = 0; move < moves; ++move) {
        if (backwards && move) {
            --pull;
            sway = std::int8_t(sway + pull);
            if (sway >= 0) drift -= 2;
        }
        Box beam{(column * 8 + drift) >> 3, (start * 8 + direction * 2 * move) >> 3, width, height};
        if (s.action == shot_widening_beam) {
            // Meant to widen as it flies, but the original looks up the wrong
            // number: it stays 2 cells wide while the second sprite is a party
            // member, and covers whole rows if that sprite is an enemy.
            beam.width = tuning.actions.fix_bow_beam ? 2 + 2 * std::min(move / 4, 10) : std::uint8_t(2 + 2 * (s.second_sprite - 0x0E));
            beam.x = std::int8_t(beam.x - beam.width / 2);
        } else if (beam.y < 0) { beam.height += beam.y; beam.y = 0; }
        // Drifting right off the left edge wraps the width around to a full row.
        if (beam.x < 0) { beam.width = std::uint8_t(beam.width + beam.x); beam.x = 0; }
        for (auto& c : s.field.combatants)
            if (c.standing() && meets(beam.x, beam.width, c.x, c.width) && meets(beam.y, beam.height, c.y, c.height)) c.marks |= marks::touched_by_beam;
    }
}

bool BattleEngine::beam(bool enemy) {
    for (int pulse = 0; pulse < 8; ++pulse) {
        cue(Cue::projectile, s.action, s.target);
        sound(enemy ? 0x20 : 0x18);
        cue(Cue::wait, 7);
    }
    mark_beam_path();
    if (!enemy) cue(Cue::name_action, s.action, s.actor);
    cue(Cue::finish_effects);
    const auto strike = [&] { if (target().marks & marks::touched_by_beam) magic_damage(); };
    if (enemy) each_member(strike); else each_enemy(strike);
    return finish_action();
}

// ---------------------------------------------------------------- attacks

bool BattleEngine::attack_target() {
    s.action_message = me().weapon ? 0x47 : 0x11;
    message(0x0F, s.actor);
    resolve_attack();
    return true;
}

// How computer-controlled party members attack.
bool BattleEngine::party_attack() {
    if (!s.ordered && me().hp <= hp_part(s.actor, 2) && s.random.byte() >= 0x60) return false;
    const auto found = look_around(s.actor, s.actor_range, Look::opponents_of_party);
    if (!found.yes) return false;
    s.target = std::uint8_t(found.who);
    if (!spend(me().attack_cost)) return false;

    const int weapon = me().weapon;
    if (weapon == 0x24 && s.piercing_beam) {
        s.action = shot_widening_beam;
        cue(Cue::projectile, s.action, s.target);
        mark_beam_path();
        message(0x0F, s.actor);
        message_on_target(0x15);
        cue(Cue::finish_effects);
        each_enemy([&] { if (target().marks & marks::touched_by_beam) { s.action_message = 0; resolve_attack(); } });
        return true;
    }
    if (weapon != 0x24 && s.actor_range < 10) return attack_target();
    s.action_message = weapon == 0x24 ? 0x15 : 0x14;
    s.action = std::uint8_t(weapon == 0x24 ? shot_beam : weapon == 0x1C ? shot_fast : shot_plain);
    sound(0x15);
    cue(Cue::projectile, s.action, s.target);
    message(0x0F, s.actor);
    message_on_target(s.action_message);
    cue(Cue::finish_effects);
    s.action_message = 0;
    resolve_attack();
    return true;
}

bool BattleEngine::enemy_attack() {
    if ((me().habits & habit::first_closes_in) && s.random.byte() < 0x40) return false;
    const auto found = look_around(s.actor, me().habits & habit::keeps_distance ? 3 : 1, Look::party);
    if (!found.yes) return false;
    s.target = std::uint8_t(found.who);
    const int cost = s.action_cost;
    s.action_cost = 0;
    if (!spend(cost)) return false;
    message(0x0F, s.actor);
    if (me().habits & habit::hit_and_run) {
        if (s.random.byte() < 0x5C) { resolve_attack(); return true; }
        me().marks |= marks::back_off;
    }
    if (me().type >= 0x5B && look_around(s.actor, 1, Look::party).yes) area_attack();
    else resolve_attack();
    return true;
}

// Strikes everyone next to a large enemy and knocks them back a cell.
void BattleEngine::area_attack() {
    const auto victim = me().victim;
    for (int who = 0; who < party_slots; ++who) {
        if (!at(who).present() || at(who).has(status::defeated | status::invisible)) { me().marks &= ~marks::missed; continue; }
        me().victim = std::uint8_t(who);
        const auto found = look_around(s.actor, 1, Look::party);
        if (found.yes) {
            s.target = std::uint8_t(found.who);
            // Which side of the attacker the target's centre is on.
            const auto side = [](int centre, int start, int size) { return centre < start ? 0 : centre < start + size ? 1 : 2; };
            const int column = side(target().x + target().width / 2, me().x, me().width);
            const int row = side(target().y + target().height / 2, me().y, me().height);
            constexpr Direction away[3][3] = {{Direction::up_left, Direction::up, Direction::up_right},
                {Direction::left, Direction::right, Direction::right}, {Direction::down_left, Direction::down, Direction::down_right}};
            const auto direction = away[row][column];
            resolve_attack(false);
            if (!(me().marks & marks::missed)) {
                target().hp = subtract_hp(target().hp, s.amount);
                refresh_panel(s.target);
                if (try_step(s.field, s.target, direction).kind == StepResult::clear) {
                    cue(Cue::flash, reaction::knocked_back | static_cast<int>(direction) << 4, s.target);
                    target().x = std::uint8_t(target().x + offsets[static_cast<int>(direction)].x);
                    target().y = std::uint8_t(target().y + offsets[static_cast<int>(direction)].y);
                } else flash(reaction::hurt);
                cue(Cue::wait_for_reader);
                cue(Cue::finish_effects);
                if (target().hp == 0 && !auto_revive()) defeat_target();
            }
        }
        me().marks &= ~marks::missed;
    }
    me().victim = victim;
}

// ---------------------------------------------------------------- actions

bool BattleEngine::try_random_action() {
    const int action = me().actions[s.random.byte() % 4];
    s.action = std::uint8_t(action);
    const bool physical = action < 2 || (action >= 0x1F && action < 0x23);
    if (!physical && me().has(status::sealed)) { spend(1); return false; }
    return run_action(action);
}

bool BattleEngine::run_action(int action) {
    auto info = actions[action];
    for (const auto& c : tuning.data) if (c.kind == DataChange::action && c.number == action) {
        if (c.field == DataChange::cost) info.cost = std::uint8_t(c.value);
        if (c.field == DataChange::amount) info.amount = std::uint16_t(c.value);
    }
    s.action = std::uint8_t(action);
    s.action_message = info.message;
    s.amount = info.amount;
    const int cost = info.cost ? info.cost : s.points;
    if (cost > s.points) { spend(1); return false; }
    s.action_cost = std::uint8_t(cost);
    return perform(action);
}

bool BattleEngine::perform(int action) {
    const auto on_party_member = [&](auto effect) {          // a blessing for one random member
        const auto who = random_party_member();
        if (!who || !effect.allowed(*who)) return false;
        s.target = std::uint8_t(*who);
        flash(reaction::helped);
        sound(0x1A);
        cue(Cue::name_action, s.action, s.actor);
        effect.apply(target());
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    };
    const auto on_whole_party = [&](auto apply) {
        cast_on_everyone();
        sound(0x1A);
        each_member([&] { apply(target()); flash(reaction::helped); });
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    };
    struct Always { static bool allowed(int) { return true; } };
    const auto more_points = [](Combatant& c, int amount) {
        const int points = (c.action_points + amount) & 0xFF;
        c.action_points = std::uint8_t(points & 0x80 ? 0x80 : points);
    };
    const auto afflict = [&](std::uint8_t what, int turns) {
        target().status |= what;
        if (turns) target().status_turns = std::uint8_t(turns);
    };
    const auto resisted = [&] { message_on_target(0x49); };
    const auto wear_off = [&] { target().status &= ~status::curable; target().status_turns = 0; };

    switch (action) {
    case 0x01: return party_attack();

    case 0x02: case 0x03: case 0x04: return heal_member();

    case 0x05: case 0x07: {                                  // lightning on one enemy
        const auto who = pick_enemy_for_spell();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        sound(0x19);
        cue(Cue::projectile, s.action, s.target);
        cue(Cue::name_action, s.action, s.actor);
        cue(Cue::finish_effects);
        magic_damage();
        return finish_action();
    }
    case 0x06:                                               // damage to every enemy
        cast_on_everyone();
        sound(0x1B);
        each_enemy([&] { magic_damage(); });
        return finish_action();

    case 0x08: {                                             // earthquake
        sound(0x1C);
        each_enemy([&] { if (!target().has(status::invisible)) cue(Cue::shake, 0x33, s.target); });
        name_it();
        cue(Cue::finish_effects);
        each_enemy([&] { if (!target().has(status::invisible)) magic_damage(); });
        return finish_action();
    }
    case 0x09: {                                             // a beam straight up the field
        // Looks for an enemy at least three rows ahead, checking further to the
        // sides each time. The first width is whatever the last search left over.
        Box aim{me().x, me().y, aim_width_, 0};
        for (int tries = 0; tries < 16; ++tries) {
            for (int who = party_slots; who < combatant_count; ++who) {
                const auto& c = at(who);
                const int gap = aim.x - c.x;
                const bool in_column = gap >= 0 ? gap < c.width : gap + aim.width > 0;
                if (!c.standing() || !in_column || aim.y - c.y < 3) continue;
                s.target = std::uint8_t(who);
                if (tries == 0) {
                    if (s.random.byte() >= 0x80) { s.action = shot_wide_beam; s.amount = 2500; }
                    return beam(false);
                }
                me().victim = s.target;                      // not lined up: move below it instead
                s.action_cost = 255;
                if (const auto path = path_below_target(s.field, s.actor, s.target, s.random, s.best_cell)) walk(*path);
                return true;
            }
            if (aim.x > 0) { --aim.x; aim.width += 2; } else aim.width += 1;
        }
        return false;
    }
    case 0x0A: {
        struct E : Always { decltype(more_points) f; void apply(Combatant& c) { f(c, 4); } };
        return on_party_member(E{{}, more_points});
    }
    case 0x0B: return on_whole_party([&](Combatant& c) { more_points(c, 5); });
    case 0x0C: {                                             // never the second member
        struct E { static bool allowed(int who) { return who != 1; }
                   static void apply(Combatant& c) { add_capped(c.attack, c.base_attack / 4); } };
        return on_party_member(E{});
    }
    case 0x0D: return on_whole_party([](Combatant& c) { add_capped(c.attack, c.base_attack / 4); });
    case 0x0E: {
        struct E : Always { static void apply(Combatant& c) { add_capped(c.defense, c.base_defense / 2); } };
        return on_party_member(E{});
    }
    case 0x0F: return on_whole_party([](Combatant& c) { add_capped(c.defense, c.base_defense); });

    case 0x10: {                                             // invisibility for a member
        const auto who = random_party_member();              // never one already invisible
        if (!who) return false;
        s.target = std::uint8_t(*who);
        afflict(status::invisible, 0);
        refresh_panel(s.target);
        flash(reaction::helped);
        sound(0x17);
        cue(Cue::name_action, s.action, s.actor);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x11: {                                             // summon a creature to fight for the party
        const auto slot = free_enemy_slot();
        const bool special_fight = std::any_of(s.field.combatants.begin() + party_slots, s.field.combatants.end(),
            [](const auto& c) { return !c.has(status::defeated) && c.type == ignored_enemy_type; });
        if (!slot || special_fight) return false;
        const auto summoner = box_of(me()); const Box place{summoner.x, summoner.y - 2, 2, 2};
        // Off the top edge the original skips the check for free space.
        for (const auto& c : s.field.combatants) if (place.y >= 0 && c.present() && overlaps(place, box_of(c))) return false;
        cue(Cue::create, s.action, *slot);
        arrival_ = true;
        s.target = std::uint8_t(*slot);
        return finish_action();
    }
    case 0x12: {                                             // confuse one enemy
        const auto who = pick_enemy_for_spell();
        if (!who || at(*who).has(status::confused)) return false;
        s.target = std::uint8_t(*who);
        cue(Cue::name_action, s.action, s.actor);
        // The original has this test backwards: it works when the check fails.
        if (magic_check() != (tuning.actions.fix_confuse_spell != 0)) { resisted(); return finish_action(); }
        afflict(status::confused, 0);
        sound(0x17);
        flash(reaction::hindered);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x13:                                               // put every enemy to sleep
        cast_on_everyone();
        sound(0x17);
        each_enemy([&] {
            if (!magic_check() || target().has(status::invisible)) { resisted(); return; }
            afflict(status::asleep, 2);
            flash(reaction::hindered);
            message_on_target(s.action_message);
        });
        cue(Cue::finish_effects);
        return finish_action();

    case 0x14:                                               // slow every enemy
        cast_on_everyone();
        sound(0x1A);
        each_enemy([&] {
            if (!magic_check()) { resisted(); return; }
            target().agility = std::uint16_t(std::max(0, target().agility - 5));
            target().slowed |= 4;
            flash(reaction::hindered);
            message_on_target(s.action_message);
        });
        cue(Cue::finish_effects);
        return finish_action();

    case 0x15: {                                             // cure one member; also an item
        for (int who = 0; who < party_slots; ++who) {
            if (!at(who).standing() || !at(who).has(status::curable)) continue;
            s.target = std::uint8_t(who);
            wear_off();
            refresh_panel(s.target);
            sound(8);
            cue(Cue::target_glows, s.action, s.target);
            name_it();
            message_on_target(s.action_message);
            cue(Cue::finish_effects);
            return finish_action();
        }
        if (s.item_uses) { message(0x5B, 0); s.item_uses = 0; }
        return false;
    }
    case 0x16:                                               // cure everyone
        cast_on_everyone();
        sound(8);
        each_member([&] { wear_off(); refresh_panel(s.target); cue(Cue::target_glows, s.action, s.target); });
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();

    case 0x1F: case 0x20: case 0x21: case 0x22: return enemy_attack();

    case 0x23: case 0x25: case 0x2B: {                       // breath on one member
        const auto who = random_party_member();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        sound(0x20);
        cue(Cue::projectile, s.action, s.target);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        magic_damage();
        return finish_action();
    }
    case 0x24: {                                             // eight bolts on one member
        const auto who = random_party_member();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        message_on_target(s.action_message);
        for (int bolt = 0; bolt < 8; ++bolt) {
            sound(0x21);
            cue(Cue::projectile, s.action, s.target);
            cue(Cue::wait, 2);
        }
        cue(Cue::wait_for_reader);
        cue(Cue::finish_effects);
        magic_damage();
        return finish_action();
    }
    case 0x26:                                               // earthquake under the party
        sound(0x1C);
        each_member([&] { if (!target().has(status::invisible)) cue(Cue::shake, 0x24, s.target); });
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        each_member([&] { if (!target().has(status::invisible)) magic_damage(); });
        return finish_action();

    case 0x27:                                               // storm
        sound(0x20);
        cue(Cue::actor_glows);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        each_member([&] { magic_damage(); });
        return finish_action();

    case 0x28: {                                             // freeze one member
        const auto who = random_party_member();
        if (!who || at(*who).has(status::frozen)) return false;
        s.target = std::uint8_t(*who);
        if (magic_check()) {
            afflict(status::frozen, 3);
            refresh_panel(s.target);
            sound(0x16);
            message_on_target(s.action_message);
        }
        return finish_action();
    }
    case 0x29: case 0x2A: {                                  // put to sleep or confuse the party
        const bool sleep = action == 0x29;
        sound(0x16);
        cue(Cue::actor_glows);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        each_member([&] {
            if (!magic_check()) return;
            afflict(sleep ? status::asleep : status::confused, sleep ? 2 : 3);
            refresh_panel(s.target);
            if (!sleep) flash(reaction::hindered);
            message_on_target(sleep ? 0x3B : 0x3A);
        });
        if (!sleep) cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x2C: case 0x30: {                                  // copy itself, or revive a fallen enemy
        const auto slot = free_enemy_slot();
        if (!slot) return false;
        auto& newcomer = at(*slot);
        if (action == 0x2C) { newcomer.width = me().width; newcomer.height = me().height; newcomer.type = 0; }
        else if (!newcomer.present()) return false;
        s.target = std::uint8_t(*slot);
        const auto self = box_of(me()); const Box place{self.x + ((self.width - newcomer.width) >> 1), self.y + self.height, newcomer.width, newcomer.height};
        if (place.x >= 0) {                                  // past the left edge the original checks nothing
            if (place.x + place.width >= field_width || place.y + place.height >= field_height) return false;
            for (const auto& c : s.field.combatants) if (c.present() && overlaps(place, box_of(c))) return false;
        }
        cue(Cue::create, s.action, *slot);
        arrival_ = true;
        s.target = std::uint8_t(*slot);
        return finish_action();
    }
    case 0x2D: {                                             // double an ally's defense, for good
        const auto who = random_enemy();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        target().defense = std::uint16_t(target().defense * 2);
        flash(reaction::helped);
        sound(0x16);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x2E: case 0x2F: {                                  // heal the enemies
        int who = party_slots;
        while (who < combatant_count && !(at(who).standing() && at(who).hp <= hp_part(who, 1))) ++who;
        if (who == combatant_count) return false;
        if (action == 0x2E) {
            s.target = std::uint8_t(who);
            s.amount = std::uint16_t(hp_part(who, 1));
            heal_target();
            sound(8);
            cue(Cue::target_glows, s.action, s.target);
        } else {
            sound(8);
            each_enemy([&] { s.amount = target().max_hp; heal_target(); cue(Cue::target_glows, s.action, s.target); });
        }
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x31: {                                             // needles: a physical hit from any distance
        const auto who = random_party_member();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        sound(0x15);
        cue(Cue::projectile, s.action, s.target);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        s.action_message = 0;
        resolve_attack();
        return finish_action();
    }
    case 0x33:                                               // guard until the next turn
        if (me().has(status::guarding)) return false;
        me().defense = std::uint16_t(me().defense * 2);
        me().status |= status::guarding;
        message(0x37, s.actor);
        return finish_action();

    case 0x34: return self_destruct();

    case 0x35: {                                             // seal a member's magic
        const auto who = random_party_member();
        if (!who || at(*who).has(status::sealed) || at(*who).actions[0] < 2) return false;
        s.target = std::uint8_t(*who);
        if (!magic_check()) return false;
        afflict(status::sealed, 4);
        refresh_panel(s.target);
        sound(0x16);
        flash(reaction::hindered);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x37: {                                             // hide an ally
        const auto who = random_enemy();
        if (!who) return false;
        s.target = std::uint8_t(*who);
        afflict(status::invisible, 3);
        flash(reaction::helped);
        sound(0x16);
        message_on_target(s.action_message);
        cue(Cue::finish_effects);
        return finish_action();
    }
    case 0x38: return me().y % 2 ? beam(true) : false;       // a beam straight down, from odd rows only

    default: spend(1); return true;                          // unused numbers just pass time
    }
}

std::optional<int> BattleEngine::free_enemy_slot() {
    for (int who = party_slots; who < combatant_count; ++who) if (!at(who).standing()) return who;
    return std::nullopt;
}

bool BattleEngine::heal_member() {
    cue(Cue::show_number, s.amount);
    const auto who = neediest_member();
    if (!who) return false;
    s.target = std::uint8_t(*who);
    heal_target();
    name_it();
    message_on_target(s.action_message);
    sound(8);
    refresh_panel(s.target);
    cue(Cue::target_glows, s.action, s.target);
    cue(Cue::wait_for_reader);
    cue(Cue::finish_effects);
    return finish_action();
}

// Needs two members within two cells. Hits everyone in reach with doubled attack.
bool BattleEngine::self_destruct() {
    const auto in_blast = [&](int who) {
        const auto& c = at(who);
        const std::uint8_t unseen = me().type & 0x80 ? status::defeated : status::defeated | status::invisible;
        return c.present() && !c.has(unseen) && overlaps(reach(me(), 2), box_of(c));
    };
    int close = 0;
    for (int who = 0; who < party_slots; ++who) close += in_blast(who);
    if (close < 2) return false;

    s.target = s.actor;
    flash(reaction::falls);
    sound(0x1F);
    for (int i = 0; i < 10; ++i) {
        cue(Cue::target_glows, s.action, s.target);
        cue(Cue::tremble, 0, s.target);
        s.random.below(3);                                   // the shaking uses two rolls
        s.random.below(3);
        cue(Cue::wait, 6);
    }
    message_on_target(s.action_message);
    cue(Cue::finish_effects);
    me().status = status::defeated;
    me().attack = std::uint16_t(me().attack * 2);
    remove_target();
    for (int who = 0; who < party_slots; ++who) {
        if (!in_blast(who)) continue;
        s.target = std::uint8_t(who);
        s.action_message = 0;
        resolve_attack();
    }
    return finish_action();
}

// ---------------------------------------------------------------- items

bool BattleEngine::use_healing_item() {
    cue(Cue::show_number, s.amount);
    auto who = neediest_member();
    for (int member = 0; !who && member < party_slots; ++member)     // items also help above three quarters
        if (at(member).standing() && at(member).hp <= at(member).max_hp - hp_part(member, 3)) who = member;
    if (!who) { message(0x5A, 0); s.item_uses = 0; return false; }
    ++s.item_uses;
    s.action = 2;
    s.target = std::uint8_t(*who);
    heal_target();
    name_it();
    message_on_target(s.action_message);
    sound(8);
    refresh_panel(s.target);
    cue(Cue::target_glows, s.action, s.target);
    cue(Cue::wait_for_reader);
    cue(Cue::finish_effects);
    return finish_action();
}

// Lasts until the end of the battle.
bool BattleEngine::stat_item(std::uint16_t Combatant::* stat, bool also_hp) {
    s.target = s.item_user;
    auto& user = at(s.item_user);
    if (stat) add_capped(user.*stat, s.amount);
    else user.action_points = std::uint8_t(user.action_points + s.amount);
    if (also_hp) add_capped(user.hp, s.amount);
    ++s.item_uses;
    s.action = 2;
    cue(Cue::show_number, s.amount);
    name_it();
    message_on_target(s.action_message);
    sound(8);
    refresh_panel(s.target);
    cue(Cue::target_glows, s.action, s.target);
    cue(Cue::wait_for_reader);
    cue(Cue::finish_effects);
    return finish_action();
}

// Puts an enemy next to a member to sleep and sends it away. Not for big ones.
bool BattleEngine::sleep_item() {
    const auto enemy_beside = [&](int member) -> std::optional<int> {
        const auto victim = std::exchange(at(member).victim, nobody);
        const auto found = look_around(member, 1, Look::opponents_of_party);
        at(member).victim = victim;
        if (found.yes && at(found.who).type < 0x5A) return found.who;
        return std::nullopt;
    };
    auto enemy = enemy_beside(s.item_user);
    s.target = s.item_user;
    for (int who = 0; !enemy && who < party_slots; ++who)
        if (at(who).standing()) { enemy = enemy_beside(who); s.target = std::uint8_t(who); }
    if (enemy) {
        s.target = std::uint8_t(*enemy);
        s.action_cost = 8;
        if (const auto path = path_away_from_opponents(s.field, s.target, 8, s.best_cell)) {
            flash(reaction::hindered);
            cue(Cue::name_item, s.item, s.item_user);
            cue(Cue::finish_effects);
            walk_free(s.target, *path);
            target().status |= status::asleep;
            target().status_turns = 2;
            message_on_target(s.action_message);
            return true;
        }
    }
    message(0x5E, 0);
    return false;
}

// Atrushan's dragon. Everything is known before it is shown, so the cues come in one piece.
bool BattleEngine::dragon_attack(int which) {
    if (which < 0 || which >= dragon::kinds || me().slowed & dragon::used || !dragon::healthy(me())) return false;
    std::vector<int> enemies; each_enemy([&] { enemies.push_back(s.target); });
    if (enemies.empty()) return false;
    for (std::size_t i = enemies.size(); i > 1; --i) std::swap(enemies[i - 1], enemies[s.random.below(std::uint8_t(i))]);       // in no order
    const auto part = [](int amount, unsigned percent) { return int(std::min<std::uint64_t>(std::uint64_t(amount) * percent / 100, 0xFFFF)); };
    const auto hit = [&](Cue c, int who, int amount) { cue(c, amount, who); at(who).hp = subtract_hp(at(who).hp, std::uint16_t(amount)); };
    me().slowed |= dragon::used;
    cue(Cue::dragon_comes, which, s.actor);
    for (const int who : enemies) hit(Cue::dragon_strikes, who, part(95 + s.random.below(11), tuning.battle.party_damage_percent));
    // The silver one's fire goes round him; only who is near is burned, and all alike.
    const auto apart = [](int a, int wide, int b, int broad) { return std::max({b - (a + wide), a - (b + broad), 0}); };
    const Box mine = box_of(me()); const int blast = which == dragon::silver ? 95 + s.random.below(11) : dragon::keepsakes[which].damage;
    for (const int who : enemies) {
        if (which == dragon::black) { hit(Cue::dragon_breathes, who, dragon::resists(at(who).type) ? 0 : at(who).hp); continue; }      // 0 = resists
        const Box theirs = box_of(at(who)); const int x = apart(mine.x, mine.width, theirs.x, theirs.width), y = apart(mine.y, mine.height, theirs.y, theirs.height);
        if (which != dragon::silver || x * x + y * y <= dragon::silver_reach * dragon::silver_reach) hit(Cue::dragon_breathes, who, part(blast, tuning.actions.party_magic_damage_percent));
    }
    cue(Cue::dragon_rests, which, s.actor);
    cue(Cue::finish_effects);
    me().hp = dragon::hp_afterwards(me(), which);
    spend(std::max(action_points_for(s.field, s.actor, tuning.turns) * dragon::keepsakes[which].points / 256, 1));
    refresh_panel(s.actor);
    for (const int who : enemies) {
        s.target = std::uint8_t(who); const bool stays = which == dragon::black && dragon::resists(target().type);
        if (stays && target().hp) message_on_target(0x49);
        else if (which == dragon::black && !stays) { target().status = status::defeated; message_on_target(0x18); cue(Cue::finish_effects); remove_target(); }      // it is gone already
        else if (!target().hp) defeat_target();
    }
    cue(Cue::dragon_goes, which, s.actor);
    return true;
}

bool BattleEngine::use_item() {
    const auto prepare = [&](int message, int amount) {
        s.action_message = std::uint8_t(message);
        s.amount = std::uint16_t(amount);
    };
    switch (s.item) {
    case 0x43: prepare(0x2F, 50); return use_healing_item();
    case 0x44: prepare(0x2F, 120); return use_healing_item();
    case 0x46: case 0x4F: prepare(0x30, 6500); return use_healing_item();
    case 0x47: prepare(0, 500); ++s.item_uses; return perform(0x08);
    case 0x4B: prepare(0x45, 0); ++s.item_uses; s.action = 0x15; return perform(0x15);
    case 0x4E: prepare(0x33, 0); return sleep_item();
    case 0x57: prepare(0x5F, 80); return stat_item(&Combatant::intelligence);
    case 0x58: prepare(0x60, 100); return stat_item(&Combatant::attack);
    case 0x59: prepare(0x61, 500); return stat_item(&Combatant::defense);
    case 0x5A: prepare(0x62, 200); return stat_item(&Combatant::max_hp, true);
    case 0x5B: prepare(0x63, 80); return stat_item(&Combatant::agility);
    case 0x5C: prepare(0x64, 15); return stat_item(nullptr);
    case 0x64: {                                             // everyone back to full
        prepare(0x65, 0);
        ++s.item_uses;
        name_it();
        sound(8);
        for (int who = 0; who < party_slots; ++who) if (at(who).standing()) at(who).hp = at(who).max_hp;
        message_on_target(s.action_message);
        s.action = 2;
        each_member([&] { cue(Cue::target_glows, s.action, s.target); refresh_panel(s.target); });
        cue(Cue::wait_for_reader);
        each_member([&] { cue(Cue::finish_effects); });
        return finish_action();
    }
    default: message(0x5C, 0); return false;                 // nothing happens
    }
}

} // namespace ed
