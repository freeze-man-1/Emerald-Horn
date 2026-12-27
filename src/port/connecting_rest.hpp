// What was found last, by following the original's code instead of playing: the ends of
// commands that few scripts use, an item that puts enemies to sleep, and the like.
// connecting_routines.hpp explains how these work; tools/make_entries.py makes the table.
#pragma once
#include "connecting_start.hpp"
#include "battle_memory.hpp"
#include "../rules/paths.hpp"
#include <algorithm>
#include <utility>

namespace ed::links {

// ---------------------------------------------------------------- story commands (6E)

// @6e:7441 command over, everything around is drawn
// @6e:78d6 command over, item was replaced
// @6e:7924 command over, given and put on
inline bool rare_over_1(Core& m) { return next_command(m, 1); }
// @6e:6b16 command over, the song goes on
// @6e:6b22 command over, the song from before
// @6e:77ad command over, everybody is healed
// @6e:77b9 command over, everybody is hurt
// @6e:789f command over, named
inline bool rare_over_2(Core& m) { return next_command(m, 2); }
// The song that belongs here once more, after a jingle.
// @6e:6b2e the song goes on
inline bool song_goes_on(Core& m) { m.cpu.a = m.get(0x3275); m.cpu.x = m.get(0x3276); if (m.get(0x2088) & 8) std::swap(m.cpu.a, m.cpu.x); return m.jump(0x6B4C, 24); }
// @6e:6fe8 walk is over
inline bool walk_is_over(Core& m) { m.cpu.x = m.get(0x2097); m.cpu.a = m.get(0x27C4 + m.cpu.x); return m.jump(0x6467, 12); }
// @6e:743b command: draw everything around
inline bool command_around(Core& m) { return other_bank(m, 0x743B, 0x69); }
// The last result says how many points.
// @6e:7799 command: heal or hurt everybody
inline bool command_everybody(Core& m) {
    const int what = operand(m, 1); m.cpu.a = m.get(0x2099); m.cpu.y = m.get(0x209A); m.spend(20);
    return what == 0 ? other_bank(m, 0x77A7, 0x6C) : what == 1 ? other_bank(m, 0x77B3, 0x6C) : m.jump(0x77B9, 4);
}
// @6e:7897 command: name something for the next text
inline bool command_name(Core& m) { m.cpu.x = std::uint8_t(operand(m, 1)); m.cpu.a = m.get(0x2099); return call(m, 0x789C, 0x5258, 24); }
// @6e:78cc command: one item for another
inline bool command_replace(Core& m) { m.cpu.a = m.get(0x2099); m.cpu.y = m.get(0x209A); return other_bank(m, 0x78D0, 0x6B); }
// @6e:655b say and wait: unpack
inline bool say_unpacks(Core& m) { return other_bank(m, 0x655B, 0x6E); }
// @6e:6561 say and wait: show
inline bool say_shows(Core& m) { m.bits(0x2084, 8, true); return m.jump(0x5044, 11); }

// Who is meant: one of the fighters while a fight goes on.
// @6e:668a figure of somebody, or of a fighter
inline bool figure_of_anybody(Core& m) { if (m.get(0x2083) & 1) return short_call(m, 0x6693, 0x66A8); return short_call(m, 0x668D, 0x6697); }
// @6e:66a8 fighter who is meant
inline bool fighter_meant(Core& m) {
    const int who = m.cpu.a; m.cpu.x = std::uint8_t(who); m.spend(30);
    if (who == 0x88 || who == 0x89) { m.cpu.y = m.get(who == 0x88 ? 0x20AE : 0x20AF); m.cpu.nz(m.cpu.y); return m.done(10); }     // whoever's turn it is, the target
    int slot = who;                                              // $80 to $87: this very one
    if (who == 0x8A) slot = m.get(0x323B) & 3;
    else if (who < 0x80 || who > 0x8A) { if (who & 0x80) m.cpu.x = m.get(0x20A4); slot = m.get(0xED54 + m.cpu.x); }
    slot &= 0x7F; m.cpu.y = std::uint8_t(slot); return m.done(10, slot);
}
// @6e:6695 fighter's figure
inline bool fighters_figure(Core& m) { m.cpu.y = m.cpu.a; m.cpu.nz(m.cpu.a); return m.done(9); }
// @6e:6ef7 command: face, nobody there
inline bool face_nobody(Core& m) {
    const int who = operand(m, 1), task = who == 0xFF ? m.get(0xED54 + m.get(0x20A4)) : who & 0x80 ? m.get(0x2FEF) : m.get(0xED54 + who);
    if (task < at::no_task && (who != 0xFF || m.get(0x20A4) < 48)) return false;       // somebody is there: directions::face
    if (task == m.get(0x2FEF)) m.put(0x2FEB, operand(m, 2));    // nor is the leader: this is how he comes on later
    return next_command(m, 3);
}

// ---------------------------------------------------------------- menus

// The two longest texts were put elsewhere by the translation.
// @6c:655c text of what was raised
inline bool raised_text(Core& m) {
    if (m.cpu.a != 0x0D && m.cpu.a != 0x0E) return other_bank(m, 0x657A, 0x70);
    m.word(0x207C, m.cpu.a == 0x0D ? 0x6581 : 0x6594); m.cpu.a = m.get(0x322B); return m.jump(0x504D, 26);
}
// @70:6b9a text number $322b of the levels
inline bool text_of_levels(Core& m) { m.cpu.x = m.get(0x322B); return other_bank(m, 0x6B9D, 0x71); }
// @6c:6580 text of what was raised is there
inline bool raised_told(Core& m) { return m.done(7); }
// @6c:794e window drawn, figures
inline bool window_figures(Core& m) { return call(m, 0x794E, 0x4A64); }
// Nobody stands at an empty place: a sound, and once more.
// @6a:7d1a whose: this one?
inline bool whose_this(Core& m) {
    const int place = m.cpu.a; m.put(0x7D09, place); if (place & 0x80) return m.jump(0x4B6E, 9);
    m.cpu.y = std::uint8_t(place); m.cpu.x = m.get(0x3225 + place); const int who = m.get(0xE80A + m.cpu.x);
    if (!who || who & 0x80) return sound(m, 0x7D05, 6);
    return m.jump(0x4B6E, 26);
}
// @6d:7710 cursor stays
inline bool cursor_stays(Core& m) {
    const int menu = now(m); m.cpu.a = m.get(0x2003); if (!m.get(0x27C4 + menu)) return m.done(24);
    m.cpu.x = std::uint8_t(menu); m.cpu.y = m.get(0x29FE + menu); m.cpu.a |= 0x40; m.put(0x2A24 + m.cpu.y, m.cpu.a); return m.done(40);
}

// ---------------------------------------------------------------- fights

// With the makers' menu switched on the player is asked first.
// @6f:6b66 escape: ask  ~3
inline bool escape_ask(Core& m) { m.cpu.a = 1; m.cpu.y = m.get(0x6B69); return call(m, 0x6B6A, 0x4AAA); }
// @6f:6b6d escape: asked
inline bool escape_asked(Core& m) { return rest(m, 0x6B6D); }
// @6f:6b75 escape: answer
inline bool escape_answer(Core& m) {
    if (!(m.cpu.a & 0x80)) { m.put(0x35B6, m.cpu.a); return m.jump(0x6A43, 10); }
    m.put(0x20A4, 0); m.put(0x20A8, 0x30); m.cpu.a = 0x30; m.spend(20); return other_bank(m, 0x6B83, 0x6E);
}
// @6f:6b99 escape: scene is over
inline bool escape_scene_over(Core& m) { return m.jump(0x6A43, 4); }

// Choosing whom to go after: Select goes to the enemy the pointer touches, and from there to the next one.
// @70:72aa pointer: next enemy
inline bool pointer_next(Core& m) {
    auto& about = m.ram(memory::in_code(0x6F, orders::about)); const bool begins = about == orders::asks_enemy;      // an ally's spell: the pointer is on an enemy from the start
    if (!begins && !(m.get(0x222D) & 4)) return false;           // the other buttons: pointer_buttons
    const int me = now(m), slot = m.get(0x272C + me);
    if (begins) {
        about = orders::pointer_there; if (const int victim = m.get(0xE942 + slot); victim >= party_slots && victim < combatant_count && !(m.get(0xE95C + victim) & status::defeated)) m.put(0x285C + me, victim);
    }
    int enemy = m.get(0x285C + me); bool moved = false;
    m.bits(0x2CC1 + m.get(at::task_figure + me), 1, !(enemy & 0x80) && (m.get(at::frames) & 8));
    const auto middle = [&](int place, int size) { return (m.get(place + enemy) + ((m.get(size + enemy) - 2) >> 1)) & 0xFF; };
    const auto go = [&](int place, int to) { moved |= m.get(place + slot) != to; m.put(place + slot, to); };
    if (!(enemy & 0x80) && m.get(0xE80A + enemy)) { go(0xE817, middle(0xE817, 0xE983)); go(0xE824, middle(0xE824, 0xE990)); }
    if (!moved) {
        for (int i = 0; i < combatant_count; ++i) { enemy = enemy + 1 >= party_slots && enemy + 1 < combatant_count ? enemy + 1 : party_slots; if (m.get(0xE80A + enemy) && (!begins || !(m.get(0xE95C + enemy) & status::defeated))) break; }
        m.put(0x285C + me, enemy); go(0xE817, middle(0xE817, 0xE983)); go(0xE824, middle(0xE824, 0xE990));
    }
    m.cpu.x = std::uint8_t(me); m.spend(300); return call(m, 0x72FA, 0x7342);
}
// @70:72fd pointer: it is there
inline bool pointer_went(Core& m) { return sound(m, 0x72FF, 5); }
// @70:7302 pointer: next enemy, sound
inline bool pointer_goes_on(Core& m) { return rest(m, 0x72A7); }

// Where an enemy who is to fall asleep walks first: as far from everybody else as it gets.
// The steps lie in memory the last one first. Carry: there is nowhere to go.
// @70:74e4 way out for y
inline bool way_out(Core& m) {
    const int who = m.cpu.y; m.put(0x3225, who); const auto ram = directions::game(m); const auto state = memory::read(ram); auto best = state.best_cell;
    const auto path = who < combatant_count ? path_away_from_opponents(state.field, who, m.get(0x35B2), best) : std::nullopt;
    m.ram(memory::in_code(0x70, 0x740A)) = best.x; m.ram(memory::in_code(0x70, 0x740B)) = best.y;
    if (!path) return yes(m, true, 40000);
    m.put(0x3231, best.x); m.put(0x3233, best.y); m.put(0x35BD, int(path->size())); for (std::size_t i = 0; i < path->size(); ++i) m.put(0x35BE + int(i), int((*path)[path->size() - 1 - i]));
    m.flag(pce::C, false); return m.done(60000);
}

// ---------------------------------------------------------------- the makers' own menu on the map (69)

// Travel, look at the map, levels, gold, things, and what may be left out of the game: walls, fights ...
// It is opened with Run and Select if the setting "Developers' menu" is on.
namespace makers {
inline constexpr int chosen = 0x72FF, held = 0x73AF, line_heights = 0x750F, line_bits = 0x7515;
inline bool ask(Core& m) { m.cpu.a = m.get(chosen); m.cpu.y = 1; return call(m, 0x7300, 0x4AAA); }
inline bool over(Core& m) { m.cpu.a = 1; return m.jump(0x4B6C, 3); }
// Everything that opens something of its own waits like this.
inline bool wait(Core& m, int again) { return rest(m, again); }
inline bool on_or_off(Core& m, int back, int height, bool on) { m.put(0x2074, height); m.put(0x2073, 0x0F); m.come_back_to(back); m.spend(40); return text(m, on ? 0x7453 : 0x745A); }
// The lines "on" and "off" stand on, from the last one up.
inline bool line(Core& m, int number) { m.push(number); return on_or_off(m, 0x7401, m.get(line_heights + number), m.get(line_bits + number) & m.get(0x2086)); }
inline bool layers(Core& m) {
    const int letters = m.word(0x7432);                          // elsewhere in the Japanese text
    for (int i = 0; i < 3; ++i) m.put(letters + m.get(0x7440 + i), m.get(0x7443 + i) & m.get(0x2087) ? 'A' + i : '?');
    m.cpu.y = 3; m.spend(100); return text(m, 0x7439);
}
}
// @69:72e2 makers' menu
inline bool makers_menu(Core& m) { return call(m, 0x72E2, 0x4B33); }
// @69:72e9 makers' menu will answer  ~7
// @70:6a06 levels will answer
inline bool makers_will_answer(Core& m) { return m.jump(0x4B61, 4); }
// @69:72ec makers' menu: text  ~4,5
inline bool makers_text(Core& m) { return text(m, 0x72EC); }
// Where the leader is, and the camera.
// @69:72ef makers' menu: places  ~1,2
inline bool makers_places(Core& m) {
    int to = 0x3123; const auto add = [&](int from) { while (const int c = m.get(from++)) m.put(to++, c); };
    const auto number = [&](int value) { for (const int unit : {1000, 100, 10, 1}) m.put(to++, '0' + value / unit % 10); };
    add(m.word(0x7465)); number(m.word(0x2068)); add(m.word(0x7471)); number(m.word(0x206A)); add(m.word(0x747D)); number(m.word(0x2046)); add(m.word(0x7489)); number(m.word(0x2048));
    m.put(to, 0); m.word(0x207E, to); m.spend(6000); return call(m, 0x72F2, 0x5044);
}
// @69:72f5 makers' menu: lines
inline bool makers_lines(Core& m) { m.come_back_to(0x72F8); return makers::line(m, 5); }
// @69:7401 makers' menu: next line
inline bool makers_next_line(Core& m) { const int next = m.pop() - 1; return next < 0 ? m.done(12) : makers::line(m, next); }
// @69:7456 makers' menu: on
// @69:745d makers' menu: off
// @69:743c makers' menu: layers are told  ~1,2
inline bool makers_told(Core& m) { return m.done(7); }
// @69:72f8 makers' menu: layers  ~7
inline bool makers_layers(Core& m) { m.come_back_to(0x72FB); return makers::layers(m); }
// @69:72fb makers' menu: last line  ~4
inline bool makers_last_line(Core& m) { return makers::on_or_off(m, 0x72FE, 0x15, m.get(0x2088) & 1); }
// @69:72fe makers' menu: choose  ~1
// @69:73e7 makers' menu: line changed
// @69:7546 makers' menu: gold was given
inline bool makers_choose(Core& m) { return makers::ask(m); }
// @69:7303 makers' menu: cursor
inline bool makers_cursor(Core& m) { m.add(0x279E + m.cpu.x, 1); return makers::wait(m, 0x7306); }
// @69:7309 makers' menu: chosen
inline bool makers_chosen(Core& m) {
    const int answer = answer_here(m); if (!answer) return makers::wait(m, 0x7306);
    m.put(makers::chosen, answer); m.spend(40); if (answer & 0x80) return call(m, 0x7335, 0x4990);
    const auto line = [&](int bit) { m.put(0x2086, m.get(0x2086) ^ bit); m.come_back_to(0x73E7); return makers::line(m, 5); };
    const auto layer = [&](int bit) { m.put(0x2087, m.get(0x2087) ^ bit); m.come_back_to(0x73C1); return makers::layers(m); };
    switch (answer) {
    case 1: return call(m, 0x733B, 0x4990);                      // travel
    case 2: return call(m, 0x736B, 0x4990);                      // look around, and go there with the button held
    case 3: return call(m, 0x7549, 0x49A0);                      // levels
    case 4: {                                                    // an eighth of the gold on top
        const int gold = (m.get(0xE7AE) | m.get(0xE7AF) << 8 | m.get(0xE7B0) << 16) >> 3;
        for (int i = 0; i < 3; ++i) m.put(0x3471 + i, gold >> 8 * i);
        return call(m, 0x7543, 0x48EC, 90);
    }
    case 5: return call(m, 0x7588, 0x49A0);                      // things
    case 6: return line(0x01); case 7: return line(0x02); case 8: return line(0x04); case 9: return line(0x08); case 14: return line(0x20);
    case 11: return layer(8); case 12: return layer(4); case 13: return layer(2);
    case 15: m.put(0x2088, m.get(0x2088) ^ 1); return makers_last_line(m);
    default: return call(m, 0x7335, 0x4990);
    }
}
// @69:7338 makers' menu is over
// @69:7369 makers' menu is over, travelling
// @69:73ac makers' menu is over, going there  ~3
// @69:73d0 makers' menu is over, layers
inline bool makers_over(Core& m) { return makers::over(m); }

// @69:733e makers' menu: where to
inline bool makers_travel(Core& m) { m.bits(0x2084, 2, true); return other_bank(m, 0x7340, 0x69); }
// All 67 places. What the menu's own list begins with are three rooms of tests.
// @69:7910 where to: every place
inline bool every_place(Core& m) {
    int count = 0; const bool makers_too = m.get(0x2084) & 2; if (makers_too) for (const int test : {0xFD, 0xFE, 0xFF}) m.put(0xEBD4 + count++, test);
    for (int at = 0; at < (makers_too ? 0xC9 : 0x21); at += 3) m.put(0xEBD4 + count++, m.get(0x7A04 + at));
    m.put(0x7949, makers_too ? 0xC9 : 0x21); m.put(0x3250, count); m.spend(1500); return where_to_list(m);
}
// @69:7346 where to: wait
inline bool makers_travel_waits(Core& m) { return makers::wait(m, 0x7346); }
// @69:7349 where to: chosen
inline bool makers_travel_chosen(Core& m) { const int answer = answer_here(m); m.cpu.a = std::uint8_t(answer); return !answer ? makers::wait(m, 0x7346) : answer & 0x80 ? makers_text(m) : other_bank(m, 0x7350, 0x69); }
// @69:79b3 go to this place
inline bool go_to_place(Core& m) {
    const int place = m.get(0xEBD3 + m.cpu.a); int at = 0;
    if (place >= 0xFD) at = 0xC9 + 3 * (place - 0xFD); else { while (at < 0xC9 && m.get(0x7A04 + at) != place) at += 3; if (at >= 0xC9) at = 0; }
    m.put(0x79FC, m.get(0x263B)); m.put(0x263A, m.get(0x7A05 + at)); m.put(0x263C, m.get(0x7A06 + at)); m.put(0x263B, 0);
    m.cpu.a = 6; m.cpu.x = 0x39; m.spend(900); return other_bank(m, 0x79F5, 0x6E);
}
// @69:79fb go to this place: scripts of the room  ~1
inline bool go_to_place_scripts(Core& m) { m.cpu.a = m.get(0x79FC); return other_bank(m, 0x79FD, 0x6E); }
// @69:7a03 go to this place: done
inline bool go_to_place_done(Core& m) { return m.done(7); }
// @69:7356 travel: wait for the scripts
inline bool makers_leaving_waits(Core& m) { return makers::wait(m, 0x7356); }
// @69:7359 travel: leave
inline bool makers_leaving(Core& m) { if (!answer_here(m)) return makers::wait(m, 0x7356); m.put(0x3252, 0); m.cpu.a = 0xFF; return other_bank(m, 0x7363, 0x69); }
// @69:667c leave the area, to a place in it
inline bool leave_to_place(Core& m) { m.put(0x263D, 1); return m.jump(0x6683, 10); }
// @69:667f leave the area, to an entrance
inline bool leave_to_entrance(Core& m) { m.put(0x263D, 0); return m.jump(0x6683, 10); }

// @69:736e makers' menu: look around
inline bool makers_look(Core& m) { return other_bank(m, 0x736E, 0x6C); }
// @69:7374 look around: wait
inline bool makers_look_waits(Core& m) { return makers::wait(m, 0x7374); }
// @69:7377 look around: over
inline bool makers_looked(Core& m) { if (!answer_here(m)) return makers::wait(m, 0x7374); m.put(makers::held, 0x14); return makers::wait(m, 0x7381); }
// @69:7384 look around: go there?
inline bool makers_go_there(Core& m) {
    if (!(m.get(at::buttons) & 1)) return makers_text(m);
    m.add(makers::held, -1); if (!m.get(makers::held)) return makers::wait(m, 0x7381);
    for (int i = 0; i < 4; ++i) m.put(0x2068 + i, m.get(0x2F4B + i));
    return other_bank(m, 0x73A6, 0x69);
}

// @69:73c1 makers' menu: layer changed
inline bool makers_layer_changed(Core& m) { return call(m, 0x73C1, 0x4990); }
// @69:73c4 makers' menu: draw it
inline bool makers_layer_drawn(Core& m) { return other_bank(m, 0x73CA, 0x69); }
// The view of the ground's marks needs the makers' own console.
// @69:62ae everything once more
inline bool everything_once_more(Core& m) { m.put(0x6398, 0); return m.jump(0x62B1, 20); }

// Atrushan and Tamrin get what they need for the next level.
inline bool makers_next_level(Core& m, int slot) {
    for (; slot < 2; ++slot) if (m.get(0xE99D + slot) < 0x8C) { m.put(0x3225, slot); m.cpu.y = std::uint8_t(slot); m.cpu.a = m.get(0xE99D + slot); return other_bank(m, 0x756A, 0x70); }
    return other_bank(m, 0x754E, 0x70);
}
// @69:754c makers' menu: levels
inline bool makers_levels(Core& m) { return makers_next_level(m, 0); }
// @69:7570 makers' menu: so much for the next level
inline bool makers_level(Core& m) { const int slot = m.get(0x3225); for (int i = 0; i < 3; ++i) m.put(0xE9AA + 13 * i + slot, m.get(0x2004 + i)); m.spend(60); return makers_next_level(m, slot + 1); }
// @70:69fd levels: a task of their own
inline bool levels_task(Core& m) { m.put(0x6B73, 0); return call(m, 0x6A00, 0x4B16); }
// @69:7554 makers' levels: wait
inline bool makers_levels_wait(Core& m) { return makers::wait(m, 0x7554); }
// @69:7557 makers' levels: over
inline bool makers_levels_over(Core& m) { return answer_here(m) ? makers_text(m) : makers::wait(m, 0x7554); }

// @69:758b makers' menu: things
inline bool makers_things(Core& m) { return other_bank(m, 0x758B, 0x6A); }
// @6a:7093 list of everything there is
inline bool list_of_everything(Core& m) {
    for (const auto& [at, value] : {std::pair{0x6D52, 2}, {0x6AAC, 0}, {0x6A29, 0}, {0x6D56, 11}, {0x6D5A, 0x20 - 11}, {0x6A2B, 0}, {0x6A27, 0}, {0x6BA2, 10}, {0x6BAF, 14}, {0x6A26, 8}}) m.put(at, value);
    for (int item = 1; item < item_count; ++item) m.put(0xEBD3 + item, item);
    m.put(0x3250, item_count - 1); m.bits(0x2084, 0x80, false); m.bits(0x2082, 0x80, false); m.cpu.x = 0xBB; m.cpu.y = 0x70; m.spend(3500); return list_task(m);
}
// @69:7591 makers' things: wait
inline bool makers_things_wait(Core& m) { return makers::wait(m, 0x7591); }
// Whoever has room first gets it.
inline bool makers_give(Core& m, int place) {
    for (; place < 5; ++place) if (const int type = m.get(0xE80A + place); type && !(type & 0x80)) { m.cpu.y = std::uint8_t(place); m.cpu.a = m.get(0x75AB); return other_bank(m, 0x75AC, 0x6A); }
    return makers::over(m);
}
// @69:7594 makers' things: chosen
inline bool makers_thing_chosen(Core& m) {
    const int answer = answer_here(m); if (!answer) return makers::wait(m, 0x7591); if (answer & 0x80) return makers::over(m);
    m.put(0x75AB, m.get(0xEBD3 + answer)); return makers_give(m, 0);
}
// @69:75b2 makers' things: was there room?
inline bool makers_thing_given(Core& m) { return m.cpu.p & pce::C ? makers_give(m, m.cpu.y + 1) : makers_things(m); }
// @6a:68f1 put into a bag
inline bool put_into_bag(Core& m) { m.push(m.cpu.a); m.cpu.a = m.cpu.y; return call(m, 0x68F3, 0x69DF, 15); }
// @6a:68f6 put into a bag: there
inline bool put_there(Core& m) { m.cpu.a = m.pop(); if (!(m.cpu.p & pce::C)) m.put(0xEA05 + m.cpu.y, m.cpu.a); m.cpu.nz(m.cpu.a); return m.done(20); }

// table made by tools/make_entries.py
inline constexpr LiveRoutine rest_live_table[] = {
    {"command over, everything around is drawn", 0x6E, 0x7441, {0x4C,0x63,0x64,0xB1,0x93,0x4A,0xAA,0xC8}, kernel::live<rare_over_1>},
    {"command over, item was replaced", 0x6E, 0x78D6, {0x4C,0x63,0x64,0xAD,0x80,0x32,0x20,0x20}, kernel::live<rare_over_1>},
    {"command over, given and put on", 0x6E, 0x7924, {0x4C,0x63,0x64,0xAD,0x3B,0x26,0x8D,0x7A}, kernel::live<rare_over_1>},
    {"command over, the song goes on", 0x6E, 0x6B16, {0x4C,0x5D,0x64,0xAD,0x77,0x32,0xAE,0x78}, kernel::live<rare_over_2>},
    {"command over, the song from before", 0x6E, 0x6B22, {0x4C,0x5D,0x64,0x20,0x69,0x48,0x2C,0xAF}, kernel::live<rare_over_2>},
    {"command over, everybody is healed", 0x6E, 0x77AD, {0x80,0x0A,0xA5,0x99,0xA4,0x9A,0x20,0x69}, kernel::live<rare_over_2>},
    {"command over, everybody is hurt", 0x6E, 0x77B9, {0x4C,0x5D,0x64,0x5A,0xAD,0x80,0x32,0x20}, kernel::live<rare_over_2>},
    {"command over, named", 0x6E, 0x789F, {0x4C,0x5D,0x64,0xB1,0x93,0x30,0x10,0xA2}, kernel::live<rare_over_2>},
    {"the song goes on", 0x6E, 0x6B2E, {0xAD,0x75,0x32,0xAE,0x76,0x32,0x80,0x12}, kernel::live<song_goes_on>},
    {"walk is over", 0x6E, 0x6FE8, {0xA6,0x97,0xBD,0xC4,0x27,0x4C,0x67,0x64}, kernel::live<walk_is_over>},
    {"command: draw everything around", 0x6E, 0x743B, {0x20,0x57,0x48,0x2C,0xBC,0x63,0x4C,0x63}, kernel::live<command_around>},
    {"command: heal or hurt everybody", 0x6E, 0x7799, {0xB1,0x93,0xF0,0x06,0xC9,0x01,0xF0,0x0E}, kernel::live<command_everybody>},
    {"command: name something for the next text", 0x6E, 0x7897, {0xB1,0x93,0xAA,0xA5,0x99,0x20,0x58,0x52}, kernel::live<command_name>},
    {"command: one item for another", 0x6E, 0x78CC, {0xA5,0x99,0xA4,0x9A,0x20,0x63,0x48,0x2C}, kernel::live<command_replace>},
    {"say and wait: unpack", 0x6E, 0x655B, {0x20,0x75,0x48,0x2C,0x18,0x7D,0xB7,0x84}, kernel::live<say_unpacks>},
    {"say and wait: show", 0x6E, 0x6561, {0xB7,0x84,0x4C,0x44,0x50,0xB1,0x93,0x44}, kernel::live<say_shows>},
    {"figure of somebody, or of a fighter", 0x6E, 0x668A, {0x8F,0x83,0x06,0x44,0x08,0xBC,0x8C,0x29}, kernel::live<figure_of_anybody>},
    {"fighter who is meant", 0x6E, 0x66A8, {0xAA,0x10,0x14,0xC9,0x88,0x90,0x13,0xF0}, kernel::live<fighter_meant>},
    {"fighter's figure", 0x6E, 0x6695, {0xA8,0x60,0xA8,0x10,0x0A,0xC9,0xFF,0xF0}, kernel::live<fighters_figure>},
    {"command: face, nobody there", 0x6E, 0x6EF7, {0xB1,0x93,0x20,0x97,0x66,0xA0,0x02,0xB1}, kernel::live<face_nobody>},
    {"text of what was raised", 0x6C, 0x655C, {0xC9,0x0D,0xD0,0x08,0xA9,0x81,0x85,0x7C}, kernel::live<raised_text>},
    {"text number $322b of the levels", 0x70, 0x6B9A, {0xAE,0x2B,0x32,0x20,0x87,0x48,0x2C,0x80}, kernel::live<text_of_levels>},
    {"text of what was raised is there", 0x6C, 0x6580, {0x60,0x0D,0x41,0x67,0x69,0x6C,0xB5,0xA0}, kernel::live<raised_told>},
    {"window drawn, figures", 0x6C, 0x794E, {0x20,0x64,0x4A,0x20,0x90,0x79,0xEE,0x21}, kernel::live<window_figures>},
    {"whose: this one?", 0x6A, 0x7D1A, {0x8D,0x09,0x7D,0x30,0x0C,0xA8,0xBE,0x25}, kernel::live<whose_this>},
    {"cursor stays", 0x6D, 0x7710, {0xBD,0xC4,0x27,0x0A,0xAA,0xA5,0x03,0x7C}, kernel::live<cursor_stays>},
    {"escape: ask", 0x6F, 0x6B66, {0xA9,0x01,0xA0,0x01,0x20,0xAA,0x4A,0x20}, kernel::live<escape_ask>, false, 3},
    {"escape: asked", 0x6F, 0x6B6D, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<escape_asked>},
    {"escape: answer", 0x6F, 0x6B75, {0x30,0x06,0x8D,0xB6,0x35,0x4C,0x43,0x6A}, kernel::live<escape_answer>},
    {"escape: scene is over", 0x6F, 0x6B99, {0x4C,0x43,0x6A,0xAD,0xA8,0x35,0x0A,0x0A}, kernel::live<escape_scene_over>},
    {"pointer: next enemy", 0x70, 0x72AA, {0x20,0x66,0x73,0xAD,0x2D,0x22,0x89,0x04}, kernel::live<pointer_next>},
    {"pointer: it is there", 0x70, 0x72FD, {0xA9,0x05,0x20,0xCD,0x4A,0x80,0xA3,0xBC}, kernel::live<pointer_went>},
    {"pointer: next enemy, sound", 0x70, 0x7302, {0x80,0xA3,0xBC,0x2C,0x27,0xBD,0x5C,0x28}, kernel::live<pointer_goes_on>},
    {"way out for y", 0x70, 0x74E4, {0x8C,0x25,0x32,0xA9,0x0A,0x8D,0x91,0x77}, kernel::live<way_out>},
    {"makers' menu", 0x69, 0x72E2, {0x20,0x33,0x4B,0x93,0x20,0xEC,0x72,0x4C}, kernel::live<makers_menu>},
    {"makers' menu will answer", 0x69, 0x72E9, {0x4C,0x61,0x4B,0x20,0x0A,0x50,0x2C,0x35}, kernel::live<makers_will_answer>, false, 7},
    {"levels will answer", 0x70, 0x6A06, {0x4C,0x61,0x4B,0xC2,0x8C,0x25,0x32,0xB9}, kernel::live<makers_will_answer>},
    {"makers' menu: text", 0x69, 0x72EC, {0x20,0x0A,0x50,0x2C,0x35,0x7F,0x20,0x61}, kernel::live<makers_text>, false, 4,5},
    {"makers' menu: places", 0x69, 0x72EF, {0x2C,0x35,0x7F,0x20,0x61,0x74,0x20,0xEE}, kernel::live<makers_places>, false, 1,2},
    {"makers' menu: lines", 0x69, 0x72F5, {0x20,0xEE,0x73,0x20,0x1E,0x74,0x20,0x11}, kernel::live<makers_lines>},
    {"makers' menu: next line", 0x69, 0x7401, {0x7A,0x88,0x10,0xEB,0x60,0xA9,0x01,0x44}, kernel::live<makers_next_line>},
    {"makers' menu: on", 0x69, 0x7456, {0x2C,0x1B,0x75,0x60,0x20,0x0A,0x50,0x2C}, kernel::live<makers_told>},
    {"makers' menu: off", 0x69, 0x745D, {0x2C,0x20,0x75,0x60,0x20,0x6B,0x51,0x2C}, kernel::live<makers_told>},
    {"makers' menu: layers are told", 0x69, 0x743C, {0x2C,0x03,0x75,0x60,0x00,0x02,0x04,0x08}, kernel::live<makers_told>, false, 1,2},
    {"makers' menu: layers", 0x69, 0x72F8, {0x20,0x1E,0x74,0x20,0x11,0x74,0xA9,0x01}, kernel::live<makers_layers>, false, 7},
    {"makers' menu: last line", 0x69, 0x72FB, {0x20,0x11,0x74,0xA9,0x01,0x20,0xAA,0x4A}, kernel::live<makers_last_line>, false, 4},
    {"makers' menu: choose", 0x69, 0x72FE, {0xA9,0x01,0x20,0xAA,0x4A,0xFE,0x9E,0x27}, kernel::live<makers_choose>, false, 1},
    {"makers' menu: line changed", 0x69, 0x73E7, {0x4C,0xFE,0x72,0x45,0x86,0x85,0x86,0xA0}, kernel::live<makers_choose>},
    {"makers' menu: gold was given", 0x69, 0x7546, {0x4C,0xFE,0x72,0x20,0xA0,0x49,0x44,0x11}, kernel::live<makers_choose>},
    {"makers' menu: cursor", 0x69, 0x7303, {0xFE,0x9E,0x27,0x20,0xC4,0x54,0xBD,0x24}, kernel::live<makers_cursor>},
    {"makers' menu: chosen", 0x69, 0x7309, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0xFF,0x72}, kernel::live<makers_chosen>},
    {"makers' menu is over", 0x69, 0x7338, {0x4C,0x6C,0x4B,0x20,0x90,0x49,0x97,0x84}, kernel::live<makers_over>},
    {"makers' menu is over, travelling", 0x69, 0x7369, {0x80,0xCD,0x20,0x90,0x49,0x20,0x69,0x48}, kernel::live<makers_over>},
    {"makers' menu is over, going there", 0x69, 0x73AC, {0x4C,0x38,0x73,0x00,0xA9,0x08,0x80,0x06}, kernel::live<makers_over>, false, 3},
    {"makers' menu is over, layers", 0x69, 0x73D0, {0x4C,0x38,0x73,0xA9,0x20,0x80,0x0E,0xA9}, kernel::live<makers_over>},
    {"makers' menu: where to", 0x69, 0x733E, {0x97,0x84,0x20,0x57,0x48,0x2C,0x10,0x79}, kernel::live<makers_travel>},
    {"where to: every place", 0x69, 0x7910, {0x20,0x20,0x79,0xA2,0xA6,0xA0,0x35,0xF7}, kernel::live<every_place>},
    {"where to: wait", 0x69, 0x7346, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<makers_travel_waits>},
    {"where to: chosen", 0x69, 0x7349, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x9C,0x20}, kernel::live<makers_travel_chosen>},
    {"go to this place", 0x69, 0x79B3, {0xA8,0xB9,0xD3,0xEB,0xC9,0xFD,0x90,0x0E}, kernel::live<go_to_place>},
    {"go to this place: scripts of the room", 0x69, 0x79FB, {0xA9,0x00,0x20,0x75,0x48,0x2C,0x2A,0x79}, kernel::live<go_to_place_scripts>, false, 1},
    {"go to this place: done", 0x69, 0x7A03, {0x60,0x02,0x03,0x21,0x06,0x03,0x15,0x11}, kernel::live<go_to_place_done>},
    {"travel: wait for the scripts", 0x69, 0x7356, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<makers_leaving_waits>},
    {"travel: leave", 0x69, 0x7359, {0xBD,0x24,0x2A,0xF0,0xF8,0x9C,0x52,0x32}, kernel::live<makers_leaving>},
    {"leave the area, to a place in it", 0x69, 0x667C, {0xA9,0x01,0x89,0x62,0x8D,0x3D,0x26,0xC7}, kernel::live<leave_to_place>},
    {"leave the area, to an entrance", 0x69, 0x667F, {0x62,0x8D,0x3D,0x26,0xC7,0x82,0x20,0x33}, kernel::live<leave_to_entrance>},
    {"makers' menu: look around", 0x69, 0x736E, {0x20,0x69,0x48,0x2C,0x21,0x72,0x20,0xC4}, kernel::live<makers_look>},
    {"look around: wait", 0x69, 0x7374, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<makers_look_waits>},
    {"look around: over", 0x69, 0x7377, {0xBD,0x24,0x2A,0xF0,0xF8,0xA9,0x14,0x8D}, kernel::live<makers_looked>},
    {"look around: go there?", 0x69, 0x7384, {0x93,0x01,0x28,0x22,0xD0,0x03,0x4C,0xEC}, kernel::live<makers_go_there>},
    {"makers' menu: layer changed", 0x69, 0x73C1, {0x20,0x90,0x49,0x20,0x57,0x48,0x2C,0x23}, kernel::live<makers_layer_changed>},
    {"makers' menu: draw it", 0x69, 0x73C4, {0x20,0x57,0x48,0x2C,0x23,0x77,0x20,0x57}, kernel::live<makers_layer_drawn>},
    {"everything once more", 0x69, 0x62AE, {0x20,0x54,0x64,0xA9,0xFE,0x48,0x20,0xBE}, kernel::live<everything_once_more>},
    {"makers' menu: levels", 0x69, 0x754C, {0x44,0x11,0x20,0x81,0x48,0x2C,0xFD,0x69}, kernel::live<makers_levels>},
    {"makers' menu: so much for the next level", 0x69, 0x7570, {0xAC,0x25,0x32,0xA5,0x04,0x99,0xAA,0xE9}, kernel::live<makers_level>},
    {"levels: a task of their own", 0x70, 0x69FD, {0x9C,0x73,0x6B,0x20,0x16,0x4B,0x2C,0x09}, kernel::live<levels_task>},
    {"makers' levels: wait", 0x69, 0x7554, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<makers_levels_wait>},
    {"makers' levels: over", 0x69, 0x7557, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0xEC,0x72}, kernel::live<makers_levels_over>},
    {"makers' menu: things", 0x69, 0x758B, {0x20,0x5D,0x48,0x2C,0x93,0x70,0x20,0xC4}, kernel::live<makers_things>},
    {"list of everything there is", 0x6A, 0x7093, {0xA2,0x02,0x8E,0x52,0x6D,0x9C,0xAC,0x6A}, kernel::live<list_of_everything>},
    {"makers' things: wait", 0x69, 0x7591, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<makers_things_wait>},
    {"makers' things: chosen", 0x69, 0x7594, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x1E,0xA8}, kernel::live<makers_thing_chosen>},
    {"makers' things: was there room?", 0x69, 0x75B2, {0x90,0xD7,0xC8,0xC0,0x05,0x90,0xEA,0x4C}, kernel::live<makers_thing_given>},
    {"put into a bag", 0x6A, 0x68F1, {0x48,0x98,0x20,0xDF,0x69,0x68,0xB0,0x03}, kernel::live<put_into_bag>},
    {"put into a bag: there", 0x6A, 0x68F6, {0x68,0xB0,0x03,0x99,0x05,0xEA,0x60,0x8D}, kernel::live<put_there>},
};

} // namespace ed::links
