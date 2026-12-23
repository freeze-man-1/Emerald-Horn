// From one area to the next: the picture goes dark, the area is read from the
// disc, scripts build it up, and the picture comes back.
//
// A script asks for the change by leaving where to go in $263a (area), $263b
// (room) and $263c (entrance). This is one task of the original's, cut where it
// waits, like fight_flow.hpp: read the functions in order. What an area looks
// like (its map, who is there) is decided by its scripts; `set_up_map` and
// `load_pictures` in direction_routines.hpp do what they ask for.
#pragma once
#include "fight_flow.hpp"

namespace ed::areas {
using namespace menu;
using fight_flow::original, fight_flow::task_ends, fight_flow::show_screen;

enum AreaMemory { area = 0x263A, room = 0x263B, entrance = 0x263C, kind_of_change = 0x263D, loaded_area = 0x2643, transition_kind = 0x3252,      // bit 7: no scripts for leaving and coming
    unpacker = 0x6448, portrait_task = 0x77C0, unpack_debug = 0x6398, fades_running = 0x20AD, back_low = 0x29B2, back_high = 0x29D8 };

// ---------------------------------------------------------------- how the picture goes and comes back

// Colours fade by a task of its own, from one of 8 steps to another: 7 is normal,
// 0 black, or with the other table 0 is normal and 7 white.
struct Fade { int from, to; bool white = false, figures_too = true, not_the_text = false; int frames = 1; };
inline void start_fade(Screen& s, const Fade& f, bool screen_comes_on) {
    s.start_task(0xE0, 0x69, f.frames == 1 ? 0x6C95 : 0x6CA2, false); const int task = s.look(0x202D);
    const auto put = [&](int column, int value) { s.set(column + task, value); };
    put(0x272C, f.not_the_text ? 0xFE : 0xFF); put(0x2752, 0xFF); put(0x2778, f.figures_too ? 0xFF : 0); put(0x279E, f.figures_too ? 0xFF : 0);      // a bit for each of the 32 palettes
    put(0x27C4, f.from); put(0x285C, f.to); put(0x27EA, f.to < f.from ? 0xFF : 1); put(0x2810, f.frames); put(0x2836, f.white);
    s.set(fades_running, s.look(fades_running) + 1); s.bit(0x2083, 7, screen_comes_on);
}
inline bool fade_begins(Screen& s) { const int task = s.me(); s.set(0x285C + task, s.look(0x27EA + task) & 0x80 ? 0 : 7); return s.wait(0x6CA8, s.look(0x2810 + task)); }
inline bool dimming_begins(Screen& s) { return s.wait(0x6CA8, s.look(0x2810 + s.me())); }

inline void keep_colours(Screen& s, bool back = false) { for (int i = 0; i < 0x400; ++i) { if (back) s.set(0x3600 + i, s.look(0xF000 + i)); else s.set(0xF000 + i, s.look(0x3600 + i)); } }

inline constexpr Fade to_black{7, 0}, from_black{0, 7}, to_white{0, 7, true}, from_white{7, 0, true}, scenery_to_black{7, 0, false, false}, scenery_from_black{0, 7, false, false},
    scenery_to_white{0, 7, true, false}, scenery_from_white{7, 0, true, false}, half_dark{7, 4, false, true, true, 4}, from_half{4, 0, false, true, true, 4}, half_back{0, 4, false, true, true, 4}, whole_back{4, 7, false, true, true, 4};

inline bool back_to_caller(Screen& s) { return s.go((s.look(back_low + s.me()) | s.look(back_high + s.me()) << 8) + 1); }
inline bool redraw(Screen& s, int then) { return s.call(0x4A5E, 0, s.me(), 0, then); }
inline bool out_by(Screen& s, const Fade& f, int wait_at) { keep_colours(s); start_fade(s, f, false); return s.wait(wait_at); }
inline bool in_by(Screen& s, const Fade& f, int wait_at) { keep_colours(s); start_fade(s, f, true); return redraw(s, wait_at); }

// Called with twice the kind, plus one if the picture comes back.
enum { gone_dark = 0x68C6, scenery_gone = 0x6907, seen_again = 0x68E2, half_way = 0x6951 };
inline bool transition(Screen& s) {
    const int from = s.called.from; s.set(back_low + s.me(), from); s.set(back_high + s.me(), from >> 8); s.forget_caller = true;
    switch (s.called.a) {
    case 0: return out_by(s, to_black, gone_dark);                case 1: return in_by(s, from_black, 0x68DF);
    case 2: return out_by(s, to_white, gone_dark);                case 3: return in_by(s, from_white, 0x68DF);
    case 4: show_screen(s, false); return back_to_caller(s);      case 5: return s.go(0x68A3);              // at once, but not in the middle of a picture
    case 6: return out_by(s, scenery_to_black, scenery_gone);     case 7: return in_by(s, scenery_from_black, 0x68DF);
    case 8: return out_by(s, scenery_to_white, scenery_gone);     case 9: return in_by(s, scenery_from_white, 0x68DF);
    case 10: keep_colours(s); start_fade(s, half_dark, false); return redraw(s, 0x694E);
    case 11: keep_colours(s); start_fade(s, half_back, true); return redraw(s, 0x694E);
    case 12: keep_colours(s, true); return out_by(s, from_half, gone_dark);
    case 13: keep_colours(s, true); return in_by(s, whole_back, 0x68DF);
    default: return s.give_up();
    }
}
inline bool still_fading(const Screen& s) { return s.look(fades_running); }
inline bool dark(Screen& s) { if (still_fading(s)) return s.wait(); show_screen(s, false); keep_colours(s, true); return back_to_caller(s); }
inline bool scenery_dark(Screen& s) { if (still_fading(s)) return s.wait(); s.set(0x20F3, s.look(0x20F3) & 0x7F); keep_colours(s, true); return back_to_caller(s); }
inline bool clear_again(Screen& s) { if (still_fading(s)) return s.wait(); keep_colours(s, true); return back_to_caller(s); }
inline bool halfway(Screen& s) { return still_fading(s) ? s.wait() : back_to_caller(s); }

// ---------------------------------------------------------------- the change

inline bool leave(Screen& s) {                                       // then the scripts of the old area tidy up
    if (!(s.look(0x20F3) & 0xC0)) return original(s, 0x6698);
    return original(s, 0x6692);
}
inline bool old_area_left(Screen& s) { return s.look(transition_kind) & 0x80 ? s.go(0x66B2) : original(s, 0x66A8); }
inline void end_if_running(Screen& s, int task_at) { if (const int task = s.look(task_at); !(task & 0x80)) { s.remove_task(task); s.set(task_at, 0xFF); } }
inline bool read_from_disc(Screen& s) {
    end_if_running(s, unpacker);
    if (s.look(area) == s.look(loaded_area)) return s.go(0x66BE);    // only another room
    s.set(loaded_area, s.look(area)); s.with.a = s.look(area);
    return s.call(0x6738, s.look(area), s.me(), 0, 0x66BE);          // music off, then `read_area`, its sounds, its own start, and `read_the_rest`
}
// Nobody is there yet. The map is unpacked by a task, one square at a time.
inline bool empty_room(Screen& s) {
    s.set(0x2FE8, 0); s.set(unpack_debug, s.look(0x2020) & 0x80 ? s.look(0x2087) : 0);
    for (int i = 0; i < 16; ++i) s.set(0x620B + i, 0x7F);
    s.start_task(0x50, 0x69, 0x6488, false); s.set(unpacker, s.look(0x202D));
    s.set(0x205D, 0); s.set(0x2098, 0);                              // blocks changed by the story; scripts running
    s.set(0x3289, 0); s.set(0x3292, 0); end_if_running(s, portrait_task);
    s.set(0x323E, 0); s.set(0x323F, 0); s.set(0x2FE7, 0x80); s.set(0x323D, s.look(0x422C + s.look(0x323C)));
    return original(s, s.look(room) ? 0x66C4 : 0x66C1);              // room 0 is chosen by a script, from the entrance. Then the room's own script loads its map and people
}
inline bool room_built(Screen& s) { if (!s.answer()) return s.wait(); return s.look(transition_kind) & 0x80 ? original(s, 0x66E9) : original(s, 0x66DF); }
inline bool party_placed(Screen& s) { return s.answer() ? original(s, 0x6700) : s.wait(); }      // then the picture comes back
inline bool arrived(Screen& s) { s.set(transition_kind, 0); s.bit(0x2082, 4, false); return original(s, 0x671D); }       // scripts that begin on arrival
inline bool over(Screen& s) { return s.answer() ? task_ends(s) : s.wait(); }

// ---------------------------------------------------------------- the disc

// An area's program begins at sector n * 128 + 2 of the data track. How many
// sectors it has is in a table. 80 fit into ordinary memory; the rest, tiles
// mostly, goes into the memory for speech.
enum DiscCall { length = 0x20F8, to_bank = 0x20FA, to_address = 0x20FB, sector = 0x20FC, how = 0x20FF, lengths = 0x3C28, in_memory = 80, any_bank = 4 };
inline bool plain_console(Machine& m) { return m.cpu.mpr[1] == 0xF8 && m.cpu.mpr[7] == 0x87 && !(m.get(0x2020) & 0x10); }        // not with an Arcade Card, which would keep areas
inline int find_on_disc(Machine& m, int number) {
    const int at = number * 128 + 2; m.put(0x2616, number); m.put(sector, 0); m.put(sector + 1, at >> 8); m.put(sector + 2, at); m.cpu.y = std::uint8_t(number);
    return m.get(lengths + number);
}
inline bool read_area(Machine m) {
    if (!plain_console(m)) return false;
    m.put(length, std::min(find_on_disc(m, m.cpu.a), int(in_memory))); m.put(how, any_bank); m.put(to_bank, m.get(0x2021) + 11);
    m.cpu.pc = 0x3B97; m.spend(120); return true;
}
inline bool read_the_rest(Machine m) {
    if (!plain_console(m)) return false;
    const int number = m.cpu.a, all = find_on_disc(m, number); m.put(length, all);
    if (all <= in_memory) { m.flag(pce::C, true); m.go_back(); m.spend(100); return true; }
    const int at = number * 128 + 2 + in_memory; m.put(length, all - in_memory); m.put(sector + 1, at >> 8); m.put(sector + 2, at); m.put(to_bank, 0); m.put(to_address, 0);
    m.cpu.pc = 0x3BC7; m.spend(150); return true;
}

inline constexpr LiveRoutine live_table[] = {
    {"area: leave",          0x69, 0x668D, {0x83,0xC0,0xF3,0xF0,0x06,0xAD,0x52,0x32}, on_screen<leave>},
    {"area: left",           0x69, 0x66A3, {0xAD,0x52,0x32,0x30,0x0A,0xA9,0x0E,0xA2}, on_screen<old_area_left>},
    {"area: read",           0x69, 0x66B2, {0x20,0x57,0x48,0x2C,0x2F,0x64,0xAD,0x3A}, on_screen<read_from_disc>},
    {"area: empty room",     0x69, 0x66BE, {0x20,0xB6,0x67,0x20,0x9A,0x67,0x20,0x75}, on_screen<empty_room>},
    {"area: room built",     0x69, 0x66D5, {0xBD,0x24,0x2A,0xF0,0xF8,0xAD,0x52,0x32}, on_screen<room_built>},
    {"area: party placed",   0x69, 0x66FB, {0xBD,0x24,0x2A,0xF0,0xF8,0xA9,0x28,0x20}, on_screen<party_placed>},
    {"area: arrived",        0x69, 0x6718, {0x9C,0x52,0x32,0x47,0x82,0xA9,0x26,0x20}, on_screen<arrived>},
    {"area: over",           0x69, 0x6728, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0xE1,0x54}, on_screen<over>},
    {"transition",           0x69, 0x685C, {0x0A,0xAA,0xA4,0x2C,0x68,0x99,0xB2,0x29}, on_screen<transition>},
    {"transition: dark",     0x69, 0x68C6, {0xA5,0xAD,0xD0,0xF9,0x77,0xF3,0x67,0xF3}, on_screen<dark>},
    {"transition: scenery",  0x69, 0x6907, {0xA5,0xAD,0xD0,0xF9,0x77,0xF3,0x20,0x57}, on_screen<scenery_dark>},
    {"transition: clear",    0x69, 0x68E2, {0xA5,0xAD,0xD0,0xF9,0x20,0x57,0x48,0x2C}, on_screen<clear_again>},
    {"transition: half way", 0x69, 0x6951, {0xA5,0xAD,0xD0,0xF9,0x4C,0x87,0x68,0x20}, on_screen<halfway>},
    {"fade begins",          0x69, 0x6C95, {0xBD,0xEA,0x27,0x30,0x04,0xA9,0x07,0x80}, on_screen<fade_begins>},
    {"dimming begins",       0x69, 0x6CA2, {0xBD,0x10,0x28,0x20,0xBF,0x54,0xBD,0xC4}, on_screen<dimming_begins>},
    {"disc: area",           0xF8, 0x3B7C, {0x20,0xBF,0x3D,0x20,0x07,0x3C,0xA5,0xF8}, read_area},
    {"disc: the rest",       0xF8, 0x3BA1, {0x20,0x07,0x3C,0xA5,0xF8,0x38,0xE9,0x50}, read_the_rest},
};

} // namespace ed::areas
