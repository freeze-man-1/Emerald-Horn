// The small pieces between the big routines: calling one thing after another,
// putting numbers where the next one wants them, waiting for an answer.
//
// The original jumps into the middle of its routines whenever something it called
// comes back, so a routine that calls three others has four entries here. The line
// above a function, "@bank:address name", is where it belongs; tools/make_entries.py
// makes the table at the end of it.
#pragma once
#include "settings.hpp"
#include "direction_routines.hpp"
#include "kernel_routines.hpp"
#include "letter_routines.hpp"

namespace ed::links {
using kernel::Core; namespace at = kernel::at;

// What the original does with JSR. `from` is the address of the call, `to` what is called.
inline bool call(Core& m, int from, int to, unsigned cycles = 12) { m.come_back_to(from + 3); return m.jump(to, cycles); }
// The same for a routine in another bank and for the System Card: the address follows the call.
// The same for a call in two bytes (BSR): it comes back one byte earlier.
inline bool short_call(Core& m, int from, int to, int cycles = 8) { return call(m, from - 1, to, cycles); }
inline bool other_bank(Core& m, int from, int bank) { m.come_back_to(from + 3); return kernel::call_bank(m, bank); }
inline bool card(Core& m, int from) { m.come_back_to(from + 3); return kernel::call_card<false>(m); }
inline bool rest(Core& m, int from) { return call(m, from, 0x54C4); }
inline int now(Core& m) { return m.get(at::this_task); }
// Runs one of the kernel's routines here and now, as a part of ours.
template <class F> void here(Core& m, F f) { const auto pc = m.cpu.pc; m.come_back_to(pc); f(m); m.cpu.pc = pc; }

// @68:49d7 nothing more to do
// @68:4ab0 back from drawing the pointer
// @68:4ac5 back from the figures' curtain
// @68:4acc back from the figures' curtain, end
// @68:4ad3 back from sound
// @68:4b15 back from bank 69
// @69:67aa room was made
// @6c:7aa0 music stops
// @6c:7ac4 disc stops
// @6d:668d figure is drawn
// @6d:6846 leader stands
// @6d:6e28 idle for now
// @6e:6b52 music begins
// @6e:7c00 portrait is there
// @69:6783 disc fades
// @73:6015 area has no program
// @f8:3ba0 files are read
// @f8:3bf0 disc plays
// @f8:3daf track plays
inline bool nothing(Core& m) { return m.done(7); }

// ---------------------------------------------------------------- pieces of a page of picture memory (68:4353)

// Figures that are drawn into the background need pictures of one to eight tiles.
// A page has room for eight pieces, and every kind of piece has its own places in it.
// The page's address and the place in it go to $70 and $6f.
struct Piece { int place = 0, page = 0; };
inline int new_page(Core& m) {
    m.bits(0x2082, 2, true); directions::Loaded stage(directions::game(m)); const auto page = stage.tiles.take(2, 0x10, true);
    if (page) directions::keep(m, stage);
    m.bits(0x2082, 2, false); return page.value_or(0);
}
inline std::optional<Piece> take_piece(Core& m, int kind) {
    constexpr int pages = 0x30B7, used = 0x30C7, count = 0x30D7, sizes = 0x43D1, bits = 0x4382, low = 0x4396, high = 0x43AA;
    const int before = m.get(count), size = m.get(sizes + kind); m.put(count, before + size); if (before + size > 0xFF) m.add(count, 1);
    if (kind == 5) { const int page = new_page(m); m.put(0x2070, page); m.put(0x206F, 0); return Piece{0, page}; }      // a whole page
    struct Way { int first; std::array<std::uint8_t, 8> masks; int ways; };
    static constexpr Way kinds[] = {{0, {1, 2, 4, 8, 16, 32, 64, 128}, 8}, {8, {0x03, 0x0C, 0x30, 0xC0}, 4}, {12, {0x05, 0x0A, 0x50, 0xA0}, 4}, {16, {0x0F, 0xF0}, 2}, {18, {0x55, 0xAA}, 2}};
    const auto& way = kinds[kind == 6 ? 2 : kind];
    for (int i = 0; i < 16; ++i) {
        int found = -1;
        if (!m.get(pages + i)) { m.put(pages + i, new_page(m)); m.put(used + i, 0); found = 0; }
        else for (int k = 0; k < way.ways && found < 0; ++k) if (!(m.get(used + i) & way.masks[std::size_t(k)])) found = k;
        if (found < 0) continue;
        const int place = way.first + found; m.put(used + i, m.get(used + i) | m.get(bits + place));
        const Piece piece{m.get(low + place), (m.get(pages + i) + m.get(high + place)) & 0xFF}; m.put(0x2070, piece.page); m.put(0x206F, piece.place);
        m.cpu.x = std::uint8_t(i); m.cpu.y = std::uint8_t(place); return piece;
    }
    return std::nullopt;                                             // the original stops the game here
}
// @68:4353 piece of a page
inline bool piece_of_a_page(Core& m) { const auto piece = take_piece(m, m.cpu.a); if (!piece) return false; m.flag(pce::C, false); return m.done(250, piece->place); }

// ---------------------------------------------------------------- windows for what is said (68:4930)

inline void place_for_speech(Core& m) { const bool beside_panels = m.get(0x2080) & 0x20; m.put(0x2077, beside_panels ? 10 : 1); m.put(0x2079, beside_panels ? 22 : 30); m.put(0x2078, 19); m.put(0x207A, 9); }
// @68:4930 window for speech
inline bool speech_window(Core& m) {
    if (m.get(0x3121)) return m.done(15, m.get(0x3121));
    place_for_speech(m); m.cpu.x = m.get(0x2FEF); m.spend(60); return other_bank(m, 0x493A, 0x6D);
}
// @68:4940 window for speech, above or below
inline bool speech_window_place(Core& m) { if (m.get(0x2064) >= 0x11) m.put(0x2078, 2); m.cpu.a = 2; m.spend(20); return call(m, 0x494A, 0x4985); }
// @68:494d window for speech, sound
inline bool speech_window_sound(Core& m) { m.cpu.a = 4; return m.jump(0x4ACD, 9); }
// @68:496d window for speech below
inline bool speech_window_below(Core& m) { if (m.get(0x3121)) return m.done(15, m.get(0x3121)); place_for_speech(m); return m.jump(0x4985, 60); }
inline void keep_registers(Core& m) { m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); }
// @68:4978 open window
inline bool open_window(Core& m) { keep_registers(m); m.spend(9); return other_bank(m, 0x497B, 0x6C); }
// @68:4981 window is there
// @68:499e window is gone
inline bool registers_back(Core& m) { m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.result(m.pop()); return m.done(25); }
// @68:4985 open window with a margin
inline bool open_with_margin(Core& m) { return call(m, 0x4985, 0x4978); }
// @68:4988 window's margin
inline bool window_margin(Core& m) { m.put(0x311B, 2); m.put(0x2073, 2); return m.done(18, 2); }
// @68:4990 close window
inline bool close_window(Core& m) { keep_registers(m); if (!m.get(0x3121)) return registers_back(m); m.spend(15); return other_bank(m, 0x4998, 0x6C); }
inline constexpr int keep_open = 0x49AD;                             // how many windows stay
inline bool close_next(Core& m) { const int open = m.get(0x3121), stay = m.get(keep_open); if (open != stay) return call(m, 0x49A6, 0x4990, 20); m.flag(pce::C, true); m.flag(pce::Z, true); m.flag(pce::N, false); m.cpu.a = std::uint8_t(open); return m.done(18); }
// @68:49a9 close next window
inline bool one_more_window(Core& m) { return close_next(m); }
// @68:49a0 close all windows
inline bool close_all(Core& m) { m.put(keep_open, 0); m.spend(10); return close_next(m); }

// ---------------------------------------------------------------- the stage goes dark for the menu, and comes back

// @68:49b1 put stage away
inline bool put_stage_away(Core& m) { if (m.get(0x2082) & 8) return m.done(13); m.bits(0x2082, 8, true); return call(m, 0x49B6, 0x4194, 15); }
// @68:4a2d stage comes back
inline bool stage_comes_back(Core& m) { if (!(m.get(0x2082) & 8)) return m.done(13); m.bits(at::video_control, 0xC0, false); m.bits(0x2082, 8, false); return call(m, 0x4A36, 0x4194, 30); }
// @68:4a51 stage is there
inline bool stage_is_there(Core& m) { return call(m, 0x4A51, 0x4A5E); }
// @68:4a54 stage in the light
inline bool stage_in_the_light(Core& m) { m.put(at::colours_waiting, 2); m.bits(at::video_control, 0xC0, true); return m.done(28, 2); }
// @68:4a5e everything in its place
inline bool everything_placed(Core& m) { return other_bank(m, 0x4A5E, 0x69); }
// @68:4a64 figures in their places
inline bool figures_placed(Core& m) { return other_bank(m, 0x4A64, 0x6B); }
// @68:4a6a figures behind what is before them
inline bool figures_masked(Core& m) { return other_bank(m, 0x4A6A, 0x6B); }
// @68:4a70 figures to the screen
inline bool figures_sent(Core& m) { return call(m, 0x4A70, 0x5C3C); }
// @68:4a73 figures from the next picture on
inline bool figures_from_next_picture(Core& m) { return m.jump(0x4194, 4); }

// ---------------------------------------------------------------- short ways to other banks

// @68:4aaa draw the pointer
inline bool draw_pointer(Core& m) { return other_bank(m, 0x4AAA, 0x6D); }
// @68:4abf figures' curtain
inline bool curtain(Core& m) { return other_bank(m, 0x4ABF, 0x6D); }
// @68:4ac6 figures' curtain opens
inline bool curtain_opens(Core& m) { return other_bank(m, 0x4AC6, 0x6D); }
// @68:4acd play sound
inline bool play_sound(Core& m) { return other_bank(m, 0x4ACD, 0x6C); }
// @68:4b0f from bank 69
inline bool from_bank_69(Core& m) { return other_bank(m, 0x4B0F, 0x69); }
// @68:4b6e answer
inline bool answer(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.cpu.y = m.get(at::task_partner + m.cpu.x); m.put(at::task_answer + m.cpu.y, m.cpu.a); return m.jump(0x4B56, 20); }
// @68:4ba2 take figure away
inline bool take_figure_away(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.cpu.y = m.get(at::task_figure + m.cpu.x); m.put(at::task_figure + m.cpu.x, 0xFF); m.result(m.cpu.y); return m.jump(0x5C11, 24); }

// ---------------------------------------------------------------- sets of pictures

// A free one of the sixteen places for sets.
inline bool free_set(Core& m) { for (int i = 0; i < 16; ++i) if (m.get(0x2BD8 + i) & 0x80) { m.cpu.x = std::uint8_t(i); m.put(0x2BEC, i); return true; } return false; }
// @68:4c4b free set
inline bool find_free_set(Core& m) { if (free_set(m)) { m.result(m.get(0x2BD8 + m.cpu.x)); m.flag(pce::C, false); return m.done(40); } m.cpu.x = 16; m.flag(pce::C, true); return m.done(180); }
// The tiles and colours of a set are remembered in units of 32.
inline void remember_set(Core& m) {
    const int set = m.get(0x2BEC), first = m.word(0x2BE9) >> 5; m.put(0x2BED + set, first); m.put(0x2BFD + set, first >> 8);
    m.put(0x2C1D + set, m.get(0x2039)); m.put(0x2C0D + set, m.get(0x2038)); m.put(0x2C2D + set, m.cpu.mpr[4]); m.put(0x2C4D + set, m.get(m.word(0x2038)) & 0x7F); m.put(0x2C3D + set, m.get(0x2BEB));
    m.cpu.x = std::uint8_t(set); m.cpu.y = 0; m.result(m.get(0x2BEB)); m.spend(330);
}
// @68:5dda remember set
inline bool remember(Core& m) { remember_set(m); return m.done(7); }
inline void recall_set(Core& m) {
    const int set = m.get(0x2BEC); m.put(0x2BEB, m.get(0x2C3D + set)); const int first = (m.get(0x2BED + set) | m.get(0x2BFD + set) << 8) << 5;
    m.put(0x5E38, first); m.word(0x2BE9, first); m.cpu.x = std::uint8_t(set); m.cpu.y = std::uint8_t(first); m.result(first >> 8);
}
// @68:5e13 recall set
inline bool recall(Core& m) { recall_set(m); return m.done(170); }
// The animations of the small things: sign for a button, sparks and the like.
inline void small_things(Core& m, int number) { const int entry = 0x524C + number * 2; m.word(0x2038, m.word(entry)); m.cpu.mpr[4] = std::uint8_t(m.get(0x2021) + 1); m.cpu.y = std::uint8_t(number * 2); m.result(m.cpu.mpr[4]); m.flag(pce::C, false); }
// @68:5238 small things
inline bool find_small_things(Core& m) { small_things(m, m.cpu.a); return m.done(50); }

