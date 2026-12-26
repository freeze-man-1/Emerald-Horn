// What single films do beyond the core: their effects, how pictures are loaded and drawn,
// the slot machine and the shooting gallery (moved_routine.hpp).
//
// A line "// @from-to name" above a function says which code on the English disc it
// replaces; tools/make_scene_patterns.py makes the table at the end from these lines. The
// functions start where the program counter is and find everything else from there.
#pragma once
#include "moved_routine.hpp"
#include "film_effects.hpp"
#include "minigame_routines.hpp"

namespace ed::moved::scenes {

using namespace glue::minigame;

// ---------------------------------------------------------------- reading the code
inline int code(Core& m, int offset) { return m.get(m.cpu.pc + offset); }
inline int code_word(Core& m, int offset) { return m.word(m.cpu.pc + offset); }
// Calls what the original calls at this offset, or jumps there. Afterwards the piece
// that begins behind the call goes on.
inline bool go(Core& m, int offset, unsigned cycles = 12) { const int from = m.cpu.pc + offset, to = m.word(from + 1); m.come_back_to(from + 3); return m.jump(to, cycles); }
inline bool off_to(Core& m, int offset, unsigned cycles = 12) { return m.jump(code_word(m, offset + 1), cycles); }
inline bool wait_here(Core& m, int offset, int frames = 0) { return rest(m, m.cpu.pc + offset, frames); }

// @1303081-1303089 waiting for the fade  fixed
inline bool wait_for_fade(Core& m) { return wait_here(m, 3); }
// @1303084-1303089 fading?  fixed
inline bool still_fading(Core& m) { if (m.get(fading)) return wait_here(m, 0); return m.jump(m.cpu.pc + 5, 8); }

// ---------------------------------------------------------------- both mini games
// The sound driver is told where everything is: a list of five places in the program.
// @13042d4-13042da sound: start
inline bool sound_start(Core& m) { m.put(0x20F8, 0); m.result(0); return go(m, 3, 20); }
// @13042da-13042e3 sound: speed
inline bool sound_speed(Core& m) { m.put(0x20F8, 2); m.result(2); return go(m, 6, 20); }
// @13042e3-13042f2 sound: its banks  ~1
inline bool sound_banks(Core& m) { const int bank = m.get(0x2021) + code(m, 1); m.put(0x20F8, bank); m.put(0x20F9, bank + 1); m.result(3); return go(m, 12, 40); }
inline bool sound_list(Core& m, int which, int call) {             // the subroutine that takes a place from the list, then the driver
    const int take = m.cpu.pc + call - 2 + m.get(m.cpu.pc + call - 3), list = m.word(take + 1);
    m.put(0x20F8, m.get(list + which)); m.put(0x20F9, m.get(list + which + 1)); m.cpu.y = std::uint8_t(which + 1);
    m.result(code(m, call - 1)); return go(m, call, 70);
}
// @13042f2-13042fa sound: first list
inline bool sound_first_list(Core& m) { return sound_list(m, 0, 5); }
// @13042fa-1304303 sound: a list
// @1304303-130430c sound: a list
// @130430c-1304315 sound: a list
// @1304315-130431e sound: a list
// @130431e-1304327 sound: a list
inline bool sound_next_list(Core& m) { return sound_list(m, code(m, 1), 6); }
// @1304327-1304330 sound: on
inline bool sound_on(Core& m) { m.put(0x20F8, code(m, 1)); m.result(code(m, 5)); return off_to(m, 6, 20); }
// @1304341-130434d sound: play
inline bool sound_play(Core& m) {
    if (m.cpu.a & 0x80) {                                         // FF stop; FE and FD loud and quiet, for the voices
        const int what = m.cpu.a; m.push(m.cpu.x); m.push(m.cpu.y); m.cpu.y = std::uint8_t(what); if (what == 0xFE || what == 0xFD) { m.put(0x248A, what == 0xFE ? 5 : 0); return m.jump(m.cpu.pc + 12, 45); }
        if (what == 0xFC && code(m, 0x18) == 0x1A) { m.put(0x20F8, m.cpu.x); m.result(0x13); } else m.result(0x10);
        return go(m, 9, 45);
    }
    m.push(m.cpu.x); m.push(m.cpu.y); m.cpu.y = m.cpu.a; m.put(0x20F8, m.cpu.a); m.result(0x0B); return go(m, 9, 32); }
// @130434d-1304350 sound: played
inline bool sound_played(Core& m) { m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.nz(m.cpu.x); return m.done(19); }

// A sheet of pictures for the objects: where its tiles are, its list of shapes, and its number.
struct Sheets { int tiles_high, tiles, list, list_high, block; };
inline void set_sheet(Core& m, const Sheets& s, int sheet, int page, int which, int block) {
    const int tiles = page << 3, list = 0x5BE3 + which * 2;
    m.put(s.tiles_high + sheet, tiles >> 8); m.put(s.tiles + sheet, tiles); m.put(s.list + sheet, m.get(list)); m.put(s.list_high + sheet, m.get(list + 1)); m.put(s.block + sheet, block);
    m.spend(330);
}

// All pictures' places are free again.
// @13029cf-13029ea objects: none
inline bool no_objects(Core& m) {
    const int from = code_word(m, 1), to = code_word(m, 3), size = code_word(m, 5); for (int i = 0; i < size; ++i) m.put(to + i, m.get(from + (i & 1)));
    m.put(code_word(m, 8), 0); m.put(code_word(m, 13), code(m, 11)); m.put(code_word(m, 18), code(m, 16)); m.put(code_word(m, 21), code(m, 16)); m.put(code_word(m, 24), 0); return m.done(60 + 6 * unsigned(size));
}
// @= 20 .. .. 20 .. .. 20 .. .. EE 41 22  interrupt: own part and sound  any
// @= 20 .. .. 20 .. .. EE 41 22  interrupt: sound  any
inline bool interrupt_calls(Core& m) { return go(m, 0); }

// ---------------------------------------------------------------- the slot machine
// @1302f18-1302f9c slot: everything in its place
inline bool slot_begins(Core& m) {
    using namespace slot; if (m.get(object_count) + 4 > most_objects) return false;
    const Sheets sheets{0x2D1E, 0x2D0E, 0x2D2E, 0x2D3E, 0x2D4E};
    m.put(stopping, 0xFF); m.put(standing, 0);
    set_sheet(m, sheets, 0, m.get(0xE676), 0, 0); set_sheet(m, sheets, 1, m.get(0xE677), 1, 2);
    for (int reel = 0; reel < 3; ++reel) {
        const int task = new_task(m, 0x10, 0x6147); if (task < 0) return false;
        m.put(reel_tasks + reel, task); m.put(reel_number + task, reel);
    }
    for (int i = 0; i < 4; ++i) {                                 // the lever and the three buttons
        const int object = add_object(m, 0x10); m.put(buttons + i, object); m.put(object_look + object, 0x80);
        m.put(object_x + object, m.get(0x647D + i)); m.put(object_y + object, m.get(0x6481 + i)); m.put(object_palette + object, m.get(0x6485 + i)); m.put(object_frame + object, m.get(0x6489 + i));
    }
    slot::show_gold(m); m.spend(1800);
    return rest(m, 0x5F9C);
}
// @1302f9c-1302fa4 slot: it is light  fixed
inline bool slot_is_light(Core& m) { return wait_here(m, m.get(fading) ? 0 : 8); }
// @1303076-1303081 slot: leaving
inline bool slot_leaves(Core& m) { m.put(slot::leave_game, 0); m.result(code(m, 4)); return go(m, 5, 20); }
// @1303089-13030a4 slot: gone
inline bool slot_gone(Core& m) { for (int i = 0; i < 4; ++i) remove_object(m, m.get(slot::buttons + i)); m.spend(400); return task_ends(m); }
// @1303147-1303174 slot: a reel
inline bool reel_begins(Core& m) {
    using namespace slot; const int task = m.get(task_now), reel = m.get(reel_number + task), object = add_object(m, 0x10); if (object < 0) return false;
    m.put(reel_object + task, object); m.put(object_look + object, 0x81); m.put(object_x + object, m.get(0x648D + reel)); m.put(object_y + object, m.get(0x6490 + reel));
    m.put(object_palette + object, 1); m.put(object_frame + object, 1); m.spend(280);
    return rest(m, 0x6174);
}

// ---------------------------------------------------------------- the shooting gallery
// @12c3115-12c314c gallery: the counter
inline bool gallery_counter(Core& m) {                            // four pieces side by side
    using namespace shooting; if (!room_for(m, 4)) return false;
    for (int i = 0; i < 4; ++i) draw_new(m, 0x0F, m.get(0x614C + i), m.get(0x6150 + i), i + 2, 2, 0x81);
    m.spend(1000); return task_ends(m);
}
// @12c3154-12c31fd gallery: everything in its place
inline bool gallery_begins(Core& m) {
    using namespace shooting; if (!room_for(m, 2)) return false;
    const Sheets sheets{0x2D49, 0x2D39, 0x2D59, 0x2D69, 0x2D79};
    set_sheet(m, sheets, 0, m.get(0xE673), 0, 0); set_sheet(m, sheets, 1, m.get(0xE674), 1, 9);
    draw_new(m, 0x10, 0x58, 0xB0, 0, 8, 0x80); m.put(gun, mine(m));
    const int own = own_object + m.get(task_now), gun_now = m.get(own);
    draw_new(m, 0x0A, 0xD0, 0x40, 2, 8, 0x80); m.put(needle, m.get(own)); m.put(own, gun_now);
    m.put(power, 15); m.put(shots_left, shots); m.put(state, 0);
    for (int i = 0; i < 8; ++i) { const int task = new_task(m, 0x10, 0x6272); if (task < 0) return false; m.put(own_number + task, i); }
    m.spend(2500); return rest(m, 0x61FD);
}
// @12c3272-12c32d1 gallery: a target
inline bool target_begins(Core& m) {
    using namespace shooting; if (!room_for(m, 1)) return false;
    Random random{m.get(0x2249), m.get(0x224A), m.get(0x224B)}; const int kind = random.byte() & 7; m.put(0x2249, random.low); m.put(0x224A, random.high);
    const int task = m.get(task_now), number = m.get(own_number + task);
    m.put(own_kind + task, kind); draw_new(m, 0x12, m.get(0x64BB + number), m.get(0x64C3 + number), figure_walking(kind, number & 4), kind, 0x80);
    m.put(condition + mine(m), 1); m.spend(450); return rest(m, 0x62D1);
}
// One of the pictures was drawn anew for the translation. When its turn comes to be
// unpacked, the new one is copied instead: 384 tiles from bank 7E.
// @12c4796-12c47e9 gallery: the other picture
inline bool other_picture(Core& m) {
    if (m.word(0x2029) != 0x9E7E) return m.jump(0x4647, 25);
    const auto before = m.cpu.mpr[4]; m.cpu.mpr[4] = 0x7E;
    for (int i = 0; i < 0x0C00; ++i) m.video_word(m.word(0x8140 + i * 2));
    m.cpu.mpr[4] = before; m.word(0x2010, 0); m.put(0x2011, 0); m.word(0x2029, 0xA60C); m.cpu.y = 0; m.spend(0x0C00 * 16); return m.jump(0x46D4, 40);
}

// ---------------------------------------------------------------- the translation's own pieces
// The subtitles use the graphics chip, too, so while the film itself is at work there a
// byte says "busy". The program's calls were led through these small pieces.
// @96e38a-96e390 busy: picture memory
inline bool busy_begins(Core& m) { const int busy = code_word(m, 1); m.put(busy, m.get(busy) + 1); return go(m, 3, 20); }
// @96e394-96e39a busy: over
inline bool busy_over(Core& m) { m.put(code_word(m, 1), 0); return off_to(m, 3, 10); }
// @96e3b5-96e3b9 busy: nothing more
inline bool busy_no_more(Core& m) { m.put(code_word(m, 1), 0); return m.done(12); }
inline bool more_or_over(Core& m, bool more, int branch) { return more ? off_to(m, branch + 2, 12) : m.jump(m.cpu.pc + branch + 2 + std::int8_t(code(m, branch + 1)), 12); }
// @96e3a0-96e3a7 busy: more to clear?  ~3
inline bool more_to_clear(Core& m) { m.result(m.cpu.a | m.get(0x2010)); return more_or_over(m, m.cpu.a, 2); }
// @96e3a7-96e3ae busy: more rows?  ~3
inline bool more_rows(Core& m) { const int left = (m.get(0x2014) - 1) & 0xFF; m.put(0x2014, left); return more_or_over(m, left, 2); }

// The script command that calls a routine with a number: starting the speech is one of
// those, and from that moment the subtitles count their time.
// @96e3b9-96e3bf speech: the command
inline bool speech_command(Core& m) { m.cpu.a = std::uint8_t(m.get(m.word(0x208A) + m.cpu.y)); m.cpu.y = m.pop(); return go(m, 3, 25); }
inline void mark_time(Core& m, int routine) {                     // its count goes up, and it notes the next frame
    const int count = m.word(routine + 3), noted = m.word(routine + 9), time = m.word(m.word(routine + 6)) + 1;
    m.put(count, m.get(count) + 1); m.word(noted, time);
}
// @96e3bf-96e3e8 speech: was it that?  ~4,11,23,30
inline bool speech_started(Core& m) {
    const int called = code_word(m, 1); const int routine = m.get(called) | m.get(code_word(m, 8)) << 8, mark = code_word(m, 15);
    if (routine == (code(m, 4) | code(m, 11) << 8) || routine == (code(m, 23) | code(m, 30) << 8)) { mark_time(m, mark); m.spend(75); }
    return m.done(45, 5);
}

// @96e3e8-96e403 speech: it starts
inline bool speech_starts(Core& m) { mark_time(m, m.cpu.pc); return m.done(55); }

// The script command that calls a routine of the console. Three of them switch the screen
// on and off; the number of times is what the glue goes by, as the subtitles hide the
// picture themselves. Any other is called as before.
// @96e403-96e414 screen: the command  ~2,5,9,16
inline bool screen_command(Core& m) {
    int at = m.cpu.pc; if (m.get(at) == 0x8D) { m.put(m.word(at + 1), m.cpu.a); at += 3; }
    const int called = m.word(at + 1), routine = m.word(called), here = m.cpu.pc; const auto is = [&](int i, int byte) { return m.get(at + i) == byte; };
    for (int guard = 0; guard < 4 && is(0, 0xAD) && is(3, 0xC9) && is(5, 0xD0) && is(7, 0xAD) && is(10, 0xC9) && is(12, 0xD0); ++guard) {
        const bool this_one = routine == (m.get(at + 4) | m.get(at + 11) << 8); m.spend(20);
        if (!this_one) { at += 7 + std::int8_t(m.get(at + 6)); continue; }
        const auto count_it = [&](int place) { const int count = m.word(place); m.put(count, m.get(count) + 1); return m.get(count); };
        if (routine == 0xE099) {                                  // off
            count_it(at + 15); if (!m.get(at + 18)) { at += 21 + m.get(at + 20); continue; }
            m.put(m.word(at + 24), m.get(at + 22)); at += 26;
            if (is(0, 0x20)) { m.cpu.pc = std::uint16_t(at); return go(m, 0, 40); }
            m.put(m.word(at + 3), m.get(at + 1)); return m.done(50, 2);
        }
        at += 14;
        if (is(0, 0xF7)) { m.put(0x20F3, is(2, 0xE7) ? m.get(0x20F3) | 0xC0 : (m.get(0x20F3) | 0x80) & ~0x40); at += 6 + m.get(at + 5); }
        const int count = count_it(at + 1);
        if (m.get(m.word(at + 4)) & 1) {                          // the subtitles hide it at the moment
            m.put(m.word(at + 12), m.get(at + 10)); at += 14;
            if (m.get(at + 1)) m.put(m.word(at + 5), 0);
            at += 7;
            if (is(0, 0xF7)) { m.put(0x20F3, m.get(0x20F3) | 0xC0); at += 4; if (is(0, 0xAD) && is(3, 0xC9) && count == m.get(at + 4)) m.put(0x221F, 2); }
            return m.done(70, 2);
        }
        at += 9 + m.get(at + 8);
    }
    if (!is(0, 0x20)) { m.cpu.pc = std::uint16_t(here); return false; }
    m.cpu.pc = std::uint16_t(at); return go(m, 0);
}
// @8ee437-8ee43e screen: switched off  ~6
inline bool screen_is_off(Core& m) { m.put(code_word(m, 3), code(m, 1)); return m.done(20, 2); }
// @96e44f-96e452 screen: called
inline bool screen_called(Core& m) { return m.done(9, 2); }
// @96e453-96e460 colours: may they be shown?
inline bool colours_shown(Core& m) { if (m.get(code_word(m, 1)) & 1) return m.done(14); m.result(m.get(code_word(m, 8))); return off_to(m, 10, 20); }

// Behind the film's own part of the frame interrupt (film_routines.hpp).
// @aad395-aad3a0 subtitles go on
inline bool subtitles_go_on(Core& m) { return routines::film_subtitles_go_on(m); }
// @a83d89-a83d8d subtitles: back
inline bool subtitles_back(Core& m) { m.cpu.mpr[7] = m.pop(); return m.done(15); }

// Single films load some of their pictures in larger or smaller steps than the game did, so
// that the speech stays in step: after "busy" they change the number of rows that are left.
// @d2e3ae-d2e3b6 busy: a picture with steps of its own  ~1,2,4,5,7
// @= 20 .. .. A5 13 C9 .. D0  busy: a wide picture?
inline bool own_steps(Core& m) { return go(m, 0); }
inline int which_picture(Core& m) { return m.get(code_word(m, 1)); }
inline bool so_many_rows(Core& m, bool yes, int rows) { if (yes) m.put(0x2014, rows); return m.done(35); }
// @d2e3b1-d2e3c3 film 34: steps
inline bool steps_34(Core& m) { return so_many_rows(m, which_picture(m) == 0x26 && m.get(0x2014) == 0x40, 0x3C); }
// @106e3eb-106e412 film 41: steps
inline bool steps_41(Core& m) { const int n = which_picture(m); return so_many_rows(m, (n == 0x30 || n == 0x3F) && m.get(0x2014) == 0x40, n == 0x30 ? 0x1C : 0x3C); }
// @112e3aa-112e3be film 44: steps
inline bool steps_44(Core& m) { const int n = which_picture(m); return so_many_rows(m, n == 0x1A || n == 0x16 || n == 0x02, 0x20); }
// @82e478-82e48c film 20: steps
inline bool steps_20(Core& m) { const int n = which_picture(m); return so_many_rows(m, n == 0x0E || n == 0x14 || n == 0x15, 0x17); }
// @11ee38e-11ee39a film 47: steps
inline bool steps_47(Core& m) { return so_many_rows(m, which_picture(m) == 0x0A, 0x1C); }
// Film 37 rests twice before one picture.
// @dee3a7-dee3af film 37: a picture
inline bool rests_37(Core& m) { if (m.get(code_word(m, 2)) != 0x3E) return off_to(m, 0x0F, 18); m.push(m.cpu.a); return go(m, 8, 18); }
// @dee3af-dee3b6 film 37: a rest
inline bool first_rest_37(Core& m) { return go(m, 0); }
// @dee3b2-dee3b9 film 37: another
inline bool second_rest_37(Core& m) { return go(m, 0); }
// @dee3b5-dee3b9 film 37: goes on
inline bool rested_37(Core& m) { m.result(m.pop()); return off_to(m, 1); }
// @dee505-dee518 film 37: a mouth, but not in one picture
inline bool mouth_37(Core& m) { m.put(code_word(m, 1), m.cpu.a); m.put(0x2000, 0); if (m.get(code_word(m, 6)) == 0x3F && m.get(0x2011) < 8) return m.done(30); return off_to(m, 0x13, 25); }
// Before a part of the picture memory is emptied: how much of it.
// @11ee461-11ee473 film 47: less to clear
inline bool clear_47(Core& m) { m.put(0x2011, m.get(code_word(m, 5)) == 0x2E ? 0x70 : 0x80); return off_to(m, 0x0F, 30); }
// @eae47a-eae498 film 3a: less to clear
inline bool clear_3a(Core& m) { const int n = m.get(code_word(m, 5)); m.put(0x2011, n == 0x33 || n == 0x2D || n == 0x1B || n == 0x15 ? 0x70 : 0x80); return off_to(m, 0x1B, 40); }
// The speech is started by the console; the time is noted when it has begun.
// @11ee453-11ee459 speech: play
inline bool speech_play(Core& m) { return go(m, 0); }
// @11ee459-11ee45c speech: playing
inline bool speech_playing(Core& m) { return off_to(m, 0); }
// @11ee45c-11ee461 speech: play, by its number
inline bool speech_play_number(Core& m) { return go(m, 0); }
// @11ee45f-11ee461 speech: goes on
inline bool speech_goes_on(Core& m) { return m.jump(m.cpu.pc - 6, 8); }

// Film 27 lays one background out for a wider screen: rows of the map are 128 places apart
// and start further left. The numbers are inside the drawing routine's instructions.
// @9ee3b1-9ee3dd film 27: wide rows
inline bool wide_rows(Core& m) {
    const int at = m.cpu.pc; const bool wide = m.get(0x2000 | code(m, 1)) == code(m, 3); const int numbers = at + (wide ? 6 : 0x2C);
    if (!wide) return m.jump(numbers, 14);
    const auto both = [&](int offset, int value) { m.put(m.word(at + offset), value); };
    both(9, m.get(at + 7)); both(12, m.get(at + 7)); both(17, m.get(at + 15)); both(20, m.get(at + 15)); for (int i = 0; i < 5; ++i) both(25 + i * 3, m.get(at + 23));
    m.pop(); m.pop(); return off_to(m, 0x29, 90);
}
// @9ee3dd-9ee403 film 27: rows as before
inline bool usual_rows(Core& m) {
    int at = m.cpu.pc; while (m.get(at) == 0xA9) { const int value = m.get(at + 1); for (at += 2; m.get(at) == 0x8D; at += 3) m.put(m.word(at + 1), value); }
    return m.done(75);
}

// The translation has pictures of its own, with writing in them. Which one is due is
// known from the number of times the screen was switched and the place it goes to.
inline bool picture_begins(Core& m, int call) { const int busy = code_word(m, 1); m.put(busy, m.get(busy) + 1); m.put(code_word(m, 4), m.cpu.a); m.put(code_word(m, 7), m.cpu.x); return go(m, call, 30); }
// @82e38a-82e396 own picture: where to
// @106e38a-106e396 own picture: where to
inline bool own_picture_place(Core& m) { return picture_begins(m, 9); }
// @106e399-106e3b1 film 41: own picture?
inline bool own_picture_41(Core& m) { if (which_picture(m) != 0x25 || code(m, 8) || code(m, 14) != 0x20) return m.done(40); m.pop(); m.pop(); return go(m, 0x15, 45); }
// @106e3b1-106e3c4 film 41: own picture
inline bool draw_own_41(Core& m) { const int busy = code_word(m, 1); m.put(busy, m.get(busy) + 1); m.push(m.cpu.mpr[5]); m.push(m.cpu.mpr[6]); m.cpu.mpr[5] = std::uint8_t(code(m, 10)); m.cpu.mpr[6] = std::uint8_t(code(m, 10) + 1); return go(m, 0x10, 40); }
// @106e3c4-106e3ce film 41: own picture drawn
inline bool own_drawn_41(Core& m) { m.cpu.mpr[6] = m.pop(); m.cpu.mpr[5] = m.pop(); m.put(code_word(m, 7), 0); return m.done(30); }
// @82e399-82e3be film 20: own picture?
inline bool own_picture_20(Core& m) { const int n = which_picture(m); if ((n != 0x0E && n != 0x14) || code(m, 0x0F) || code(m, 0x18) != 0x30) return m.done(40); m.pop(); m.pop(); return go(m, 0x22, 45); }
// @82e3be-82e45b film 20: own picture
inline bool draw_own_20(Core& m) {                                // two packed pictures one after the other
    using routines::PackedReader; const int at = m.cpu.pc, busy = m.word(at + 1); const bool first = m.get(m.word(at + 10)) == 0x0E;
    const auto five = m.cpu.mpr[5], six = m.cpu.mpr[6]; const int bank = m.get(at + (first ? 0x11 : 0x29)); m.cpu.mpr[5] = std::uint8_t(bank); m.cpu.mpr[6] = std::uint8_t(bank + 1);
    const auto unpack = [&](int from, int words) { PackedReader::begin(m, false, from); PackedReader reader(m, false); for (int i = 0; i < words; ++i) { const int low = reader.next(), high = reader.next(); m.video(1, low); m.video(2, high); } reader.keep(); m.spend(unsigned(words) * 200); };
    const auto place = [&](int offset) { return m.get(at + offset) | m.get(at + offset + 2) << 8; };
    unpack(place(first ? 0x18 : 0x30), (first ? 0x80 : 0x41) * 16);
    m.put(0x20F7, 0); m.video(0, 0); m.video_word(m.get(at + 0x5E) | m.get(at + 0x60) << 8); m.put(0x20F7, 2); m.video(0, 2);
    unpack(place(first ? 0x6F : 0x75), 5 * 64);
    m.word(0x2010, 0); m.cpu.mpr[5] = five; m.cpu.mpr[6] = six; m.put(busy, 0); return m.done(100);
}

// ---------------------------------------------------------------- the bar with the subtitles
// The picture ends early and the subtitles stand below it, on black. The line interrupt
// does that in up to four steps a frame, `step` tells which is next.
struct Bar { int step, edge, showing, shown_before, age, colours; explicit Bar(int at) : step(at), edge(at - 8), showing(at - 6), shown_before(at - 5), age(at - 4), colours(at - 2) {} };
inline void control(Core& m, int value) { m.video(0, 5); m.video(1, value); }
inline void next_line(Core& m, int line) { m.video(0, 6); m.video_word(line); }
// The lines are in the film's code, and film 2e changes them there: it moves the bar up when the picture gets smaller.
// From here on: where the interrupt comes last in a frame.
inline int last_line(Core& m, int at) {
    for (int i = 0; i < 0xE0; ++i, ++at) if (m.get(at) == 0x03 && m.get(at + 1) == 0x06 && m.get(at + 2) == 0x13 && m.get(at + 4) == 0x23 && m.get(at + 6) == 0x60) return m.get(at + 3) | m.get(at + 5) << 8;
    return 0x120;
}
// Two lines, for a bar with one line of text or with two; the code jumps there after it has gone a step on.
inline int line_by_edge(Core& m, const Bar& b, int at, int with_edge, int without) {
    for (int i = 0; i < 0xC0; ++i, ++at) if (m.get(at) == 0xEE && m.word(at + 1) == b.step && m.get(at + 3) == 0x4C) {
        const int to = m.word(at + 4); if (m.get(to) != 0x03 || m.get(to + 2) != 0xAD || m.word(to + 3) != b.edge || m.get(to + 7) != 0x13 || m.get(to + 13) != 0x13) break;
        const int line = to + (m.get(b.edge) ? 14 : 8); return m.get(line) | m.get(line + 2) << 8;
    }
    return m.get(b.edge) ? with_edge : without;
}
inline void bar_waits(Core& m, const Bar& b, int at) { m.put(b.step, 4); next_line(m, last_line(m, at)); }
inline void text_begins(Core& m, const Bar& b, int at) { const int line = line_by_edge(m, b, at, 0xF9, 0x101); m.put(b.step, m.get(b.step) + 1); next_line(m, line); }
inline void text_ends(Core& m, const Bar& b, int at) { const int line = line_by_edge(m, b, at, 0x119, 0x111); m.put(b.step, 3); next_line(m, line); }
inline bool line_done(Core& m) {                                  // back from the interrupt
    m.video(0, m.get(0x20F7)); m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.a = m.pop(); m.cpu.p = std::uint8_t(m.pop() & ~pce::B);
    const int low = m.pop(); return m.jump(low | m.pop() << 8, 30);
}
inline void first_colour(Core& m, int low, int high) { m.put(0x0402, 0); m.put(0x0403, 0); m.put(0x0404, low); m.put(0x0405, high); }
// @8c4627-8c4636 bar: a line  any
inline bool bar_line(Core& m) {
    const Bar b(code_word(m, 1)); const int table = m.word(code_word(m, 4) + 2 + 1), now = m.get(b.step), at = m.word(table + now * 2);
    if (now < 1 || now > 4) return false;
    if (now == 1 || (now == 2 && m.get(at) == 0xAD && m.word(at + 1) != b.shown_before)) { m.come_back_to(m.cpu.pc + 6); return m.jump(at, 45); }
    m.cpu.cycles += 65; m.cpu.ticks += 65ull * m.cpu.clock_divisor; m.bus.sync_now(m.cpu);                           // as late in the line as the original: what is switched on now shows from the next line on
    if (now == 2) {
        if (m.get(b.shown_before) && m.get(b.age) == 2) { control(m, (m.get(0x20F3) & 0x7F) | 0x40); text_ends(m, b, at); }
        else bar_waits(m, b, at);
    } else if (now == 3) { control(m, m.get(0x20F3) & 0x3F); bar_waits(m, b, at); }
    else {                                                        // the next frame can begin
        control(m, m.get(0x20F3)); int more = at + 0x27; const bool lit = !m.get(b.colours);
        if (lit) { const int colours = m.word(0x2220); first_colour(m, m.get(colours), m.get(colours + 1)); }
        if (m.get(more) == 0xAD) { if (lit && m.get(m.word(more + 1))) { m.put(0x0403, 1); const int from = m.word(more + 11), size = m.word(more + 15); for (int i = 0; i < size; ++i) m.put(0x0404 + (i & 1), m.get(from + i)); m.spend(unsigned(size) * 6); } }
        for (; m.get(more) == 0xA9; more += 10) if (m.get(more + 1)) {       // things to give back: the interrupt's routines
            for (int list = m.word(more + 5); m.get(list) == 0xA9; list += 5) m.put(m.word(list + 3), m.get(list + 1));
            m.put(m.word(more + 8), 0);
        }
        next_line(m, 0); m.put(b.step, 0);
    }
    m.spend(55); return line_done(m);
}
// @8c462d-8c4636 bar: line done  any
inline bool bar_line_done(Core& m) { return line_done(m); }
// @8c4643-8c4649 a moment to the end of the line  ~1  any
inline bool line_ends(Core& m) { const int turns = code(m, 1); m.cpu.x = 0; m.cpu.nz(0); return m.jump(m.cpu.pc + 6, unsigned(2 + turns * 8)); }
// @8c4649-8c466f bar: the picture ends here  any
inline bool bar_begins(Core& m) {
    const int at = m.cpu.pc; const Bar b(code_word(m, 0x1C)); control(m, m.get(0x20F3) & 0x3F); first_colour(m, 0, 0);
    if (!m.get(code_word(m, 0x0F + 1)) && m.get(b.showing)) { text_begins(m, b, at); } else bar_waits(m, b, at);
    return m.done(150);
}
// Film 47 has two more things to do there: a light below the picture, and white figures.
// @11c4ded-11c4e50 film 47 bar: the picture ends here  ~18,52  any
inline bool bar_begins_47(Core& m) {
    const int at = m.cpu.pc; const Bar b(m.word(at + 0x2C)); control(m, m.get(0x20F3) & 0x3F); first_colour(m, 0, 0);
    if (m.get(at + 0x10)) { m.put(0x0402, 0xD1); m.put(0x0403, 0); m.put(0x0404, 0); m.put(0x0405, 0); m.put(0x0404, 0xFF); m.put(0x0405, 1); m.put(b.step, m.get(b.step) + 1); next_line(m, 0xF9); return m.done(180); }
    if (m.get(at + 0x34)) { m.put(0x0403, 1); for (int i = 0; i < 0x3F; ++i) { m.put(0x0404, 0); m.put(0x0405, 0); } control(m, (m.get(0x20F3) & 0x7F) | 0x40); bar_waits(m, b, at); return m.done(1000); }
    if (!m.get(m.word(at + 0x4D)) && m.get(b.showing)) { text_begins(m, b, at); } else bar_waits(m, b, at);
    return m.done(160);
}
// @11c4e50-11c4e57 film 47 bar: the light?  any
inline bool light_47(Core& m) {
    if (m.get(code_word(m, 1))) return m.jump(m.cpu.pc + 5, 12);
    const Bar b(m.word(m.cpu.pc + 0x39)); if (m.get(b.shown_before) && m.get(b.age) == 2) { control(m, (m.get(0x20F3) & 0x7F) | 0x40); text_ends(m, b, m.cpu.pc); } else bar_waits(m, b, m.cpu.pc);
    return m.done(90);
}
// @11c4e5b-11c4e7a film 47 bar: the light  any
inline bool light_shown_47(Core& m) {
    m.video(0, 7); m.video_word(0); m.video(0, 8); m.video_word(0xE0); control(m, (m.get(0x20F3) & 0x3F) | 0x80); const int step = code_word(m, 0x16); m.put(step, m.get(step) + 1); next_line(m, 0x118); return m.done(100);
}

// Line effects and the bar share the interrupt: the effects have it down to where the bar begins.
inline void bar_takes_over(Core& m, int routine) { m.put(m.word(routine + 3), 1); next_line(m, m.get(routine + 8) | m.get(routine + 10) << 8); }
// @8c476d-8c479b effects: the next line  ~25,30  any
inline bool effects_next_line(Core& m) {
    const bool bar = m.get(code_word(m, 5)); const int line = m.cpu.a;
    if (line == 0xFF && !bar) return off_to(m, 9, 20);
    if (!bar || line < code(m, 0x0D)) { m.result(m.get(code_word(m, 0x29) + m.cpu.x)); return off_to(m, 0x2B, 35); }
    bar_takes_over(m, code_word(m, 0x16)); m.put(code_word(m, 0x1B), code(m, 0x19)); m.put(code_word(m, 0x20), code(m, 0x1E)); const int back = code_word(m, 0x23); m.put(back, m.get(back) + 1);
    return off_to(m, 0x25, 100);
}
// @8c479b-8c47bd effects: on
inline bool effects_on(Core& m) {
    const bool bar = m.get(code_word(m, 4)), before = m.get(0x202E) & 0x40; m.put(0x202E, m.get(0x202E) | 0x40);
    if (bar && !before) { const int count = code_word(m, 9); m.put(count, m.get(count) + 1); }
    if (bar && before) { m.put(code_word(m, 0x19), code(m, 0x17)); m.put(code_word(m, 0x1E), code(m, 0x1C)); }
    return m.done(45);
}
// @8c47c8-8c47e8 effects: off  ~11,16
inline bool effects_off(Core& m) {
    m.put(0x202E, m.get(0x202E) & ~0x40);
    if (m.get(code_word(m, 3))) { bar_takes_over(m, code_word(m, 8)); m.put(code_word(m, 0x0D), code(m, 0x0B)); m.put(code_word(m, 0x12), code(m, 0x10)); m.put(0x20F3, m.get(0x20F3) | 4); control(m, m.get(0x20F3)); }
    return m.done(90);
}
// ---------------------------------------------------------------- pictures of the translation
// A picture that is about to be unpacked is known by its bank and place. Some are
// replaced: the unpacker is sent to another place.
inline bool other_place(Core& m) {
    int at = m.cpu.pc; bool found = false;
    while (m.get(at) == 0xAD || m.get(at) == 0x43) {
        bool right;
        if (m.get(at) == 0xAD) { right = m.get(m.word(at + 1)) == m.get(at + 4); at += 5; } else { right = m.cpu.mpr[4] == m.get(at + 3); at += 4; }
        const int other = at + 2 + std::int8_t(m.get(at + 1)); at += 2;
        if (!right || m.get(0x2029) != m.get(at + 3) || m.get(0x202A) != m.get(at + 9)) { at = other; continue; }
        m.put(0x2029, m.get(at + 13)); m.put(0x202A, m.get(at + 17)); const int bank = m.get(at + 21); for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i);
        found = true; break;
    }
    while (m.get(at) != 0xA5 || m.get(at + 1) != 0x12) { if (!found) return false; ++at; }
    m.result(m.get(0x2012)); return m.jump(m.word(at + (m.cpu.a ? 8 : 5)), 60);
}
// @8c4718-8c476d picture: another place?
// @8c473f-8c476d picture: another place?
// @9c3354-9c3384 picture: another place?
// @a83cd1-a83d01 picture: another place?
inline bool picture_place(Core& m) { return other_place(m); }
// @e83f1c-e83f42 film 3a: a larger picture
inline bool picture_size_3a(Core& m) { const int n = m.get(code_word(m, 1)); if (n == 0x2B || n == 0x19 || n == 0x31) m.word(0x2010, 0x0680); m.cpu.a = std::uint8_t(n); return off_to(m, 0x23, 40); }

