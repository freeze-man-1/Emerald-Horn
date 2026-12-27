// The small pieces between the big routines of menus, shops and fights.
// connecting_routines.hpp explains how these work; tools/make_entries.py makes the table.
#pragma once
#include "ally_orders.hpp"
#include "connecting_routines.hpp"
#include "fight_routines.hpp"
#include "menu_routines.hpp"

namespace ed::links {

// Prints the text whose address follows the call.
inline bool text(Core& m, int from) { return call(m, from, 0x500A); }
inline bool sound(Core& m, int from, int number) { m.cpu.a = std::uint8_t(number); return call(m, from, 0x4ACD); }
// Tasks leave their answer at $2a24. Nothing there yet: wait for the next picture.
inline int answer_here(Core& m) { m.cpu.x = std::uint8_t(now(m)); return m.get(at::task_answer + m.cpu.x); }

// @68:4977 window for speech is open
// @69:668c leaving was started
// @69:6431 fight's own task was stopped
// @6a:68b2 nothing to do here
// @6a:7924 empty lines were drawn
// @6a:777b name was printed
// @6d:7791 choice has its place
// @6f:6ce2 text was shown
// @6f:7e6c damage text was shown  ~5
// @69:7c51 details stay
// @6f:7dc3 defeat was looked at
// @6f:6cde message was shown
// @6f:6e19 members stand in formation
// @70:7362 pointer has its place
// @70:7ef3 points were shown
// @70:6ba3 level message was shown
inline bool nothing_more(Core& m) { return m.done(7); }

// ---------------------------------------------------------------- the menu's cursor (6D:763c)

// Kinds of cursor, at $279e: 0 a small figure, 1 a letter, 2 a figure that doesn't blink, 3 a panel at the left.
inline int cursor_kind(Core& m) { return m.get(0x279E + now(m)); }
// @6d:763c new cursor
inline bool new_cursor(Core& m) { m.push(m.cpu.y); m.push(m.cpu.a); return call(m, 0x763E, 0x4B33, 20); }
// @6d:7645 new cursor will answer
inline bool cursor_will_answer(Core& m) { return call(m, 0x7645, 0x4B61); }
// @6d:7648 new cursor's first choice
inline bool cursor_starts_at(Core& m) {
    const int choice = (m.pop() & 0x7F) - 1, x = m.cpu.x; m.put(0x2752 + x, choice); m.put(0x272C + x, choice);
    for (const int at : {0x2778, 0x279E, 0x27C4}) m.put(at + x, 0);
    m.put(0x27EA + x, m.pop()); m.put(0x2091, x); return m.done(70, x);
}
inline bool cursor_can_move(Core& m) {
    const int me = now(m); m.cpu.x = std::uint8_t(me); m.bits(0x2080, 0x80, true); m.cpu.y = m.get(0x3251);
    if (m.get(0x2752 + me) >= m.get(0xEC54 + m.cpu.y)) m.put(0x2752 + me, 0);
    m.spend(40); return rest(m, 0x767B);
}
// @6d:7662 cursor appears
inline bool cursor_appears(Core& m) {
    const int kind = cursor_kind(m); if (kind > 2) return false;
    m.put(0x2633, 0); if (kind == 1) return cursor_can_move(m);
    m.cpu.x = std::uint8_t(now(m)); m.cpu.a = m.get(0x27EA + m.cpu.x); m.come_back_to(0x7669);
    if (kind == 0) m.bits(0x2080, 0x40, true);
    return m.jump(kind ? 0x797F : 0x7960, 80);
}
// @6d:7669 cursor can move
inline bool cursor_moves(Core& m) { return cursor_can_move(m); }
// @6d:76a0 cursor: chosen
inline bool cursor_chosen(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(0x76B8, (m.cpu.a | m.get(0x2752 + m.cpu.x)) + 1); m.cpu.a = m.cpu.y; m.spend(20); return call(m, 0x76AA, 0x4ACD); }
// @6d:76ad cursor goes
inline bool cursor_goes(Core& m) {
    const int kind = cursor_kind(m); if (kind > 2) return false;
    m.bits(0x2080, 0x80, false); if (kind == 1) return rest(m, 0x76B4);
    m.come_back_to(0x76B4); if (kind == 0) m.bits(0x2080, 0x40, false);
    return m.jump(kind ? 0x7998 : 0x7979, 60);
}
// @6d:76b4 cursor is gone  ~4
inline bool cursor_is_gone(Core& m) { return rest(m, 0x76B4); }
// @6d:76b7 cursor answers  ~1
inline bool cursor_answers(Core& m) { m.cpu.a = m.get(0x76B8); return m.jump(0x4B6E, 6); }
// @6d:7960 cursor's figure
inline bool cursor_figure(Core& m) { m.put(0x796D, m.cpu.a); return call(m, 0x7963, 0x78C7); }
// @6d:7966 cursor's figure is made  ~7
inline bool cursor_figure_made(Core& m) { m.cpu.a = 0x10; return call(m, 0x7968, 0x4D52); }
// @6d:797f sign's figure
inline bool sign_figure(Core& m) { m.put(0x798C, m.cpu.a); return call(m, 0x7982, 0x7920); }
// @6d:7985 sign's figure is made  ~7
inline bool sign_figure_made(Core& m) { m.cpu.a = 0x10; return call(m, 0x7987, 0x4D52); }
// @6d:796b cursor has its figure  ~2
// @6d:798a sign has its figure  ~2
inline bool has_figure(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(at::task_figure + m.cpu.x, m.cpu.a); return m.done(16); }
// @6d:7979 cursor's figure goes
inline bool cursor_figure_goes(Core& m) { return call(m, 0x7979, 0x4BA2); }
// @6d:797c cursor's pictures go
inline bool cursor_pictures_go(Core& m) { return m.jump(0x78F4, 4); }
// @6d:7998 sign's figure goes
inline bool sign_figure_goes(Core& m) { return call(m, 0x7998, 0x4BA2); }
// @6d:799b sign's pictures go
inline bool sign_pictures_go(Core& m) { return m.jump(0x794D, 4); }
// A panel at the left is lit, or not any more: number in Y.
// @6d:7825 panel is lit
inline bool panel_is_lit(Core& m) {
    const bool off = m.cpu.p & pce::C;
    return off ? menu::on_screen<menu::panel_light<false>>(m) : menu::on_screen<menu::panel_light<true>>(m);
}

// ---------------------------------------------------------------- the main menu and its lists (6A)

// @6a:6033 menu is closed
inline bool menu_is_closed(Core& m) { m.bits(0x2080, 0x10, false); m.put(0x346F, 0); m.spend(12); return rest(m, 0x6038); }
// @6a:627a menu closes
inline bool menu_closes(Core& m) { return other_bank(m, 0x627A, 0x6A); }
// @6a:6280 menu closes: stage
inline bool menu_closes_stage(Core& m) { return call(m, 0x6280, 0x4A2D); }
// @6a:6283 menu closes: done
inline bool menu_closed(Core& m) { return menu_is_closed(m); }
// @6a:6286 menu opens: stage
inline bool menu_opens_stage(Core& m) { return call(m, 0x6286, 0x49B1); }
// @6a:6b6e list will answer
// @6a:7d00 whose will answer
// @6f:63a2 turn will answer
// @6f:6cee formation will answer
inline bool will_answer(Core& m) { return m.jump(0x4B61, 4); }
// @6a:7cf7 whose thing
inline bool whose(Core& m) { m.put(0x7D09, m.cpu.a); return call(m, 0x7CFA, 0x4B16); }
// @6a:7d08 whose: choose  ~1
inline bool whose_choose(Core& m) { m.cpu.a = m.get(0x7D09); return call(m, 0x7D0A, 0x4AAA); }
// @69:68df wait there
inline bool wait_1(Core& m) { return rest(m, 0x68DF); }
// @69:694e wait there too
inline bool wait_2(Core& m) { return rest(m, 0x694E); }
// @69:7c3f details wait for the next picture
inline bool wait_3(Core& m) { return rest(m, 0x7C3F); }
// @6a:7d0d whose: the panels light up
inline bool whose_panels(Core& m) { m.put(0x279E + m.cpu.x, 3); return rest(m, 0x7D12); }
// @6a:7706 info: nothing there
inline bool info_nothing(Core& m) { return text(m, 0x7706); }
// @6a:7709 info: nothing there, close
inline bool info_close(Core& m) { return call(m, 0x770C, 0x4990); }
// @6a:770f info: leave
// @6a:76dc info: leave it
inline bool info_leave(Core& m) { return call(m, 0x76DC, 0x4990); }
// @6a:76df info: left
inline bool info_left(Core& m) { m.cpu.a = 0xFF; return m.jump(0x4B6E, 6); }
// @6a:76cd info: which thing
inline bool info_which(Core& m) { return text(m, 0x76CD); }
inline bool info_show(Core& m) { const int kind = m.get(0x76AA) - 1; if (kind < 0 || kind > 2) return false; m.cpu.x = std::uint8_t(kind * 2); m.cpu.a = m.cpu.x; return m.jump(m.word(0x76E4 + kind * 2), 25); }
// @6a:76d0 info: which thing, asked
inline bool info_asked(Core& m) { return info_show(m); }
// @6a:7712 info: key items
inline bool info_key_items(Core& m) { return other_bank(m, 0x7712, 0x6A); }
// @6a:7718 info: are there any?
inline bool info_any(Core& m) { if (!m.get(0x3250)) return text(m, 0x7706); return rest(m, 0x771D); }
// @6a:772a info: this one
inline bool info_this(Core& m) { m.put(0x327D, m.get(0xEBD3 + m.cpu.a)); m.push(0x77); m.push(0x32); m.push(m.get(0x327D)); m.put(0x2074, 11); m.spend(40); return call(m, 0x7769, 0x790A); }
// @6a:790a empty lines
inline bool empty_lines(Core& m) { return text(m, 0x790A); }
inline bool one_empty_line(Core& m, int left) { m.push(left); return text(m, 0x7914); }
// @6a:790d empty lines, first one
inline bool first_empty_line(Core& m) { return one_empty_line(m, m.get(0x2079) - 1); }
// @6a:7917 empty lines, next one
inline bool next_empty_line(Core& m) { const int left = m.pop() - 1; return left ? one_empty_line(m, left) : text(m, 0x791E); }
// @6a:7921 empty lines, last one
inline bool last_empty_line(Core& m) { return m.done(14); }
// @6a:776c name of the thing
inline bool name_of_thing(Core& m) { m.put(0x2073, 1); m.put(0x2074, 11); m.cpu.a = m.pop(); m.spend(24); return other_bank(m, 0x7775, 0x71); }
inline void window_place(Core& m, int left, int top, int width, int height) { m.put(0x2077, left); m.put(0x2078, top); m.put(0x2079, width); m.put(0x207A, height); m.spend(24); }
// @6a:7733 info: window
inline bool info_window(Core& m) { window_place(m, 10, 10, 22, 15); return call(m, 0x7743, 0x4978); }
// @6a:7746 info: picture
inline bool info_picture(Core& m) { m.cpu.a = 0x0D; m.cpu.x = 0x39; return other_bank(m, 0x774A, 0x6E); }
// @6a:7750 info: look at it
inline bool info_look(Core& m) { return rest(m, 0x7750); }
// @6a:7753 info: seen enough?
inline bool info_seen(Core& m) { if (!answer_here(m)) return rest(m, 0x7750); return other_bank(m, 0x7758, 0x6E); }
// @6a:775e info: window closes
inline bool info_window_closes(Core& m) { return call(m, 0x775E, 0x4990); }
// @6a:7761 info: another one
inline bool info_another(Core& m) { return text(m, 0x76CD); }
// @6a:7b3b party: formation begins
inline bool formation_begins(Core& m) { return other_bank(m, 0x7B3B, 0x6F); }
// @6a:7b41 party: formation, wait
inline bool formation_waits(Core& m) { return rest(m, 0x7B41); }
// @6a:72ed paper's colours
inline bool paper(Core& m) { return m.done(12, m.get(0x7345)); }
// @6c:6153 find a tile of the picture
inline bool find_tile(Core& m) { if (m.get(0x2084) & 8) return false; m.put(0x6160, 0); m.cpu.x = m.get(0x2071) >> 1; m.cpu.y = m.get(0x2072) >> 1; m.cpu.a = m.cpu.y; return m.jump(0x59AF, 45); }

// ---------------------------------------------------------------- script commands (6E)

inline bool script_result(Core& m, int value, int back) { m.cpu.a = std::uint8_t(value); m.cpu.x = 0; if (back) m.come_back_to(back); return m.jump(0x6483, 10); }
// @6e:639c result: yes
inline bool result_yes(Core& m) { return script_result(m, 1, 0); }
// @6e:63a0 result: no
inline bool result_no(Core& m) { return script_result(m, 0, 0); }
// @6e:6b53 command: will there be a fight?
inline bool will_there_be_a_fight(Core& m) { m.put(0x35A9, operand(m, 1) & 3); m.cpu.y = 2; m.put(0x35A8, operand(m, 2)); m.spend(40); return call(m, 0x6B60, 0x7C94); }
// @6e:6b63 command: there will, or not
inline bool there_will(Core& m) { return script_result(m, m.cpu.p & pce::C ? 1 : 0, 0x6B68); }
// @6e:6b68 command over, will there be a fight?
// @6e:6b6e command over, there will be a fight
inline bool over_three(Core& m) { return next_command(m, 3); }
// @6e:6b25 command: music off
inline bool command_music_off(Core& m) { return other_bank(m, 0x6B25, 0x6C); }
// @6e:6b2b command over, music off
inline bool over_two(Core& m) { return next_command(m, 2); }
// @6e:6b71 command: fight
inline bool command_fight(Core& m) { return other_bank(m, 0x6B71, 0x6F); }
// @6e:6e21 command: shop's own
inline bool command_shop(Core& m) { return other_bank(m, 0x6E21, 0x6A); }
// @6e:7a40 command: fighters
inline bool command_fighters(Core& m) { return other_bank(m, 0x7A40, 0x70); }
// @6e:6b77 command over, fight
// @6e:6e27 command over, shop's own
// @6e:7a46 command over, fighters
inline bool over_one(Core& m) { return next_command(m, 1); }
// @6e:6bcc command: choose  ~1,3
inline bool command_choose(Core& m) { m.cpu.a = m.get(0x6BCD); m.cpu.y = m.get(0x6BCF); return call(m, 0x6BD0, 0x4AAA); }
// @6e:6bd3 command: choose, wait
inline bool command_choose_wait(Core& m) { return rest(m, 0x6BD3); }

// ---------------------------------------------------------------- colours that change by themselves: water, fire (69:77b9)

// Up to four lists of an area, each for one set of colours; a list has one line per
// colour: which one, and where its steps are (how long, then the colour; 0 starts again, $ff stays).
namespace shimmer {
enum : int { fades = 0x20AD, lists = 0x3289, list_owner = 0x328A, list_number = 0x328E, count = 0x3292, colour = 0x3293, steps = 0x331B, bank = 0x33A3, place = 0x33E7, wait = 0x342B, most = 0x44, its_task = 0x77C0, first_set = 0x7840, changed = 0x790D };

inline void add_list(Core& m, int list) {
    const int owner = m.get(list_owner + list); m.put(first_set, owner & 0x80 ? m.get(0x2F5B) : m.get(0x2BEB + owner) | 0x10);
    m.cpu.a = m.get(list_number + list); here(m, kernel::find_in_kind); m.word(0x2043, m.word(0x2043) + 2); m.spend(120);
    for (int guard = 0; guard < 256; ++guard) {
        const int line = m.get(m.word(0x2043)); m.cpu.a = std::uint8_t(line); if (line == 0xFF) return;
        m.cpu.a = std::uint8_t((line >> 4) + m.get(first_set)); here(m, [](Core& c) { kernel::find_colours(c); }); m.word(0x2012, m.word(0x2012) + (line & 15) * 2);
        here(m, kernel::remember_data_banks); m.word(0x2043, m.word(0x2043) + 1); m.cpu.y = 0; here(m, kernel::find_entry);
        if (const int i = m.get(count); i < most) {
            m.put(count, i + 1); m.put(bank + i, m.cpu.mpr[4]); m.put(place + i, 0); m.put(wait + i, 0);
            for (int half = 0; half < 2; ++half) { m.put(steps + 68 * half + i, m.get(0x2010 + half)); m.put(colour + 68 * half + i, m.get(0x2012 + half)); }
        }
        here(m, kernel::data_banks_back); m.word(0x2043, m.word(0x2043) + 2); m.spend(260);
    }
}
inline void one_step(Core& m, int i) {
    if (!m.get(wait + i)) {
        m.cpu.mpr[4] = m.get(bank + i); m.cpu.mpr[5] = std::uint8_t(m.cpu.mpr[4] + 1);
        const int to = m.get(colour + i) | m.get(colour + 68 + i) << 8, from = m.get(steps + i) | m.get(steps + 68 + i) << 8; m.word(0x2010, to); m.word(0x2012, from);
        int at = m.get(place + i), pictures = m.get(from + at); if (!pictures) { at = 0; pictures = m.get(from); }
        if (pictures != 0xFF || m.get(0x3288)) { m.put(wait + i, pictures); m.put(place + i, at + 3); }
        m.put(to, m.get(from + ((at + 1) & 0xFF))); m.put(to + 1, m.get(from + ((at + 2) & 0xFF))); m.add(changed, 1); m.spend(130);
    }
    m.add(wait + i, -1); m.spend(25);
}
} // namespace shimmer
// @69:77cc shimmer: its task  ~1
inline bool shimmer_task(Core& m) { if (!(m.get(shimmer::its_task) & 0x80)) return m.done(16); return call(m, 0x77D1, 0x4B33); }
// @69:77d8 shimmer: its task runs
inline bool shimmer_task_runs(Core& m) { m.put(shimmer::its_task, m.cpu.x); return m.done(12); }
inline bool shimmer_new(Core& m, int owner) {
    const int list = m.get(shimmer::lists); if (list >= 4) return false;
    m.put(shimmer::lists, list + 1); m.put(shimmer::list_number + list, m.cpu.a); m.put(shimmer::list_owner + list, owner); shimmer::add_list(m, list); return m.jump(0x77CC, 40);
}
// @69:77dc shimmer: of the map
inline bool shimmer_of_map(Core& m) { return shimmer_new(m, 0x80); }
// @69:77e0 shimmer: of a figure
inline bool shimmer_of_figure(Core& m) { return shimmer_new(m, m.get(0x2BEC)); }
// @69:77f9 shimmer: all once more
inline bool shimmer_again(Core& m) { m.put(shimmer::count, 0); int list = 0; do shimmer::add_list(m, list); while (++list < m.get(shimmer::lists)); m.cpu.y = std::uint8_t(list); return m.done(30); }
// @69:788c shimmer
inline bool shimmers(Core& m) {
    if (m.get(shimmer::fades) || (m.get(0x2083) & 1) || (m.get(0x2082) & 8) || !(m.get(at::video_control) & 0xC0)) return m.done(30);
    m.put(shimmer::changed, 0); const int count = m.get(shimmer::count); for (int i = 0; i < count; ++i) { m.put(0x78AA, i); shimmer::one_step(m, i); }
    if (m.get(shimmer::changed)) m.put(at::colours_waiting, 2);
    return m.done(50);
}
// @6e:71e3 speech: start the disc
inline bool speech_starts(Core& m) { return call(m, 0x71E3, language::either(0x7ED9, 0x3B0C)); }

// ---------------------------------------------------------------- an area comes back after a fight (69:663d)

// Where a tile of the map lies: blocks of 16 by 16, four by four of them.
inline int map_tile(Core& m, int x, int y) { const int block = (x >> 4 & 3) | (y >> 4 & 3) << 2, in = y & 15; return ((x & 15) | m.get(0x4E4E + in)) + m.get(0x4E6E + block) + ((m.get(0x4E5E + in) + m.get(0x4E7E + block)) << 8); }
// @69:6654 ground of a fight is drawn
inline bool ground(Core& m) {
    if (m.get(0x6398)) return false; const int keep = m.get(0x63B1), more = m.get(0x63B3), left = m.word(0x2046), top = m.word(0x2048), map = m.get(0x2042) << 13; m.cpu.mpr[6] = std::uint8_t(map >> 13);
    for (int row = 0; row < 18; ++row) {
        for (int i = 0; i < 20; ++i) {
            const int at = map_tile(m, left + i, top + row) & 0x1FFF, tile = m.ram(std::uint32_t(map | (at & ~0x1000))) + m.get(0x2054);
            m.put(0x2EA6 + 2 * i, tile); m.put(0x2EA7 + 2 * i, ((m.ram(std::uint32_t(map | at | 0x1000)) & keep) | more) + m.get(0x2055) + (tile >> 8));
        }
        m.cpu.x = 11; m.cpu.y = std::uint8_t(row + 2); here(m, kernel::find_cell); m.cpu.a = 20; here(m, (kernel::move_strip<false, false>)); m.spend(2200);
    }
    return m.done(20, 18);
}
// @69:663d ground of a fight
inline bool ground_place(Core& m) { for (int i = 0; i < 4; ++i) m.put(0x2046 + i, m.get(0x35AC + i)); return call(m, 0x6651, 0x63BC); }

// ---------------------------------------------------------------- fights: into them and out again (6F)

// @69:6683 leave the area
inline bool leave_area(Core& m) { m.bits(0x2082, 0x10, true); return call(m, 0x6685, 0x4B33); }
// @69:642f fight's own task stops  ~4
inline bool own_task_stops(Core& m) { m.cpu.x = m.get(0x6448); if (m.cpu.x & 0x80) { m.cpu.nz(m.cpu.x); return m.done(26); } return call(m, 0x644B, 0x54E3, 20); }
// @69:644e fight's own task has stopped
inline bool own_task_has_stopped(Core& m) { m.put(0x6448, 0xFF); return m.done(14, 0xFF); }
// @6f:606e fight: figures go
inline bool fight_figures_go(Core& m) { m.cpu.a = 0x29; return other_bank(m, 0x6070, 0x6E); }
// @6f:6076 fight: wait for that
inline bool fight_wait(Core& m) { return rest(m, 0x6076); }
// @6f:6079 fight: scripts
inline bool fight_scripts(Core& m) { m.cpu.a = 0x0E; m.cpu.x = 0x29; return other_bank(m, 0x607D, 0x6E); }
// @6f:6083 fight: field is emptied
inline bool fight_field(Core& m) { return other_bank(m, 0x6083, 0x69); }
// @6f:60a3 fight: how many
inline bool fight_how_many(Core& m) { return call(m, 0x60A3, 0x6246); }
// @6f:60a6 fight: its scripts
inline bool fight_own_scripts(Core& m) { m.cpu.a = m.get(0x2640); return other_bank(m, 0x60A9, 0x6E); }
// @6f:60af fight: load them
inline bool fight_load(Core& m) { m.cpu.a = 1; return other_bank(m, 0x60B1, 0x6E); }
// @6f:60b7 fight: wait for the enemies
inline bool fight_wait_enemies(Core& m) { return rest(m, 0x60B7); }
// @6f:60bf fight: party
inline bool fight_party(Core& m) { return call(m, 0x60BF, 0x628D); }
// @6f:60c2 fight: party's numbers
inline bool fight_party_numbers(Core& m) { return other_bank(m, 0x60C2, 0x70); }
// @6f:60c8 fight: scripts again
inline bool fight_scripts_again(Core& m) { m.cpu.a = m.get(0x2640); return other_bank(m, 0x60CB, 0x6E); }
// @6f:60d1 fight: enemies
inline bool fight_enemies(Core& m) { return call(m, 0x60D1, 0x62D2); }
// @6f:60d4 fight: wait once
inline bool fight_wait_once(Core& m) { return rest(m, 0x60D4); }
// @6f:60f3 fight: ground is drawn
inline bool fight_ground(Core& m) { return other_bank(m, 0x60F3, 0x69); }
// @6f:6115 fight: colours
inline bool fight_colours(Core& m) { m.put(at::colours_waiting, 2); return call(m, 0x611A, 0x4194); }
// @6f:611d fight: light
inline bool fight_light(Core& m) { return other_bank(m, 0x611D, 0x69); }
// @6f:612a fight: first of all
inline bool fight_first(Core& m) { return other_bank(m, 0x612A, 0x70); }
// @6f:6130 fight: whose turn
inline bool fight_whose_turn(Core& m) { return other_bank(m, 0x6130, 0x70); }
// @6f:6136 fight: turn
inline bool fight_turn(Core& m) { return call(m, 0x6136, 0x639C); }
// @6f:6139 fight: turn goes on
inline bool fight_turn_goes_on(Core& m) { return rest(m, 0x6139); }
// @6f:639c turn is a task
inline bool turn_task(Core& m) { return call(m, 0x639C, 0x4B16); }
// @6f:640b turn is over
inline bool turn_is_over(Core& m) { return m.jump(0x4B6C, 4); }
// @6f:6148 fight over: everybody goes
inline bool everybody_goes(Core& m) { m.push(m.cpu.a); m.put(0x20AE, 0xFF); m.cpu.y = 0xFF; m.spend(9); return other_bank(m, 0x614D, 0x70); }
// @6f:6153 fight over: how
inline bool fight_ended_how(Core& m) { m.result(m.pop()); return m.jump(0x6154, 4); }
// @70:67bc all fighters leave
inline bool all_leave(Core& m) { m.cpu.y = 0; return m.jump(0x67BD, 2); }
inline bool next_leaves(Core& m, int from) {
    for (int slot = from; slot < 13; ++slot) { m.put(0x3225, slot); m.cpu.y = std::uint8_t(slot); m.spend(20); if (!(m.get(0xEB4A + slot) & 0x80)) return other_bank(m, 0x67C5, 0x70); }
    m.cpu.y = 13; m.flag(pce::C, true); return m.done(10);
}
// @70:67bd all fighters leave, first
inline bool first_leaves(Core& m) { return next_leaves(m, m.cpu.y); }
// @70:67cb all fighters leave, next
inline bool another_leaves(Core& m) { return next_leaves(m, m.get(0x3225) + 1); }

inline bool message(Core& m, int from, int number) { m.cpu.a = std::uint8_t(number); return call(m, from, 0x6CD7); }
// @6f:615f lost: music
inline bool lost_music(Core& m) { m.cpu.a = 0x0F; return other_bank(m, 0x6161, 0x6C); }
// @6f:6167 lost: message
inline bool lost_message(Core& m) { m.cpu.y = m.get(0xE80A) ? 0 : 1; m.spend(12); return message(m, 0x6170, 0); }
// @6f:61a6 back: party
inline bool back_party(Core& m) { return other_bank(m, 0x61A6, 0x70); }
// @6f:61ac back: dark
inline bool back_dark(Core& m) { return other_bank(m, 0x61AC, 0x69); }
// @6f:61b2 back: transition
inline bool back_transition(Core& m) { m.cpu.a = 0; return other_bank(m, 0x61B3, 0x69); }
// @6f:61b9 back: wait
inline bool back_wait(Core& m) { return rest(m, 0x61B9); }
// @6f:61bc back: is it dark?
inline bool back_is_dark(Core& m) { if (!answer_here(m)) return rest(m, 0x61B9); m.bits(at::video_control, 0xC0, false); m.spend(14); return call(m, 0x61C5, 0x4990); }
// @6f:61c8 back: panels
inline bool back_panels(Core& m) { return other_bank(m, 0x61C8, 0x6A); }
inline bool field_ends(Core& m) { m.put(0x3252, 2); m.spend(10); return other_bank(m, 0x61D6, 0x69); }
// Checks whether pictures that people borrowed in the fight were all given back.
// @6f:61ce back: pictures
// @6f:6347 pictures all given back?
inline bool given_back(Core& m) {
    if (m.word(0x6001) != m.word(0x30B5) || m.word(0x6003) != m.word(0x30D7)) return false;
    if (m.cpu.pc == 0x6347) return m.done(60); m.spend(60); return field_ends(m);
}
// @6f:61d1 back: next area
inline bool back_area(Core& m) { return field_ends(m); }
// @6f:61dc back: fight is over
inline bool fight_is_over(Core& m) { m.bits(0x2083, 1, false); return m.jump(0x54E1, 11); }
// @6f:61e1 won: gold and experience
inline bool won(Core& m) { return other_bank(m, 0x61E1, 0x70); }
// @6f:61e7 won: shares
inline bool won_shares(Core& m) { return other_bank(m, 0x61E7, 0x70); }
// @6f:6213 won: music
inline bool won_music(Core& m) { m.cpu.a = 0xA3; return other_bank(m, 0x6215, 0x6C); }
// @6f:621b won: message
inline bool won_message(Core& m) { return message(m, 0x621D, 1); }
// @6f:62b2 member enters
inline bool member_enters(Core& m) { m.cpu.a = 0x0E; m.cpu.x = 0x43; return other_bank(m, 0x62B6, 0x6E); }
// @6f:62fe enemy enters
inline bool enemy_enters(Core& m) { m.cpu.a = 0x28; return other_bank(m, 0x6300, 0x6E); }
// @70:69e3 recovers: message
inline bool recovers(Core& m) { m.cpu.y = m.get(0x3225); m.cpu.a = 0x42; return other_bank(m, 0x69E8, 0x6F); }

// ---------------------------------------------------------------- fights: messages

// @6f:6cd7 message
inline bool message_by_number(Core& m) { m.cpu.x = 0; return other_bank(m, 0x6CD8, 0x71); }
// @71:7080 message: its text
inline bool message_text(Core& m) { m.put(0x207C, 0x90); m.put(0x207D, 0x70); m.push(m.cpu.x); m.cpu.x = 0x70; return call(m, 0x7089, 0x4586, 30); }
// @71:708c message begins
inline bool message_begins(Core& m) { m.cpu.a = m.pop(); return m.jump(0x504D, 8); }
// @6f:6bcf fight's menu: its text
inline bool fight_menu_text(Core& m) { m.cpu.a = 3; return m.jump(0x6CD7, 6); }
// @6f:6cdf formation: text
inline bool formation_text(Core& m) { return text(m, 0x6CDF); }
// @6f:7e66 damage in the window
inline bool damage_text(Core& m) { m.put(0x7E71, m.cpu.a); return text(m, 0x7E69); }
// @68:5006 show text here, by whom
inline bool text_by_whom(Core& m) {
    const int who = m.get(0x322B); m.push(m.cpu.y); m.push(who); const int from = m.word(0x2103 + m.cpu.sp); m.word(0x203D, from);
    m.put(0x207C, m.get(from + 2)); m.put(0x207D, m.get(from + 3)); m.cpu.a = m.pop(); m.cpu.y = m.pop(); return m.jump(0x504D, 70);
}
// @70:6b97 level message
inline bool level_message(Core& m) { m.cpu.x = 0; return other_bank(m, 0x6B9D, 0x71); }
inline bool level_line(Core& m, int from, int number) { m.cpu.a = std::uint8_t(number); return call(m, from, 0x6B97); }
// @70:6a49 level: a line
inline bool level_text(Core& m) { return call(m, 0x6A49, 0x5006); }
// @70:6a4c level: a line was shown
inline bool level_text_shown(Core& m) { return m.jump(0x6A4F, 5); }
// @70:6b42 level: another line was shown
inline bool level_text_2_shown(Core& m) { return m.jump(0x6B45, 5); }
// @70:6a6b level: intelligence
inline bool level_1(Core& m) { return level_line(m, 0x6A6D, 9); }
// @70:6a8c level: attack
inline bool level_2(Core& m) { return level_line(m, 0x6A8E, 10); }
// @70:6aad level: defense
inline bool level_3(Core& m) { return level_line(m, 0x6AAF, 11); }
// @70:6b0f level: HP
inline bool level_4(Core& m) { return level_line(m, 0x6B11, 12); }
// @70:6b30 level: agility
inline bool level_5(Core& m) { return level_line(m, 0x6B32, 13); }
// @70:6b3f level: another line
inline bool level_text_2(Core& m) { return call(m, 0x6B3F, 0x5006); }
// @70:6b4b level: action point
inline bool level_6(Core& m) { return level_line(m, 0x6B4D, 14); }
// @70:6b50 level: end
inline bool level_text_3(Core& m) { m.bits(0x2082, 0x40, false); return call(m, 0x6B52, 0x5006); }
// @70:6b55 level: next one
inline bool level_next(Core& m) { return m.jump(0x6A14, 9); }

// ---------------------------------------------------------------- fights: the player's turn

// @6f:638f stand with frame 3
inline bool figure_looks(Core& m, int value) { m.cpu.x = m.get(0xEB4A + m.cpu.y); m.cpu.a = std::uint8_t(value); m.put(0x27EA + m.cpu.x, value); m.cpu.nz(m.cpu.x); return m.done(20); }
inline bool figure_still(Core& m) { return figure_looks(m, 3); }
// @6f:6393 figure can walk
inline bool figure_walks(Core& m) { return figure_looks(m, 1); }
// @6f:6492 player's turn goes on
inline bool turn_goes_on(Core& m) { return m.jump(0x6439, 4); }
// @6f:64b8 player opens the menu
inline bool open_fight_menu(Core& m) { return call(m, 0x64B8, 0x6A03); }
// @6f:64cb member's turn
inline bool members_turn(Core& m) {
    if (!m.get(0x35B1)) return m.jump(0x4B6C, 40);
    if (m.get(at::buttons) & 2 || (orders::has_control() && m.get(0x2228) & 2)) return call(m, 0x64DC, 0x6A03, 45);      // held is enough: with everybody on Auto there is no other way in
    return m.jump(0x64E1, 45);
}
// The menu's four commands are listed behind the call at $6a43.
// @6f:6a03 fight's menu
inline bool fight_menu(Core& m) { const int from = m.pop() | m.pop() << 8; m.word(0x6A44, from + 1); return sound(m, 0x6A12, 2); }
// @6f:6a15 fight's menu: message  ~7
inline bool fight_menu_message(Core& m) { m.cpu.a = m.get(0x35B1); m.come_back_to(0x6A1B); m.cpu.a = 3; return m.jump(0x6CD7, 40); }
// @6f:6a1b fight's menu: choose  ~1
inline bool fight_menu_choose(Core& m) { if (!orders::has_words(m)) return menu::on_screen<orders::add_words>(m); m.cpu.a = m.get(0x6A1C); m.cpu.y = m.get(0x6A1E); return call(m, 0x6A1F, 0x4AAA); }
// @6f:6a22 fight's menu: wait
inline bool fight_menu_wait(Core& m) { return rest(m, 0x6A22); }
// @6f:6a2a fight's menu: chosen
inline bool fight_menu_chosen(Core& m) {
    const int answer = m.cpu.a; m.put(0x6A1C, answer); if (answer & 0x80) return rest(m, 0x6A34);
    if (answer == orders::control_word(m)) return orders::control(m);
    if (answer == orders::word) return menu::on_screen<orders::open>(m);
    m.cpu.x = std::uint8_t(answer * 2); m.cpu.a = m.cpu.x; return m.jump(m.word(0x6A44 + m.cpu.x), 25);
}
// @6f:6a3d fight's menu closes  ~7
inline bool fight_menu_closes(Core& m) { return other_bank(m, 0x6A3D, 0x6C); }
// @6f:6a43 fight's menu: go back  ~1,2
inline bool fight_menu_back(Core& m) { return m.jump(m.word(0x6A44), 4); }
// @6f:64bb menu was left
// @6f:64df menu was left there
inline bool menu_was_left(Core& m) { return m.jump(0x64CB, 4); }
inline bool ask_whose(Core& m, int from, int first) { m.cpu.a = std::uint8_t(first); return other_bank(m, from, 0x6A); }
// @6f:6a4e order: move
inline bool order(Core& m) {
    if (m.get(0x35B1) < 2) return message(m, 0x6A9F, 7);
    m.put(0x6A97, m.get(0x20AE)); m.put(0x20AE, 0x80); m.put(0x6A66, m.get(0x35B0) + 1); m.spend(40); return ask_whose(m, 0x6A67, m.get(0x6A66));
}
// @6f:6aa2 order: too few points  ~3,4
inline bool order_too_few(Core& m) { return m.jump(0x6A1B, 4); }
// @6f:6a6d order: whose
inline bool order_whose(Core& m) { return rest(m, 0x6A6D); }
inline bool order_over(Core& m) { m.cpu.a = m.get(0x6A97); m.put(0x20AE, m.cpu.a); return m.jump(0x6A15, 10); }
// @6f:6a70 order: this one
inline bool order_this(Core& m) { const int answer = answer_here(m); if (!answer) return rest(m, 0x6A6D); m.cpu.a = std::uint8_t(answer); return m.jump(0x6A75, 14); }
// @6f:6a75 order: this one is it
inline bool order_this_is_it(Core& m) {
    const int answer = m.cpu.a; if (answer & 0x80) return order_over(m);
    m.put(0x6A66, answer); m.cpu.y = std::uint8_t(answer); m.cpu.a = m.get(0x3225 + answer); m.put(0x3225, m.cpu.a); m.spend(25); return other_bank(m, 0x6A81, 0x70);
}
// @6f:6a87 order: whereto
inline bool order_whereto(Core& m) { return rest(m, 0x6A87); }
// @6f:6a8a order: there
inline bool order_there(Core& m) { const int answer = answer_here(m); if (!answer) return rest(m, 0x6A87); m.cpu.a = std::uint8_t(answer); return m.jump(0x6A8F, 14); }
// @6f:6a8f order: there it is
inline bool order_there_it_is(Core& m) { if (m.get(orders::about) == orders::asks_enemy || m.get(orders::about) == orders::pointer_there) return orders::enemy(m); if (m.cpu.a & 0x80) return order_over(m); m.cpu.a = 2; return call(m, 0x6A93, 0x7D76); }
// @6f:6a96 order: done  ~1
inline bool order_done(Core& m) { return order_over(m); }
// @6f:6aa7 item: whose
// With one bag for everybody: whoever's turn it is takes it out.
inline auto stock(Core& m) {
    const auto at = [](int place) { return place < 40 ? 0xEA05 + place : 0xE7BD + place - 40; };
    return SharedBag([&m, at](int place) { return int(m.get(at(place))); }, [&m, at](int place, int item) { m.put(at(place), item); }, [&m](int slot) { return m.get(0xE80A + slot) != 0; });
}
inline bool item_whose(Core& m) {
    const int actor = m.get(0x20AE); m.put(0x6B1E, actor); m.put(0x20AE, 0x80); m.spend(18);
    if (menu::one_bag()) { int place = 0; while (place < 4 && m.get(0x3226 + place) != actor) ++place; m.cpu.a = std::uint8_t(place + 1); return m.jump(0x6AC0, 20); }
    return ask_whose(m, 0x6AB2, m.get(0x6AB1)); }
// @6f:6ab0 item: whose, again  ~1
inline bool item_whose_again(Core& m) { return ask_whose(m, 0x6AB2, m.get(orders::about) == orders::asks_control ? m.get(orders::chosen) : m.get(0x6AB1)); }
// @6f:6ab8 item: whose, wait
inline bool item_whose_wait(Core& m) { return rest(m, 0x6AB8); }
inline bool item_over(Core& m) { m.cpu.a = m.get(0x6B1E); m.put(0x20AE, m.cpu.a); return m.jump(0x6A1B, 10); }
// @6f:6abb item: this one's
inline bool item_this(Core& m) { const int answer = answer_here(m); if (!answer) return rest(m, 0x6AB8); m.cpu.a = std::uint8_t(answer); return m.jump(0x6AC0, 14); }
// @6f:6ac0 item: this one it is
inline bool item_this_it_is(Core& m) {
    if (m.get(orders::about) == orders::asks_member) return orders::member(m);
    if (m.get(orders::about) == orders::asks_control) return orders::control_chosen(m);
    const int answer = m.cpu.a; m.put(0x6AB1, answer); if (answer & 0x80) return item_over(m);
    const int place = answer - 1, slot = m.get(0x3226 + place); m.put(0x3223, place); m.put(0x6AA5, slot); m.cpu.x = std::uint8_t(slot); m.cpu.y = std::uint8_t(place); m.spend(45);
    if (m.get(0xE95C + slot) & 0x80) return sound(m, 0x6AD9, 6);
    m.cpu.a = 0x10; return other_bank(m, 0x6AE0, 0x6A);
}
// @6f:6adc item: they can't
inline bool item_cannot(Core& m) { return ask_whose(m, 0x6AB2, m.get(0x6AB1)); }
// @6f:6ae6 item: which, wait
inline bool item_which_wait(Core& m) { return rest(m, 0x6AE6); }
// @6f:6ae9 item: which
inline bool item_which(Core& m) {
    const int about = m.get(orders::about); if (about == orders::list_is_open) return orders::listed(m);
    if (about > orders::list_is_open && about <= orders::asks_nothing) return orders::ask(m);
    const int answer = answer_here(m); if (!answer) return rest(m, 0x6AE6); m.cpu.a = std::uint8_t(answer); return m.jump(0x6AEE, 14); }
// @6f:6aee item: which one
inline bool item_which_one(Core& m) {
    int answer = m.cpu.a; if (answer & 0x80) return menu::one_bag() ? item_over(m) : ask_whose(m, 0x6AB2, m.get(0x6AB1));
    if (menu::one_bag()) { menu::Screen s(m); const auto all = menu::usable_things(s); const int at = answer <= int(all.size()) ? stock(m).bring(all[std::size_t(answer - 1)], m.get(0x6AA5)) : -1; if (at < 0) return item_over(m); answer = at + 1; }
    m.put(0x6AFE, answer - 1); const int place = m.get(0x6AA5) * 8 + answer - 1; m.put(0x6B3B, place); m.cpu.y = std::uint8_t(place); const int item = m.get(0xEA05 + place); m.put(0x6AA6, item);
    int at = 0; while (at < 0x54 && m.get(0x6BD4 + at) != item) at += 6;
    m.cpu.x = std::uint8_t(at); m.spend(unsigned(60 + 3 * at)); if (at >= 0x54) return message(m, 0x6B1A, 0x5C);
    m.put(0x35B3, m.get(0x6BD5 + at)); m.put(0x35B8, m.get(0x6BD8 + at)); m.put(0x35B9, m.get(0x6BD9 + at)); m.cpu.a = m.get(0x6BD9 + at);
    m.come_back_to(0x6B38); return m.jump(m.word(0x6BD6 + at), 45);
}
// @6f:6b1d item: not this one  ~1
inline bool item_not(Core& m) { return item_over(m); }
// @6f:6b38 item: was it used?  ~3
inline bool item_used(Core& m) { if (m.cpu.p & pce::C) return item_over(m); m.cpu.y = m.get(0x6B3B); return other_bank(m, 0x6B3C, 0x6E); }
// @6f:6b42 item: it is gone
inline bool item_gone(Core& m) { m.put(0x20AE, m.get(0x6B1E)); m.spend(15); return m.jump(m.get(0x35B1) ? 0x6A15 : m.word(0x6A44), 8); }
// @6f:6b55 pass
inline bool pass(Core& m) { m.put(0x35B1, 0); return m.jump(0x6A3D, 9); }
// @6f:7db1 defeated one leaves
inline bool defeated_leaves(Core& m) { m.cpu.y = m.get(0x20AF); return other_bank(m, 0x7DB3, 0x70); }
// @6f:7db9 defeated one: message
inline bool defeated_message(Core& m) { m.cpu.a = 0; return call(m, 0x7DBA, 0x7E66); }
// @6f:7dbd defeated one: is it over?
inline bool defeated_over(Core& m) { return other_bank(m, 0x7DBD, 0x70); }

// Is there room for a figure of somebody's size, a step further? Direction 8 is where they are.
struct Room { int slot, way, first, top; };
inline int in_the_way(Core& m, const Room& r) {                     // -1 nobody, $ff the edge, or who
    m.put(0x3225, r.first); const int x = (m.get(0x41E7 + r.way) + m.get(0xE817 + r.slot)) & 0xFF, y = (m.get(0x41F9 + r.way) + m.get(0xE824 + r.slot)) & 0xFF, wide = m.get(0xE983 + r.slot), high = m.get(0xE990 + r.slot);
    for (const auto& [at, value] : {std::array{0x6C66, r.top}, std::array{0x6C82, r.first}, std::array{0x6C87, r.slot}}) m.ram(memory::in_code(0x6F, std::uint32_t(at))) = std::uint8_t(value);
    m.put(0x5340, x);
    if (x >= 20 || x + wide >= 21) return 0xFF;
    m.put(0x5356, y); if (y < r.top || y >= 18 || y + high >= 19) return 0xFF;
    m.put(0x5350, wide); m.put(0x5366, high);
    const auto apart = [](int here, int there, int size_there, int size_here) { const int gap = here - there; return gap >= 0 ? gap >= size_there : -gap >= size_here; };
    for (int i = r.first; i < 13; ++i) {
        m.put(0x3225, i); if (i == r.slot || !m.get(0xE80A + i) || (m.get(0xE95C + i) & 0x80)) continue;
        if (!apart(x, m.get(0xE817 + i), m.get(0xE983 + i), wide) && !apart(y, m.get(0xE824 + i), m.get(0xE990 + i), high)) return i;
    }
    return -1;
}
inline bool look_for_room(Core& m, const Room& r) { const int who = in_the_way(m, r); m.cpu.y = std::uint8_t(who < 0 ? 13 : who); m.flag(pce::C, who >= 0); return m.done(700); }
// @6f:6c28 who is at the pointer
inline bool who_is_there(Core& m) { return look_for_room(m, {m.cpu.y, 8, 5, 0}); }
// @6f:6c34 room for a step in the formation
inline bool room_in_formation(Core& m) { return look_for_room(m, {m.cpu.y, m.cpu.a, 0, 11}); }

// ---------------------------------------------------------------- the formation window (6F:6ce8)

// @6f:6ce8 formation
inline bool formation(Core& m) { return call(m, 0x6CE8, 0x4B16); }
// @6f:6cf1 formation: window
inline bool formation_window(Core& m) { window_place(m, 10, 12, 22, 9); return call(m, 0x6D01, 0x4978); }
inline bool next_member_stands(Core& m, int slot) {
    if (slot == 5) return other_bank(m, 0x6E13, 0x6E);
    m.put(0x3225, slot); const int who = m.get(0xE80A + slot); m.put(0x322F, who); if (!who || (who & 0x80)) m.put(0xE80A + slot, who | 0x80);
    m.put(0x3231, m.get(0xE8F4 + slot)); m.put(0x3233, m.get(0xE901 + slot) + 11); m.cpu.a = 0x0E; m.cpu.x = 0x43; m.spend(60); return other_bank(m, 0x6DEE, 0x6E);
}
// @6f:6d04 formation: members
inline bool formation_members(Core& m) { m.come_back_to(0x6D07); return next_member_stands(m, 0); }
// @6f:6df4 formation: member stands
inline bool formation_member_stands(Core& m) {
    const int slot = m.get(0x3225), task = m.get(0xEB4A + slot), figure = m.get(at::task_figure + task); m.bits(0x2CC1 + figure, 8, false); m.put(0x27EA + task, 3); m.spend(60);
    return next_member_stands(m, slot + 1);
}
// @6f:6d07 formation: no enemies
inline bool formation_no_enemies(Core& m) { for (int i = 5; i < 13; ++i) { m.put(0xE80A + i, 0); m.put(0xEB4A + i, 0xFF); } m.spend(180); return rest(m, 0x6D0A); }
// @6f:6d0d formation: light
inline bool formation_light(Core& m) { return other_bank(m, 0x6D0D, 0x69); }
inline bool formation_moves(Core& m) { const int slot = m.get(0x3226 + m.get(0x35B0)); m.put(0x20AE, slot); m.put(0x27EA + m.get(0xEB4A + slot), 1); m.spend(50); return rest(m, 0x6D1F); }
// @6f:6d13 formation: first member
inline bool formation_first(Core& m) { for (const int at : {0x35BB, 0x35B0, 0x35B6}) m.put(at, 0); return formation_moves(m); }
// @6f:6d1f formation: wait
inline bool formation_wait(Core& m) { return rest(m, 0x6D1F); }
inline void keep_place(Core& m) { const int slot = m.get(0x20AE); m.put(0x27EA + m.get(0xEB4A + slot), 3); m.put(0xE8F4 + slot, m.get(0xE817 + slot)); m.put(0xE901 + slot, m.get(0xE824 + slot) - 11); m.spend(60); }
// @6f:6d22 formation: buttons
inline bool formation_buttons(Core& m) {
    const int pressed = m.get(at::pressed_this_pass) | m.get(0x35BB), slot = m.get(0x20AE), task = m.get(0xEB4A + slot); m.put(0x35BB, pressed);
    if (!(m.get(0x2752 + task) & 0x80)) { m.spend(30); return rest(m, 0x6D1F); }
    m.put(0x35BB, 0);
    if (pressed & 1) { keep_place(m); m.add(0x35B0, 1); return sound(m, 0x6D6F, 2); }
    if (pressed & 2) { keep_place(m); m.add(0x35B0, -1); return sound(m, 0x6D7C, 3); }
    const int way = m.get(0x421B + ((pressed | m.get(at::buttons)) >> 4)); m.spend(60); if (way & 0x80) return rest(m, 0x6D1F);
    m.put(0xEB83, way); if (in_the_way(m, {slot, way, 0, 11}) < 0) m.put(0x2752 + task, way);
    m.spend(700); return rest(m, 0x6D1F);
}
// @6f:6d67 formation: button I
inline bool formation_forward(Core& m) { keep_place(m); m.add(0x35B0, 1); return sound(m, 0x6D6F, 2); }
// @6f:6d74 formation: button II
inline bool formation_back(Core& m) { keep_place(m); m.add(0x35B0, -1); return sound(m, 0x6D7C, 3); }
// @6f:6d72 formation: next member
// @6f:6d7f formation: member before
inline bool formation_next(Core& m) { if (m.get(0x35B0) < 5) return formation_moves(m); return other_bank(m, 0x6D86, 0x70); }
// @6f:6d8c formation: done
inline bool formation_done(Core& m) { for (int i = 0; i < 5; ++i) if (m.get(0xE80A + i) == 0x80) m.put(0xE80A + i, 0); m.spend(90); return call(m, 0x6D8F, 0x4990); }
// @6f:6d92 formation: over
inline bool formation_over(Core& m) { return m.jump(0x4B6C, 4); }

// ---------------------------------------------------------------- fighters and the pointer for orders (70)

// @70:6d1f fighter stands still
inline bool stands_still(Core& m) { const int way = m.get(0x2752 + m.cpu.x); if (!(way & 0x80)) return false; return m.done(14, way); }
// @70:6e47 fighter's next picture
inline bool same_picture(Core& m) { if (!(m.get(0x2810 + m.cpu.x) & 3)) return false; m.cpu.a = m.get(0x2810 + m.cpu.x); m.cpu.nz(m.cpu.a & 3); return m.done(18); }
// @70:6e42 fighter's picture
inline bool fighters_picture(Core& m) { if (!(m.cpu.p & pce::Z)) return m.done(11); const int count = m.get(0x2810 + m.cpu.x) + 1; if (!(count & 3)) return false; m.put(0x2810 + m.cpu.x, count); m.cpu.a = std::uint8_t(count); return m.done(26); }
// @70:71ec fades away, wait  ~1
inline bool fades(Core& m) { m.cpu.a = 3; return call(m, 0x71EE, 0x54BF); }
// @70:7285 order's pointer
inline bool order_pointer(Core& m) { return call(m, 0x7285, 0x4B16); }
// @70:728b order's pointer, for whom
inline bool order_pointer_whom(Core& m) { const int slot = m.get(0x3225); m.put(0x272C + m.cpu.x, slot); m.cpu.y = std::uint8_t(slot); m.put(0x7330, m.get(0xE817 + slot)); m.put(0x7335, m.get(0xE824 + slot)); return m.jump(0x4B61, 45); }
inline void pointer_place(Core& m) {
    const int me = now(m), slot = m.get(0x272C + me); m.put(0x2062, m.get(0xE817 + slot) + 11); m.put(0x2064, m.get(0xE824 + slot) + 2); m.cpu.x = std::uint8_t(me); m.spend(50);
}
// @70:72a1 pointer appears
inline bool pointer_appears(Core& m) { m.come_back_to(0x72A4); m.cpu.a = 1; return call(m, 0x733F, 0x4ABF); }
// @70:7342 pointer's place
inline bool pointer_has_place(Core& m) { pointer_place(m); return call(m, 0x7357, 0x4F28); }
// @70:735a pointer's place, y
inline bool pointer_place_y(Core& m) { return call(m, 0x735A, 0x4F47); }
// @70:735d pointer's place, both
inline bool pointer_place_both(Core& m) { m.cpu.x = std::uint8_t(now(m)); return call(m, 0x735F, 0x4F66); }
inline bool pointer_looks(Core& m) {
    const int me = now(m), slot = m.get(0x272C + me), who = in_the_way(m, {slot, 8, 5, 0}); m.cpu.x = std::uint8_t(me);
    m.put(0x285C + me, who >= 5 && who < 13 ? who : 0xFF); m.spend(750); return rest(m, 0x72A7);
}
// @70:72a4 pointer: who is there
inline bool pointer_who(Core& m) { return pointer_looks(m); }
// @70:7366 pointer blinks
inline void blink(Core& m) { const int me = now(m), figure = m.get(at::task_figure + me); m.cpu.x = std::uint8_t(me); m.cpu.y = std::uint8_t(figure); m.bits(0x2CC1 + figure, 1, !(m.get(0x285C + me) & 0x80) && (m.get(at::frames) & 8)); m.spend(35); }
inline bool pointer_blinks(Core& m) { blink(m); return m.done(7); }
// @70:72aa pointer: buttons
inline bool pointer_buttons(Core& m) {
    const int me = now(m), slot = m.get(0x272C + me), pressed = m.get(0x222D); if (pressed & 4 || m.ram(memory::in_code(0x6F, orders::about)) == orders::asks_enemy) return false;
    blink(m);
    if (pressed & 1) { const int who = m.get(0x285C + me); m.put(0xE942 + slot, who); m.cpu.x = std::uint8_t(me); m.cpu.y = std::uint8_t(slot); return who & 0x80 ? sound(m, 0x7318, 6) : sound(m, 0x7311, 2); }
    if (pressed & 2) return sound(m, 0x7321, 3);
    const int way = m.get(0x421B + ((pressed | m.get(at::buttons)) >> 4)); if (way & 0x80) return rest(m, 0x72A7);
    m.put(0x2752 + me, way); const int who = in_the_way(m, {slot, way, 0, 0}); m.spend(700); if (who == 0xFF) return rest(m, 0x72A7);
    m.put(0xE817 + slot, m.get(0xE817 + slot) + m.get(0x41E7 + way)); m.put(0xE824 + slot, m.get(0xE824 + slot) + m.get(0x41F9 + way));
    m.put(0x27C4 + me, 4); m.cpu.x = std::uint8_t(me); return rest(m, 0x72E7);
}
// @70:72f0 pointer moves on
inline bool pointer_moves_on(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.add(0x27C4 + m.cpu.x, -1); if (m.get(0x27C4 + m.cpu.x)) return rest(m, 0x72E7); return pointer_looks(m); }
inline bool pointer_goes(Core& m, int answer) { m.push(answer); return call(m, 0x7327, 0x4AC6); }
// @70:7314 pointer: chosen
// @70:731b pointer: nobody there
inline bool pointer_chosen(Core& m) { return pointer_goes(m, 1); }
// @70:7324 pointer: back
inline bool pointer_back(Core& m) { return pointer_goes(m, 0xFF); }
// The member stood at the pointer's place all the time; now back.
// @70:732a pointer answers  ~6
inline bool pointer_answers(Core& m) { const int slot = m.get(0x272C + now(m)); m.put(0xE817 + slot, m.get(0x7330)); m.put(0xE824 + slot, m.get(0x7335)); m.cpu.a = m.pop(); m.cpu.x = std::uint8_t(now(m)); m.cpu.y = std::uint8_t(slot); return m.jump(0x4B6E, 45); }

// The arrow beside the panels shows whose turn it is.
// @70:7e7a arrow appears
inline bool arrow_appears(Core& m) { return other_bank(m, 0x7E7A, 0x6D); }
// @70:7e80 arrow's figure
inline bool arrow_figure(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(0x279E + m.cpu.x, 0); m.put(0x2778 + m.cpu.x, 0); m.cpu.a = 3; m.spend(20); return call(m, 0x7E88, 0x4ABF); }
// @70:7e8b arrow waits
inline bool arrow_waits(Core& m) { return rest(m, 0x7E8B); }
inline bool arrow_leaves(Core& m) { return call(m, 0x7ED7, 0x4AC6); }
// @70:7ed7 arrow leaves
inline bool arrow_is_leaving(Core& m) { return arrow_leaves(m); }
// @70:7e8e arrow at the end of a fight
inline bool arrow_ends(Core& m) {
    if (m.get(0x20AE) != 0xFF) return false;
    m.add(0x279E + m.cpu.x, 1); const int panel = m.get(0x2778 + m.cpu.x); m.spend(45); if (panel >= 5) return arrow_leaves(m);
    m.cpu.y = std::uint8_t(panel); m.cpu.a = std::uint8_t(panel); m.flag(pce::C, true); return other_bank(m, 0x7ED1, 0x6D);
}
// @70:7eda arrow has left
inline bool arrow_has_left(Core& m) { return m.jump(0x54E1, 4); }

// table made by tools/make_entries.py
inline constexpr LiveRoutine menu_live_table[] = {
    {"window for speech is open", 0x68, 0x4977, {0x60,0x48,0xDA,0x5A,0x20,0x69,0x48,0x2C}, kernel::live<nothing_more>},
    {"leaving was started", 0x69, 0x668C, {0x60,0x83,0xC0,0xF3,0xF0,0x06,0xAD,0x52}, kernel::live<nothing_more>},
    {"fight's own task was stopped", 0x69, 0x6431, {0x60,0xA9,0x7F,0xA2,0x0F,0x9D,0x0B,0x62}, kernel::live<nothing_more>},
    {"nothing to do here", 0x6A, 0x68B2, {0x60,0x62,0xC2,0xBE,0x26,0x32,0xB3,0xFF}, kernel::live<nothing_more>},
    {"empty lines were drawn", 0x6A, 0x7924, {0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x20}, kernel::live<nothing_more>, false, 6},
    {"name was printed", 0x6A, 0x777B, {0x60,0x48,0xA9,0x07,0x85,0x74,0x20,0x0A}, kernel::live<nothing_more>},
    {"choice has its place", 0x6D, 0x7791, {0x60,0x20,0x76,0x4A,0x9D,0x77,0xA7,0x77}, kernel::live<nothing_more>},
    {"text was shown", 0x6F, 0x6CE2, {0x2C,0xE6,0x6C,0x60,0x12,0x00,0x20,0x16}, kernel::live<nothing_more>},
    {"damage text was shown", 0x6F, 0x7E6C, {0x2C,0x70,0x7E,0x60,0x11,0xFF,0x00,0x20}, kernel::live<nothing_more>, false, 5},
    {"details stay", 0x69, 0x7C51, {0x60,0x20,0x69,0x48,0x2C,0x90,0x79,0xAC}, kernel::live<nothing_more>},
    {"defeat was looked at", 0x6F, 0x7DC3, {0x60,0x20,0x2E,0x66,0x90,0x0D,0x20,0x2E}, kernel::live<nothing_more>},
    {"message was shown", 0x6F, 0x6CDE, {0x60,0x20,0x0A,0x50,0x2C,0xE6,0x6C,0x60}, kernel::live<nothing_more>},
    {"members stand in formation", 0x6F, 0x6E19, {0x60,0x82,0xBD,0x0A,0xE8,0x10,0x07,0xC9}, kernel::live<nothing_more>},
    {"pointer has its place", 0x70, 0x7362, {0x60,0x4C,0xC6,0x4A,0xA6,0x2C,0xBC,0x8C}, kernel::live<nothing_more>},
    {"points were shown", 0x70, 0x7EF3, {0x60,0xA5,0xAE,0xC9,0x05,0xB0,0x0C,0xC2}, kernel::live<nothing_more>},
    {"level message was shown", 0x70, 0x6BA3, {0x60,0x44,0x55,0xA6,0x2D,0xAD,0x36,0x32}, kernel::live<nothing_more>},
    {"new cursor", 0x6D, 0x763C, {0x5A,0x48,0x20,0x33,0x4B,0x93,0x20,0x62}, kernel::live<new_cursor>},
    {"new cursor will answer", 0x6D, 0x7645, {0x20,0x61,0x4B,0x68,0x29,0x7F,0x3A,0x9D}, kernel::live<cursor_will_answer>},
    {"new cursor's first choice", 0x6D, 0x7648, {0x68,0x29,0x7F,0x3A,0x9D,0x52,0x27,0x9D}, kernel::live<cursor_starts_at>},
    {"cursor appears", 0x6D, 0x7662, {0x9C,0x33,0x26,0x62,0x20,0x5C,0x77,0xF7}, kernel::live<cursor_appears>},
    {"cursor can move", 0x6D, 0x7669, {0xF7,0x80,0xA6,0x2C,0xBD,0x52,0x27,0xAC}, kernel::live<cursor_moves>},
    {"cursor: chosen", 0x6D, 0x76A0, {0xA6,0x2C,0x1D,0x52,0x27,0x1A,0x8D,0xB8}, kernel::live<cursor_chosen>},
    {"cursor goes", 0x6D, 0x76AD, {0x77,0x80,0xA9,0x01,0x20,0x5C,0x77,0x20}, kernel::live<cursor_goes>},
    {"cursor is gone", 0x6D, 0x76B4, {0x20,0xC4,0x54,0xA9,0x00,0x4C,0x6E,0x4B}, kernel::live<cursor_is_gone>, false, 4},
    {"cursor answers", 0x6D, 0x76B7, {0xA9,0x00,0x4C,0x6E,0x4B,0x85,0x03,0xA6}, kernel::live<cursor_answers>, false, 1},
    {"cursor's figure", 0x6D, 0x7960, {0x8D,0x6D,0x79,0x20,0xC7,0x78,0xA9,0x10}, kernel::live<cursor_figure>},
    {"cursor's figure is made", 0x6D, 0x7966, {0xA9,0x10,0x20,0x52,0x4D,0x80,0x06,0x01}, kernel::live<cursor_figure_made>, false, 7},
    {"sign's figure", 0x6D, 0x797F, {0x8D,0x8C,0x79,0x20,0x20,0x79,0xA9,0x10}, kernel::live<sign_figure>},
    {"sign's figure is made", 0x6D, 0x7985, {0xA9,0x10,0x20,0x52,0x4D,0x80,0x06,0x01}, kernel::live<sign_figure_made>, false, 7},
    {"cursor has its figure", 0x6D, 0x796B, {0x80,0x06,0x01,0x81,0x00,0x00,0x00,0x00}, kernel::live<has_figure>, false, 2},
    {"sign has its figure", 0x6D, 0x798A, {0x80,0x06,0x01,0x81,0x00,0x00,0x00,0x00}, kernel::live<has_figure>, false, 2},
    {"cursor's figure goes", 0x6D, 0x7979, {0x20,0xA2,0x4B,0x4C,0xF4,0x78,0x8D,0x8C}, kernel::live<cursor_figure_goes>},
    {"cursor's pictures go", 0x6D, 0x797C, {0x4C,0xF4,0x78,0x8D,0x8C,0x79,0x20,0x20}, kernel::live<cursor_pictures_go>},
    {"sign's figure goes", 0x6D, 0x7998, {0x20,0xA2,0x4B,0x4C,0x4D,0x79,0x01,0x38}, kernel::live<sign_figure_goes>},
    {"sign's pictures go", 0x6D, 0x799B, {0x4C,0x4D,0x79,0x01,0x38,0x00,0x00,0xF8}, kernel::live<sign_pictures_go>},
    {"panel is lit", 0x6D, 0x7825, {0x90,0x07,0x80,0x0E,0xA6,0x2C,0xBC,0x2C}, kernel::live<panel_is_lit>},
    {"menu is closed", 0x6A, 0x6033, {0x47,0x80,0x9C,0x6F,0x34,0x20,0xC4,0x54}, kernel::live<menu_is_closed>},
    {"menu closes", 0x6A, 0x627A, {0x20,0x5D,0x48,0x2C,0xF1,0x71,0x20,0x2D}, kernel::live<menu_closes>},
    {"menu closes: stage", 0x6A, 0x6280, {0x20,0x2D,0x4A,0x4C,0x33,0x60,0x20,0xB1}, kernel::live<menu_closes_stage>},
    {"menu closes: done", 0x6A, 0x6283, {0x4C,0x33,0x60,0x20,0xB1,0x49,0xAD,0x64}, kernel::live<menu_closed>},
    {"menu opens: stage", 0x6A, 0x6286, {0x20,0xB1,0x49,0xAD,0x64,0x62,0x3A,0x0A}, kernel::live<menu_opens_stage>},
    {"list will answer", 0x6A, 0x6B6E, {0x4C,0x61,0x4B,0xAD,0x50,0x32,0xD0,0x05}, kernel::live<will_answer>},
    {"whose will answer", 0x6A, 0x7D00, {0x4C,0x61,0x4B,0xA9,0x06,0x20,0xCD,0x4A}, kernel::live<will_answer>},
    {"turn will answer", 0x6F, 0x63A2, {0x4C,0x61,0x4B,0xA6,0xAE,0xE0,0x05,0xB0}, kernel::live<will_answer>},
    {"formation will answer", 0x6F, 0x6CEE, {0x4C,0x61,0x4B,0xA9,0x0A,0x85,0x77,0xA9}, kernel::live<will_answer>},
    {"whose thing", 0x6A, 0x7CF7, {0x8D,0x09,0x7D,0x20,0x16,0x4B,0x2C,0x08}, kernel::live<whose>},
    {"whose: choose", 0x6A, 0x7D08, {0xA9,0x01,0x20,0xAA,0x4A,0xA9,0x03,0x9D}, kernel::live<whose_choose>, false, 1},
    {"wait there", 0x69, 0x68DF, {0x20,0xC4,0x54,0xA5,0xAD,0xD0,0xF9,0x20}, kernel::live<wait_1>},
    {"wait there too", 0x69, 0x694E, {0x20,0xC4,0x54,0xA5,0xAD,0xD0,0xF9,0x4C}, kernel::live<wait_2>},
    {"details wait for the next picture", 0x69, 0x7C3F, {0x20,0xC4,0x54,0x44,0x04,0xD0,0xAC,0x80}, kernel::live<wait_3>},
    {"whose: the panels light up", 0x6A, 0x7D0D, {0xA9,0x03,0x9D,0x9E,0x27,0x20,0xC4,0x54}, kernel::live<whose_panels>},
    {"info: nothing there", 0x6A, 0x7706, {0x20,0x0A,0x50,0x2C,0x66,0x7D,0x20,0x90}, kernel::live<info_nothing>},
    {"info: nothing there, close", 0x6A, 0x7709, {0x2C,0x66,0x7D,0x20,0x90,0x49,0x4C,0xDC}, kernel::live<info_close>},
    {"info: leave", 0x6A, 0x770F, {0x4C,0xDC,0x76,0x20,0x5D,0x48,0x2C,0xDC}, kernel::live<info_leave>},
    {"info: leave it", 0x6A, 0x76DC, {0x20,0x90,0x49,0xA9,0xFF,0x4C,0x6E,0x4B}, kernel::live<info_leave>},
    {"info: left", 0x6A, 0x76DF, {0xA9,0xFF,0x4C,0x6E,0x4B,0xEE,0x76,0xEA}, kernel::live<info_left>},
    {"info: which thing", 0x6A, 0x76CD, {0x20,0x0A,0x50,0x2C,0x56,0x7D,0xAD,0xAA}, kernel::live<info_which>},
    {"info: which thing, asked", 0x6A, 0x76D0, {0x2C,0x56,0x7D,0xAD,0xAA,0x76,0x3A,0x0A}, kernel::live<info_asked>},
    {"info: key items", 0x6A, 0x7712, {0x20,0x5D,0x48,0x2C,0xDC,0x6A,0xAD,0x50}, kernel::live<info_key_items>},
    {"info: are there any?", 0x6A, 0x7718, {0xAD,0x50,0x32,0xF0,0xE9,0x20,0xC4,0x54}, kernel::live<info_any>},
    {"info: this one", 0x6A, 0x772A, {0xA8,0xB9,0xD3,0xEB,0x8D,0x7D,0x32,0x44}, kernel::live<info_this>},
    {"empty lines", 0x6A, 0x790A, {0x20,0x0A,0x50,0x2C,0x98,0x7D,0xA5,0x79}, kernel::live<empty_lines>},
    {"empty lines, first one", 0x6A, 0x790D, {0x2C,0x98,0x7D,0xA5,0x79,0x3A,0x48,0x20}, kernel::live<first_empty_line>},
    {"empty lines, next one", 0x6A, 0x7917, {0x2C,0x9B,0x7D,0x68,0x3A,0xD0,0xF5,0x20}, kernel::live<next_empty_line>},
    {"empty lines, last one", 0x6A, 0x7921, {0x2C,0x9D,0x7D,0x60,0x00,0x00,0x00,0x00}, kernel::live<last_empty_line>, false, -1, -1, 4},
    {"name of the thing", 0x6A, 0x776C, {0xA9,0x01,0x85,0x73,0xA9,0x0B,0x85,0x74}, kernel::live<name_of_thing>},
    {"info: window", 0x6A, 0x7733, {0xA9,0x0A,0x85,0x77,0xA9,0x0A,0x85,0x78}, kernel::live<info_window>},
    {"info: picture", 0x6A, 0x7746, {0xA9,0x0D,0xA2,0x39,0x20,0x75,0x48,0x2C}, kernel::live<info_picture>},
    {"info: look at it", 0x6A, 0x7750, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<info_look>},
    {"info: seen enough?", 0x6A, 0x7753, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x75,0x48}, kernel::live<info_seen>},
    {"info: window closes", 0x6A, 0x775E, {0x20,0x90,0x49,0x4C,0xCD,0x76,0x48,0xA9}, kernel::live<info_window_closes>},
    {"info: another one", 0x6A, 0x7761, {0x4C,0xCD,0x76,0x48,0xA9,0x0B,0x85,0x74}, kernel::live<info_another>},
    {"party: formation begins", 0x6A, 0x7B3B, {0x20,0x7B,0x48,0x2C,0xE8,0x6C,0x20,0xC4}, kernel::live<formation_begins>},
    {"party: formation, wait", 0x6A, 0x7B41, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<formation_waits>},
    {"paper's colours", 0x6A, 0x72ED, {0xAD,0x45,0x73,0x60,0xA9,0x01,0x85,0xF7}, kernel::live<paper>},
    {"find a tile of the picture", 0x6C, 0x6153, {0x62,0x8D,0x60,0x61,0xA5,0x71,0x4A,0xAA}, kernel::live<find_tile>},
    {"result: yes", 0x6E, 0x639C, {0xA9,0x01,0x80,0x01,0x62,0x82,0x4C,0x83}, kernel::live<result_yes>},
    {"result: no", 0x6E, 0x63A0, {0x62,0x82,0x4C,0x83,0x64,0x20,0x97,0x64}, kernel::live<result_no>},
    {"command: will there be a fight?", 0x6E, 0x6B53, {0xB1,0x93,0x29,0x03,0x8D,0xA9,0x35,0xC8}, kernel::live<will_there_be_a_fight>},
    {"command: there will, or not", 0x6E, 0x6B63, {0xB0,0x06,0x20,0xA0,0x63,0x4C,0x57,0x64}, kernel::live<there_will>},
    {"command over, will there be a fight?", 0x6E, 0x6B68, {0x4C,0x57,0x64,0x20,0x9C,0x63,0x4C,0x57}, kernel::live<over_three>},
    {"command over, there will be a fight", 0x6E, 0x6B6E, {0x4C,0x57,0x64,0x20,0x7B,0x48,0x2C,0x05}, kernel::live<over_three>},
    {"command: music off", 0x6E, 0x6B25, {0x20,0x69,0x48,0x2C,0xAF,0x7A,0x4C,0x5D}, kernel::live<command_music_off>},
    {"command over, music off", 0x6E, 0x6B2B, {0x4C,0x5D,0x64,0xAD,0x75,0x32,0xAE,0x76}, kernel::live<over_two>},
    {"command: fight", 0x6E, 0x6B71, {0x20,0x7B,0x48,0x2C,0x05,0x60,0x4C,0x63}, kernel::live<command_fight>},
    {"command: shop's own", 0x6E, 0x6E21, {0x20,0x5D,0x48,0x2C,0xB2,0x68,0x4C,0x63}, kernel::live<command_shop>},
    {"command: fighters", 0x6E, 0x7A40, {0x20,0x81,0x48,0x2C,0xA4,0x6B,0x4C,0x63}, kernel::live<command_fighters>},
    {"command over, fight", 0x6E, 0x6B77, {0x4C,0x63,0x64,0xB1,0x93,0x20,0x84,0x4A}, kernel::live<over_one>},
    {"command over, shop's own", 0x6E, 0x6E27, {0x4C,0x63,0x64,0x82,0x38,0x44,0x10,0x44}, kernel::live<over_one>},
    {"command over, fighters", 0x6E, 0x7A46, {0x4C,0x63,0x64,0x44,0x2E,0x8D,0x7A,0x34}, kernel::live<over_one>},
    {"command: choose", 0x6E, 0x6BCC, {0xA9,0x01,0xA0,0x00,0x20,0xAA,0x4A,0x20}, kernel::live<command_choose>, false, 1,3},
    {"command: choose, wait", 0x6E, 0x6BD3, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<command_choose_wait>},
    {"shimmer: its task", 0x69, 0x77CC, {0xAE,0xC0,0x77,0x10,0x0A,0x20,0x33,0x4B}, kernel::live<shimmer_task>, false, 1},
    {"shimmer: its task runs", 0x69, 0x77D8, {0x8E,0xC0,0x77,0x60,0xA2,0x80,0x80,0x03}, kernel::live<shimmer_task_runs>},
    {"shimmer: of the map", 0x69, 0x77DC, {0xA2,0x80,0x80,0x03,0xAE,0xEC,0x2B,0xAC}, kernel::live<shimmer_of_map>},
    {"shimmer: of a figure", 0x69, 0x77E0, {0xAE,0xEC,0x2B,0xAC,0x89,0x32,0xC0,0x04}, kernel::live<shimmer_of_figure>},
    {"shimmer: all once more", 0x69, 0x77F9, {0x9C,0x92,0x32,0xC2,0x5A,0x44,0x08,0x7A}, kernel::live<shimmer_again>},
    {"shimmer", 0x69, 0x788C, {0xA5,0xAD,0xD0,0x2B,0x8F,0x83,0x28,0xBF}, kernel::live<shimmers>},
    {"speech: start the disc", 0x6E, 0x71E3, {0x20,0xD9,0x7E,0x68,0x85,0xF9,0x68,0x85}, kernel::live<speech_starts>},
    {"ground of a fight is drawn", 0x69, 0x6654, {0x62,0x48,0x48,0x20,0xCB,0x4D,0x62,0x20}, kernel::live<ground>},
    {"ground of a fight", 0x69, 0x663D, {0xAD,0xAC,0x35,0x85,0x46,0xAD,0xAD,0x35}, kernel::live<ground_place>},
    {"leave the area", 0x69, 0x6683, {0xC7,0x82,0x20,0x33,0x4B,0x93,0x20,0x8D}, kernel::live<leave_area>},
    {"fight's own task stops", 0x69, 0x642F, {0x44,0x16,0x60,0xA9,0x7F,0xA2,0x0F,0x9D}, kernel::live<own_task_stops>, false, 4},
    {"fight's own task has stopped", 0x69, 0x644E, {0xA9,0xFF,0x8D,0x48,0x64,0x60,0xA5,0x87}, kernel::live<own_task_has_stopped>},
    {"fight: figures go", 0x6F, 0x606E, {0xA9,0x29,0x20,0x75,0x48,0x2C,0x69,0x79}, kernel::live<fight_figures_go>},
    {"fight: wait for that", 0x6F, 0x6076, {0x20,0xC4,0x54,0xA9,0x0E,0xA2,0x29,0x20}, kernel::live<fight_wait>},
    {"fight: scripts", 0x6F, 0x6079, {0xA9,0x0E,0xA2,0x29,0x20,0x75,0x48,0x2C}, kernel::live<fight_scripts>},
    {"fight: field is emptied", 0x6F, 0x6083, {0x20,0x57,0x48,0x2C,0x2F,0x64,0xAD,0xB5}, kernel::live<fight_field>},
    {"fight: how many", 0x6F, 0x60A3, {0x20,0x46,0x62,0xAD,0x40,0x26,0x20,0x75}, kernel::live<fight_how_many>},
    {"fight: its scripts", 0x6F, 0x60A6, {0xAD,0x40,0x26,0x20,0x75,0x48,0x2C,0x2A}, kernel::live<fight_own_scripts>},
    {"fight: load them", 0x6F, 0x60AF, {0xA9,0x01,0x20,0x75,0x48,0x2C,0x63,0x79}, kernel::live<fight_load>},
    {"fight: wait for the enemies", 0x6F, 0x60B7, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<fight_wait_enemies>},
    {"fight: party", 0x6F, 0x60BF, {0x20,0x8D,0x62,0x20,0x81,0x48,0x2C,0x64}, kernel::live<fight_party>},
    {"fight: party's numbers", 0x6F, 0x60C2, {0x20,0x81,0x48,0x2C,0x64,0x68,0xAD,0x40}, kernel::live<fight_party_numbers>},
    {"fight: scripts again", 0x6F, 0x60C8, {0xAD,0x40,0x26,0x20,0x75,0x48,0x2C,0x2A}, kernel::live<fight_scripts_again>},
    {"fight: enemies", 0x6F, 0x60D1, {0x20,0xD2,0x62,0x20,0xC4,0x54,0x20,0x5D}, kernel::live<fight_enemies>},
    {"fight: wait once", 0x6F, 0x60D4, {0x20,0xC4,0x54,0x20,0x5D,0x48,0x2C,0xFB}, kernel::live<fight_wait_once>},
    {"fight: ground is drawn", 0x6F, 0x60F3, {0x20,0x57,0x48,0x2C,0x3D,0x66,0xA9,0x0A}, kernel::live<fight_ground>},
    {"fight: colours", 0x6F, 0x6115, {0xA9,0x02,0x8D,0x1F,0x22,0x20,0x94,0x41}, kernel::live<fight_colours>},
    {"fight: light", 0x6F, 0x611D, {0x20,0x57,0x48,0x2C,0x75,0x6C,0xF7,0xF3}, kernel::live<fight_light>},
    {"fight: first of all", 0x6F, 0x612A, {0x20,0x81,0x48,0x2C,0x12,0x69,0x20,0x81}, kernel::live<fight_first>},
    {"fight: whose turn", 0x6F, 0x6130, {0x20,0x81,0x48,0x2C,0x76,0x69,0x20,0x9C}, kernel::live<fight_whose_turn>},
    {"fight: turn", 0x6F, 0x6136, {0x20,0x9C,0x63,0x20,0xC4,0x54,0xBD,0x24}, kernel::live<fight_turn>},
    {"fight: turn goes on", 0x6F, 0x6139, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<fight_turn_goes_on>},
    {"turn is a task", 0x6F, 0x639C, {0x20,0x16,0x4B,0x2C,0xA5,0x63,0x4C,0x61}, kernel::live<turn_task>},
    {"turn is over", 0x6F, 0x640B, {0x4C,0x6C,0x4B,0xA6,0xAE,0xE0,0x05,0xB0}, kernel::live<turn_is_over>},
    {"fight over: everybody goes", 0x6F, 0x6148, {0x48,0xA0,0xFF,0x84,0xAE,0x20,0x81,0x48}, kernel::live<everybody_goes>},
    {"fight over: how", 0x6F, 0x6153, {0x68,0xC9,0x01,0xD0,0x03,0x4C,0xE1,0x61}, kernel::live<fight_ended_how>},
    {"all fighters leave", 0x70, 0x67BC, {0xC2,0x8C,0x25,0x32,0xB9,0x4A,0xEB,0x30}, kernel::live<all_leave>},
    {"all fighters leave, first", 0x70, 0x67BD, {0x8C,0x25,0x32,0xB9,0x4A,0xEB,0x30,0x06}, kernel::live<first_leaves>},
    {"all fighters leave, next", 0x70, 0x67CB, {0xAC,0x25,0x32,0xC8,0xC0,0x0D,0x90,0xEA}, kernel::live<another_leaves>},
    {"lost: music", 0x6F, 0x615F, {0xA9,0x0F,0x20,0x69,0x48,0x2C,0x86,0x7A}, kernel::live<lost_music>},
    {"lost: message", 0x6F, 0x6167, {0xC2,0xAD,0x0A,0xE8,0xD0,0x01,0xC8,0xA9}, kernel::live<lost_message>},
    {"back: party", 0x6F, 0x61A6, {0x20,0x81,0x48,0x2C,0xBB,0x69,0x20,0x57}, kernel::live<back_party>},
    {"back: dark", 0x6F, 0x61AC, {0x20,0x57,0x48,0x2C,0x71,0x6C,0x62,0x20}, kernel::live<back_dark>},
    {"back: transition", 0x6F, 0x61B2, {0x62,0x20,0x57,0x48,0x2C,0x44,0x68,0x20}, kernel::live<back_transition>},
    {"back: wait", 0x6F, 0x61B9, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<back_wait>},
    {"back: is it dark?", 0x6F, 0x61BC, {0xBD,0x24,0x2A,0xF0,0xF8,0x77,0xF3,0x67}, kernel::live<back_is_dark>},
    {"back: panels", 0x6F, 0x61C8, {0x20,0x5D,0x48,0x2C,0xF1,0x71,0x20,0x47}, kernel::live<back_panels>},
    {"back: pictures", 0x6F, 0x61CE, {0x20,0x47,0x63,0xA9,0x02,0x8D,0x52,0x32}, kernel::live<given_back>},
    {"pictures all given back?", 0x6F, 0x6347, {0xAD,0x01,0x60,0xCD,0xB5,0x30,0xD0,0x06}, kernel::live<given_back>},
    {"back: next area", 0x6F, 0x61D1, {0xA9,0x02,0x8D,0x52,0x32,0x20,0x57,0x48}, kernel::live<back_area>},
    {"back: fight is over", 0x6F, 0x61DC, {0x07,0x83,0x4C,0xE1,0x54,0x20,0x81,0x48}, kernel::live<fight_is_over>},
    {"won: gold and experience", 0x6F, 0x61E1, {0x20,0x81,0x48,0x2C,0x06,0x68,0x20,0x81}, kernel::live<won>},
    {"won: shares", 0x6F, 0x61E7, {0x20,0x81,0x48,0x2C,0x2D,0x68,0x20,0x81}, kernel::live<won_shares>},
    {"won: music", 0x6F, 0x6213, {0xA9,0xA3,0x20,0x69,0x48,0x2C,0x86,0x7A}, kernel::live<won_music>},
    {"won: message", 0x6F, 0x621B, {0xA9,0x01,0x20,0xD7,0x6C,0x20,0x90,0x49}, kernel::live<won_message>},
    {"member enters", 0x6F, 0x62B2, {0xA9,0x0E,0xA2,0x43,0x20,0x75,0x48,0x2C}, kernel::live<member_enters>},
    {"enemy enters", 0x6F, 0x62FE, {0xA9,0x28,0x20,0x75,0x48,0x2C,0x69,0x79}, kernel::live<enemy_enters>},
    {"recovers: message", 0x70, 0x69E3, {0xAC,0x25,0x32,0xA9,0x42,0x20,0x7B,0x48}, kernel::live<recovers>},
    {"message", 0x6F, 0x6CD7, {0x82,0x20,0x87,0x48,0x2C,0x80,0x70,0x60}, kernel::live<message_by_number>},
    {"message: its text", 0x71, 0x7080, {0xDA,0xA2,0x90,0x86,0x7C,0xA2,0x70,0x86}, kernel::live<message_text>},
    {"message begins", 0x71, 0x708C, {0x68,0x4C,0x4D,0x50,0x18,0x84,0x85,0x98}, kernel::live<message_begins>},
    {"fight's menu: its text", 0x6F, 0x6BCF, {0xA9,0x03,0x4C,0xD7,0x6C,0x43,0x2F,0xFE}, kernel::live<fight_menu_text>},
    {"formation: text", 0x6F, 0x6CDF, {0x20,0x0A,0x50,0x2C,0xE6,0x6C,0x60,0x12}, kernel::live<formation_text>},
    {"damage in the window", 0x6F, 0x7E66, {0x8D,0x71,0x7E,0x20,0x0A,0x50,0x2C,0x70}, kernel::live<damage_text>},
    {"show text here, by whom", 0x68, 0x5006, {0xAD,0x2B,0x32,0x89,0x62,0x5A,0x48,0xBA}, kernel::live<text_by_whom>},
    {"level message", 0x70, 0x6B97, {0x82,0x80,0x03,0xAE,0x2B,0x32,0x20,0x87}, kernel::live<level_message>},
    {"level: a line", 0x70, 0x6A49, {0x20,0x06,0x50,0x2C,0x95,0x6B,0xAC,0x25}, kernel::live<level_text>},
    {"level: a line was shown", 0x70, 0x6A4C, {0x2C,0x95,0x6B,0xAC,0x25,0x32,0xB9,0x5B}, kernel::live<level_text_shown>},
    {"level: another line was shown", 0x70, 0x6B42, {0x2C,0x95,0x6B,0xAE,0x25,0x32,0xFE,0xB3}, kernel::live<level_text_2_shown>},
    {"level: intelligence", 0x70, 0x6A6B, {0xA9,0x09,0x20,0x97,0x6B,0xAC,0x25,0x32}, kernel::live<level_1>},
    {"level: attack", 0x70, 0x6A8C, {0xA9,0x0A,0x20,0x97,0x6B,0xAC,0x25,0x32}, kernel::live<level_2>},
    {"level: defense", 0x70, 0x6AAD, {0xA9,0x0B,0x20,0x97,0x6B,0xAC,0x25,0x32}, kernel::live<level_3>},
    {"level: HP", 0x70, 0x6B0F, {0xA9,0x0C,0x20,0x97,0x6B,0xAC,0x25,0x32}, kernel::live<level_4>},
    {"level: agility", 0x70, 0x6B30, {0xA9,0x0D,0x20,0x97,0x6B,0xAE,0x25,0x32}, kernel::live<level_5>},
    {"level: another line", 0x70, 0x6B3F, {0x20,0x06,0x50,0x2C,0x95,0x6B,0xAE,0x25}, kernel::live<level_text_2>},
    {"level: action point", 0x70, 0x6B4B, {0xA9,0x0E,0x20,0x97,0x6B,0x67,0x82,0x20}, kernel::live<level_6>},
    {"level: end", 0x70, 0x6B50, {0x67,0x82,0x20,0x06,0x50,0x2C,0x95,0x6B}, kernel::live<level_text_3>},
    {"level: next one", 0x70, 0x6B55, {0x2C,0x95,0x6B,0x4C,0x14,0x6A,0x02,0x03}, kernel::live<level_next>},
    {"stand with frame 3", 0x6F, 0x638F, {0xA9,0x03,0x80,0x02,0xA9,0x01,0xBE,0x4A}, kernel::live<figure_still>},
    {"figure can walk", 0x6F, 0x6393, {0xA9,0x01,0xBE,0x4A,0xEB,0x9D,0xEA,0x27}, kernel::live<figure_walks>},
    {"player's turn goes on", 0x6F, 0x6492, {0x4C,0x39,0x64,0xA4,0xAE,0xBE,0x4A,0xEB}, kernel::live<turn_goes_on>},
    {"player opens the menu", 0x6F, 0x64B8, {0x20,0x03,0x6A,0x4C,0xCB,0x64,0xAD,0xB1}, kernel::live<open_fight_menu>},
    {"member's turn", 0x6F, 0x64CB, {0x20,0xC3,0x64,0xAD,0xB1,0x35,0xD0,0x03}, kernel::live<members_turn>},
    {"fight's menu", 0x6F, 0x6A03, {0x68,0x18,0x69,0x01,0x8D,0x44,0x6A,0x68}, kernel::live<fight_menu>},
    {"fight's menu: message", 0x6F, 0x6A15, {0x20,0xBE,0x64,0x20,0xCF,0x6B,0xA9,0x01}, kernel::live<fight_menu_message>, false, 7},
    {"fight's menu: choose", 0x6F, 0x6A1B, {0xA9,0x01,0xA0,0x02,0x20,0xAA,0x4A,0x20}, kernel::live<fight_menu_choose>, false, 1},
    {"fight's menu: wait", 0x6F, 0x6A22, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<fight_menu_wait>},
    {"fight's menu: chosen", 0x6F, 0x6A2A, {0x8D,0x1C,0x6A,0x30,0x05,0x0A,0xAA,0x7C}, kernel::live<fight_menu_chosen>},
    {"fight's menu closes", 0x6F, 0x6A3D, {0x20,0x69,0x48,0x2C,0x77,0x66,0x4C,0x00}, kernel::live<fight_menu_closes>, false, 7},
    {"fight's menu: go back", 0x6F, 0x6A43, {0x4C,0x00,0x00,0xA7,0x6A,0x4E,0x6A,0x5B}, kernel::live<fight_menu_back>, false, 1,2},
    {"menu was left", 0x6F, 0x64BB, {0x4C,0xCB,0x64,0xAD,0xB1,0x35,0x80,0x07}, kernel::live<menu_was_left>},
    {"menu was left there", 0x6F, 0x64DF, {0x80,0xEA,0x20,0x7B,0x66,0xA6,0xAE,0xB3}, kernel::live<menu_was_left>},
    {"order: move", 0x6F, 0x6A4E, {0xAD,0xB1,0x35,0xC9,0x02,0x90,0x48,0xA5}, kernel::live<order>},
    {"order: too few points", 0x6F, 0x6AA2, {0x4C,0x1B,0x6A,0x01,0x01,0xA5,0xAE,0x8D}, kernel::live<order_too_few>, false, 3,4},
    {"order: whose", 0x6F, 0x6A6D, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<order_whose>},
    {"order: this one", 0x6F, 0x6A70, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x1F,0x8D}, kernel::live<order_this>},
    {"order: this one is it", 0x6F, 0x6A75, {0x30,0x1F,0x8D,0x66,0x6A,0xA8,0xB9,0x25}, kernel::live<order_this_is_it>},
    {"order: whereto", 0x6F, 0x6A87, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<order_whereto>},
    {"order: there", 0x6F, 0x6A8A, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x05,0xA9}, kernel::live<order_there>},
    {"order: there it is", 0x6F, 0x6A8F, {0x30,0x05,0xA9,0x02,0x20,0x76,0x7D,0xA9}, kernel::live<order_there_it_is>},
    {"order: done", 0x6F, 0x6A96, {0xA9,0x00,0x85,0xAE,0x4C,0x15,0x6A,0xA9}, kernel::live<order_done>, false, 1},
    {"item: whose", 0x6F, 0x6AA7, {0xA5,0xAE,0x8D,0x1E,0x6B,0xA9,0x80,0x85}, kernel::live<item_whose>},
    {"item: whose, again", 0x6F, 0x6AB0, {0xA9,0x01,0x20,0x5D,0x48,0x2C,0xF7,0x7C}, kernel::live<item_whose_again>, false, 1},
    {"item: whose, wait", 0x6F, 0x6AB8, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<item_whose_wait>},
    {"item: this one's", 0x6F, 0x6ABB, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0xB1,0x6A}, kernel::live<item_this>},
    {"item: this one it is", 0x6F, 0x6AC0, {0x8D,0xB1,0x6A,0x30,0x58,0x3A,0x8D,0x23}, kernel::live<item_this_it_is>},
    {"item: they can't", 0x6F, 0x6ADC, {0x80,0xD2,0xA9,0x10,0x20,0x5D,0x48,0x2C}, kernel::live<item_cannot>},
    {"item: which, wait", 0x6F, 0x6AE6, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<item_which_wait>},
    {"item: which", 0x6F, 0x6AE9, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x02,0x80}, kernel::live<item_which>},
    {"item: which one", 0x6F, 0x6AEE, {0x10,0x02,0x80,0xBE,0x3A,0x8D,0xFE,0x6A}, kernel::live<item_which_one>},
    {"item: not this one", 0x6F, 0x6B1D, {0xA9,0x00,0x85,0xAE,0x4C,0x1B,0x6A,0xBD}, kernel::live<item_not>, false, 1},
    {"item: was it used?", 0x6F, 0x6B38, {0xB0,0xE3,0xA0,0x00,0x20,0x75,0x48,0x2C}, kernel::live<item_used>, false, 3},
    {"item: it is gone", 0x6F, 0x6B42, {0xAD,0x1E,0x6B,0x85,0xAE,0xAD,0xB1,0x35}, kernel::live<item_gone>},
    {"pass", 0x6F, 0x6B55, {0x9C,0xB1,0x35,0x4C,0x3D,0x6A,0x9C,0xB1}, kernel::live<pass>},
    {"defeated one leaves", 0x6F, 0x7DB1, {0xA4,0xAF,0x20,0x81,0x48,0x2C,0xEA,0x6C}, kernel::live<defeated_leaves>},
    {"defeated one: message", 0x6F, 0x7DB9, {0x62,0x20,0x66,0x7E,0x20,0x81,0x48,0x2C}, kernel::live<defeated_message>},
    {"defeated one: is it over?", 0x6F, 0x7DBD, {0x20,0x81,0x48,0x2C,0xD4,0x67,0x60,0x20}, kernel::live<defeated_over>},
    {"who is at the pointer", 0x6F, 0x6C28, {0xA9,0x05,0x8D,0x82,0x6C,0x9C,0x66,0x6C}, kernel::live<who_is_there>},
    {"room for a step in the formation", 0x6F, 0x6C34, {0xA2,0x0B,0x8E,0x66,0x6C,0x80,0x03,0x9C}, kernel::live<room_in_formation>},
    {"formation", 0x6F, 0x6CE8, {0x20,0x16,0x4B,0x2C,0xF1,0x6C,0x4C,0x61}, kernel::live<formation>},
    {"formation: window", 0x6F, 0x6CF1, {0xA9,0x0A,0x85,0x77,0xA9,0x0C,0x85,0x78}, kernel::live<formation_window>},
    {"formation: members", 0x6F, 0x6D04, {0x20,0xC8,0x6D,0x20,0xB8,0x6D,0x20,0xC4}, kernel::live<formation_members>},
    {"formation: member stands", 0x6F, 0x6DF4, {0xAC,0x25,0x32,0xBE,0x4A,0xEB,0xBC,0x8C}, kernel::live<formation_member_stands>},
    {"formation: no enemies", 0x6F, 0x6D07, {0x20,0xB8,0x6D,0x20,0xC4,0x54,0x20,0x57}, kernel::live<formation_no_enemies>},
    {"formation: light", 0x6F, 0x6D0D, {0x20,0x57,0x48,0x2C,0x75,0x6C,0x9C,0xBB}, kernel::live<formation_light>},
    {"formation: first member", 0x6F, 0x6D13, {0x9C,0xBB,0x35,0x9C,0xB0,0x35,0x9C,0xB6}, kernel::live<formation_first>},
    {"formation: wait", 0x6F, 0x6D1F, {0x20,0xC4,0x54,0xAD,0x34,0x26,0x0D,0xBB}, kernel::live<formation_wait>},
    {"formation: buttons", 0x6F, 0x6D22, {0xAD,0x34,0x26,0x0D,0xBB,0x35,0x8D,0xBB}, kernel::live<formation_buttons>},
    {"formation: button I", 0x6F, 0x6D67, {0x20,0x95,0x6D,0xEE,0xB0,0x35,0xA9,0x02}, kernel::live<formation_forward>},
    {"formation: button II", 0x6F, 0x6D74, {0x20,0x95,0x6D,0xCE,0xB0,0x35,0xA9,0x03}, kernel::live<formation_back>},
    {"formation: next member", 0x6F, 0x6D72, {0x80,0x0B,0x20,0x95,0x6D,0xCE,0xB0,0x35}, kernel::live<formation_next>},
    {"formation: member before", 0x6F, 0x6D7F, {0xAD,0xB0,0x35,0xC9,0x05,0x90,0x96,0x20}, kernel::live<formation_next>},
    {"formation: done", 0x6F, 0x6D8C, {0x20,0x1A,0x6E,0x20,0x90,0x49,0x4C,0x6C}, kernel::live<formation_done>},
    {"formation: over", 0x6F, 0x6D92, {0x4C,0x6C,0x4B,0xA4,0xAE,0x20,0x8F,0x63}, kernel::live<formation_over>},
    {"fighter stands still", 0x70, 0x6D1F, {0xBD,0x52,0x27,0x10,0x01,0x60,0xC9,0x08}, kernel::live<stands_still>},
    {"fighter's next picture", 0x70, 0x6E47, {0xBD,0x10,0x28,0x89,0x03,0xD0,0x15,0x29}, kernel::live<same_picture>},
    {"fighter's picture", 0x70, 0x6E42, {0xD0,0x1F,0xFE,0x10,0x28,0xBD,0x10,0x28}, kernel::live<fighters_picture>},
    {"fades away, wait", 0x70, 0x71EC, {0xA9,0x03,0x20,0xBF,0x54,0x20,0xC0,0x70}, kernel::live<fades>, false, 1},
    {"order's pointer", 0x70, 0x7285, {0x20,0x16,0x4B,0x2C,0xA1,0x72,0xAD,0x25}, kernel::live<order_pointer>},
    {"order's pointer, for whom", 0x70, 0x728B, {0xAD,0x25,0x32,0x9D,0x2C,0x27,0xA8,0xB9}, kernel::live<order_pointer_whom>},
    {"pointer appears", 0x70, 0x72A1, {0x20,0x3D,0x73,0x20,0x88,0x73,0x20,0xC4}, kernel::live<pointer_appears>},
    {"pointer's place", 0x70, 0x7342, {0xA6,0x2C,0xBC,0x2C,0x27,0xB9,0x17,0xE8}, kernel::live<pointer_has_place>},
    {"pointer's place, y", 0x70, 0x735A, {0x20,0x47,0x4F,0xA6,0x2C,0x20,0x66,0x4F}, kernel::live<pointer_place_y>},
    {"pointer's place, both", 0x70, 0x735D, {0xA6,0x2C,0x20,0x66,0x4F,0x60,0x4C,0xC6}, kernel::live<pointer_place_both>},
    {"pointer: who is there", 0x70, 0x72A4, {0x20,0x88,0x73,0x20,0xC4,0x54,0x20,0x66}, kernel::live<pointer_who>},
    {"pointer blinks", 0x70, 0x7366, {0xA6,0x2C,0xBC,0x8C,0x29,0xBD,0x5C,0x28}, kernel::live<pointer_blinks>},
    {"pointer: buttons", 0x70, 0x72AA, {0x20,0x66,0x73,0xAD,0x2D,0x22,0x89,0x04}, kernel::live<pointer_buttons>},
    {"pointer moves on", 0x70, 0x72F0, {0xDE,0xC4,0x27,0xD0,0xF2,0x80,0xAD,0x20}, kernel::live<pointer_moves_on>},
    {"pointer: chosen", 0x70, 0x7314, {0x80,0x05,0xA9,0x06,0x20,0xCD,0x4A,0xA9}, kernel::live<pointer_chosen>},
    {"pointer: nobody there", 0x70, 0x731B, {0xA9,0x01,0x80,0x07,0xA9,0x03,0x20,0xCD}, kernel::live<pointer_chosen>},
    {"pointer: back", 0x70, 0x7324, {0xA9,0xFF,0x48,0x20,0x63,0x73,0xA6,0x2C}, kernel::live<pointer_back>},
    {"pointer answers", 0x70, 0x732A, {0xA6,0x2C,0xBC,0x2C,0x27,0xA9,0x00,0x99}, kernel::live<pointer_answers>, false, 6},
    {"arrow appears", 0x70, 0x7E7A, {0x20,0x6F,0x48,0x2C,0x16,0x78,0xA6,0x2C}, kernel::live<arrow_appears>},
    {"arrow's figure", 0x70, 0x7E80, {0xA6,0x2C,0x9E,0x9E,0x27,0x9E,0x78,0x27}, kernel::live<arrow_figure>},
    {"arrow waits", 0x70, 0x7E8B, {0x20,0xC4,0x54,0xFE,0x9E,0x27,0x44,0x61}, kernel::live<arrow_waits>},
    {"arrow leaves", 0x70, 0x7ED7, {0x20,0x84,0x7F,0x4C,0xE1,0x54,0xAD,0xB1}, kernel::live<arrow_is_leaving>},
    {"arrow at the end of a fight", 0x70, 0x7E8E, {0xFE,0x9E,0x27,0x44,0x61,0xC9,0xFF,0xF0}, kernel::live<arrow_ends>},
    {"arrow has left", 0x70, 0x7EDA, {0x4C,0xE1,0x54,0xAD,0xB1,0x35,0xA0,0x0A}, kernel::live<arrow_has_left>},
};

} // namespace ed::links