// A new figure with numbers from the caller's code: picture, flags, x, y.
// @68:4d52 new figure from here
inline bool new_figure_here(Core& m) { m.push(m.cpu.x); m.push(m.cpu.y); return call(m, 0x4D54, 0x5BD4, 13); }
// @68:4d57 new figure's numbers
inline bool new_figure_numbers(Core& m) {
    if (!(m.cpu.p & pce::C)) {
        const int figure = m.cpu.a, from = m.get(0x2100 | std::uint8_t(m.cpu.sp + 3)) | m.get(0x2100 | std::uint8_t(m.cpu.sp + 4)) << 8; int next = from + 3; m.word(at::call_place, from);
        for (const int place : {0x2CA1, 0x2CC1, 0x2D01, 0x2D21, 0x2D41, 0x2D61}) m.put(place + figure, m.get(next++));
        m.put(0x2D81 + figure, m.get(0x2BEC)); m.cpu.a = std::uint8_t(figure);
    }
    m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.nz(m.cpu.x); return m.done(140);
}

// ---------------------------------------------------------------- where a figure is

// $5e and $60: the figure's place plus a small step, which isn't negative.
inline void beside_figure(Core& m, int axis, int step) { const int low = m.get((axis ? 0x2D41 : 0x2D01) + m.cpu.y) + step, high = m.get((axis ? 0x2D61 : 0x2D21) + m.cpu.y) + (low >> 8); const int to = axis ? 0x2060 : 0x205E; m.put(to, low); m.put(to + 1, high); m.flag(pce::C, high > 0xFF); m.result(high); }
// @68:4eb6 figure's x
inline bool figure_x(Core& m) { beside_figure(m, 0, m.cpu.a); return m.done(28); }
// @68:4ed3 figure's y
inline bool figure_y(Core& m) { beside_figure(m, 1, m.cpu.a); return m.done(28); }
inline void in_tiles(Core& m) { here(m, kernel::to_tiles<0x205E, 0x2025, 0x2062>); here(m, kernel::to_tiles<0x2060, 0x2026, 0x2064>); }
inline void figure_in_tiles(Core& m) { m.cpu.y = m.get(at::task_figure + m.cpu.x); beside_figure(m, 0, 0); beside_figure(m, 1, 0); in_tiles(m); m.spend(80); }
// @6d:659f where a figure stands
inline bool where_figure_stands(Core& m) { figure_in_tiles(m); return m.done(10); }
// @6d:6593 where a figure stands, and wants to go
inline bool where_and_whereto(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(0x2066, m.get(0x27EA + m.cpu.x)); m.put(0x2067, m.get(0x2810 + m.cpu.x)); figure_in_tiles(m); return m.done(35); }
// @6d:6595 where somebody stands, and wants to go
inline bool where_somebody_goes(Core& m) { m.put(0x2066, m.get(0x27EA + m.cpu.x)); m.put(0x2067, m.get(0x2810 + m.cpu.x)); figure_in_tiles(m); return m.done(32); }

// ---------------------------------------------------------------- messages: the sign for a button (68:50a3)

// @68:50a3 button is awaited
inline bool sign_wanted(Core& m) { return other_bank(m, 0x50A3, 0x6D); }
// @68:50a9 sign's place
inline bool sign_placed(Core& m) { return other_bank(m, 0x50A9, 0x71); }
// @68:50af sign blinks
inline bool sign_blinks(Core& m) { m.bits(0x2080, 0x40, true); m.put(0x2B5D, 0); m.spend(12); return rest(m, 0x50B4); }
// @68:50d1 button came, sound
inline bool button_sound(Core& m) { m.cpu.a = 5; return call(m, 0x50D3, 0x4ACD); }
// @68:50d6 button came
inline bool button_came(Core& m) { m.bits(0x2080, 0x40, false); m.spend(7); return other_bank(m, 0x50D8, 0x71); }
// @68:50de sign goes
inline bool sign_goes(Core& m) { return other_bank(m, 0x50DE, 0x6D); }
// @68:50e4 sign is gone
inline bool sign_is_gone(Core& m) { return rest(m, 0x50E4); }
// @68:50e7 message goes on
inline bool message_goes_on(Core& m) { m.cpu.x = std::uint8_t(now(m)); return m.jump(0x5084, 8); }
// @68:5984 colours of a set, one of them
inline bool one_colour(Core& m) { m.push(m.cpu.x); return call(m, 0x5985, 0x5994); }
// @68:5988 colours of a set, found
inline bool one_colour_found(Core& m) { const int place = m.get(0x2012) + (m.pop() * 2 & 0xFF); m.put(0x2012, place); if (place > 0xFF) m.add(0x2013, 1); m.flag(pce::C, place > 0xFF); return m.done(26, place); }
// @71:628a sign for a button
inline bool button_sign(Core& m) { m.cpu.a = 0x10; return call(m, 0x628C, 0x4D52); }
// @71:628f sign for a button, its place
inline bool button_sign_place(Core& m) { return m.jump(0x6297, 4); }

// The sign's pictures and those of the other small thing are loaded when the first
// one is wanted, and given back after the last.
struct SmallSet { int place, wanted, number, pictures, things; };    // place: which set; wanted: how many want it
inline constexpr SmallSet button_set{0x3475, 0x7927, 0x7E, 0x0C, 4}, other_set{0x3474, 0x78CE, 0x7D, 0x0B, 3};
template <const SmallSet& S, int After> bool want_set(Core& m) {
    m.put(0x2BEC, m.get(S.place));
    if (m.get(S.wanted)) { m.add(S.wanted, 1); m.cpu.nz(m.get(S.wanted)); return m.done(35); }
    const bool found = free_set(m); if (!found) m.cpu.x = 16;
    m.put(S.place, m.cpu.x); m.put(0x2BD8 + m.cpu.x, S.number); m.put(0x2BE9, 0); m.put(0x2BEA, S.pictures); m.word(0x2010, 0x799E); m.cpu.a = 0x10;
    m.come_back_to(After); m.come_back_to(0x7914); return m.jump(0x5940, 130);
}
template <const SmallSet& S> bool set_loaded(Core& m) { small_things(m, S.things); remember_set(m); m.add(S.wanted, 1); m.cpu.nz(m.get(S.wanted)); return m.done(60); }
template <const SmallSet& S> bool set_over(Core& m) {
    m.add(S.wanted, -1); if (m.get(S.wanted)) { m.cpu.nz(m.get(S.wanted)); return m.done(16); }
    m.put(0x2BD8 + m.get(S.place), 0xFF); recall_set(m); return m.done(190);
}
// @6d:7920 sign's pictures  ~7
inline bool sign_pictures(Core& m) { return want_set<button_set, 0x7941>(m); }
// @6d:7941 sign's pictures loaded
inline bool sign_pictures_loaded(Core& m) { return set_loaded<button_set>(m); }
// @6d:794d sign's pictures over
inline bool sign_pictures_over(Core& m) { return set_over<button_set>(m); }
// @6d:78c7 small pictures  ~7
inline bool small_pictures(Core& m) { return want_set<other_set, 0x78E8>(m); }
// @6d:78e8 small pictures loaded
inline bool small_pictures_loaded(Core& m) { return set_loaded<other_set>(m); }
// @6d:78f4 small pictures over
inline bool small_pictures_over(Core& m) { return set_over<other_set>(m); }
// @6d:7914 small pictures' colours
inline bool small_pictures_colours(Core& m) { if (m.get(at::video_control) & 0x40) { m.put(at::colours_waiting, 2); m.cpu.a = 2; } m.put(0x2BEB, 0); m.cpu.nz(m.cpu.a); return m.done(25); }

// ---------------------------------------------------------------- to another area (69:668d)

// A task that waits for others: "transition" fades, the rest is done by tasks of their own in bank 6E.
// @69:6692 leaving: the picture fades
inline bool leaving(Core& m) { m.cpu.a = std::uint8_t(m.get(0x3252) * 2); return call(m, 0x6695, 0x685C); }
// @69:6698 leaving: scripts for it
inline bool leaving_scripts(Core& m) { m.cpu.a = 0x29; return other_bank(m, 0x669A, 0x6E); }
// @69:66a0 leaving: wait
inline bool leaving_wait(Core& m) { return rest(m, 0x66A0); }
// @69:66a8 leaving: the room's script
inline bool leaving_room(Core& m) { m.cpu.a = 0x0E; m.cpu.x = 0x29; return other_bank(m, 0x66AC, 0x6E); }
// @69:66c1 arriving: the area's own script
inline bool area_script(Core& m) { return call(m, 0x66C1, 0x679A); }
// @69:66c4 arriving: run the scripts
inline bool area_scripts_run(Core& m) { return other_bank(m, 0x66C4, 0x6E); }
// @69:66ca arriving: the room is built
inline bool room_built_by_scripts(Core& m) { m.cpu.a = 1; return other_bank(m, 0x66CC, 0x6E); }
// @69:66d2 arriving: wait for the room
inline bool wait_for_room(Core& m) { return rest(m, 0x66D2); }
// @69:66df arriving: the room's scripts
inline bool room_scripts(Core& m) { m.cpu.a = 0x0E; m.cpu.x = 0x28; return other_bank(m, 0x66E3, 0x6E); }
// @69:66e9 arriving: run them
inline bool room_scripts_run(Core& m) { return other_bank(m, 0x66E9, 0x6E); }
inline void arrival(Core& m) { m.cpu.x = m.get(0x263D); m.result(m.cpu.x ? 0x4B : m.get(0x263C)); }
// @69:66ef arriving: the way in
inline bool way_in(Core& m) { arrival(m); m.spend(25); return other_bank(m, 0x66F2, 0x6E); }
// @69:67ab which way in
inline bool which_way_in(Core& m) { arrival(m); return m.done(16); }
// @69:66f8 arriving: wait for the party
inline bool wait_for_party(Core& m) { return rest(m, 0x66F8); }
// @69:6700 arrived: scripts for it
inline bool arrived_scripts(Core& m) { m.cpu.a = 0x28; return other_bank(m, 0x6702, 0x6E); }
// @69:6708 arrived: wait
inline bool arrived_wait(Core& m) { return rest(m, 0x6708); }
// @69:670b arrived: everybody stands
inline bool everybody_stands(Core& m) { return other_bank(m, 0x670B, 0x69); }
// @69:6711 arrived: light
inline bool arrived_light(Core& m) { m.bits(0x2082, 4, false); m.cpu.a = 5; m.flag(pce::C, false); return call(m, 0x6715, 0x685C, 20); }
// @69:6857 stage comes to light
inline bool comes_to_light(Core& m) { m.cpu.a = std::uint8_t(m.cpu.a << 1 | 1); return m.jump(0x685C, 8); }
// @69:685b stage goes dark
inline bool goes_dark(Core& m) { m.cpu.a = std::uint8_t(m.cpu.a << 1); return m.jump(0x685C, 2); }
// @69:671d arrived: last scripts
inline bool last_scripts(Core& m) { m.cpu.a = 0x26; return other_bank(m, 0x671F, 0x6E); }
// @69:6725 arrived: wait for them
inline bool wait_for_last(Core& m) { return rest(m, 0x6725); }
// @69:6738 new area: sound off
inline bool new_area_quiet(Core& m) { return other_bank(m, 0x6738, 0x6C); }
inline bool stop_disc(Core& m) { if (m.get(0x3286) == m.get(0x3285)) m.put(0x3285, 0); m.put(0x3286, 0); m.cpu.a = 0x0C; m.spend(20); return card(m, 0x677D); }
// @69:673e new area: disc fades
inline bool new_area_disc(Core& m) { m.put(0x3285, 0); m.come_back_to(0x6743); return stop_disc(m); }
// @69:676d disc fades out
inline bool disc_fades(Core& m) { return stop_disc(m); }
// @69:6743 new area: no program yet
inline bool no_program_yet(Core& m) { return other_bank(m, 0x6743, 0x69); }
// @69:6201 forget the area's program
inline bool forget_program(Core& m) { m.put(0x6000, 0xFF); m.put(0x6001, 0xFF); return m.done(20, 0xFF); }
// @69:6749 new area: read it
inline bool read_new_area(Core& m) { m.cpu.a = m.get(0x2643); return call(m, 0x674C, 0x3B03); }
// @69:674f new area: its sounds
inline bool new_area_sounds(Core& m) { return other_bank(m, 0x674F, 0x6C); }
// @69:6755 new area: its program
inline bool new_area_program(Core& m) { return other_bank(m, 0x6755, m.get(0x203F)); }
// @69:675b new area: its music
inline bool new_area_music(Core& m) { return short_call(m, 0x675B, 0x6784); }
// @69:675d new area: is button I held?
inline bool new_area_ready(Core& m) { if ((m.get(0x2086) & 0x80) && !(m.get(0x2020) & 0x80) && !(m.get(at::buttons) & 1)) m.bits(0x2086, 0x80, true); return m.done(20); }
// @69:6784 music of an area
inline bool area_music(Core& m) { const int area = m.get(0x2643); m.cpu.a = std::uint8_t(area); if (area == m.get(0x2642)) { m.flag(pce::C, true); m.flag(pce::Z, true); m.flag(pce::N, false); return m.done(20); } m.push(area); return call(m, 0x678D, 0x3B06, 18); }
// @69:6790 music of an area is loaded
inline bool area_music_loaded(Core& m) { m.result(m.pop()); if (m.cpu.p & pce::C) return m.done(13); m.put(0x2642, m.cpu.a); return m.jump(0x676D, 20); }
// @69:679a area's first script
inline bool first_script(Core& m) { if (m.get(0x263B)) return m.done(16, m.get(0x263B)); m.cpu.a = 0x0F; m.cpu.x = m.get(0x263C); m.spend(16); return other_bank(m, 0x67A4, 0x6E); }
// @69:6844 transition by a task
inline bool transition_task(Core& m) { m.put(0x6851, m.cpu.a); return call(m, 0x6847, 0x4B16); }
// @69:684d transition by a task, wait  ~4
inline bool transition_task_wait(Core& m) { return m.jump(0x4B61, 4); }
// @69:6850 transition task  ~1
inline bool transition_task_runs(Core& m) { m.cpu.a = m.get(0x6851); return short_call(m, 0x6852, 0x685C); }
// @69:6854 transition task is over
inline bool transition_task_over(Core& m) { return m.jump(0x4B6C, 4); }
// The caller's address was kept in the task.
inline bool transition_over(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.result(m.get(0x29B2 + m.cpu.x)); m.cpu.pc = std::uint16_t((m.cpu.a | m.get(0x29D8 + m.cpu.x) << 8) + 1); m.spend(27); return true; }
// @69:6887 transition over
inline bool transition_ends(Core& m) { return transition_over(m); }
// @69:68a3 light at once
inline bool light_at_once(Core& m) { m.put(at::colours_waiting, 2); return call(m, 0x68A8, 0x4194); }
// @69:68ab light at once: figures
inline bool light_figures(Core& m) { return call(m, 0x68AB, 0x4A5E); }
// @69:68ae light at once: picture
inline bool light_picture(Core& m) { m.bits(at::video_control, 0xC0, true); return call(m, 0x68B2, 0x4194, 20); }
// @69:68b5 light at once is over
inline bool light_over(Core& m) { return transition_over(m); }
// @69:68b7 dark at once
inline bool dark_at_once(Core& m) { m.bits(at::video_control, 0xC0, false); return transition_over(m); }