// ---------------------------------------------------------------- effects as tasks (film_effects.hpp has their middle)
enum : int { effects = 0x202E, own_first = 0x2716, own_second = 0x2736, own_third = 0x2756 };
inline void leave_black(Core& m) { first_colour(m, 0, 0); }
// @8c4390-8c439a film 23: waves begin
inline bool waves_begin(Core& m) { const int task = m.cpu.x; m.put(effects, 0); m.put(own_first + task, 0); m.cpu.a = std::uint8_t(code(m, 6)); m.put(own_second + task, m.cpu.a); return m.jump(m.cpu.pc + 10, 25); }
// @8c441c-8c4421 effect: the new list is ready
inline bool new_list(Core& m) { m.put(effects, m.get(effects) | 0x80); return go(m, 2, 20); }
// @8c442d-8c443c effect: over, black
inline bool effect_over(Core& m) { leave_black(m); m.spend(20); return task_ends(m); }
// @8c443c-8c444b film 23: the picture grows
inline bool growing_begins(Core& m) { const int task = m.cpu.x; m.put(effects, 1); m.put(own_first + task, 0); m.put(own_second + task, 1); return wait_here(m, 15); }
// @8c444b-8c4458 film 23: this step
inline bool growing(Core& m) { m.put(0x2000, m.get(own_first + m.cpu.x)); m.put(0x2001, m.get(own_second + m.cpu.x)); return go(m, 10, 25); }
// @8c4463-8c4489 film 23: grown?
inline bool grown(Core& m) {
    const int task = m.get(task_now), step = (m.word(0x2000) + (code(m, 3) | code(m, 10) << 8)) & 0xFFFF; m.word(0x2000, step); m.put(own_first + task, step); m.put(own_second + task, step >> 8); m.spend(50);
    if (step >> 8 != code(m, 0x1A)) return rest(m, 0x744B);
    m.put(0xE686, 0); return task_ends(m);
}
// @8c4489-8c4498 film 23: the picture shrinks
inline bool shrinking_begins(Core& m) { const int task = m.cpu.x; m.put(effects, 1); m.put(own_first + task, 0); m.put(own_second + task, 0x20); return wait_here(m, 15); }
// @8c44b0-8c44d3 film 23: gone?
inline bool shrunk(Core& m) {
    const int task = m.get(task_now), step = (m.word(0x2000) - (code(m, 6) | code(m, 12) << 8)) & 0xFFFF; m.word(0x2000, step); m.put(own_first + task, step); m.put(own_second + task, step >> 8); m.spend(50);
    if (step >> 8) return rest(m, 0x7498);
    m.put(0xE686, 0); return task_ends(m);
}
// @8c451c-8c4524 film 23: trembling begins
inline bool trembling_begins(Core& m) { m.put(effects, 0); m.put(own_first + m.cpu.x, 0); m.put(own_second + m.cpu.x, m.cpu.a); return m.jump(m.cpu.pc + 8, 16); }
// @8c4576-8c457d effect: goes on after a rest  fixed ~1,6
inline bool effect_rests(Core& m) { return rest(m, m.cpu.pc + 7 + std::int8_t(code(m, 6)), code(m, 1)); }
inline bool lid(Core& m, int offset) {                            // two edges that shake, each eight lines wide
    if (!m.get(0xE686)) return m.jump(m.cpu.pc + offset + 0x7F, 15);
    const int by = glue::films::roll(m) & 3, upper = 0x48 - by, lower = 0x60 + by; m.word(0x2010, glue::films::list); m.put(0x2000, by);
    const int lines[] = {0, 0, upper, 8, 0, upper + 8, 16, 0, lower, 8, 0, lower + 8, 0, 0, 0xFF};
    for (int i = 0; i < 15; ++i) m.put(glue::films::list + i, lines[i]);
    return m.jump(m.cpu.pc + offset + 0x6D, 220);
}
// @8c4589-8c460a film 23: shaking edges begin
inline bool edges_begin(Core& m) { m.put(effects, 0); return lid(m, 2); }
// @8c458b-8c460a film 23: shaking edges
inline bool edges(Core& m) { return lid(m, 0); }

