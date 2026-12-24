// How a fight begins and ends: the flashing screen, the field, who stands where,
// the turns, and then the victory text, levels, or the way back to the map.
//
// It is one long task of the original's, cut at the places where it waits or
// where a routine that isn't ours (or a script) has to run first. Each function
// is one stretch; read them in order. `original` names a place where the game's
// own instructions make such a call and come back to our next stretch.
// The turns themselves are in turn_player.hpp, the figures in fight_routines.hpp.
#pragma once
#include "fight_routines.hpp"
#include "save_list.hpp"

namespace ed::fight_flow {
using namespace menu;

enum FlowMemory { flashes = 0x6000, tiles_before = 0x6001, result = 0x35B6, screen_off = 0x20F3, colours_new = 0x221F, attacker = 0x20AE, slot = 0x3225, enemies = 0x35AA,
    exp_won = 0x35E0, gold_won = 0x35DE, wanted_type = 0x322F, wanted_x = 0x3231, wanted_y = 0x3233, types_kept = 0xEB57, left_to_spawn = 0x62F5,
    hp = 0xE87F, status_now = 0xE95C, level = 0xE99D, step_of_curtain = 0x69D4, window_is_open = 0x6B73 };
enum Result { goes_on = 0, won = 1, lost = 2, escaped = 3 };
enum Line { came_to = 0x42, victory = 0x68, exp_to_go_1 = 0x69, exp_to_go_2 = 0x6A, earned = 1, defeat = 0, next_level = 8 };      // messages of the fights
enum Sound { fight_begins = 0x0D, level_up = 0x0C };

inline bool original(Screen& s, int call_site) { return s.go(call_site); }
inline bool task_ends(Screen& s) { return s.go(0x54E1); }
inline void show_screen(Screen& s, bool on) { s.set(screen_off, on ? s.look(screen_off) | 0xC0 : s.look(screen_off) & 0x3F); }
inline bool say(Screen& s, int line, int who, int then) { return s.call(0x6CD7, line, 0, who, then); }
// One of the party's rules, with the player's settings.
inline int apply(Screen& s, saves::Rule rule, Registers in = {}) { return saves::apply(s, rule, in); }

// ---------------------------------------------------------------- into the fight

inline void turn_colours(Screen& s) {                                // to their opposites and back
    s.set(0x20AD, s.look(0x20AD) ^ 0x80); for (int i = 0; i < 0x400; ++i) s.set(0x3600 + i, s.look(0x3600 + i) ^ (i & 1 ? 1 : 0xFF));
    s.set(colours_new, 2);
}
inline bool begin(Screen& s) { return s.wait(0x6021, 8); }
inline bool call_to_arms(Screen& s) {
    if (s.bit(0x2081, 0) || s.bit(0x2082, 4) || s.bit(0x2080, 4)) { s.bit(0x2083, 0, false); return task_ends(s); }      // a scene, a change of area or the menu was quicker
    return s.call(0x4ACD, fight_begins, 0, 0, 0x602F);
}
inline bool flash(Screen& s) { turn_colours(s); return s.wait(0x6042); }
inline bool first_flash(Screen& s) { s.set(flashes, 2); return flash(s); }
inline bool flash_back(Screen& s) { turn_colours(s); return s.wait(0x6052, 4); }
inline bool next_flash(Screen& s) { s.set(flashes, s.look(flashes) - 1); return s.look(flashes) ? flash(s) : s.wait(0x605C, 10); }

// The screen fills up from its edges, by a task of its own.
inline bool curtain(Screen& s) { s.start_task(s.look(0x266C + s.me()), 0x69, 0x69E0); return s.wait(0x6065); }
inline bool draw_curtain(Screen& s, int step) {
    const auto blank = std::uint16_t(s.look16(0x311F));
    for (int x = 0; x < 32; ++x) { s.set_place(x, step, blank); s.set_place(x, 29 - step, blank); }
    for (int y = 0; y < 30; ++y) { s.set_place(step, y, blank); s.set_place(31 - step, y, blank); }
    s.background_changed = true; s.set(step_of_curtain, step);
    return step & 1 ? s.wait(0x69F3, 1) : s.wait(0x69F3);
}
inline bool curtain_starts(Screen& s) { return draw_curtain(s, 0); }
inline bool curtain_goes_on(Screen& s) { const int step = s.look(step_of_curtain) + 1; return step < 16 ? draw_curtain(s, step) : s.answers(1); }

inline bool curtain_closed(Screen& s) { if (!s.answer()) return s.wait(); show_screen(s, false); return original(s, 0x606E); }      // scripts tidy up the map
inline bool field_empty(Screen& s) {
    for (int i = 0; i < 2; ++i) { s.set(tiles_before + i, s.look(0x30B5 + i)); s.set(tiles_before + 2 + i, s.look(0x30D7 + i)); }
    s.bit(0x2082, 6, true); return original(s, 0x60A3);              // rolls how many enemies; a script loads them
}
inline bool enemies_loaded(Screen& s) { return s.answer() ? original(s, 0x60BF) : s.wait(); }

// The party takes its places from the formation, eleven rows down. A script makes each figure.
inline bool place_party(Screen& s, int who) {
    for (; who < party_slots; ++who) {
        const int type = s.look(member_type + who); s.set(slot, who); s.set(types_kept + who, type);
        if (!type) continue;
        if (type & 0x80) { s.set(member_type + who, 0); continue; }  // sits this one out
        s.set(wanted_type, type); s.set(wanted_x, s.look(0xE8F4 + who)); s.set(wanted_y, s.look(0xE901 + who) + 11);
        return original(s, 0x62B2);
    }
    return s.fine();
}
inline bool party_enters(Screen& s) { return place_party(s, 0); }
inline bool next_member_enters(Screen& s) { return place_party(s, s.look(slot) + 1); }
inline void types_back(Screen& s) { for (int i = 0; i < party_slots; ++i) s.set(member_type + i, s.look(types_kept + i)); }

inline bool spawn(Screen& s, int who) {
    for (; who < combatant_count; ++who) {
        s.set(slot, who); s.set(member_type + who, 0);
        if (!s.look(left_to_spawn)) continue;
        s.set(left_to_spawn, s.look(left_to_spawn) - 1); apply(s, routines::enemy_position);
        return original(s, 0x62FE);                                  // a script picks one of the area's enemies
    }
    return s.fine();
}
inline bool enemies_enter(Screen& s) { s.set16(exp_won, 0); s.set16(gold_won, 0); s.set(left_to_spawn, s.look(enemies)); return spawn(s, party_slots); }
inline bool next_enemy_enters(Screen& s) { return spawn(s, s.look(slot) + 1); }

inline bool frame_the_field(Screen& s) {
    in_menu_bank(s, [&] { show_panels(s); });
    s.window_at(10, 1, 22, 20); if (!letters::frame_around(s)) return s.give_up();
    return original(s, 0x60F3);                                      // the field's tiles
}
inline bool open_message_window(Screen& s) { s.open_window(10, 21, 22, 7); s.start_task(0x71, 0x70, 0x7E7A, false); return s.wait(0x6115); }
inline bool curtain_up(Screen& s) { show_screen(s, true); s.set(result, goes_on); return original(s, 0x612A); }                      // who begins, and the first turn
inline bool turn_over(Screen& s) {
    if (!s.answer()) return s.wait();
    if (s.look(result) == goes_on) return original(s, 0x6130);
    s.bit(0x2082, 6, false); s.set(attacker, 0xFF); s.with.a = s.look(result); return original(s, 0x6148);                           // everybody leaves the field
}

// ---------------------------------------------------------------- and out of it

inline bool leave_fight(Screen& s, int area_change) { s.set(0x263D, area_change); return original(s, 0x61A6); }
inline bool over(Screen& s) {
    switch (s.called.a) {
    case won: return original(s, 0x61E1);                            // gold and EXP
    case escaped: apply(s, routines::restore_stats); types_back(s); return leave_fight(s, 2);
    default: return original(s, 0x615F);                             // sad music, "defeated", then `all_lost`
    }
}
// Back to the state before the fight. Options and the clock stay.
inline bool all_lost(Screen& s) {
    const int kept = s.look(options), clock = s.look16(0x2635);
    saves::back_to_before(s); s.set16(0x2635, clock); s.set(options, kept);
    in_menu_bank(s, [&] { system_menu::use_options(s); }); return leave_fight(s, s.look(0x322C));
}

inline std::uint32_t big(const Screen& s, int at) { return std::uint32_t(s.look16(at) | s.look(at + 2) << 16); }
inline bool say_victory(Screen& s) { s.number(0, big(s, gold), 7); return say(s, victory, s.called.y, 0x61F8); }
inline bool say_exp(Screen& s, int who, int line, int then) {
    if (!s.look(member_type + who)) return s.go(then);
    apply(s, routines::exp_to_go, {0, std::uint8_t(who), 0}); return say(s, line, who, then);
}
inline bool first_hero(Screen& s) { return say_exp(s, 0, exp_to_go_1, 0x6202); }
inline bool second_hero(Screen& s) { return say_exp(s, 1, exp_to_go_2, 0x620D); }
inline bool say_earned(Screen& s) { s.number(0, std::uint32_t(s.look16(exp_won)), 0); s.number(1, std::uint32_t(s.look16(gold_won)), 0); return original(s, 0x6213); }     // fanfare and text
inline bool levels(Screen& s) {
    s.close_window(); apply(s, routines::restore_stats); types_back(s);
    s.set(0x70, window_is_open, 0); s.start_task(s.look(0x266C + s.me()), 0x70, 0x6A09); return s.wait(0x6235);
}
inline bool levels_done(Screen& s) { return s.answer() ? leave_fight(s, 2) : s.wait(); }

// Everybody recovers from what the fight did; the defeated get up with 1 HP.
inline bool recover(Screen& s, int who) {
    for (; who < party_slots; ++who) {
        s.set(slot, who); if (!s.look(member_type + who)) continue;
        const int was = s.look(status_now + who); s.set(status_now + who, 0);
        if (!s.look(hp + who) && !s.look(hp + 13 + who)) s.set(hp + who, 1);
        in_menu_bank(s, [&] { show_panel_of(s, who); });
        if (was & ed::status::defeated) return original(s, 0x69E3);      // "came to"
    }
    return s.fine();
}
inline bool recover_all(Screen& s) { return recover(s, 0); }
inline bool next_recovers(Screen& s) { return recover(s, s.look(slot) + 1); }

inline bool back_to_the_map(Screen& s) {
    if (!s.answer()) return s.wait();
    for (int i = 0; i < 2; ++i) if (s.look(tiles_before + i) != s.look(0x30B5 + i) || s.look(tiles_before + 2 + i) != s.look(0x30D7 + i)) return s.give_up();      // tiles were lost: the original tells its developers
    show_screen(s, false); s.close_window(); in_menu_bank(s, [&] { hide_panels(s); });
    s.set(0x3252, 2); s.bit(0x2082, 4, true); s.start_task(0x20, 0x69, 0x668D, false);        // draws the map again
    s.bit(0x2083, 0, false); return task_ends(s);
}

// ---------------------------------------------------------------- a new level

// What it brings is in ../rules/party.cpp. Every line is told after its value has grown.
inline bool who_grows(Screen& s, int who) {
    for (; who < 2; ++who) {
        s.set(slot, who); const int type = s.look(member_type + who); if (!type || type & 0x80) continue;
        if (apply(s, routines::level_from_exp) == s.look(level + who)) continue;
        s.bit(0x2082, 6, true); s.set(level + who, s.look(level + who) + 1);
        if (!who && saves::tuning && saves::tuning->party.allies_grow) apply(s, routines::allies_follow, {std::uint8_t(s.look(level) - 1), 0, 0});
        if (!s.look(window_is_open)) { s.set(window_is_open, 1); s.open_window(11, 5, 20, 16); }
        return s.call(0x6B97, next_level, 0, who, 0x6A44);
    }
    if (s.look(window_is_open)) s.close_window();
    return s.answers(1);
}
inline bool first_grows(Screen& s) { return who_grows(s, 0); }
inline bool more_levels(Screen& s) { return who_grows(s, s.look(slot)); }
inline bool level_sound(Screen& s) { return s.call(0x4ACD, level_up, 0, 0, 0x6A49); }
inline bool action_point(Screen& s) { return original(s, s.look(level + s.look(slot)) & 3 ? 0x6B50 : 0x6B3F); }      // every fourth level

inline constexpr LiveRoutine live_table[] = {
    {"fight begins",         0x6F, 0x601C, {0xA9,0x08,0x20,0xBF,0x54,0x8F,0x81,0xF3}, on_screen<begin>},
    {"fight: to arms",       0x6F, 0x6021, {0x8F,0x81,0xF3,0xCF,0x82,0xF0,0xCF,0x80}, on_screen<call_to_arms>},
    {"fight: first flash",   0x6F, 0x602F, {0xA9,0x02,0x8D,0x00,0x60,0x20,0x57,0x48}, on_screen<first_flash>},
    {"fight: flash back",    0x6F, 0x6042, {0x20,0x57,0x48,0x2C,0x2D,0x6E,0xA9,0x02}, on_screen<flash_back>},
    {"fight: next flash",    0x6F, 0x6052, {0xCE,0x00,0x60,0xD0,0xDD,0xA9,0x0A,0x20}, on_screen<next_flash>},
    {"fight: curtain",       0x6F, 0x605C, {0x20,0x57,0x48,0x2C,0xD7,0x69,0x20,0xC4}, on_screen<curtain>},
    {"curtain starts",       0x69, 0x69E0, {0x62,0x8D,0xD4,0x69,0x44,0x18,0x20,0x64}, on_screen<curtain_starts>},
    {"curtain goes on",      0x69, 0x69F3, {0xAD,0xD4,0x69,0x1A,0xC9,0x10,0x90,0xE6}, on_screen<curtain_goes_on>},
    {"fight: curtain closed",0x6F, 0x6065, {0xBD,0x24,0x2A,0xF0,0xF8,0x77,0xF3,0x67}, on_screen<curtain_closed>},
    {"fight: field empty",   0x6F, 0x6089, {0xAD,0xB5,0x30,0x8D,0x01,0x60,0xAD,0xB6}, on_screen<field_empty>},
    {"fight: enemies loaded",0x6F, 0x60BA, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x8D,0x62}, on_screen<enemies_loaded>},
    {"party enters",         0x6F, 0x628D, {0x82,0x8E,0x25,0x32,0xBD,0x0A,0xE8,0x9D}, on_screen<party_enters>},
    {"next member enters",   0x6F, 0x62BC, {0xAE,0x25,0x32,0xE8,0xE0,0x05,0x90,0xCA}, on_screen<next_member_enters>},
    {"enemies enter",        0x6F, 0x62D2, {0xA9,0x00,0x8D,0xE0,0x35,0xA9,0x00,0x8D}, on_screen<enemies_enter>},
    {"next enemy enters",    0x6F, 0x6306, {0xAE,0x25,0x32,0xBD,0x0A,0xE8,0xF0,0x00}, on_screen<next_enemy_enters>},
    {"fight: field framed",  0x6F, 0x60D7, {0x20,0x5D,0x48,0x2C,0xFB,0x70,0xA9,0x0A}, on_screen<frame_the_field>},
    {"fight: window",        0x6F, 0x60F9, {0xA9,0x0A,0x85,0x77,0xA9,0x15,0x85,0x78}, on_screen<open_message_window>},
    {"fight: curtain up",    0x6F, 0x6123, {0xF7,0xF3,0xE7,0xF3,0x9C,0xB6,0x35,0x20}, on_screen<curtain_up>},
    {"fight: turn over",     0x6F, 0x613C, {0xBD,0x24,0x2A,0xF0,0xF8,0xAD,0xB6,0x35}, on_screen<turn_over>},
    {"fight over",           0x6F, 0x6154, {0xC9,0x01,0xD0,0x03,0x4C,0xE1,0x61,0xC9}, on_screen<over>},
    {"fight lost",           0x6F, 0x6173, {0xA5,0x88,0x48,0xAD,0x36,0x26,0x48,0xAD}, on_screen<all_lost>},
    {"victory",              0x6F, 0x61ED, {0x20,0x81,0x48,0x2C,0x7F,0x67,0xA9,0x68}, on_screen<say_victory>},
    {"victory: first hero",  0x6F, 0x61F8, {0xAD,0x0A,0xE8,0xF0,0x05,0x82,0xA9,0x69}, on_screen<first_hero>},
    {"victory: second hero", 0x6F, 0x6202, {0xAD,0x0B,0xE8,0xF0,0x06,0xA2,0x01,0xA9}, on_screen<second_hero>},
    {"victory: earned",      0x6F, 0x620D, {0x20,0x81,0x48,0x2C,0x97,0x67,0xA9,0xA3}, on_screen<say_earned>},
    {"victory: levels",      0x6F, 0x6220, {0x20,0x90,0x49,0x20,0x81,0x48,0x2C,0xAC}, on_screen<levels>},
    {"victory: levels done", 0x6F, 0x6235, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0xA1,0x61}, on_screen<levels_done>},
    {"party recovers",       0x70, 0x69BB, {0x82,0x8E,0x25,0x32,0xBD,0x0A,0xE8,0xF0}, on_screen<recover_all>},
    {"next one recovers",    0x70, 0x69EE, {0xAE,0x25,0x32,0xE8,0xE0,0x05,0x90,0xC6}, on_screen<next_recovers>},
    {"back to the map",      0x6F, 0x61BC, {0xBD,0x24,0x2A,0xF0,0xF8,0x77,0xF3,0x67}, on_screen<back_to_the_map>},
    {"who grows",            0x70, 0x6A09, {0xC2,0x8C,0x25,0x32,0xB9,0x0A,0xE8,0xF0}, on_screen<first_grows>},
    {"more levels",          0x70, 0x6A14, {0x20,0x81,0x48,0x2C,0x30,0x60,0xAC,0x25}, on_screen<more_levels>},
    {"level up: sound",      0x70, 0x6A44, {0xA9,0x0C,0x20,0xCD,0x4A,0x20,0x06,0x50}, on_screen<level_sound>},
    {"level up: every fourth",0x70, 0x6B35, {0xAE,0x25,0x32,0xBD,0x9D,0xE9,0x29,0x03}, on_screen<action_point>},
};

} // namespace ed::fight_flow