// @73:6000 area's own program  only if it does nothing
inline bool area_program(Core& m) { const int first = m.word(0x6001); if (m.get(0x6000) != 0x4C || m.get(first) != 0x60) return false; return m.done(11); }

// ---------------------------------------------------------------- sounds (6C:79f8)

// An area has six pieces of sound data; the player is told where each lies.
// `then`: what is asked of it next. 3b24 asks the player for number a.
inline bool ask_player(Core& m, int from, int number) { m.cpu.a = std::uint8_t(number); return call(m, from, 0x3B24); }
inline void data_place(Core& m, int entry) { const int table = m.word(0x2043); m.put(0x20F8, m.get(table + entry)); m.put(0x20F9, m.get(table + entry + 1)); m.cpu.y = std::uint8_t(entry + 1); m.spend(40); }
// @6c:79f8 area's sounds
inline bool sounds_1(Core& m) { m.put(0x20F8, 0); return ask_player(m, 0x79FB, 0); }
// @6c:79fe area's sounds 2
inline bool sounds_2(Core& m) { m.put(0x20F8, 2); return ask_player(m, 0x7A04, 2); }
inline void find_sound_data(Core& m) {
    if (m.get(0x2083) & 0x40) { m.word(0x2043, 0x8000); m.cpu.a = std::uint8_t(m.get(0x203F) + 0x13); m.cpu.mpr[4] = m.cpu.a; return; }
    const int area = m.get(0x203F); m.cpu.mpr[4] = std::uint8_t(area); m.cpu.y = 0x12; m.word(0x2043, m.word(0x8013)); m.cpu.a = std::uint8_t(m.get(0x8012) + area); m.cpu.mpr[4] = m.cpu.a; m.cpu.mpr[5] = std::uint8_t(m.cpu.a + 1);
}
// @6c:79ca find sound data
inline bool sound_data(Core& m) { find_sound_data(m); m.cpu.nz(m.cpu.a); return m.done(70); }
// @6c:7a07 area's sounds 3
inline bool sounds_3(Core& m) { find_sound_data(m); m.put(0x20F8, m.cpu.a); m.put(0x20F9, m.cpu.a + 1); m.spend(80); return ask_player(m, 0x7A11, 3); }
// @6c:7a14 area's sounds 4
inline bool sounds_4(Core& m) { data_place(m, 0); return ask_player(m, 0x7A19, 4); }
// @6c:7a1c area's sounds 5
inline bool sounds_5(Core& m) { data_place(m, 10); return ask_player(m, 0x7A22, 5); }
// @6c:7a25 area's sounds 6
inline bool sounds_6(Core& m) { data_place(m, 2); return ask_player(m, 0x7A2B, 6); }
// @6c:7a2e area's sounds 7
inline bool sounds_7(Core& m) { data_place(m, 4); return ask_player(m, 0x7A34, 7); }
// @6c:7a37 area's sounds 8
inline bool sounds_8(Core& m) { data_place(m, 6); return ask_player(m, 0x7A3D, 8); }
// @6c:7a40 area's sounds 9
inline bool sounds_9(Core& m) { data_place(m, 8); return ask_player(m, 0x7A46, 9); }
// @6c:7a49 area's sounds 10
inline bool sounds_10(Core& m) { m.put(0x20F8, 0x4C); m.cpu.a = 10; return m.jump(0x3B24, 12); }
// @6c:7a5c sounds off
inline bool sounds_off(Core& m) { m.cpu.a = 1; return m.jump(0x3B24, 6); }
// @6c:7a6a ask the player
inline bool ask(Core& m) { return call(m, 0x7A6A, 0x3B24); }
// @6c:7a6d player was asked
inline bool asked(Core& m) { m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.nz(m.cpu.x); return m.done(15); }
// @6c:7a86 music, unless it plays already
inline bool music(Core& m) { if (m.cpu.a == m.get(0x3285)) { m.flag(pce::C, true); m.flag(pce::Z, true); m.flag(pce::N, false); return m.done(16); } m.push(m.cpu.a); return short_call(m, 0x7A8C, 0x7AAF, 14); }
// @6c:7a8e other music
inline bool other_music(Core& m) {
    const int wanted = m.pop(); m.put(0x3285, wanted); m.cpu.a = std::uint8_t(wanted);
    if (wanted & 0x80) { m.cpu.a &= 0x7F; return m.jump(0x7A61, 18); }                      // of the sound chip
    if (wanted == m.get(0x3286)) { m.cpu.a = 0; m.spend(20); return card(m, 0x7A9A); }      // the disc is there already
    m.put(0x3286, wanted); m.cpu.x = 1; return m.jump(0x3B18, 25);
}
// @6c:7aaf music off
inline bool music_off(Core& m) { if (!m.get(0x3285)) return m.done(16, 0); m.cpu.nz(m.get(0x3285)); m.cpu.a = m.get(0x3285); return short_call(m, 0x7AB4, 0x7ABA); }
// @6c:7ab6 music is off
inline bool music_is_off(Core& m) { m.put(0x3285, 0); return m.done(12); }
// @6c:7aba music fades
inline bool music_fades(Core& m) { if (m.get(0x3285) & 0x80) { m.put(0x20F8, 0x0C); m.cpu.a = 0x13; return m.jump(0x3B24, 14); } m.cpu.a = 0x0D; return card(m, 0x7ABE); }

// ---------------------------------------------------------------- windows (6C:7967)

// @6c:662e forget a window's text
inline bool forget_window_text(Core& m) { return call(m, 0x662E, 0x666A); }
// @6c:7976 close window: its text
inline bool closing_text(Core& m) { return other_bank(m, 0x7976, 0x6C); }
// @6c:797c close window: what was behind  ~1
inline bool closing_background(Core& m) { if (m.get(0x797D)) return call(m, 0x7983, 0x4A64, 18); return call(m, 0x7980, 0x78E9, 14); }
// @6c:7983 close window: figures
inline bool closing_figures(Core& m) { return call(m, 0x7983, 0x4A64); }

// ---------------------------------------------------------------- people (6D)

// The picture that fits what somebody is doing: which way in bits 2 to 4, the step in bits 0 and 1.
inline void show_pose(Core& m, int pose) {
    pose &= 0x1F; m.put(0x2A70 + m.cpu.x, pose); m.cpu.y = std::uint8_t(pose | m.get(0x2882 + m.cpu.x)); const int picture = m.get(0x6763 + m.cpu.y); m.result(picture);
    if (!(picture & 0x80)) { m.cpu.y = m.get(at::task_figure + m.cpu.x); m.put(0x2CA1 + m.cpu.y, picture); }
}
inline void look_ahead(Core& m) { const int way = (m.get(0x28F4 + m.cpu.x) & 7) << 2; m.put(0x6587, way); show_pose(m, (m.get(0x2A70 + m.cpu.x) & 0xE3) | way); }
// @6d:6550 show pose
inline bool pose(Core& m) { show_pose(m, m.cpu.a); return m.done(45); }
// @6d:6577 look where one goes
inline bool look_where_one_goes(Core& m) { look_ahead(m); return m.done(80); }
// @6d:658a stand still
inline bool stand_still(Core& m) { m.cpu.x = std::uint8_t(now(m)); show_pose(m, m.get(0x2A70 + m.cpu.x) & 0xFC); return m.done(60); }
// @6d:6686 person is drawn
inline bool person_drawn(Core& m) { m.cpu.y = m.pop(); m.spend(4); return other_bank(m, 0x6687, 0x6B); }
inline bool leader_waits(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(0x28F4 + m.cpu.x, 0xFF); m.put(0x2940 + m.cpu.x, m.get(0x322E)); m.spend(30); return rest(m, 0x6835); }
// @6d:6828 leader waits for a direction
// @6d:68ea leader has touched something
inline bool leader_stands(Core& m) { return leader_waits(m); }
// @6d:6838 leader's turn
inline bool leaders_turn(Core& m) {
    if (m.get(0x2083) & 1) return m.done(13);
    const int way = m.get(0x28F4 + m.cpu.x);
    if (way & 0x80) { m.cpu.a = std::uint8_t(way); if (m.get(0x2081) & 1) return rest(m, 0x6835); return call(m, 0x6843, 0x658A, 25); }
    if (way & 0x40) { m.put(0x28F4 + m.cpu.x, way & 7); m.cpu.a = way & 7; return m.jump(0x6877, 30); }
    m.cpu.a = way & 7; m.put(0x2FED, 0); return call(m, 0x6857, 0x69EC, 35);
}
// @6d:685a leader can't go there
inline bool leader_blocked(Core& m) {
    if (!(m.cpu.p & pce::C)) return m.jump(0x686F, 4);
    m.cpu.x = std::uint8_t(now(m)); look_ahead(m); m.spend(90);
    if (m.get(0x2FED) || (m.get(0x2081) & 1) || !(m.get(0x2086) & 2)) return leader_waits(m);
    m.cpu.a = 0x27; return other_bank(m, 0x68E4, 0x6E);
}
// @6d:68e2 scripts for a wall
inline bool wall_scripts(Core& m) { m.cpu.a = 0x27; return other_bank(m, 0x68E4, 0x6E); }
// A guard who sees the leader shouts, and then does what he does.
// @6d:7081 guard shouts
inline bool guard_shouts(Core& m) { m.cpu.a = 0x11; m.spend(2); return other_bank(m, 0x7083, 0x6C); }
// @6d:7089 guard has shouted
inline bool guard_has_shouted(Core& m) { m.flag(pce::C, false); return m.done(9); }
// @6d:6ec8 idle, next time
inline bool idle_next_time(Core& m) { return m.jump(0x6DEA, 4); }

// ---------------------------------------------------------------- script commands (6E)

inline int operand(Core& m, int i) { return m.get(m.word(0x2093) + i); }
inline bool next_command(Core& m, int bytes) { static constexpr int over[] = {0, 0x6463, 0x645D, 0x6457, 0x6451, 0x644D}; return m.jump(over[bytes], 4); }
// @6e:6987 command over
// @6e:6b88 command over, window
// @6e:710f command over, party
// @6e:72f0 command over, music
// @6e:7438 command over, stage
// @6e:74b1 command over, portrait
// @6e:74b7 command over, new portrait
// @6e:751b command over, saved
// @6e:6571 command over, line by number
// @6e:6adf command over, someone left
// @6e:6aa5 command over, someone joined
// @6e:6aae command over, someone gone
inline bool over_1(Core& m) { return next_command(m, 1); }
// @6e:6b11 command over, song
// @6e:6b9f command over, window closed
// @6e:70ec command over, breath
// @6e:711a command over, sound
// @6e:656a command over, line
// @6e:736f command over, fade
inline bool over_2(Core& m) { return next_command(m, 2); }
// @6e:7142 command over, pictures
// @6e:7136 command over, colours
inline bool over_3(Core& m) { return next_command(m, 3); }