// A picture and another one in turns, as long as a flag is set.
// @e83382-e8338a in turns: first
// @e833ad-e833b5 in turns: second
inline bool in_turns(Core& m) { m.cpu.x = std::uint8_t(m.get(code_word(m, 1) + m.cpu.x)); m.cpu.a = 0; return go(m, 5, 20); }
// @e8338a-e83398 in turns: coloured
// @= 20 .. .. A6 27 BD 36 27  in turns: shown
inline bool turn_coloured(Core& m) { return go(m, 0); }
// @e8338d-e83398 in turns: where  ~5
inline bool turn_place(Core& m) { m.put(0x2000, code(m, 1)); m.put(0x2001, code(m, 5)); return go(m, 8, 20); }
// @e83398-e833a3 in turns: how long
inline bool turn_time(Core& m) { const int task = m.get(task_now); m.put(own_third + task, m.get(own_second + task)); return wait_here(m, 11); }
// @e833a3-e833ad in turns: over?  ~4
inline bool turn_over(Core& m) { const int task = m.cpu.x; if (!m.get(code_word(m, 1))) return m.jump(m.cpu.pc + 5 + std::int8_t(code(m, 4)), 15); const int time = code_word(m, 6) + task, left = (m.get(time) - 1) & 0xFF; m.put(time, left); return left ? wait_here(m, 0) : m.jump(m.cpu.pc + 10, 25); }

// ---------------------------------------------------------------- film 47: a voice from the voice chip
// @11c366f-11c3674 a rest of some frames  fixed ~1
inline bool rest_some(Core& m) { return wait_here(m, 5, code(m, 1)); }
// @11c3674-11c3677 voice: stop the last  fixed
inline bool voice_begins(Core& m) { return go(m, 0); }
// @11c3677-11c36a2 voice: which
inline bool voice_which(Core& m) {
    const int number = m.get(0x26F6 + m.get(task_now)) * 2; const auto entry = [&](int offset) { return m.get(code_word(m, offset) + number); }; m.push(number);
    m.put(0x20FE, entry(9)); m.put(0x20FD, entry(14)); m.put(0x20FA, 0); m.put(0x20F8, entry(21)); m.put(0x20F9, entry(26)); m.cpu.x = std::uint8_t(number);
    if (m.get(0x20F9) || m.get(0x20F8) >= 0x20) { if (code(m, 0x5D) != 0xFA || code(m, 0x5E) != 0x20) { m.pop(); return false; } m.cpu.x = m.pop(); return go(m, 0x5E, 70); }        // too long: it comes from the disc
    return go(m, 0x28, 70);
}
// @11c36a2-11c36b2 voice: load
inline bool voice_load(Core& m) { for (const int at : {0x20FF, 0x20FA, 0x20FB}) m.put(at, 0); m.result(0); return go(m, 0x0A, 25); }
// @11c36b2-11c36d1 voice: say it
inline bool voice_play(Core& m) { m.put(0x20FA, 0); m.put(0x20FB, 0); m.cpu.x = m.pop(); m.put(0x20F8, 0); m.put(0x20F9, m.get(code_word(m, 0x0C) + m.cpu.x) * 8); m.put(0x20FE, 0); m.put(0x20FF, code(m, 0x16)); m.cpu.a = std::uint8_t(code(m, 0x16)); return go(m, 0x19, 50); }
// @11c36ce-11c36d4 voice: said  fixed
inline bool voice_said(Core& m) { m.spend(10); return task_ends(m); }