// A command below $a0 is a routine of its own.
// @6e:609d command by number
inline bool command(Core& m) {
    const int number = operand(m, 0); if (number >= 0xA0) return false;
    m.cpu.y = 1; m.cpu.x = std::uint8_t(number * 2); m.cpu.a = m.cpu.x; m.flag(pce::C, number & 0x80);
    m.come_back_to(0x60C3); return m.jump(m.word((number & 0x80 ? 0x7A3A : 0x6894) + m.cpu.x), 60);
}
// @6e:688a command's routine
inline bool command_routine(Core& m) { const int number = m.cpu.a; m.cpu.x = std::uint8_t(number * 2); m.cpu.a = m.cpu.x; m.flag(pce::C, number & 0x80); return m.jump(m.word((number & 0x80 ? 0x7A3A : 0x6894) + m.cpu.x), 18); }
// @6e:60e9 script ends: windows close
inline bool ending_windows(Core& m) { return call(m, 0x60E9, 0x49A0); }
// @6e:60ec script ends: its task too
inline bool ending_task(Core& m) { return call(m, 0x60EC, 0x54E3); }
inline bool say_line(Core& m, int line) { m.put(0x6598, line); m.come_back_to(0x656A); return call(m, 0x6577, 0x4B16, 16); }
// @6e:6566 say a line
inline bool say(Core& m) { return say_line(m, operand(m, 1)); }
// @6e:656d say the line with this number
inline bool say_result(Core& m) { m.put(0x6598, m.get(0x2099)); m.come_back_to(0x6571); return call(m, 0x6577, 0x4B16, 16); }
// @6e:657d line has its task
inline bool line_has_task(Core& m) { const int script = m.get(0x2097); m.put(at::task_partner + m.cpu.x, script); m.cpu.x = std::uint8_t(script); m.add(0x2B08 + script, 1); m.cpu.nz(m.get(0x2B08 + script)); m.cpu.a = std::uint8_t(script); return m.done(30); }
// @6e:6587 line: window
inline bool line_window(Core& m) { return call(m, 0x6587, 0x4930); }
// @6e:658a line: unpack it
inline bool line_unpacked(Core& m) { m.word(0x207E, 0x3123); m.put(0x20AB, m.get(0x327A)); m.cpu.a = m.get(0x6598); m.spend(28); return other_bank(m, 0x6599, 0x6E); }
// @6e:659f line: tell it
inline bool line_told(Core& m) { m.word(0x207C, 0x3123); m.cpu.a = (m.get(0x2081) & 0x80) && (m.get(0x2088) & 1) ? 0 : m.get(0x3279); return call(m, 0x65B1, 0x504D, 35); }
// @6e:6697 task of a figure
inline bool task_of_figure(Core& m) {
    int who = m.cpu.a; m.cpu.y = std::uint8_t(who);
    if (who & 0x80) { if (who != 0xFF) { m.cpu.x = m.get(0x2FEF); m.cpu.nz(m.cpu.x); return m.done(20); } who = m.get(0x20A4); m.cpu.y = std::uint8_t(who); }
    m.cpu.x = m.get(0xED54 + who); m.cpu.nz(m.cpu.x); return m.done(18);
}
// @6e:6981 command: bank 69
inline bool command_69(Core& m) { return other_bank(m, 0x6981, 0x69); }
// @6e:6a5c command: borrow pictures
inline bool borrow(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return call(m, 0x6A5E, 0x4BB0, 16); }
// How somebody new stands there, until the script says otherwise.
// @6e:6a61 command: borrowed pictures
inline bool borrowed(Core& m) { for (const auto& [place, value] : {std::array{0x2FE7, 0x80}, std::array{0x3230, 0x21}, std::array{0x3237, 0x10}, std::array{0x3236, 0}, std::array{0x3235, 0x20}, std::array{0x3239, 4}, std::array{0x3240, 0x0C}}) m.put(place, value); m.spend(65); m.cpu.a = 0x0C; return next_command(m, 2); }
// @6e:6b4c start music
inline bool start_music(Core& m) { return other_bank(m, 0x6B4C, 0x6C); }
// @6e:6b85 command: open window
inline bool command_window(Core& m) { return call(m, 0x6B85, 0x4978); }
// @6e:6f8f command: walk
inline bool walk(Core& m) { m.put(0x6FD6, 0x18); return call(m, 0x6F94, 0x66DC); }
inline bool walk_on(Core& m) {
    for (;;) {
        m.cpu.y = m.get(0x272C + m.cpu.x); const int doing = m.get(0x28F4 + m.cpu.y);
        if (!(doing & 0x80)) { m.cpu.a = std::uint8_t(doing); return rest(m, 0x6FC5); }
        const int steps = m.get(0x2778 + m.cpu.x);
        if (!steps) { m.put(0x2940 + m.cpu.y, m.get(0x279E + m.cpu.x)); return call(m, 0x6FE5, 0x670A); }
        m.put(0x28F4 + m.cpu.y, m.get(0x2752 + m.cpu.x)); m.put(0x2940 + m.cpu.y, m.get(0x6FD6)); m.put(0x2778 + m.cpu.x, steps - 1); m.spend(60);
    }
}
// @6e:6f97 command: walk begins
inline bool walk_begins(Core& m) {
    const int who = operand(m, 1), script = m.get(0x2097), task = who == 0xFF ? m.get(0xED54 + m.get(0x20A4)) : who & 0x80 ? m.get(0x2FEF) : m.get(0xED54 + who);
    m.put(0x279E + script, m.get(0x2940 + task)); m.put(0x272C + script, task); m.put(0x2752 + script, operand(m, 2) ^ 0x40); m.put(0x2778 + script, operand(m, 3)); m.put(0x27C4 + script, 4);
    m.cpu.x = std::uint8_t(script); m.spend(130); return walk_on(m);
}
// @6e:6fc8 walk goes on
// @6e:6fbd walk goes on, next step
inline bool walk_goes_on(Core& m) { return walk_on(m); }
// @6e:70d6 command: breathe
inline bool breathe(Core& m) { return call(m, 0x70D6, 0x66DC); }
// @6e:70d9 breathing
inline bool breathing(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); m.put(language::either(0x7AA9, 0x70EF), m.cpu.a); if (!m.get(0x3121)) return call(m, 0x70E9, 0x670A, 25); return call(m, 0x70E3, 0x500A, 25); }
// @6e:70e6 breathed
inline bool breathed(Core& m) { m.cpu.pc = 0x70E9; return call(m, 0x70E9, 0x670A, 17); }
// @6e:7105 command: party stands there
inline bool party_stands(Core& m) { m.cpu.a = m.get(0x209A); m.cpu.x = m.get(0x2099); return other_bank(m, 0x7109, 0x69); }
// @6e:7112 command: sound
inline bool command_sound(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return other_bank(m, 0x7114, 0x6C); }
// @6e:711d command: colours of the stage
inline bool stage_colours(Core& m) { if (operand(m, 1) != 0xF0) return false; m.cpu.y = 2; m.cpu.a = std::uint8_t(operand(m, 2)); m.spend(30); return other_bank(m, 0x713C, 0x69); }

// Speech from the disc: where it is, how long, and a task that counts the frames.
// @6e:71c4 command: speech
inline bool speech(Core& m) { m.put(0x2642, 0); m.come_back_to(0x71C9); if (m.get(0x3285) & 0x80) { m.put(0x3286, 0); return m.done(30, m.get(0x3285)); } m.spend(25); return other_bank(m, 0x7232, 0x6C); }
// @6e:722d disc for speech
inline bool disc_for_speech(Core& m) { if (m.get(0x3285) & 0x80) { m.put(0x3286, 0); return m.done(18, m.get(0x3285)); } return other_bank(m, 0x7232, 0x6C); }
// @6e:7238 disc is ours
inline bool disc_is_ours(Core& m) { m.put(0x3286, 0); return m.done(12); }
inline void speech_place(Core& m) { m.put(0x20FE, operand(m, 1)); m.put(0x20FD, operand(m, 2)); m.put(0x20FC, 0); m.cpu.y = 2; m.cpu.a = std::uint8_t(operand(m, 2)); }
// @6e:7203 speech's place
inline bool find_speech(Core& m) { speech_place(m); return m.done(40); }
// @6e:71c9 speech: read it
inline bool read_speech(Core& m) {
    speech_place(m); const int low = operand(m, 3), high = operand(m, 4); m.push(low); m.push(high); m.put(0x20F8, low); m.put(0x20F9, high); if (!high && low <= 0x20) m.put(0x20F8, 0x20);
    m.put(0x20FA, 0); m.cpu.y = 4; m.spend(110); return call(m, 0x71E3, language::either(0x7ED9, 0x3B0C));
}
// @6e:7ed9 read from the disc for speech
inline bool read_for_speech(Core& m) { return call(m, 0x7ED9, 0x3B0C); }
// @6e:7edc speech: from the next frame on
inline bool speech_next_frame(Core& m) { m.add(0x5EBE, 1); const int next = m.word(0x5EBF) + 1; m.word(0x5EC3, next); m.cpu.nz(m.get(next & 0xFF ? 0x5EC3 : 0x5EC4)); m.cpu.a = m.get(0x5EC0); m.flag(pce::I, false); return m.done(55); }
// @6e:723c speech goes on, wait
inline bool speech_waits(Core& m) { return rest(m, 0x723C); }
// @6e:723f speech counts
inline bool speech_counts(Core& m) {
    const int frame = m.get(at::frames), x = m.cpu.x, passed = (frame - m.get(0x2778 + x)) & 0xFF, rest_of_it = (m.get(0x272C + x) | m.get(0x2752 + x) << 8) - passed;
    const int left = speech_cut ? -1 : rest_of_it;
    m.put(0x2000, passed); m.put(0x272C + x, left); m.put(0x2752 + x, left >> 8); m.put(0x2778 + x, frame); m.spend(70); m.cpu.y = m.cpu.a = std::uint8_t(frame);
    return left >= 0 ? rest(m, 0x723C) : call(m, 0x7260, 0x3B0F);
}
// @6e:7263 speech ends
inline bool speech_ends(Core& m) { m.cpu.a = 0; return card(m, 0x7264); }
// @6e:726a speech is over
inline bool speech_is_over(Core& m) { m.put(0x72DB, 0); return m.jump(0x54E1, 9); }
// @6e:72d7 wait for the voice  ~4
inline bool wait_for_voice(Core& m) { return rest(m, 0x72D7); }
// @6e:72da voice  ~1
inline bool voice(Core& m) { if (m.get(0x72DB)) return rest(m, 0x72D7); if (!m.get(0x72DF)) m.bits(0x2081, 0x80, false); return call(m, 0x72E4, 0x670A, 14); }
// @6e:72e7 voice is over
inline bool voice_is_over(Core& m) { return next_command(m, 1); }
// @6e:72ea command: music is loaded
inline bool music_loaded(Core& m) { return other_bank(m, 0x72EA, 0x69); }
// @6e:7359 command: fade
inline bool fade(Core& m) { return call(m, 0x7359, 0x66DC); }
// @6e:735c fade begins
inline bool fade_begins(Core& m) { m.cpu.a = std::uint8_t(operand(m, 1)); return other_bank(m, 0x735E, 0x69); }
// @6e:7364 fade goes on
inline bool fade_waits(Core& m) { return rest(m, 0x7364); }
// @6e:7432 command: stage anew
inline bool stage_anew(Core& m) { if (m.get(at::video_control) & 0x80) return call(m, 0x7435, 0x4A5E); return next_command(m, 1); }
// @6e:74ae command: portrait
inline bool command_portrait(Core& m) { return call(m, 0x74AE, 0x7BBD); }
// @6e:74b4 command: draw portrait
inline bool command_draw_portrait(Core& m) { return call(m, 0x74B4, 0x7C21); }
// @6e:7515 command: save
inline bool command_save(Core& m) { return other_bank(m, 0x7515, 0x6B); }
// @6b:729a save from a script
inline bool save_from_script(Core& m) { m.cpu.a = 0xFE; m.cpu.x = 0; return m.jump(0x72A4, 8); }
// @6e:79ab wanted scripts, next one  ~1
inline bool next_wanted(Core& m) { if (m.get(0x79AC)) return m.done(13, m.get(0x79AC)); m.cpu.a = std::uint8_t(m.get(0x20A4) + 1); return m.jump(0x7973, 16); }
// @6e:7bbd portrait
inline bool portrait(Core& m) { m.cpu.a = m.get(0x20A4); return other_bank(m, 0x7BBF, 0x69); }
// @6e:7be6 portrait: what is behind it
inline bool portrait_background(Core& m) { return other_bank(m, 0x7BE6, 0x6C); }
// @6e:7bf4 portrait: frame
inline bool portrait_frame(Core& m) { return other_bank(m, 0x7BF4, 0x6C); }
// @6e:7bfa portrait: figures
inline bool portrait_figures(Core& m) { return call(m, 0x7BFA, 0x4A64); }
// @6e:7bfd portrait: window as before
inline bool portrait_window(Core& m) { return call(m, 0x7BFD, 0x7C66); }
// A caption is told twice: the first time only to measure it.
// @6e:7ea0 command: caption
inline bool caption(Core& m) { m.word(0x207E, 0x3123); m.put(0x20AB, m.get(0x327A)); ++m.cpu.y; m.cpu.a = std::uint8_t(operand(m, m.cpu.y)); m.spend(30); return other_bank(m, 0x7EB0, 0x6E); }
// @6e:7eb6 caption is measured
inline bool caption_measured(Core& m) { m.put(0x2073, 1); m.put(0x2074, 1); m.put(0x5EC8, 1); m.put(0x5EC6, 0); return call(m, 0x7EC2, 0x5044, 25); }
// @6e:7ec5 caption's window
inline bool caption_window(Core& m) { m.put(0x5EC8, 0); m.spend(5); return other_bank(m, 0x7EC8, 0x69); }
// @6e:7ece caption is shown
inline bool caption_shown(Core& m) { return m.jump(0x6B85, 4); }