// ---------------------------------------------------------------- loading and showing, small calls
// @8c31c2-8c31c6 show it
inline bool show_it(Core& m) { return go(m, 0); }
// @8c31e2-8c31e7 disc: ask  ~1
inline bool disc_ask(Core& m) { m.result(code(m, 1)); return go(m, 2); }
// @8c31e4-8c31e8 disc: ask
inline bool disc_ask_same(Core& m) { return go(m, 0); }
// @8c31e7-8c31f8 disc: read  ~5
inline bool disc_read(Core& m) { m.put(0x20FF, code(m, 1)); m.put(0x20FA, m.get(0x2021) + code(m, 5)); m.cpu.a = m.get(0x20FA); return go(m, 11, 25); }

// Films with mouths copy a rectangle of the background from a sheet. The list says for each
// picture where in the sheet it is, how wide and how high; film_routines.hpp copies the rows.
// @e834c0-e8351d mouth: which rectangle
inline bool mouth_rectangle(Core& m) {
    const int at = m.cpu.pc, entry = m.word(0x201E) + (m.cpu.a * 4 & 0xFF), to = m.cpu.y * 64 + m.cpu.x, column = m.get(entry), from = m.get(entry + 1) * 64 + column, wide = m.get(entry + 2), high = m.get(entry + 3);
    m.word(0x2010, to); m.word(0x2012, from); m.put(m.word(at + 0x2C), column); m.put(m.word(at + 0x53), wide);
    m.cpu.y = std::uint8_t((m.cpu.a * 4 & 0xFF) + 3); m.cpu.a = std::uint8_t(high);
    if (m.get(at + 0x58) != 0x8D) return m.jump(at + 0x58, 320);  // film 37 looks first where the picture is (mouth_37)
    m.put(m.word(at + 0x59), high); m.put(0x2000, 0); return m.jump(at + 0x5D, 330);
}
// As long as a flag is set, a rest of so many frames.
// @104332b-1043338 effect: still on?  ~12
inline bool still_on(Core& m) {
    if (!m.get(code_word(m, 1))) return off_to(m, 5, 18);
    const int time = code_word(m, 9) + m.cpu.x, left = (m.get(time) - 1) & 0xFF; m.put(time, left); return m.jump(m.cpu.pc + 13 + (left ? std::int8_t(code(m, 12)) : 0), 25);
}
// @803269-803285 film 20: a flag that waves: back
inline bool flag_back(Core& m) {
    if (!m.get(code_word(m, 1))) return m.jump(m.cpu.pc + 5 + std::int8_t(code(m, 4)), 12);
    m.put(0x2000, 0); m.put(0x2001, m.get(code_word(m, 8))); m.put(0x2002, code(m, 13)); m.put(0x2003, code(m, 17)); return go(m, 20, 45);
}
// @803252-803264 film 20: a flag that waves
inline bool flag_waves(Core& m) { m.put(0x2000, 0); m.put(0x2001, m.get(code_word(m, 3))); m.put(0x2002, code(m, 8)); m.put(0x2003, code(m, 12)); return go(m, 15, 35); }
// @803285-80328a effect: on?  ~4
inline bool effect_on_still(Core& m) { const bool on = m.get(code_word(m, 1)); return m.jump(m.cpu.pc + 5 + (on ? std::int8_t(code(m, 4)) : 0), 12); }
// @1043338-1043353 film 41: moves on  ~1,5,9,13,17,21
inline bool moves_on_41(Core& m) { for (int i = 0; i < 6; ++i) m.put(0x2000 + i, code(m, 1 + i * 4)); return go(m, 0x18, 50); }
// @1043353-104335d film 41: and rests
inline bool moved_on_41(Core& m) { m.put(code_word(m, 5) + m.get(task_now), code(m, 3)); m.cpu.x = m.get(task_now); return wait_here(m, 10); }
// @1043c39-1043c4d film 41: a larger picture
inline bool picture_size_41(Core& m) { const int n = m.get(code_word(m, 1)); if (n == 0x30) m.word(0x2010, 0x05F0); m.cpu.a = std::uint8_t(n); return off_to(m, 0x11, 30); }
// @11ee473-11ee4b3 film 47: a larger picture
inline bool picture_size_47(Core& m) {
    const int n = m.get(code_word(m, 1)), size = m.word(0x2010);
    if ((n == 0x26 || n == 0x20 || n == 0x1C) && size == 0x0020) m.word(0x2010, 0x001C); else if (n == 0x2C && size == 0x0168) m.word(0x2010, 0x0108);
    m.cpu.a = std::uint8_t(n); return off_to(m, 0x3D, 45);
}

// @d033ca-d033d3 film 34: for these palettes
inline bool these_palettes(Core& m) { m.put(code_word(m, 1), m.cpu.a); m.put(code_word(m, 4), m.cpu.x); m.put(code_word(m, 7), m.cpu.y); return m.jump(m.cpu.pc + 9, 15); }

// Film 34 leaves a part of one picture out: it is unpacked, but not drawn.
// @d03eb7-d03ece film 34: which picture
inline bool shorter_picture_34(Core& m) { if (m.get(code_word(m, 1)) == 0x26 && m.word(0x2010) == 0x0700) return m.jump(m.cpu.pc + 0x17, 30); m.result(m.get(code_word(m, 0x12) + m.cpu.x)); return off_to(m, 0x14, 35); }
// @d03ece-d03f07 film 34: the next tile
inline bool next_tile_34(Core& m) {
    if (m.word(0x2010) == 0x04F0) {
        routines::PackedReader reader(m, false);
        for (int tile = 0; tile < 0xD0; ++tile) {
            if (reader.from >= 0xDC00) { const int bank = m.cpu.mpr[6]; for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i); reader.from -= 0x4000; }
            for (int i = 0; i < 32; ++i) reader.next();
        }
        reader.keep(); m.put(0x20F7, 0); m.video(0, 0); m.video_word(0x3E00); m.put(0x20F7, 2); m.video(0, 2); m.word(0x2010, 0x0420); m.spend(0xD0 * 3600);
    }
    return go(m, 0x36, 20);
}
// @d03f07-d03f0a film 34: draw it  fixed
inline bool draw_tile_34(Core& m) { return go(m, 0); }
// @d03f0a-d03f1b film 34: all?  ~13
inline bool tiles_left_34(Core& m) { const int left = (m.word(0x2010) - 1) & 0xFFFF; m.word(0x2010, left); m.result(left >> 8 | (left & 0xFF)); return left ? m.jump(m.cpu.pc + 14 + std::int8_t(code(m, 13)), 30) : off_to(m, 14, 30); }

// Lines that move on their own: the list has a number for each line.
inline void line_from(Core& m, int part, int value) { m.video(0, part); m.video_word(m.word(part == 8 ? 0x2210 : 0x220C) + value); }
// @8c15d9-8c15f3 film 23: a line's height  any
inline bool line_height(Core& m) { int by = m.get(code_word(m, 3) + m.cpu.y); if (!by) by = 0xFF; line_from(m, 8, by); ++m.cpu.y; return m.jump(m.cpu.pc + 0x1A, 65); }
// @a815de-a815e4 film 2a: a line  any
inline bool line_2a(Core& m) { m.result(m.get(code_word(m, 1) + m.cpu.y)); return off_to(m, 3, 9); }
// @a815e5-a81622 film 2a: a line's place  any
inline bool line_place(Core& m) {
    const unsigned before = m.owed ? *m.owed : 0;
    line_from(m, 8, m.cpu.a); line_from(m, 7, std::int8_t(m.get(code_word(m, 0x14) + m.cpu.y)));
    ++m.cpu.y; m.put(0x208E, m.cpu.y); next_line(m, m.cpu.y + 0x40); return core::in_time(m, before, code_word(m, 0x3B), 105);
}
// @a815a2-a815a9 film 2a: line done  ~3  any
inline bool line_done_2a(Core& m) { m.put(0x208F, m.get(0x208F) + 1); return code(m, 3) ? m.done(20) : m.jump(m.cpu.pc + 7, 12); }
// @a81622-a81638 film 2a: lines from the top, the first at once  any
inline bool lines_from_top_2a(Core& m) {
    m.put(0x208E, 0); m.put(0x208F, 0);
    if (m.get(0x202E) & 0x80) { const int from = code_word(m, 8), to = code_word(m, 10), size = code_word(m, 12); for (int i = 0; i < size; ++i) m.put(to + i, m.get(from + i)); m.put(0x202E, m.get(0x202E) & 0x7F); m.spend(20 + 6 * unsigned(size)); }
    const int at_once = code_word(m, 17); m.put(at_once, m.get(at_once) + 1); return go(m, 0x13, 30);
}
// @a83a94-a83aa0 film 2a: blinds begin
inline bool blinds_begin(Core& m) { m.put(effects, 1); m.cpu.a = std::uint8_t(code(m, 5)); m.put(own_first + m.cpu.x, m.cpu.a); m.put(own_second + m.cpu.x, 0); return m.jump(m.cpu.pc + 12, 22); }

// Film 27's wide background isn't packed: it is read word by word.
// @9c2a5e-9c2a6a film 27: next byte  ~1,2
inline bool plain_byte(Core& m) { const int place = m.cpu.pc + 1, from = m.word(place); m.result(m.get(from)); m.word(place, from + 1); return m.done(26); }
// @= 20 .. .. 18 89 12 89 12 8D 02 00 08 20 .. .. 28 89 13 89 13 18 89 .. 8D 03 00 C6 15 D0  film 27: a wide row
inline bool plain_row(Core& m) {
    const int place = code_word(m, 1) + 1; int from = m.word(place), left = m.get(0x2015); const int words = left ? left : 256;
    for (int i = 0; i < words; ++i, from += 2) m.video_word(m.word(from));
    m.word(place, from); m.put(0x2015, 0); return m.jump(m.cpu.pc + 0x1E, unsigned(words) * 110);
}

// The same, where the row is already under way.
// @= 18 89 12 89 12 8D 02 00 08 20 .. ..  film 27: low byte
inline bool plain_low(Core& m) { m.flag(pce::C, false); m.video(1, m.cpu.a); m.push(m.cpu.p); return go(m, 9, 25); }
// @= 28 89 13 89 13 18 89 .. 8D 03 00 C6 15 D0  film 27: high byte
inline bool plain_high(Core& m) { m.cpu.p = m.pop(); m.video(2, m.cpu.a); const int left = (m.get(0x2015) - 1) & 0xFF; m.put(0x2015, left); return m.jump(m.cpu.pc + 15 + (left ? std::int8_t(code(m, 14)) : 0), 35); }

// Program 24: a list of names to choose from.
// @902c65-902c7c list: write it
inline bool list_written(Core& m) {
    const int count = code_word(m, 1), names = code_word(m, 9), base = m.get(0xE672) << 4; int n = 0;
    for (; n < 32; ++n) {
        int at = m.word(names + n * 2); if (!at) break;
        m.put(0xE888 + n, m.get(at)); m.put(0xE688 + n, m.get(at + 1)); m.put(0xE788 + n, m.get(at + 2));
        m.put(0x20F7, 0); m.video(0, 0); m.video_word(m.get(at + 2) * 64 + m.get(at + 1)); m.put(0x20F7, 2); m.video(0, 2);
        for (at += 3; const int c = m.get(at); ++at) { m.video_word(base + c - 0x20); m.spend(75); }
        m.spend(350);
    }
    m.put(count, n); return m.done(60);
}
// @902cef-902cf8 list: choosing begins
inline bool list_begins(Core& m) { m.put(own_first + m.cpu.x, 0); m.put(own_second + m.cpu.x, 0); return go(m, 6, 20); }
// @902cf8-902cfd list: what is pressed?
inline bool list_asks(Core& m) { return go(m, 0); }
// @902cfb-902d1e list: moves
inline bool list_moves(Core& m) {
    const int keys = m.cpu.a, task = m.get(task_now), count = m.get(0xE687); int now = m.get(own_first + task); m.put(0x2000, keys); m.cpu.x = std::uint8_t(task);
    if (keys & 1) { m.put(0x5A48, m.get(0xE888 + now)); m.put(0xE686, 0); return task_ends(m); }
    if (keys & 0x40) { now = (now + 1) & 0xFF; if (now == count) now = 0; } else if (keys & 0x10) { now = now - 1 < 0 ? (count - 1) & 0xFF : now - 1; } else return m.jump(m.cpu.pc + 0x77, 40);
    m.put(own_first + task, now); const int x = m.get(0xE688 + now) * 8 + 0x10, y = m.get(0xE788 + now) * 8 + 0x3F;
    m.word(0x2081, x); m.put(0x2084, y); m.put(0x2085, m.get(0xE788 + now) >> 5); m.cpu.a = std::uint8_t(y >> 8); m.cpu.x = 0; m.cpu.y = std::uint8_t(now); return go(m, 0x74, 170);
}
// @902d72-902d7a list: seen
inline bool list_seen(Core& m) { return go(m, 0); }
// @902d75-902d7c list: until the next frame
inline bool list_waits(Core& m) { return rest(m, 0x5CF8); }
// @901144-901148 a number is asked for
inline bool number_asked(Core& m) { m.result(m.get(code_word(m, 1))); return m.done(12); }
// @9c18d8-9c18e0 where in the picture memory
inline bool picture_memory_place(Core& m) { m.cpu.x = m.get(0x2000 | code(m, 1)); m.cpu.a = m.get(0x2000 | code(m, 3)); return go(m, 4, 20); }

// Film 2a: the blinds of film_effects.hpp close step by step.
// @a83aeb-a83af5 film 2a: blinds, ready
inline bool blinds_ready(Core& m) { m.put(code_word(m, 3) + m.cpu.x, 0xFF); m.cpu.a = 0xFF; m.put(effects, m.get(effects) | 0x80); return go(m, 7, 20); }
// @a83b00-a83b0d film 2a: blinds, one step
inline bool blinds_step(Core& m) { const int task = m.get(task_now), open = (m.get(own_first + task) - 1) & 0xFF; m.cpu.x = std::uint8_t(task); m.put(own_second + task, m.get(own_second + task) + 1); m.put(own_first + task, open); return open ? m.jump(m.cpu.pc + 10 + std::int8_t(code(m, 9)), 28) : wait_here(m, 13); }
// @a83c98-a83cc6 film 2a: the next line  any
inline bool effects_next_line_2a(Core& m) {
    const bool bar = m.get(code_word(m, 5)); const int line = m.cpu.a;
    if (line == 0xFF && !bar) return off_to(m, 9, 20);
    if (!bar || line < code(m, 0x0D)) { m.result(m.get(code_word(m, 0x29) + m.cpu.y)); return off_to(m, 0x2B, 35); }
    bar_takes_over(m, code_word(m, 0x16)); m.put(code_word(m, 0x1B), code(m, 0x19)); m.put(code_word(m, 0x20), code(m, 0x1E)); const int back = code_word(m, 0x23); m.put(back, m.get(back) + 1);
    return off_to(m, 0x25, 100);
}
// @b84c72-b84c78 film 2e: a rest that is counted
inline bool counted_rest(Core& m) { const int count = code_word(m, 1); m.put(count, m.get(count) + 1); return go(m, 3, 18); }
// @b84c78-b84c7c film 2e: rested
inline bool counted_rest_over(Core& m) { const int count = code_word(m, 1); m.put(count, m.get(count) - 1); return m.done(14); }

// A voice from the voice chip, as a subroutine (films 31, 49, 4a).
// @c433a6-c433ac voice: by number
inline bool voice_wanted(Core& m) { m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); return go(m, 3, 22); }
// @c433ac-c433d5 voice: which one
inline bool voice_number(Core& m) {
    m.cpu.y = m.pop(); m.cpu.x = m.pop(); const int number = m.pop() * 2; const auto entry = [&](int offset) { return m.get(code_word(m, offset) + number); };
    m.put(0x20FE, entry(7)); m.put(0x20FD, entry(12)); m.put(0x20FA, 0); m.put(0x20F8, entry(19)); m.put(0x20F9, entry(24)); m.cpu.x = std::uint8_t(number);
    if (m.get(0x20F9) || m.get(0x20F8) >= 0x20) return off_to(m, 0x5A, 80);
    m.push(number); return go(m, 0x26, 75);
}
// @1242c01-1242c27 voice: this one
inline bool voice_of_number(Core& m) {
    const int number = m.cpu.a * 2; const auto entry = [&](int offset) { return m.get(code_word(m, offset) + number); };
    m.put(0x20FE, entry(4)); m.put(0x20FD, entry(9)); m.put(0x20FA, 0); m.put(0x20F8, entry(16)); m.put(0x20F9, entry(21)); m.cpu.x = std::uint8_t(number); m.push(number);
    if (m.get(0x20F9) || m.get(0x20F8) >= 0x20) return m.jump(m.cpu.pc + 0x23 + std::int8_t(code(m, 0x22)), 65);
    return go(m, 0x23, 65);
}
// @1242c57-1242c5b voice: from the disc
inline bool voice_from_disc(Core& m) { m.cpu.x = m.pop(); m.cpu.nz(m.cpu.x); return off_to(m, 1); }
// @c433e5-c43401 voice: say it
inline bool voice_say(Core& m) { m.put(0x20FA, 0); m.put(0x20FB, 0); m.cpu.x = m.pop(); m.put(0x20F8, 0); m.put(0x20F9, m.get(code_word(m, 0x0C) + m.cpu.x) * 8); m.put(0x20FE, 0); m.put(0x20FF, code(m, 0x16)); m.cpu.a = std::uint8_t(code(m, 0x16)); return off_to(m, 0x19, 50); }
// @1243055-124305a sound: by number
inline bool sound_command(Core& m) { m.result(code(m, 1)); return off_to(m, 2); }
// Film 4a: all figures can turn black while the bar is there.
// @128324f-12832a7 film 4a bar: the picture ends here  ~16  any
inline bool bar_begins_4a(Core& m) {
    const int at = m.cpu.pc; const Bar b(m.word(at + 0x35)); control(m, m.get(0x20F3) & 0x3F); first_colour(m, 0, 0);
    if (m.get(at + 0x10)) { m.put(0x0403, 1); for (int i = 0; i < m.get(at + 0x19); ++i) { m.put(0x0404, 0); m.put(0x0405, 0); } control(m, (m.get(0x20F3) & 0x7F) | 0x40); bar_waits(m, b, at); return m.done(1900); }
    if (!m.get(m.word(at + 0x29)) && m.get(b.showing)) { text_begins(m, b, at); } else bar_waits(m, b, at);
    return m.done(160);
}

// ---------------------------------------------------------------- everywhere
// @8c4416-8c441a a call to the console
inline bool console_call(Core& m) { return go(m, 0); }
// @8c4421-8c4424 leads on
inline bool leads_on(Core& m) { return off_to(m, 0); }
// @e833d8-e833da back to the start  ~1
inline bool back_to_start(Core& m) { return m.jump(m.cpu.pc + 2 + std::int8_t(code(m, 1)), 4); }
// @1303081-1303084 a frame's rest  fixed
inline bool frame_rest(Core& m) { return wait_here(m, 3); }
// @96e393-96e394 back  any
inline bool back(Core& m) { return m.done(7); }
// @13030a1-13030a4 the task ends  fixed
inline bool task_over(Core& m) { return task_ends(m); }

// @8c442a-8c4439 a picture's start  fixed
inline bool picture_start(Core& m) { return go(m, 0); }