// ---------------------------------------------------------------- reading from the disc (F8:3b00)

// @f8:3b03 read an area
inline bool to_read_area(Core& m) { return m.jump(0x3B7C, 4); }
// @f8:3b06 read an area's music
inline bool to_read_music(Core& m) { return m.jump(0x3BA1, 4); }
// @f8:3b0c play from the disc
inline bool to_play(Core& m) { return m.jump(0x3BE4, 4); }
// @f8:3b0f stop the disc
inline bool to_stop(Core& m) { return m.jump(0x3BF1, 4); }
// @f8:3b18 play a track
inline bool to_play_track(Core& m) { return m.jump(0x3D81, 4); }
inline bool card_until_done(Core& m, int from) { return call(m, from, 0x3CFB); }
inline bool card_call(Core& m, int from) { return call(m, from, 0x3CFF); }
// @f8:3b97 read: until it works
inline bool read_until_done(Core& m) { return card_until_done(m, 0x3B97); }
// Something for a machine with more memory, which this isn't.
inline bool no_more_memory(Core& m) { return !(m.get(at::card_flags) & 0x10); }
// @f8:3b9d read: more memory?
inline bool read_more(Core& m) { return call(m, 0x3B9D, 0x3DCE); }
// @f8:3dce more memory?
// @f8:3e34 more memory for music?
inline bool more_memory(Core& m) { return no_more_memory(m) && m.done(13); }
// @f8:3bc7 music: sound data from the disc
inline bool music_data(Core& m) { return call(m, 0x3BC7, 0x3D63); }
// @f8:3bca music: more memory?
inline bool music_more(Core& m) { return call(m, 0x3BCA, 0x3E34); }
// @f8:3bcd music: it worked
inline bool music_worked(Core& m) { m.flag(pce::C, false); return m.done(9); }
// @f8:3be4 play: from where
inline bool play_from(Core& m) { const int low = m.get(0x20FE) + 2, middle = m.get(0x20FD) + 0x30 + (low >> 8); m.put(0x20FE, low); m.put(0x20FD, middle); m.put(0x20FC, middle >> 8); m.put(0x20FF, 0x0E); m.cpu.a = 0x0E; return card_call(m, 0x3BEA); }
// @f8:3bf1 stop: begin
inline bool stop_begins(Core& m) { return card_call(m, 0x3BF1); }
// @f8:3bf7 stop: how far
inline bool stop_status(Core& m) { return card_call(m, 0x3BF7); }
// @f8:3bfd stop: has it?
inline bool stop_done(Core& m) { if (m.cpu.a) return card_call(m, 0x3BF7); m.cpu.a = m.get(0x22A4); return m.cpu.a ? m.jump(0x3C01, 12) : m.done(20, 0); }
// @f8:3c01 stop: wait for quiet
inline bool stop_wait(Core& m) { m.cpu.a = m.get(0x22A4); return m.cpu.a ? m.jump(0x3C01, 9) : m.done(14, 0); }
inline void keep_request(Core& m) { for (int i = 0; i < 8; ++i) m.put(at::disc_request_copy + i, m.get(at::disc_request + i)); m.cpu.x = 0xFF; m.spend(130); }
// @f8:3d63 sound data: disc ready?
inline bool sound_disc_ready(Core& m) { return card_call(m, 0x3D63); }
// @f8:3d69 sound data: read
inline bool sound_data_read(Core& m) { m.cpu.x = m.cpu.a; if (m.cpu.a) return card_call(m, 0x3D63); m.put(0x20FF, 0); keep_request(m); return card_call(m, 0x3D71); }
// @f8:3d77 sound data: did it work?
inline bool sound_data_done(Core& m) {
    m.cpu.x = m.cpu.a; if (!m.cpu.a) { m.flag(pce::C, false); return m.done(15); }
    for (int i = 0; i < 8; ++i) m.put(at::disc_request + i, m.get(at::disc_request_copy + i));
    keep_request(m); return card_call(m, 0x3D71);
}
// @f8:3d81 track: is it another?
inline bool track(Core& m) { m.push(m.cpu.x); if (m.cpu.x >= 0x80) return card_call(m, 0x3D8F); m.push(m.cpu.a); m.cpu.a = 0; return card_call(m, 0x3D88); }
// @f8:3d8e track: search
inline bool track_search(Core& m) { m.result(m.pop()); return card_call(m, 0x3D8F); }
// @f8:3d95 track: play to its end
inline bool track_play(Core& m) {
    const int number = m.cpu.a, next = (number & 15) == 9 ? number + 7 : number + 1; m.put(0x20F8, number); m.put(0x20FC, next > 0x99 ? next + 0x60 : next); m.put(0x20FB, 0x80);
    m.cpu.a = std::uint8_t((m.pop() & 0x3F) | 0x80); m.put(0x20FF, m.cpu.a); m.spend(50); return card_call(m, 0x3DA9);
}

// table made by tools/make_entries.py
inline constexpr LiveRoutine live_table[] = {
    {"nothing more to do", 0x68, 0x49D7, {0x60,0xAD,0x1F,0x31,0x18,0x69,0x01,0x8D}, kernel::live<nothing>},
    {"back from drawing the pointer", 0x68, 0x4AB0, {0x60,0x20,0x6F,0x48,0x2C,0x60,0x79,0x60}, kernel::live<nothing>},
    {"back from the figures' curtain", 0x68, 0x4AC5, {0x60,0x20,0x6F,0x48,0x2C,0x98,0x79,0x60}, kernel::live<nothing>},
    {"back from the figures' curtain, end", 0x68, 0x4ACC, {0x60,0x20,0x69,0x48,0x2C,0x61,0x7A,0x60}, kernel::live<nothing>},
    {"back from sound", 0x68, 0x4AD3, {0x60,0x8D,0xC3,0xED,0x9C,0xCC,0xED,0x9C}, kernel::live<nothing>},
    {"back from bank 69", 0x68, 0x4B15, {0x60,0xBA,0xBD,0x01,0x21,0x85,0x3D,0xBD}, kernel::live<nothing>},
    {"room was made", 0x69, 0x67AA, {0x60,0xAD,0x3C,0x26,0xAE,0x3D,0x26,0xF0}, kernel::live<nothing>},
    {"music stops", 0x6C, 0x7AA0, {0x60,0x8D,0x86,0x32,0xA2,0x01,0x4C,0x18}, kernel::live<nothing>},
    {"disc stops", 0x6C, 0x7AC4, {0x60,0xA9,0x0C,0x85,0xF8,0xA9,0x13,0x4C}, kernel::live<nothing>},
    {"figure is drawn", 0x6D, 0x668D, {0x60,0xC9,0x08,0x90,0xD0,0xBC,0x8C,0x29}, kernel::live<nothing>},
    {"leader stands", 0x6D, 0x6846, {0x60,0x89,0x40,0xF0,0x07,0x29,0x07,0x9D}, kernel::live<nothing>},
    {"idle for now", 0x6D, 0x6E28, {0x60,0xA6,0x2C,0xBD,0xF4,0x28,0x89,0x38}, kernel::live<nothing>},
    {"music begins", 0x6E, 0x6B52, {0x60,0xB1,0x93,0x29,0x03,0x8D,0xA9,0x35}, kernel::live<nothing>},
    {"portrait is there", 0x6E, 0x7C00, {0x60,0xA5,0xA4,0x20,0x57,0x48,0x2C,0x35}, kernel::live<nothing>},
    {"disc fades", 0x69, 0x6783, {0x60,0xAD,0x43,0x26,0xCD,0x42,0x26,0xF0}, kernel::live<nothing>},
    {"area has no program", 0x73, 0x6015, {0x60,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}, kernel::live<nothing>},
    {"files are read", 0xF8, 0x3BA0, {0x60,0x20,0x07,0x3C,0xA5,0xF8,0x38,0xE9}, kernel::live<nothing>},
    {"disc plays", 0xF8, 0x3BF0, {0x60,0x20,0xFF,0x3C,0x2C,0x42,0xE0,0x20}, kernel::live<nothing>},
    {"track plays", 0xF8, 0x3DAF, {0x60,0x48,0xA9,0xC0,0x8D,0x9F,0x3D,0x68}, kernel::live<nothing>},
    {"piece of a page", 0x68, 0x4353, {0xA8,0xB9,0xD1,0x43,0x18,0x6D,0xD7,0x30}, kernel::live<piece_of_a_page>},
    {"window for speech", 0x68, 0x4930, {0xAD,0x21,0x31,0xD0,0x4F,0x44,0x1C,0xAE}, kernel::live<speech_window>},
    {"window for speech, above or below", 0x68, 0x4940, {0xA5,0x64,0xC9,0x11,0x90,0x04,0xA9,0x02}, kernel::live<speech_window_place>},
    {"window for speech, sound", 0x68, 0x494D, {0xA9,0x04,0x20,0xCD,0x4A,0x60,0xDF,0x80}, kernel::live<speech_window_sound>},
    {"window for speech below", 0x68, 0x496D, {0xAD,0x21,0x31,0xD0,0x12,0x44,0xDF,0x20}, kernel::live<speech_window_below>},
    {"open window", 0x68, 0x4978, {0x48,0xDA,0x5A,0x20,0x69,0x48,0x2C,0x39}, kernel::live<open_window>},
    {"window is there", 0x68, 0x4981, {0x7A,0xFA,0x68,0x60,0x20,0x78,0x49,0xA9}, kernel::live<registers_back>},
    {"window is gone", 0x68, 0x499E, {0x80,0xE1,0x62,0x8D,0xAD,0x49,0x80,0x03}, kernel::live<registers_back>},
    {"open window with a margin", 0x68, 0x4985, {0x20,0x78,0x49,0xA9,0x02,0x8D,0x1B,0x31}, kernel::live<open_with_margin>},
    {"window's margin", 0x68, 0x4988, {0xA9,0x02,0x8D,0x1B,0x31,0x85,0x73,0x60}, kernel::live<window_margin>},
    {"close window", 0x68, 0x4990, {0x48,0xDA,0x5A,0xAD,0x21,0x31,0xF0,0xE9}, kernel::live<close_window>},
    {"close next window", 0x68, 0x49A9, {0xAD,0x21,0x31,0xC9,0x00,0xD0,0xF6,0x60}, kernel::live<one_more_window>},
    {"close all windows", 0x68, 0x49A0, {0x62,0x8D,0xAD,0x49,0x80,0x03,0x20,0x90}, kernel::live<close_all>},
    {"put stage away", 0x68, 0x49B1, {0xBF,0x82,0x23,0xB7,0x82,0x20,0x94,0x41}, kernel::live<put_stage_away>},
    {"stage comes back", 0x68, 0x4A2D, {0x3F,0x82,0x2D,0x77,0xF3,0x67,0xF3,0x37}, kernel::live<stage_comes_back>},
    {"stage is there", 0x68, 0x4A51, {0x20,0x5E,0x4A,0xA9,0x02,0x8D,0x1F,0x22}, kernel::live<stage_is_there>},
    {"stage in the light", 0x68, 0x4A54, {0xA9,0x02,0x8D,0x1F,0x22,0xF7,0xF3,0xE7}, kernel::live<stage_in_the_light>},
    {"everything in its place", 0x68, 0x4A5E, {0x20,0x57,0x48,0x2C,0xB1,0x62,0x20,0x63}, kernel::live<everything_placed>},
    {"figures in their places", 0x68, 0x4A64, {0x20,0x63,0x48,0x2C,0x2E,0x60,0x20,0x63}, kernel::live<figures_placed>},
    {"figures behind what is before them", 0x68, 0x4A6A, {0x20,0x63,0x48,0x2C,0x53,0x60,0x20,0x3C}, kernel::live<figures_masked>},
    {"figures to the screen", 0x68, 0x4A70, {0x20,0x3C,0x5C,0x4C,0x94,0x41,0x38,0x2A}, kernel::live<figures_sent>},
    {"figures from the next picture on", 0x68, 0x4A73, {0x4C,0x94,0x41,0x38,0x2A,0xAA,0x68,0x8D}, kernel::live<figures_from_next_picture>},
    {"draw the pointer", 0x68, 0x4AAA, {0x20,0x6F,0x48,0x2C,0x3C,0x76,0x60,0x20}, kernel::live<draw_pointer>},
    {"figures' curtain", 0x68, 0x4ABF, {0x20,0x6F,0x48,0x2C,0x7F,0x79,0x60,0x20}, kernel::live<curtain>},
    {"figures' curtain opens", 0x68, 0x4AC6, {0x20,0x6F,0x48,0x2C,0x98,0x79,0x60,0x20}, kernel::live<curtain_opens>},
    {"play sound", 0x68, 0x4ACD, {0x20,0x69,0x48,0x2C,0x61,0x7A,0x60,0x8D}, kernel::live<play_sound>},
    {"from bank 69", 0x68, 0x4B0F, {0x20,0x57,0x48,0x2C,0x55,0x71,0x60,0xBA}, kernel::live<from_bank_69>},
    {"answer", 0x68, 0x4B6E, {0xA6,0x2C,0xBC,0xFE,0x29,0x99,0x24,0x2A}, kernel::live<answer>},
    {"take figure away", 0x68, 0x4BA2, {0xA6,0x2C,0xBC,0x8C,0x29,0xA9,0xFF,0x9D}, kernel::live<take_figure_away>},
    {"free set", 0x68, 0x4C4B, {0x82,0xBD,0xD8,0x2B,0x30,0x07,0xE8,0xE0}, kernel::live<find_free_set>},
    {"remember set", 0x68, 0x5DDA, {0xAE,0xEC,0x2B,0x20,0xFD,0x5D,0xA5,0x39}, kernel::live<remember>},
    {"recall set", 0x68, 0x5E13, {0xAE,0xEC,0x2B,0xBD,0x3D,0x2C,0x8D,0xEB}, kernel::live<recall>},
    {"small things", 0x68, 0x5238, {0x0A,0xA8,0xB9,0x4C,0x52,0x85,0x38,0xB9}, kernel::live<find_small_things>},
    {"new figure from here", 0x68, 0x4D52, {0xDA,0x5A,0x20,0xD4,0x5B,0xB0,0x39,0xBA}, kernel::live<new_figure_here>},
    {"new figure's numbers", 0x68, 0x4D57, {0xB0,0x39,0xBA,0x48,0xBD,0x03,0x21,0x85}, kernel::live<new_figure_numbers>},
    {"figure's x", 0x68, 0x4EB6, {0x18,0x79,0x01,0x2D,0x85,0x5E,0x62,0x79}, kernel::live<figure_x>},
    {"figure's y", 0x68, 0x4ED3, {0x18,0x79,0x41,0x2D,0x85,0x60,0x62,0x79}, kernel::live<figure_y>},
    {"where a figure stands", 0x6D, 0x659F, {0xBC,0x8C,0x29,0x62,0x20,0xB6,0x4E,0x62}, kernel::live<where_figure_stands>},
    {"where somebody stands, and wants to go", 0x6D, 0x6595, {0xBD,0xEA,0x27,0x85,0x66,0xBD,0x10,0x28}, kernel::live<where_somebody_goes>},
    {"where a figure stands, and wants to go", 0x6D, 0x6593, {0xA6,0x2C,0xBD,0xEA,0x27,0x85,0x66,0xBD}, kernel::live<where_and_whereto>},
    {"button is awaited", 0x68, 0x50A3, {0x20,0x6F,0x48,0x2C,0x20,0x79,0x20,0x87}, kernel::live<sign_wanted>},
    {"sign's place", 0x68, 0x50A9, {0x20,0x87,0x48,0x2C,0x8A,0x62,0xE7,0x80}, kernel::live<sign_placed>},
    {"sign blinks", 0x68, 0x50AF, {0xE7,0x80,0x9C,0x5D,0x2B,0x20,0xC4,0x54}, kernel::live<sign_blinks>},
    {"button came, sound", 0x68, 0x50D1, {0xA9,0x05,0x20,0xCD,0x4A,0x67,0x80,0x20}, kernel::live<button_sound>},
    {"button came", 0x68, 0x50D6, {0x67,0x80,0x20,0x87,0x48,0x2C,0xC0,0x62}, kernel::live<button_came>},
    {"sign goes", 0x68, 0x50DE, {0x20,0x6F,0x48,0x2C,0x4D,0x79,0x20,0xC4}, kernel::live<sign_goes>},
    {"sign is gone", 0x68, 0x50E4, {0x20,0xC4,0x54,0xA6,0x2C,0x80,0x99,0xAD}, kernel::live<sign_is_gone>},
    {"message goes on", 0x68, 0x50E7, {0xA6,0x2C,0x80,0x99,0xAD,0x56,0x2B,0xF0}, kernel::live<message_goes_on>},
    {"colours of a set, one of them", 0x68, 0x5984, {0xDA,0x20,0x94,0x59,0x68,0x0A,0x18,0x65}, kernel::live<one_colour>},
    {"colours of a set, found", 0x68, 0x5988, {0x68,0x0A,0x18,0x65,0x12,0x85,0x12,0x90}, kernel::live<one_colour_found>},
    {"sign for a button", 0x71, 0x628A, {0xA9,0x10,0x20,0x52,0x4D,0x80,0x06,0x00}, kernel::live<button_sign>},
    {"sign for a button, its place", 0x71, 0x628F, {0x80,0x06,0x00,0x81,0x00,0x00,0x00,0x00}, kernel::live<button_sign_place>},
    {"sign's pictures", 0x6D, 0x7920, {0xAD,0x75,0x34,0x8D,0xEC,0x2B,0xA9,0x00}, kernel::live<sign_pictures>, false, 7},
    {"sign's pictures loaded", 0x6D, 0x7941, {0xA9,0x04,0x20,0x38,0x52,0x20,0xDA,0x5D}, kernel::live<sign_pictures_loaded>},
    {"sign's pictures over", 0x6D, 0x794D, {0xCE,0x27,0x79,0xD0,0xFA,0xAE,0x75,0x34}, kernel::live<sign_pictures_over>},
    {"small pictures", 0x6D, 0x78C7, {0xAD,0x74,0x34,0x8D,0xEC,0x2B,0xA9,0x00}, kernel::live<small_pictures>, false, 7},
    {"small pictures loaded", 0x6D, 0x78E8, {0xA9,0x03,0x20,0x38,0x52,0x20,0xDA,0x5D}, kernel::live<small_pictures_loaded>},
    {"small pictures over", 0x6D, 0x78F4, {0xCE,0xCE,0x78,0xD0,0xFA,0xAE,0x74,0x34}, kernel::live<small_pictures_over>},
    {"small pictures' colours", 0x6D, 0x7914, {0x6F,0xF3,0x05,0xA9,0x02,0x8D,0x1F,0x22}, kernel::live<small_pictures_colours>},
    {"leaving: the picture fades", 0x69, 0x6692, {0xAD,0x52,0x32,0x20,0x5B,0x68,0xA9,0x29}, kernel::live<leaving>},
    {"leaving: scripts for it", 0x69, 0x6698, {0xA9,0x29,0x20,0x75,0x48,0x2C,0x69,0x79}, kernel::live<leaving_scripts>},
    {"leaving: wait", 0x69, 0x66A0, {0x20,0xC4,0x54,0xAD,0x52,0x32,0x30,0x0A}, kernel::live<leaving_wait>},
    {"leaving: the room's script", 0x69, 0x66A8, {0xA9,0x0E,0xA2,0x29,0x20,0x75,0x48,0x2C}, kernel::live<leaving_room>},
    {"arriving: the area's own script", 0x69, 0x66C1, {0x20,0x9A,0x67,0x20,0x75,0x48,0x2C,0x27}, kernel::live<area_script>},
    {"arriving: run the scripts", 0x69, 0x66C4, {0x20,0x75,0x48,0x2C,0x27,0x79,0xA9,0x01}, kernel::live<area_scripts_run>},
    {"arriving: the room is built", 0x69, 0x66CA, {0xA9,0x01,0x20,0x75,0x48,0x2C,0x63,0x79}, kernel::live<room_built_by_scripts>},
    {"arriving: wait for the room", 0x69, 0x66D2, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<wait_for_room>},
    {"arriving: the room's scripts", 0x69, 0x66DF, {0xA9,0x0E,0xA2,0x28,0x20,0x75,0x48,0x2C}, kernel::live<room_scripts>},
    {"arriving: run them", 0x69, 0x66E9, {0x20,0x75,0x48,0x2C,0x27,0x79,0x20,0xAB}, kernel::live<room_scripts_run>},
    {"arriving: the way in", 0x69, 0x66EF, {0x20,0xAB,0x67,0x20,0x75,0x48,0x2C,0x63}, kernel::live<way_in>},
    {"which way in", 0x69, 0x67AB, {0xAD,0x3C,0x26,0xAE,0x3D,0x26,0xF0,0x02}, kernel::live<which_way_in>},
    {"arriving: wait for the party", 0x69, 0x66F8, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<wait_for_party>},
    {"arrived: scripts for it", 0x69, 0x6700, {0xA9,0x28,0x20,0x75,0x48,0x2C,0x69,0x79}, kernel::live<arrived_scripts>},
    {"arrived: wait", 0x69, 0x6708, {0x20,0xC4,0x54,0x20,0x57,0x48,0x2C,0xBC}, kernel::live<arrived_wait>},
    {"arrived: everybody stands", 0x69, 0x670B, {0x20,0x57,0x48,0x2C,0xBC,0x63,0x27,0x82}, kernel::live<everybody_stands>},
    {"arrived: light", 0x69, 0x6711, {0x27,0x82,0xA9,0x02,0x20,0x57,0x68,0x9C}, kernel::live<arrived_light>},
    {"stage comes to light", 0x69, 0x6857, {0x38,0x2A,0x80,0x01,0x0A,0x0A,0xAA,0xA4}, kernel::live<comes_to_light>},
    {"stage goes dark", 0x69, 0x685B, {0x0A,0x0A,0xAA,0xA4,0x2C,0x68,0x99,0xB2}, kernel::live<goes_dark>},
    {"arrived: last scripts", 0x69, 0x671D, {0xA9,0x26,0x20,0x75,0x48,0x2C,0x63,0x79}, kernel::live<last_scripts>},
    {"arrived: wait for them", 0x69, 0x6725, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<wait_for_last>},
    {"new area: sound off", 0x69, 0x6738, {0x20,0x69,0x48,0x2C,0x5C,0x7A,0x9C,0x85}, kernel::live<new_area_quiet>},
    {"new area: disc fades", 0x69, 0x673E, {0x9C,0x85,0x32,0x44,0x2A,0x20,0x57,0x48}, kernel::live<new_area_disc>},
    {"disc fades out", 0x69, 0x676D, {0xAD,0x86,0x32,0xCD,0x85,0x32,0xD0,0x03}, kernel::live<disc_fades>},
    {"new area: no program yet", 0x69, 0x6743, {0x20,0x57,0x48,0x2C,0x01,0x62,0xAD,0x43}, kernel::live<no_program_yet>},
    {"forget the area's program", 0x69, 0x6201, {0xA9,0xFF,0x8D,0x00,0x60,0x8D,0x01,0x60}, kernel::live<forget_program>},
    {"new area: read it", 0x69, 0x6749, {0xAD,0x43,0x26,0x20,0x03,0x3B,0x20,0x69}, kernel::live<read_new_area>},
    {"new area: its sounds", 0x69, 0x674F, {0x20,0x69,0x48,0x2C,0xF8,0x79,0x20,0x51}, kernel::live<new_area_sounds>},
    {"new area: its program", 0x69, 0x6755, {0x20,0x51,0x48,0x2C,0x00,0x60,0x44,0x27}, kernel::live<new_area_program>},
    {"new area: its music", 0x69, 0x675B, {0x44,0x27,0x7F,0x86,0x0C,0xFF,0x20,0x09}, kernel::live<new_area_music>},
    {"new area: is button I held?", 0x69, 0x675D, {0x7F,0x86,0x0C,0xFF,0x20,0x09,0xAD,0x28}, kernel::live<new_area_ready>},
    {"music of an area", 0x69, 0x6784, {0xAD,0x43,0x26,0xCD,0x42,0x26,0xF0,0x0C}, kernel::live<area_music>},
    {"music of an area is loaded", 0x69, 0x6790, {0x68,0xB0,0x05,0x8D,0x42,0x26,0x44,0xD5}, kernel::live<area_music_loaded>},
    {"area's first script", 0x69, 0x679A, {0xAD,0x3B,0x26,0xD0,0x0B,0xA9,0x0F,0xAE}, kernel::live<first_script>},
    {"transition by a task", 0x69, 0x6844, {0x8D,0x51,0x68,0x20,0x16,0x4B,0x2C,0x50}, kernel::live<transition_task>},
    {"transition by a task, wait", 0x69, 0x684D, {0x4C,0x61,0x4B,0xA9,0x00,0x44,0x08,0x4C}, kernel::live<transition_task_wait>, false, 4},
    {"transition task", 0x69, 0x6850, {0xA9,0x00,0x44,0x08,0x4C,0x6C,0x4B,0x38}, kernel::live<transition_task_runs>, false, 1},
    {"transition task is over", 0x69, 0x6854, {0x4C,0x6C,0x4B,0x38,0x2A,0x80,0x01,0x0A}, kernel::live<transition_task_over>},
    {"transition over", 0x69, 0x6887, {0xA6,0x2C,0xBD,0xD8,0x29,0x48,0xBD,0xB2}, kernel::live<transition_ends>},
    {"light at once", 0x69, 0x68A3, {0xA9,0x02,0x8D,0x1F,0x22,0x20,0x94,0x41}, kernel::live<light_at_once>},
    {"light at once: figures", 0x69, 0x68AB, {0x20,0x5E,0x4A,0xF7,0xF3,0xE7,0xF3,0x20}, kernel::live<light_figures>},
    {"light at once: picture", 0x69, 0x68AE, {0xF7,0xF3,0xE7,0xF3,0x20,0x94,0x41,0x80}, kernel::live<light_picture>},
    {"light at once is over", 0x69, 0x68B5, {0x80,0xD0,0x77,0xF3,0x67,0xF3,0x80,0xCA}, kernel::live<light_over>},
    {"dark at once", 0x69, 0x68B7, {0x77,0xF3,0x67,0xF3,0x80,0xCA,0x20,0x57}, kernel::live<dark_at_once>},
    {"area's own program", 0x73, 0x6000, {0x4C,0x15,0x60,0x4C,0x15,0x60,0x4C,0x15}, kernel::live<area_program>},
    {"area's sounds", 0x6C, 0x79F8, {0x64,0xF8,0x62,0x20,0x24,0x3B,0xA9,0x02}, kernel::live<sounds_1>},
    {"area's sounds 2", 0x6C, 0x79FE, {0xA9,0x02,0x85,0xF8,0xA9,0x02,0x20,0x24}, kernel::live<sounds_2>},
    {"find sound data", 0x6C, 0x79CA, {0xEF,0x83,0x1D,0xA5,0x3F,0x53,0x10,0xA0}, kernel::live<sound_data>},
    {"area's sounds 3", 0x6C, 0x7A07, {0x20,0xCA,0x79,0x85,0xF8,0x1A,0x85,0xF9}, kernel::live<sounds_3>},
    {"area's sounds 4", 0x6C, 0x7A14, {0xC2,0x44,0x3B,0xA9,0x04,0x20,0x24,0x3B}, kernel::live<sounds_4>},
    {"area's sounds 5", 0x6C, 0x7A1C, {0xA0,0x0A,0x44,0x32,0xA9,0x05,0x20,0x24}, kernel::live<sounds_5>},
    {"area's sounds 6", 0x6C, 0x7A25, {0xA0,0x02,0x44,0x29,0xA9,0x06,0x20,0x24}, kernel::live<sounds_6>},
    {"area's sounds 7", 0x6C, 0x7A2E, {0xA0,0x04,0x44,0x20,0xA9,0x07,0x20,0x24}, kernel::live<sounds_7>},
    {"area's sounds 8", 0x6C, 0x7A37, {0xA0,0x06,0x44,0x17,0xA9,0x08,0x20,0x24}, kernel::live<sounds_8>},
    {"area's sounds 9", 0x6C, 0x7A40, {0xA0,0x08,0x44,0x0E,0xA9,0x09,0x20,0x24}, kernel::live<sounds_9>},
    {"area's sounds 10", 0x6C, 0x7A49, {0xA9,0x4C,0x85,0xF8,0xA9,0x0A,0x4C,0x24}, kernel::live<sounds_10>},
    {"sounds off", 0x6C, 0x7A5C, {0xA9,0x01,0x4C,0x24,0x3B,0xDA,0x5A,0xA8}, kernel::live<sounds_off>},
    {"ask the player", 0x6C, 0x7A6A, {0x20,0x24,0x3B,0x7A,0xFA,0x60,0x1A,0xF0}, kernel::live<ask>},
    {"player was asked", 0x6C, 0x7A6D, {0x7A,0xFA,0x60,0x1A,0xF0,0x06,0x1A,0xF0}, kernel::live<asked>},
    {"music, unless it plays already", 0x6C, 0x7A86, {0xCD,0x85,0x32,0xF0,0x23,0x48,0x44,0x21}, kernel::live<music>},
    {"other music", 0x6C, 0x7A8E, {0x68,0x8D,0x85,0x32,0x30,0x15,0xCD,0x86}, kernel::live<other_music>},
    {"music off", 0x6C, 0x7AAF, {0xAD,0x85,0x32,0xF0,0x10,0x44,0x04,0x9C}, kernel::live<music_off>},
    {"music is off", 0x6C, 0x7AB6, {0x9C,0x85,0x32,0x60,0x30,0x09,0xA9,0x0D}, kernel::live<music_is_off>},
    {"music fades", 0x6C, 0x7ABA, {0x30,0x09,0xA9,0x0D,0x20,0x1E,0x3B,0x2C}, kernel::live<music_fades>},
    {"forget a window's text", 0x6C, 0x662E, {0x20,0x6A,0x66,0x20,0x77,0x45,0x85,0x74}, kernel::live<forget_window_text>},
    {"close window: its text", 0x6C, 0x7976, {0x20,0x69,0x48,0x2C,0x2E,0x66,0xA9,0x00}, kernel::live<closing_text>, false, -1, -1, 6},
    {"close window: what was behind", 0x6C, 0x797C, {0xA9,0x00,0xD0,0x03,0x20,0xE9,0x78,0x20}, kernel::live<closing_background>, false, 1},
    {"close window: figures", 0x6C, 0x7983, {0x20,0x64,0x4A,0xAC,0x21,0x31,0xF0,0x04}, kernel::live<closing_figures>},
    {"show pose", 0x6D, 0x6550, {0x29,0x1F,0x9D,0x70,0x2A,0x1D,0x82,0x28}, kernel::live<pose>},
    {"look where one goes", 0x6D, 0x6577, {0xBD,0xF4,0x28,0x29,0x07,0x0A,0x0A,0x8D}, kernel::live<look_where_one_goes>},
    {"stand still", 0x6D, 0x658A, {0xA6,0x2C,0xBD,0x70,0x2A,0x29,0xFC,0x80}, kernel::live<stand_still>},
    {"person is drawn", 0x6D, 0x6686, {0x7A,0x20,0x63,0x48,0x2C,0xBF,0x61,0x60}, kernel::live<person_drawn>},
    {"leader waits for a direction", 0x6D, 0x6828, {0xA6,0x2C,0xA9,0xFF,0x9D,0xF4,0x28,0xAD}, kernel::live<leader_stands>},
    {"leader has touched something", 0x6D, 0x68EA, {0x80,0xF0,0xBC,0x8C,0x29,0xBD,0xF4,0x28}, kernel::live<leader_stands>},
    {"leader's turn", 0x6D, 0x6838, {0x8F,0x83,0x0B,0xBD,0xF4,0x28,0x10,0x07}, kernel::live<leaders_turn>},
    {"leader can't go there", 0x6D, 0x685A, {0x90,0x13,0xA6,0x2C,0x20,0x77,0x65,0xAD}, kernel::live<leader_blocked>},
    {"scripts for a wall", 0x6D, 0x68E2, {0xA9,0x27,0x20,0x75,0x48,0x2C,0x59,0x79}, kernel::live<wall_scripts>},
    {"guard shouts", 0x6D, 0x7081, {0xA9,0x11,0x20,0x69,0x48,0x2C,0x61,0x7A}, kernel::live<guard_shouts>},
    {"guard has shouted", 0x6D, 0x7089, {0x18,0x60,0xA6,0x2C,0xDE,0xBC,0x2A,0x10}, kernel::live<guard_has_shouted>},
    {"idle, next time", 0x6D, 0x6EC8, {0x4C,0xEA,0x6D,0xA6,0x2C,0xBD,0x96,0x2A}, kernel::live<idle_next_time>},
    {"command over", 0x6E, 0x6987, {0x4C,0x63,0x64,0x20,0x6F,0x48,0x2C,0x14}, kernel::live<over_1>},
    {"command over, window", 0x6E, 0x6B88, {0x4C,0x63,0x64,0xB1,0x93,0xF0,0x0D,0xC9}, kernel::live<over_1>},
    {"command over, party", 0x6E, 0x710F, {0x4C,0x63,0x64,0xB1,0x93,0x20,0x69,0x48}, kernel::live<over_1>},
    {"command over, music", 0x6E, 0x72F0, {0x4C,0x63,0x64,0x44,0x1B,0xB0,0x08,0xB1}, kernel::live<over_1>},
    {"command over, stage", 0x6E, 0x7438, {0x4C,0x63,0x64,0x20,0x57,0x48,0x2C,0xBC}, kernel::live<over_1>},
    {"command over, portrait", 0x6E, 0x74B1, {0x4C,0x63,0x64,0x20,0x21,0x7C,0x4C,0x63}, kernel::live<over_1>},
    {"command over, new portrait", 0x6E, 0x74B7, {0x4C,0x63,0x64,0xB1,0x93,0xF0,0x0D,0xC9}, kernel::live<over_1>},
    {"command over, saved", 0x6E, 0x751B, {0x4C,0x63,0x64,0xB1,0x93,0x8D,0x3E,0x32}, kernel::live<over_1>},
    {"command over, line by number", 0x6E, 0x6571, {0x4C,0x63,0x64,0x8D,0x98,0x65,0x20,0x16}, kernel::live<over_1>},
    {"command over, someone left", 0x6E, 0x6ADF, {0x4C,0x63,0x64,0x20,0x57,0x48,0x2C,0xBC}, kernel::live<over_1>},
    {"command over, someone joined", 0x6E, 0x6AA5, {0x4C,0x63,0x64,0x20,0x6F,0x48,0x2C,0x94}, kernel::live<over_1>},
    {"command over, someone gone", 0x6E, 0x6AAE, {0x4C,0x63,0x64,0xAD,0x38,0x32,0x48,0xA9}, kernel::live<over_1>},
    {"command over, song", 0x6E, 0x6B11, {0x4C,0x5D,0x64,0x44,0x18,0x4C,0x5D,0x64}, kernel::live<over_2>},
    {"command over, window closed", 0x6E, 0x6B9F, {0x4C,0x5D,0x64,0xAD,0x21,0x31,0x38,0xF1}, kernel::live<over_2>},
    {"command over, breath", 0x6E, 0x70EC, {0x4C,0x5D,0x64,0xFF,0x00,0xA5,0xA4,0x20}, kernel::live<over_2>},
    {"command over, sound", 0x6E, 0x711A, {0x4C,0x5D,0x64,0xB1,0x93,0xC9,0xF0,0xF0}, kernel::live<over_2>},
    {"command over, line", 0x6E, 0x656A, {0x4C,0x5D,0x64,0xA5,0x99,0x44,0x03,0x4C}, kernel::live<over_2>},
    {"command over, fade", 0x6E, 0x736F, {0x4C,0x5D,0x64,0xAD,0x81,0x32,0x4A,0x4A}, kernel::live<over_2>},
    {"command over, pictures", 0x6E, 0x7142, {0x4C,0x57,0x64,0x20,0xDC,0x66,0xB1,0x93}, kernel::live<over_3>},
    {"command over, colours", 0x6E, 0x7136, {0x4C,0x57,0x64,0xC8,0xB1,0x93,0x20,0x57}, kernel::live<over_3>},
    {"command by number", 0x6E, 0x609D, {0xA0,0x01,0xB2,0x93,0xC9,0xE0,0x90,0x03}, kernel::live<command>},
    {"command's routine", 0x6E, 0x688A, {0x0A,0xAA,0xB0,0x03,0x7C,0x94,0x68,0x7C}, kernel::live<command_routine>},
    {"script ends: windows close", 0x6E, 0x60E9, {0x20,0xA0,0x49,0x20,0xE3,0x54,0x27,0x84}, kernel::live<ending_windows>},
    {"script ends: its task too", 0x6E, 0x60EC, {0x20,0xE3,0x54,0x27,0x84,0xA4,0x97,0xBE}, kernel::live<ending_task>},
    {"say a line", 0x6E, 0x6566, {0xB1,0x93,0x44,0x0A,0x4C,0x5D,0x64,0xA5}, kernel::live<say>},
    {"say the line with this number", 0x6E, 0x656D, {0xA5,0x99,0x44,0x03,0x4C,0x63,0x64,0x8D}, kernel::live<say_result>},
    {"line has its task", 0x6E, 0x657D, {0xA5,0x97,0x9D,0xFE,0x29,0xAA,0xFE,0x08}, kernel::live<line_has_task>},
    {"line: window", 0x6E, 0x6587, {0x20,0x30,0x49,0xA9,0x23,0x85,0x7E,0xA9}, kernel::live<line_window>},
    {"line: unpack it", 0x6E, 0x658A, {0xA9,0x23,0x85,0x7E,0xA9,0x31,0x85,0x7F}, kernel::live<line_unpacked>},
    {"line: tell it", 0x6E, 0x659F, {0xA9,0x23,0x85,0x7C,0xA9,0x31,0x85,0x7D}, kernel::live<line_told>},
    {"task of a figure", 0x6E, 0x6697, {0xA8,0x10,0x0A,0xC9,0xFF,0xF0,0x04,0xAE}, kernel::live<task_of_figure>},
    {"command: bank 69", 0x6E, 0x6981, {0x20,0x57,0x48,0x2C,0x05,0x60,0x4C,0x63}, kernel::live<command_69>},
    {"command: borrow pictures", 0x6E, 0x6A5C, {0xB1,0x93,0x20,0xB0,0x4B,0x44,0x03,0x4C}, kernel::live<borrow>},
    {"command: borrowed pictures", 0x6E, 0x6A61, {0x44,0x03,0x4C,0x5D,0x64,0xA9,0x80,0x8D}, kernel::live<borrowed>},
    {"start music", 0x6E, 0x6B4C, {0x20,0x69,0x48,0x2C,0x86,0x7A,0x60,0xB1}, kernel::live<start_music>},
    {"command: open window", 0x6E, 0x6B85, {0x20,0x78,0x49,0x4C,0x63,0x64,0xB1,0x93}, kernel::live<command_window>},
    {"command: walk", 0x6E, 0x6F8F, {0xA9,0x18,0x8D,0xD6,0x6F,0x20,0xDC,0x66}, kernel::live<walk>},
    {"command: walk begins", 0x6E, 0x6F97, {0xB1,0x93,0x20,0x97,0x66,0xBD,0x40,0x29}, kernel::live<walk_begins>},
    {"walk goes on", 0x6E, 0x6FC8, {0x80,0xF3,0xBD,0x78,0x27,0xF0,0x10,0xBD}, kernel::live<walk_goes_on>},
    {"walk goes on, next step", 0x6E, 0x6FBD, {0xBC,0x2C,0x27,0xB9,0xF4,0x28,0x30,0x05}, kernel::live<walk_goes_on>},
    {"command: breathe", 0x6E, 0x70D6, {0x20,0xDC,0x66,0xB1,0x93,0x8D,0xA9,0x7A}, kernel::live<breathe>},
    {"breathing", 0x6E, 0x70D9, {0xB1,0x93,0x8D,0xA9,0x7A,0xAD,0x21,0x31}, kernel::live<breathing>},
    {"breathed", 0x6E, 0x70E6, {0x2C,0xA9,0x7A,0x20,0x0A,0x67,0x4C,0x5D}, kernel::live<breathed>},
    {"command: party stands there", 0x6E, 0x7105, {0xA5,0x9A,0xA6,0x99,0x20,0x57,0x48,0x2C}, kernel::live<party_stands>},
    {"command: sound", 0x6E, 0x7112, {0xB1,0x93,0x20,0x69,0x48,0x2C,0x61,0x7A}, kernel::live<command_sound>},
    {"command: colours of the stage", 0x6E, 0x711D, {0xB1,0x93,0xC9,0xF0,0xF0,0x16,0x20,0x8A}, kernel::live<stage_colours>},
    {"command: speech", 0x6E, 0x71C4, {0x9C,0x42,0x26,0x44,0x64,0x44,0x38,0xC8}, kernel::live<speech>},
    {"disc for speech", 0x6E, 0x722D, {0xAD,0x85,0x32,0x30,0x06,0x20,0x69,0x48}, kernel::live<disc_for_speech>},
    {"disc is ours", 0x6E, 0x7238, {0x9C,0x86,0x32,0x60,0x20,0xC4,0x54,0xAD}, kernel::live<disc_is_ours>},
    {"speech's place", 0x6E, 0x7203, {0xA0,0x01,0xB1,0x93,0x85,0xFE,0xC8,0xB1}, kernel::live<find_speech>},
    {"speech: read it", 0x6E, 0x71C9, {0x44,0x38,0xC8,0xB1,0x93,0x48,0x85,0xF8}, kernel::live<read_speech>},
    {"read from the disc for speech", 0x6E, 0x7ED9, {0x20,0x0C,0x3B,0x78,0xEA,0xEE,0xBE,0x5E}, kernel::live<read_for_speech>},
    {"speech: from the next frame on", 0x6E, 0x7EDC, {0x78,0xEA,0xEE,0xBE,0x5E,0xAD,0xBF,0x5E}, kernel::live<speech_next_frame>},
    {"speech goes on, wait", 0x6E, 0x723C, {0x20,0xC4,0x54,0xAD,0x41,0x22,0xA8,0x38}, kernel::live<speech_waits>},
    {"speech counts", 0x6E, 0x723F, {0xAD,0x41,0x22,0xA8,0x38,0xFD,0x78,0x27}, kernel::live<speech_counts>},
    {"speech ends", 0x6E, 0x7263, {0x62,0x20,0x1E,0x3B,0x2C,0x2D,0xE0,0x9C}, kernel::live<speech_ends>},
    {"speech is over", 0x6E, 0x726A, {0x9C,0xDB,0x72,0x4C,0xE1,0x54,0xF7,0x81}, kernel::live<speech_is_over>},
    {"wait for the voice", 0x6E, 0x72D7, {0x20,0xC4,0x54,0xA9,0x00,0xD0,0xF9,0xA9}, kernel::live<wait_for_voice>, false, 4},
    {"voice", 0x6E, 0x72DA, {0xA9,0x00,0xD0,0xF9,0xA9,0x00,0xD0,0x02}, kernel::live<voice>, false, 1, 5},
    {"voice is over", 0x6E, 0x72E7, {0x4C,0x63,0x64,0x20,0x57,0x48,0x2C,0x84}, kernel::live<voice_is_over>},
    {"command: music is loaded", 0x6E, 0x72EA, {0x20,0x57,0x48,0x2C,0x84,0x67,0x4C,0x63}, kernel::live<music_loaded>},
    {"command: fade", 0x6E, 0x7359, {0x20,0xDC,0x66,0xB1,0x93,0x20,0x57,0x48}, kernel::live<fade>},
    {"fade begins", 0x6E, 0x735C, {0xB1,0x93,0x20,0x57,0x48,0x2C,0x44,0x68}, kernel::live<fade_begins>},
    {"fade goes on", 0x6E, 0x7364, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<fade_waits>},
    {"command: stage anew", 0x6E, 0x7432, {0x7F,0xF3,0x03,0x20,0x5E,0x4A,0x4C,0x63}, kernel::live<stage_anew>},
    {"command: portrait", 0x6E, 0x74AE, {0x20,0xBD,0x7B,0x4C,0x63,0x64,0x20,0x21}, kernel::live<command_portrait>},
    {"command: draw portrait", 0x6E, 0x74B4, {0x20,0x21,0x7C,0x4C,0x63,0x64,0xB1,0x93}, kernel::live<command_draw_portrait>},
    {"command: save", 0x6E, 0x7515, {0x20,0x63,0x48,0x2C,0x9A,0x72,0x4C,0x63}, kernel::live<command_save>},
    {"save from a script", 0x6B, 0x729A, {0xA9,0xFE,0xA2,0x00,0x80,0x04,0xA9,0x34}, kernel::live<save_from_script>},
    {"wanted scripts, next one", 0x6E, 0x79AB, {0xA9,0x00,0xD0,0x05,0xA5,0xA4,0x1A,0x80}, kernel::live<next_wanted>, false, 1},
    {"portrait", 0x6E, 0x7BBD, {0xA5,0xA4,0x20,0x57,0x48,0x2C,0xCF,0x70}, kernel::live<portrait>},
    {"portrait: what is behind it", 0x6E, 0x7BE6, {0x20,0x69,0x48,0x2C,0x9A,0x78,0xAE,0xEA}, kernel::live<portrait_background>},
    {"portrait: frame", 0x6E, 0x7BF4, {0x20,0x69,0x48,0x2C,0x2B,0x78,0x20,0x64}, kernel::live<portrait_frame>},
    {"portrait: figures", 0x6E, 0x7BFA, {0x20,0x64,0x4A,0x20,0x66,0x7C,0x60,0xA5}, kernel::live<portrait_figures>},
    {"portrait: window as before", 0x6E, 0x7BFD, {0x20,0x66,0x7C,0x60,0xA5,0xA4,0x20,0x57}, kernel::live<portrait_window>},
    {"command: caption", 0x6E, 0x7EA0, {0xA9,0x23,0x85,0x7E,0xA9,0x31,0x85,0x7F}, kernel::live<caption>},
    {"caption is measured", 0x6E, 0x7EB6, {0xA9,0x01,0x85,0x73,0x85,0x74,0x8D,0xC8}, kernel::live<caption_measured>},
    {"caption's window", 0x6E, 0x7EC5, {0x9C,0xC8,0x5E,0x20,0x57,0x48,0x2C,0x10}, kernel::live<caption_window>},
    {"caption is shown", 0x6E, 0x7ECE, {0x4C,0x85,0x6B,0x20,0x1E,0x3B,0x2C,0x3C}, kernel::live<caption_shown>},
    {"read an area", 0xF8, 0x3B03, {0x4C,0x7C,0x3B,0x4C,0xA1,0x3B,0x4C,0x07}, kernel::live<to_read_area>},
    {"read an area's music", 0xF8, 0x3B06, {0x4C,0xA1,0x3B,0x4C,0x07,0x3C,0x4C,0xE4}, kernel::live<to_read_music>},
    {"play from the disc", 0xF8, 0x3B0C, {0x4C,0xE4,0x3B,0x4C,0xF1,0x3B,0x4C,0xD1}, kernel::live<to_play>},
    {"stop the disc", 0xF8, 0x3B0F, {0x4C,0xF1,0x3B,0x4C,0xD1,0x3B,0x4C,0x63}, kernel::live<to_stop>},
    {"play a track", 0xF8, 0x3B18, {0x4C,0x81,0x3D,0x4C,0xB0,0x3D,0x4C,0xFF}, kernel::live<to_play_track>},
    {"read: until it works", 0xF8, 0x3B97, {0x20,0xFB,0x3C,0x2C,0x09,0xE0,0x20,0xCE}, kernel::live<read_until_done>},
    {"read: more memory?", 0xF8, 0x3B9D, {0x20,0xCE,0x3D,0x60,0x20,0x07,0x3C,0xA5}, kernel::live<read_more>},
    {"more memory?", 0xF8, 0x3DCE, {0x4F,0x20,0xFC,0xAD,0x20,0x26,0x1A,0x29}, kernel::live<more_memory>},
    {"more memory for music?", 0xF8, 0x3E34, {0x4F,0x20,0xFC,0xAD,0x29,0x26,0x1A,0x29}, kernel::live<more_memory>},
    {"music: sound data from the disc", 0xF8, 0x3BC7, {0x20,0x63,0x3D,0x20,0x34,0x3E,0x18,0x60}, kernel::live<music_data>},
    {"music: more memory?", 0xF8, 0x3BCA, {0x20,0x34,0x3E,0x18,0x60,0x38,0x60,0xA9}, kernel::live<music_more>},
    {"music: it worked", 0xF8, 0x3BCD, {0x18,0x60,0x38,0x60,0xA9,0x02,0x18,0x65}, kernel::live<music_worked>},
    {"play: from where", 0xF8, 0x3BE4, {0x44,0xEB,0xA9,0x0E,0x85,0xFF,0x20,0xFF}, kernel::live<play_from>},
    {"stop: begin", 0xF8, 0x3BF1, {0x20,0xFF,0x3C,0x2C,0x42,0xE0,0x20,0xFF}, kernel::live<stop_begins>},
    {"stop: how far", 0xF8, 0x3BF7, {0x20,0xFF,0x3C,0x2C,0x45,0xE0,0xC9,0x00}, kernel::live<stop_status>},
    {"stop: has it?", 0xF8, 0x3BFD, {0xC9,0x00,0xD0,0xF6,0xAD,0xA4,0x22,0xD0}, kernel::live<stop_done>},
    {"stop: wait for quiet", 0xF8, 0x3C01, {0xAD,0xA4,0x22,0xD0,0xFB,0x60,0x8D,0x16}, kernel::live<stop_wait>},
    {"sound data: disc ready?", 0xF8, 0x3D63, {0x20,0xFF,0x3C,0x2C,0x45,0xE0,0xAA,0xD0}, kernel::live<sound_disc_ready>},
    {"sound data: read", 0xF8, 0x3D69, {0xAA,0xD0,0xF7,0x64,0xFF,0x20,0x3E,0x3D}, kernel::live<sound_data_read>},
    {"sound data: did it work?", 0xF8, 0x3D77, {0xAA,0xF0,0x05,0x20,0x49,0x3D,0x80,0xF2}, kernel::live<sound_data_done>},
    {"track: is it another?", 0xF8, 0x3D81, {0xDA,0xE0,0x80,0xB0,0x09,0x48,0x62,0x20}, kernel::live<track>},
    {"track: search", 0xF8, 0x3D8E, {0x68,0x20,0xFF,0x3C,0x2C,0xB4,0xE0,0x85}, kernel::live<track_search>},
    {"track: play to its end", 0xF8, 0x3D95, {0x85,0xF8,0xF8,0x18,0x69,0x01,0xD8,0x85}, kernel::live<track_play>},
};

} // namespace ed::links