// table made by tools/make_scene_patterns.py
inline const std::vector<Routine> table{
    {"waiting for the fade", Pattern("20 0E 42 AD 61 E2 D0 F8"), kernel::live<wait_for_fade>},
    {"fading?", Pattern("AD 61 E2 D0 F8 .. .. .."), kernel::live<still_fading>},
    {"sound: start", Pattern("64 F8 62 20 24 3B .. .."), kernel::live<sound_start>},
    {"sound: speed", Pattern("A9 02 85 F8 A9 02 20 24"), kernel::live<sound_speed>},
    {"sound: its banks", Pattern("A9 .. 18 65 21 85 F8 1A"), kernel::live<sound_banks>},
    {"sound: first list", Pattern("C2 44 3B A9 04 20 24 3B"), kernel::live<sound_first_list>},
    {"sound: a list", Pattern("A0 0A 44 32 A9 05 20 24"), kernel::live<sound_next_list>},
    {"sound: a list", Pattern("A0 02 44 29 A9 06 20 24"), kernel::live<sound_next_list>},
    {"sound: a list", Pattern("A0 04 44 20 A9 07 20 24"), kernel::live<sound_next_list>},
    {"sound: a list", Pattern("A0 06 44 17 A9 08 20 24"), kernel::live<sound_next_list>},
    {"sound: a list", Pattern("A0 08 44 0E A9 09 20 24"), kernel::live<sound_next_list>},
    {"sound: on", Pattern("A9 4C 85 F8 A9 0A 4C 24"), kernel::live<sound_on>},
    {"sound: play", Pattern("DA 5A A8 30 0A 85 F8 A9"), kernel::live<sound_play>},
    {"sound: played", Pattern("7A FA 60 .. .. .. .. .."), kernel::live<sound_played>},
    {"objects: none", Pattern("F3 EA 59 .. 2D 14 03 9C"), kernel::live<no_objects>},
    {"interrupt: own part and sound", Pattern("20 .. .. 20 .. .. 20 .. .. EE 41 22"), kernel::live<interrupt_calls>, true},
    {"interrupt: sound", Pattern("20 .. .. 20 .. .. EE 41 22"), kernel::live<interrupt_calls>, true},
    {"slot: everything in its place", Pattern("A9 FF 8D F6 2C 9C 0B 2D"), kernel::live<slot_begins>},
    {"slot: it is light", Pattern("AD 61 E2 D0 F8 20 0E 42"), kernel::live<slot_is_light>},
    {"slot: leaving", Pattern("9C .. .. A9 0C 20 1E 3B"), kernel::live<slot_leaves>},
    {"slot: gone", Pattern("AD 07 2D 20 69 5A AD 08"), kernel::live<slot_gone>},
    {"slot: a reel", Pattern("A9 10 20 2A 5A A6 27 9D F6 28 A8 BD"), kernel::live<reel_begins>},
    {"gallery: the counter", Pattern("82 DA A9 0F 20 2A 5A A6"), kernel::live<gallery_counter>},
    {"gallery: everything in its place", Pattern("AD 73 E6 A0 00 20 F3 59"), kernel::live<gallery_begins>},
    {"gallery: a target", Pattern("20 1E 3B 2C BA E0 29 07 A6"), kernel::live<target_begins>},
    {"gallery: the other picture", Pattern("A5 29 C9 7E D0 06 A5 2A"), kernel::live<other_picture>},
    {"busy: picture memory", Pattern("EE .. .. 20 .. .. .. .."), kernel::live<busy_begins>},
    {"busy: over", Pattern("9C .. .. 4C .. .. .. .."), kernel::live<busy_over>},
    {"busy: nothing more", Pattern("9C .. .. 60 .. .. .. .."), kernel::live<busy_no_more>},
    {"busy: more to clear?", Pattern("05 10 F0 .. 4C .. .. .."), kernel::live<more_to_clear>},
    {"busy: more rows?", Pattern("C6 14 F0 .. 4C .. .. .."), kernel::live<more_rows>},
    {"speech: the command", Pattern("B1 8A 7A 20 .. .. .. .."), kernel::live<speech_command>},
    {"speech: was it that?", Pattern("AD .. .. C9 .. D0 0C AD .. .. C9 .. D0 05 20 .. .. 80 13"), kernel::live<speech_started>},
    {"speech: it starts", Pattern("78 EA EE .. .. AD .. .."), kernel::live<speech_starts>},
    {"screen: the command", Pattern("8D .. .. AD .. .. C9 99"), kernel::live<screen_command>},
    {"screen: switched off", Pattern("A9 FF 8D .. .. 80 .. .."), kernel::live<screen_is_off>},
    {"screen: called", Pattern("A9 02 60 .. .. .. .. .."), kernel::live<screen_called>},
    {"colours: may they be shown?", Pattern("AD .. .. 4A 90 01 60 AD"), kernel::live<colours_shown>},
    {"subtitles go on", Pattern("AD .. .. F0 06 EF 2E 03"), kernel::live<subtitles_go_on>},
    {"subtitles: back", Pattern("68 53 80 60 .. .. .. .."), kernel::live<subtitles_back>},
    {"busy: a picture with steps of its own", Pattern("20 .. .. AD .. .. C9 .."), kernel::live<own_steps>},
    {"busy: a wide picture?", Pattern("20 .. .. A5 13 C9 .. D0"), kernel::live<own_steps>},
    {"film 34: steps", Pattern("AD 7E FA C9 26 D0 0A A5 14"), kernel::live<steps_34>},
    {"film 41: steps", Pattern("AD CE FA C9 30 D0 0C A5"), kernel::live<steps_41>},
    {"film 44: steps", Pattern("AD 74 FA C9 1A F0 08 C9"), kernel::live<steps_44>},
    {"film 20: steps", Pattern("AD 23 FB C9 0E F0 08 C9"), kernel::live<steps_20>},
    {"film 47: steps", Pattern("AD 38 FA C9 0A D0 04 A9"), kernel::live<steps_47>},
    {"film 37: a picture", Pattern("48 AD 57 FA C9 3E D0 06"), kernel::live<rests_37>},
    {"film 37: a rest", Pattern("20 .. .. 20 .. .. 68 .."), kernel::live<first_rest_37>},
    {"film 37: another", Pattern("20 .. .. 68 4C .. .. .."), kernel::live<second_rest_37>},
    {"film 37: goes on", Pattern("68 4C .. .. .. .. .. .."), kernel::live<rested_37>},
    {"film 37: a mouth, but not in one picture", Pattern("8D C9 6D 64 00 AD 57 FA"), kernel::live<mouth_37>},
    {"film 47: less to clear", Pattern("A9 80 85 11 AD 38 FA C9"), kernel::live<clear_47>},
    {"film 3a: less to clear", Pattern("A9 80 85 11 AD 5F FA C9"), kernel::live<clear_3a>},
    {"speech: play", Pattern("20 .. .. 2C .. .. .. .."), kernel::live<speech_play>},
    {"speech: playing", Pattern("4C .. .. .. .. .. .. .."), kernel::live<speech_playing>},
    {"speech: play, by its number", Pattern("20 .. .. 80 F8 .. .. .."), kernel::live<speech_play_number>},
    {"speech: goes on", Pattern("80 F8 .. .. .. .. .. .."), kernel::live<speech_goes_on>},
    {"film 27: wide rows", Pattern("A5 13 C9 02 D0 26 A9 5E"), kernel::live<wide_rows>},
    {"film 27: rows as before", Pattern("A9 0F 8D E3 48 8D EF 48"), kernel::live<usual_rows>},
    {"own picture: where to", Pattern("EE 85 E9 8D .. F9 8E .."), kernel::live<own_picture_place>},
    {"own picture: where to", Pattern("EE 85 E9 8D .. F9 8E .."), kernel::live<own_picture_place>},
    {"film 41: own picture?", Pattern("AD CE FA C9 25 D0 2D A9"), kernel::live<own_picture_41>},
    {"film 41: own picture", Pattern("EE 85 E9 43 20 48 43 40 48 A9"), kernel::live<draw_own_41>},
    {"film 41: own picture drawn", Pattern("68 53 40 68 53 20 9C 85"), kernel::live<own_drawn_41>},
    {"film 20: own picture?", Pattern("AD 23 FB C9 0E F0 07 C9"), kernel::live<own_picture_20>},
    {"film 20: own picture", Pattern("EE 85 E9 43 20 48 43 40 48 AD"), kernel::live<draw_own_20>},
    {"bar: a line", Pattern("AD .. .. 20 .. .. A5 F7"), kernel::live<bar_line>, true},
    {"bar: line done", Pattern("A5 F7 8D 00 00 7A FA 68"), kernel::live<bar_line_done>, true},
    {"a moment to the end of the line", Pattern("A2 .. EA CA D0 FC .. .."), kernel::live<line_ends>, true},
    {"bar: the picture ends here", Pattern("20 .. .. 9C 02 04 9C 03 04 9C 04 04 9C 05 04 AD"), kernel::live<bar_begins>, true},
    {"film 47 bar: the picture ends here", Pattern("20 EC 7E 9C 02 04 9C 03"), kernel::live<bar_begins_47>, true},
    {"film 47 bar: the light?", Pattern("AD FD 7D F0 25 A2 15 .."), kernel::live<light_47>, true},
    {"film 47 bar: the light", Pattern("03 07 13 00 23 00 03 08 13 E0"), kernel::live<light_shown_47>, true},
    {"effects: the next line", Pattern("C9 FF D0 08 AD .. .. D0 0C 4C A2 45 C9 B5 90 18 AD .. .. F0 13 20 .. .. A9 .. 8D 9E"), kernel::live<effects_next_line>, true},
    {"effects: on", Pattern("EF 2E 0B AD .. .. F0 06"), kernel::live<effects_on>},
    {"effects: off", Pattern("67 2E AD .. .. F0 18 20"), kernel::live<effects_off>},
    {"picture: another place?", Pattern("AD 5C FA C9 0D D0 20 A5"), kernel::live<picture_place>},
    {"picture: another place?", Pattern("43 10 C9 84 D0 1E A5 29"), kernel::live<picture_place>},
    {"picture: another place?", Pattern("43 10 C9 6A D0 20 A5 29"), kernel::live<picture_place>},
    {"picture: another place?", Pattern("43 10 C9 7A D0 20 A5 29"), kernel::live<picture_place>},
    {"film 3a: a larger picture", Pattern("AD 5F FA C9 2B F0 04 C9"), kernel::live<picture_size_3a>},
    {"film 23: waves begin", Pattern("64 2E 9E 16 27 A9 24 9D"), kernel::live<waves_begin>},
    {"effect: the new list is ready", Pattern("F7 2E 20 .. .. .. .. .."), kernel::live<new_list>},
    {"effect: over, black", Pattern("9C 02 04 9C 03 04 9C 04 04 9C 05 04 4C"), kernel::live<effect_over>},
    {"film 23: the picture grows", Pattern("A9 01 85 2E 9E 16 27 A9 01"), kernel::live<growing_begins>},
    {"film 23: the picture shrinks", Pattern("A9 01 85 2E 9E 16 27 A9 20"), kernel::live<shrinking_begins>},
    {"film 23: gone?", Pattern("A6 27 A5 00 38 E9 .. 85 00 A5 01 E9 .. 85 01 A5 00 9D 16 27 A5 01 9D 36 27 C9 00 D0"), kernel::live<shrunk>},
    {"film 23: this step", Pattern("BD 16 27 85 00 BD 36 27 85 01"), kernel::live<growing>},
    {"film 23: grown?", Pattern("A6 27 A9 00 18 65 00 85"), kernel::live<grown>},
    {"film 23: trembling begins", Pattern("64 2E 9E 16 27 9D 36 27"), kernel::live<trembling_begins>},
    {"effect: goes on after a rest", Pattern("A9 .. 20 09 42 80 .. .."), kernel::live<effect_rests>},
    {"film 23: shaking edges begin", Pattern("64 2E AD 86 E6 D0 03 4C"), kernel::live<edges_begin>},
    {"film 23: shaking edges", Pattern("AD 86 E6 D0 03 4C 0A 76"), kernel::live<edges>},
    {"in turns: first", Pattern("BD .. .. AA 62 20 .. .."), kernel::live<in_turns>},
    {"in turns: second", Pattern("BD .. .. AA 62 20 .. .."), kernel::live<in_turns>},
    {"in turns: coloured", Pattern("20 2A 63 A9 00 85 00 A9 00"), kernel::live<turn_coloured>},
    {"in turns: shown", Pattern("20 .. .. A6 27 BD 36 27"), kernel::live<turn_coloured>},
    {"in turns: where", Pattern("A9 00 85 00 A9 .. 85 01 20"), kernel::live<turn_place>},
    {"in turns: how long", Pattern("A6 27 BD 36 27 9D 56 27"), kernel::live<turn_time>},
    {"in turns: over?", Pattern("AD .. E6 F0 .. DE .. .."), kernel::live<turn_over>},
    {"a rest of some frames", Pattern("A9 .. 20 09 42 .. .. .."), kernel::live<rest_some>},
    {"voice: stop the last", Pattern("20 0F 3B .. .. .. .. .."), kernel::live<voice_begins>},
    {"voice: which", Pattern("A6 27 BD F6 26 0A AA DA"), kernel::live<voice_which>},
    {"voice: load", Pattern("64 FF A9 00 85 FA A9 00"), kernel::live<voice_load>},
    {"voice: say it", Pattern("A9 00 85 FA A9 00 85 FB FA 64 F8 BD .. .. 0A 0A 0A 85 F9 64 FE A9 0E 85 FF 20"), kernel::live<voice_play>},
    {"voice: said", Pattern("2C 3C E0 4C 2B 42 .. .."), kernel::live<voice_said>},
    {"show it", Pattern("20 .. .. 4C .. .. .. .."), kernel::live<show_it>},
    {"disc: ask", Pattern("A9 .. 20 .. .. .. .. .."), kernel::live<disc_ask>},
    {"disc: ask", Pattern("20 .. .. A9 .. .. .. .."), kernel::live<disc_ask_same>},
    {"disc: read", Pattern("A9 04 85 FF A9 .. 18 65"), kernel::live<disc_read>},
    {"mouth: which rectangle", Pattern("0A 0A 85 00 64 11 98 0A 26 11 0A 26 11 0A 26 11 0A 26 11 0A 26 11 0A 26 11 85 10 8A 18 65 10 85 10 62 65 11 85 11 A5 00 A8 B1 1E 8D .. .. C8 B1"), kernel::live<mouth_rectangle>},
    {"effect: still on?", Pattern("AD .. E6 D0 03 4C 2B 42 DE"), kernel::live<still_on>},
    {"film 20: a flag that waves: back", Pattern("AD 86 E6 F0 1C 64 00 AD"), kernel::live<flag_back>},
    {"film 20: a flag that waves", Pattern("64 00 AD .. .. 85 01 A9 00 85 02 A9 00"), kernel::live<flag_waves>},
    {"effect: on?", Pattern("AD .. .. D0 .. .. .. .."), kernel::live<effect_on_still>},
    {"film 41: moves on", Pattern("A9 .. 85 00 A9 .. 85 01 A9 .. 85 02 A9 .. 85 03 A9"), kernel::live<moves_on_41>},
    {"film 41: and rests", Pattern("A6 27 A9 08 9D F6 26 20"), kernel::live<moved_on_41>},
    {"film 41: a larger picture", Pattern("AD CE FA C9 30 D0 0A A9"), kernel::live<picture_size_41>},
    {"film 47: a larger picture", Pattern("AD 38 FA C9 26 F0 08 C9"), kernel::live<picture_size_47>},
    {"film 34: for these palettes", Pattern("8D .. .. 8E .. .. 8C .. .."), kernel::live<these_palettes>},
    {"film 34: which picture", Pattern("AD 7E FA C9 26 D0 0A A5 10"), kernel::live<shorter_picture_34>},
    {"film 34: the next tile", Pattern("A5 10 C9 F0 D0 30 A5 11"), kernel::live<next_tile_34>},
    {"film 34: draw it", Pattern("20 DA 46 .. .. .. .. .."), kernel::live<draw_tile_34>},
    {"film 34: all?", Pattern("A5 10 D0 02 C6 11 C6 10 A5 11 05 10 D0 .. 4C"), kernel::live<tiles_left_34>},
    {"film 23: a line's height", Pattern("03 08 B9 DD 2C C9 00 D0"), kernel::live<line_height>, true},
    {"film 2a: a line", Pattern("B9 .. .. 4C .. .. .. .."), kernel::live<line_2a>, true},
    {"film 2a: a line's place", Pattern("03 08 18 6D 10 22 8D 02 00 62 6D 11 22 8D 03 00 03 07 82"), kernel::live<line_place>, true},
    {"film 2a: line done", Pattern("E6 8F A9 .. F0 01 60 .."), kernel::live<line_done_2a>, true},
    {"film 2a: lines from the top, the first at once", Pattern("64 8E 64 8F 7F 2E 09 73 DD 2E DD 2C 00 02 77 2E EE"), kernel::live<lines_from_top_2a>, true},
    {"film 2a: blinds begin", Pattern("A9 01 85 2E A9 1F 9D 16"), kernel::live<blinds_begin>},
    {"film 27: next byte", Pattern("AD .. .. EE 5F 5A D0 03"), kernel::live<plain_byte>},
    {"film 27: a wide row", Pattern("20 .. .. 18 89 12 89 12 8D 02 00 08 20 .. .. 28 89 13 89 13 18 89 .. 8D 03 00 C6 15 D0"), kernel::live<plain_row>},
    {"film 27: low byte", Pattern("18 89 12 89 12 8D 02 00 08 20 .. .."), kernel::live<plain_low>},
    {"film 27: high byte", Pattern("28 89 13 89 13 18 89 .. 8D 03 00 C6 15 D0"), kernel::live<plain_high>},
    {"list: write it", Pattern("9C 87 E6 AD 87 E6 0A AA"), kernel::live<list_written>},
    {"list: choosing begins", Pattern("9E .. .. 9E .. .. 20 .. .."), kernel::live<list_begins>},
    {"list: what is pressed?", Pattern("20 .. .. 85 00 .. .. .."), kernel::live<list_asks>},
    {"list: moves", Pattern("85 00 A6 27 29 01 F0 0F"), kernel::live<list_moves>},
    {"list: seen", Pattern("20 47 41 A9 5C A0 F8 4C"), kernel::live<list_seen>},
    {"list: until the next frame", Pattern("A9 5C A0 F8 4C 16 42 .."), kernel::live<list_waits>},
    {"a number is asked for", Pattern("AD .. .. 9C .. .. .. .."), kernel::live<number_asked>},
    {"where in the picture memory", Pattern("A6 11 A5 10 20 .. .. 2C"), kernel::live<picture_memory_place>},
    {"film 2a: blinds, ready", Pattern("A9 FF 9D DD 2E F7 2E 20"), kernel::live<blinds_ready>},
    {"film 2a: blinds, one step", Pattern("A6 27 FE 36 27 DE 16 27"), kernel::live<blinds_step>},
    {"film 2a: the next line", Pattern("C9 FF D0 08 AD 95 6D D0 0C 4C A2 45 C9 B5 90 18 AD 95 6D F0 13 20 12 6C A9 23 8D A0"), kernel::live<effects_next_line_2a>, true},
    {"film 2e: a rest that is counted", Pattern("EE .. .. 20 .. .. .. .."), kernel::live<counted_rest>},
    {"film 2e: rested", Pattern("CE .. .. 60 .. .. .. .."), kernel::live<counted_rest_over>},
    {"voice: by number", Pattern("48 DA 5A 20 .. .. .. .."), kernel::live<voice_wanted>},
    {"voice: which one", Pattern("7A FA 68 0A AA DA BD 09"), kernel::live<voice_number>},
    {"voice: this one", Pattern("0A AA DA BD .. .. 85 FE BD .. .. 85 FD 64 FA BD .. .. 85 F8 BD .. .. 85 F9 C9 00 D0 39"), kernel::live<voice_of_number>},
    {"voice: from the disc", Pattern("FA 4C .. .. .. .. .. .."), kernel::live<voice_from_disc>},
    {"voice: say it", Pattern("A9 00 85 FA A9 00 85 FB FA 64 F8 BD .. .. 0A 0A 0A 85 F9 64 FE A9 0E 85 FF 4C"), kernel::live<voice_say>},
    {"sound: by number", Pattern("A9 01 4C .. .. .. .. .."), kernel::live<sound_command>},
    {"film 4a bar: the picture ends here", Pattern("20 00 63 9C 02 04 9C 03"), kernel::live<bar_begins_4a>, true},
    {"a call to the console", Pattern("20 .. .. 2C .. .. .. .."), kernel::live<console_call>},
    {"leads on", Pattern("4C .. .. .. .. .. .. .."), kernel::live<leads_on>},
    {"back to the start", Pattern("80 .. .. .. .. .. .. .."), kernel::live<back_to_start>},
    {"a frame's rest", Pattern("20 0E 42 .. .. .. .. .."), kernel::live<frame_rest>},
    {"back", Pattern("60 .. .. .. .. .. .. .."), kernel::live<back>, true},
    {"the task ends", Pattern("4C 2B 42 .. .. .. .. .."), kernel::live<task_over>},
    {"a picture's start", Pattern("20 20 46 9C 02 04 9C 03"), kernel::live<picture_start>},
};

} // namespace ed::moved::scenes
