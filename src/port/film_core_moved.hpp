// The parts of the film core that connect its routines: start, tasks, interrupt, loading,
// scripts. Every film program has a copy at an address of its own (moved_routine.hpp).
// film_routines.hpp holds the rules of figures, fades and scripts themselves.
//
// A routine that calls another one ends there, and a second piece goes on behind the call,
// since the task switcher and the interrupt may come in between.
#pragma once
#include "moved_routine.hpp"
#include "film_routines.hpp"
#include "minigame_routines.hpp"
#include <cstdio>

namespace ed::moved::core {

using routines::PackedReader;

// --- the code around it: addresses in it are the film's own

inline int here(Core& m) { return m.cpu.pc; }
inline int behind_branch(Core& m, int at) { return at + 2 + std::int8_t(m.get(at + 1)); }              // where the branch at this place leads
inline bool branch(Core& m, int offset, unsigned cycles = 12) { return m.jump(behind_branch(m, here(m) + offset), cycles); }
inline bool on(Core& m, int offset, unsigned cycles = 4) { return m.jump(here(m) + offset, cycles); }
inline bool jump_at(Core& m, int offset, unsigned cycles = 4) { return m.jump(m.word(here(m) + offset + 1), cycles); }
// The call at this distance from here.
inline bool call_at(Core& m, int offset, unsigned cycles = 7) {
    const int at = here(m) + offset, to = m.word(at + 1);
    if (m.get(at) != 0x20) std::fprintf(stderr, "film core: no call at %04x\n", at);                // a pattern is too short
    m.come_back_to(at + 3); return m.jump(to, cycles);
}
inline int called(Core& m, int offset) { return m.word(here(m) + offset + 1); }                        // the address it calls
template <int Offset> bool call_there(Core& m) { return call_at(m, Offset); }

enum : int { screen_state = 0x202E, first_bank = 0x2021, second_bank = 0x2022, task = 0x2027, buttons = 0x2228, pressed = 0x222D, colours_wait = 0x221F, story_state = 0xFFD0,
    colours_changed = 0xE262, fades = 0xE261, loading = 0xE23A, script_state = 0xE66C, script_result = 0xE66D, first_script = 0xE66E, next_film = 0xE671,
    edges = 0x2044, edge_width = 0x2045, edge_height = 0x2046 };
inline int own(int column, int number) { return 0x2716 + column * 0x20 + number; }                     // a task's own bytes

// --- a program starts

// The colours that are sent to the console: where they are and how many.
inline void colours_from(Core& m) { m.word(0x2220, 0x3400); m.word(0x2223, 0x3600); m.put(0x2222, 0x10); m.put(0x2225, 0x10); }

// @20 68:4000+12 start
inline bool start(Core& m) {
    m.put(screen_state, 0); m.cpu.mpr[4] = std::uint8_t(m.get(first_bank) + m.get(here(m) + 3)); return call_at(m, 9, 30);
}
// @24 7e:8000+42 variables, colours only
inline bool colour_variables(Core& m) { m.word(0x2214, 0x7F00); colours_from(m); m.put(0x2227, 1); m.result(1); return m.done(90); }
// @20 7e:8000+24 variables
inline bool clear_variables(Core& m) {                               // the film's variables as they are at its start
    const int copy = m.word(here(m) + 1), from = m.word(copy + 1), to = m.word(copy + 3), size = m.word(copy + 5);
    for (int i = 0; i < size; ++i) m.put(to + i, m.get(from + i));
    m.word(0x2214, 0x7F00); colours_from(m); m.put(0x2227, 1); m.result(1); return m.done(unsigned(17 + size * 6 + 90));
}
// @= a9 .. a2 .. a0 .. 20 1e 3b 2c 5d e0 interrupts are set
inline bool set_interrupt(Core& m) { m.cpu.a = m.get(here(m) + 1); m.cpu.x = m.get(here(m) + 3); m.cpu.y = m.get(here(m) + 5); return call_at(m, 6, 13); }
// @= 20 1e 3b 2c 99 e0 62 a2 20 a0 1e screen off
// @= 20 1e 3b 2c 84 e0 58 20 colours are prepared
// @= 20 .. .. 20 1e 3b 2c 78 e0 43 04 first wait
// @= 20 1e 3b 2c 78 e0 43 04 1a 53 08 start of the voice
// @= 20 .. .. 20 .. .. ad d0 ff 89 80 scrolling is shown
// @= 20 .. .. ad d0 ff 89 80 d0 .. 89 42 wait for a picture
// @= 20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0 colours are shown
// @= 20 1e 3b 2c 99 e0 20 .. .. ad d9 ff the player ends it
// @= 20 .. .. ad d9 ff 44 .. 60 the player ends it, wait
// @= 20 1e 3b 2c 99 e0 20 .. .. 44 .. 60 end without picture
// @= 20 1e 3b 2c 81 e0 64 f5 ad d0 ff disc is stopped
// @= 20 .. .. 4c .. .. .. .. .. call, then elsewhere
// @= ! 20 .. .. 20 63 e0 20 .. .. ee 41 22 interrupt, own part
// @= ! 20 63 e0 20 .. .. ee 41 22 ee 49 22 interrupt, sound
// @= 20 1e 3b 2c 36 e0 aa d0 page from the store
// @= 20 1e 3b 2c .. .. a9 02 60 the card, for the script
// @= 20 .. .. a9 05 60 .. .. command: call with numbers, call
inline bool call_first(Core& m) { return call_at(m, 0); }
// @= 62 a2 20 a0 1e 20 1e 3b 2c 6f e0 size of the background
inline bool background_size(Core& m) { m.cpu.a = 0; m.cpu.x = 32; m.cpu.y = 30; return call_at(m, 5, 13); }
// @= a9 .. 20 1e 3b 2c 69 e0 size of the sprites' memory
// @= a9 .. 20 1e 3b 2c 6c e0 size of the picture
inline bool number_for_card(Core& m) { m.result(m.get(here(m) + 1)); return call_at(m, 2, 9); }
// @= 62 20 1e 3b 2c 6c e0 60 usual size of the picture
inline bool usual_size(Core& m) { m.cpu.a = 0; return call_at(m, 1, 9); }
// @= ! 60 .. .. .. .. .. .. .. nothing left to do
inline bool nothing_left(Core& m) { return m.done(7); }
// @= 4c .. .. .. .. .. .. .. goes on elsewhere
inline bool goes_on_at(Core& m) { return jump_at(m, 0); }
// @= 2c ae e0 4c .. .. .. .. goes on elsewhere, behind the card
inline bool goes_on_behind(Core& m) { return jump_at(m, 3); }
// @= a9 .. 60 .. .. .. .. .. answer
inline bool answer(Core& m) { m.result(m.get(here(m) + 1)); return m.done(9); }

// @20 68:400c+16 start goes on
inline bool first_calls(Core& m) { return call_at(m, 0); }
// @20 68:400f+16 start, screen
inline bool start_screen(Core& m) { return call_at(m, 0); }
// @20 68:4012+18 start, first picture
inline bool start_first_picture(Core& m) {                          // no scrolling, no button pressed yet
    m.word(0x220C, 0); m.put(m.word(called(m, 3) + 1), 0); return call_at(m, 6, 40);
}
// @20 7e:806e+41 picture into the store
inline bool first_store(Core& m) {                                   // the last banks of the program go to the voice chip's memory
    m.put(0x20FA, m.get(first_bank) + m.get(here(m) + 1)); m.word(0x2010, m.get(here(m) + 8) | m.get(here(m) + 12) << 8); m.word(0x20FC, m.word(0x2010));
    m.put(0x20FF, m.get(here(m) + 24)); m.put(0x20F8, m.get(here(m) + 28)); m.put(0x20F9, m.get(here(m) + 32)); m.cpu.a = m.get(0x20F9); return call_at(m, 35, 70);
}
// @20 68:401b+10 start, interrupts
inline bool allow_interrupts(Core& m) { m.put(0x20F5, 0xD2); m.cpu.a = 0xD2; return call_at(m, 4, 13); }
// @20 68:402b+13 start, on
inline bool interrupts_on(Core& m) { m.cpu.p &= std::uint8_t(~pce::I); return call_at(m, 1, 9); }

inline void clear_tasks(Core& m) {
    for (int i = 0; i < 32; ++i) m.put(0x2654 + i, 0);
    m.put(0x2652, 0x21); m.put(0x2653, 0xFF); m.put(0x2675, 0xFF); m.spend(250);
}
inline void picture_memory(Core& m, int lowest) {
    m.ram(memory::in_code(0x68, 0x425D)) = std::uint8_t(lowest); for (int i = 0; i < 0x60; ++i) m.put(0x2A78 + i, 0);
    m.spend(620);
}
inline void whole_screen(Core& m) { m.put(edges, 0); m.put(edge_width, 32); m.put(edge_height, 0xF0); m.spend(26); }
// @20 68:4038+23 start, tasks
inline bool start_tasks(Core& m) {
    m.cpu.mpr[3] = std::uint8_t(m.cpu.mpr[2] + 1); clear_tasks(m); picture_memory(m, m.get(called(m, 8) + 1)); whole_screen(m); m.put(loading, 0); m.word(fades, 0); m.cpu.a = 0xF0;
    return call_at(m, 20, 60);
}
// Puts a task in line; $25 holds where it starts. Its number, or -1.
inline int add_task(Core& m, int priority, int address) {
    const int number = glue::minigame::new_task(m, priority, address); if (number >= 0) { m.word(0x2025, address); m.cpu.x = std::uint8_t(number); m.flag(pce::C, false); m.spend(155); }
    return number;
}
// @20 7e:8098+16 task that scrolls
// @23 7e:8098+16 task that scrolls, shaking
inline bool add_scroller(Core& m) {
    const int number = add_task(m, m.get(here(m) + 9), m.get(here(m) + 1) | m.get(here(m) + 5) << 8); if (number < 0) return false;
    for (int column = 0; column < 11; ++column) m.put(own(column, number), 0);
    int at = here(m) + 18; while (m.get(at) == 0x9E) at += 3;                       // STZ of the task's bytes, then of the rest
    for (; m.get(at) == 0x64; at += 2) m.put(0x2000 | m.get(at + 1), 0);
    m.put(0x204F, number); m.cpu.a = 0; return m.done(110);
}
// @20 68:404f+16 start, figures
inline bool start_figures(Core& m) {                                 // no figure and no animation yet, then the script
    for (int i = 0; i < 16; ++i) { m.put(0x2053 + i, 0); m.put(0x2063 + i, 0); }
    for (int i = 0; i < 3; ++i) m.put(0xE663 + i, 0);
    m.cpu.x = 16; m.word(first_script, m.get(here(m) + 4) | m.get(here(m) + 9) << 8); m.cpu.a = m.get(here(m) + 9); return call_at(m, 13, 306);
}
// The original means it to be of priority 2, but what counts is what was in A last: half the address.
// @20 7e:80f1+16 task of the script
inline bool add_script(Core& m) {
    const int number = add_task(m, m.get(here(m) + 7), m.get(here(m) + 3) | m.get(here(m) + 7) << 8); if (number < 0) return false;
    const int script = m.word(first_script);
    for (const int column : {0, 2}) { m.put(own(column, number), script); m.put(own(column + 1, number), script >> 8); }
    m.put(own(4, number), 0); m.word(script_state, 0); m.cpu.a = 0; return m.done(90);
}

// --- one pass for each picture

// @20 68:43db+16 sprites are sent
inline bool send_sprites(Core& m) { m.word(0x2214, 0x7F00); m.cpu.a = 0x7F; return call_at(m, 10, 21); }
// @= 9c 16 22 60 .. .. .. .. sprites are sent, none left
inline bool no_sprites_left(Core& m) { m.put(0x2216, 0); return m.done(12); }

// @20 68:405f+12 pass begins ~3
inline bool pass_begins(Core& m) { m.put(screen_state, 0); const bool plain = m.get(here(m) + 3); m.result(m.get(here(m) + 3)); return plain ? branch(m, 4, 10) : on(m, 6, 8); }
// @20 68:4061+14 pass begins again ~1
inline bool pass_again(Core& m) { const bool plain = m.get(here(m) + 1); m.result(m.get(here(m) + 1)); return plain ? branch(m, 2, 6) : on(m, 4, 4); }
// @= 20 .. .. 20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0 tasks
inline bool pass_tasks(Core& m) { return call_at(m, 0); }
// The film's part before the tasks, if it has one.
// @= 20 .. .. 20 .. .. 20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0 before the tasks
inline bool before_tasks(Core& m) { return call_at(m, 0); }
// @= a9 .. d0 06 20 1e 3b 2c 9f e0 20 .. .. 20 .. .. ad d0 ff sprites are shown
inline bool show_sprites(Core& m) { const int frozen = m.get(here(m) + 1); m.result(frozen); return frozen ? on(m, 10, 6) : call_at(m, 4, 11); }
// The state says whether the film may be ended (Run) or held (I, for the makers).
// @20 68:407e+34 buttons of a film
inline bool film_buttons(Core& m) {
    const int state = m.get(story_state), base = here(m);
    if (!(state & 0x80)) {
        if ((state & 0x42) && (m.get(buttons) & 8)) return m.jump(behind_branch(m, base + 16), 30);
        if ((state & 4) && (m.get(buttons) & 1)) return m.jump(behind_branch(m, base + 29), 45);
    }
    return call_at(m, 31, 35);
}
// The new edges of the picture: borders above and below, or at the sides.
// @20 68:4f6f+47 picture begins to move
inline bool begin_to_move(Core& m) {                                 // speeds with their signs, and for how many frames
    using namespace scroll_task; const int number = m.get(0x204F); const auto set = [&](int column, int value) { m.put(own(column, number), value); }; const auto given = [&](int i) { return int(m.get(0x2000 + i)); };
    set(speed_x, given(0)); set(speed_x_pixels, given(1)); set(sign_x, given(1) & 0x80 ? 0xFF : 0); set(speed_y, given(2)); set(speed_y_pixels, given(3)); set(sign_y, given(3) & 0x80 ? 0xFF : 0);
    set(frames, given(4)); set(frames_high, given(5)); set(scroll_task::on, 1); m.cpu.x = std::uint8_t(number); m.cpu.a = 1; return m.done(110);
}
// @= a6 4f a5 00 85 47 9d f6 27 a5 01 85 48 9d 16 28 9e 76 28 e6 50 60 place of the picture, sideways
// @= 85 03 86 02 a6 4f a5 02 85 49 9d 36 28 a5 03 85 4a 9d 56 28 9e 96 28 e6 50 60 place of the picture, upwards
inline bool place_one_way(Core& m) {
    const int upwards = m.get(here(m)) == 0x85 ? 2 : 0, number = m.get(0x204F); if (upwards) { m.put(0x2003, m.cpu.a); m.put(0x2002, m.cpu.x); }
    m.cpu.x = std::uint8_t(number); for (int i = upwards; i < upwards + 2; ++i) { const int value = m.get(0x2000 + i); m.put(0x2047 + i, value); m.put(own(scroll_task::x + i, number), value); m.cpu.a = std::uint8_t(value); }
    m.put(own(upwards ? scroll_task::y_part : scroll_task::x_part, number), 0); m.add(0x2050, 1); return m.done(45);
}
// @20 68:4e76+8 edges, width
// @20 68:4e7b+8 edges, height
inline bool new_edge(Core& m) { m.put(0x2000 | m.get(here(m) + 1), m.cpu.a); m.put(edges, m.get(edges) | (m.get(here(m) + 2) == 0x87 ? 1 : 2)); return m.done(18); }
// @20 68:4ee3+9 edges as usual
inline bool usual_edges(Core& m) { return call_at(m, 0); }
// @20 68:4ee6+12 edges as usual, sides
inline bool usual_sides(Core& m) { m.select(10); m.video(1, 2); m.video(2, 2); m.select(11); m.video(1, 0x1F); m.video(2, 4); m.put(edge_width, 32); m.put(edge_height, 0xF0); m.cpu.a = 0xF0; return m.done(60); }
// Where the picture is: whole dots of both ways.
// @20 68:4f1c+34 place of the picture
inline bool place_of_picture(Core& m) {
    const int number = m.get(0x204F); m.cpu.x = std::uint8_t(number); for (int i = 0; i < 4; ++i) { const int value = m.get(0x2000 + i); m.put(0x2047 + i, value); m.put(own(scroll_task::x + i, number), value); }
    m.put(own(scroll_task::x_part, number), 0); m.put(own(scroll_task::y_part, number), 0); m.add(0x2050, 1); m.cpu.a = m.get(0x2003); return m.done(80);
}
// @20 68:4e80+16 edges of the picture
inline bool set_edges(Core& m) {
    const auto set = [&](int reg, int low, int high) { m.select(reg); m.video(1, low); m.video(2, high); };
    const int changed = m.get(edges);
    if (changed & 1) { const int border = ((32 - m.get(edge_width)) >> 1) + 2; set(10, 2, border); set(11, m.get(edge_width) - 1, border + 2); m.spend(60); }
    if (changed & 2) {
        const int half = m.get(edge_height) >> 1, first = (0x89 - half) & 0xFF; m.put(0x2000, half);
        set(12, 2, first); set(13, m.get(edge_height) - 1, 0); set(14, first - 13, 0); m.spend(60);
        // The translation leaves here in film 2e. Its script can ask for a height of its own: room for the bar with the subtitles.
        for (int at = here(m) + 0x30; at < here(m) + 0x68; ++at) if (m.get(at) == 0x03 && m.get(at + 1) == 0x0E && m.get(at + 2) == 0x4C) {
            const int to = m.word(at + 3); if (m.get(to + 5) != 0xA9 || m.get(to + 7) != 0xF0 || m.get(to + 9) != 0x9C || m.word(to + 10) != to + 6 || m.get(to + 18) != 0x13 || m.get(to + 28) != 0x13) break;
            if (m.get(to + 6)) { m.put(to + 6, 0); set(13, m.get(to + 19), m.get(to + 21)); set(14, m.get(to + 29), m.get(to + 31)); m.spend(60); }
            break;
        }
    }
    m.put(edges, 0); return m.done(25);
}
// @20 68:40a0+13 pass is over
inline bool pass_is_over(Core& m) {
    const int base = here(m); if (m.get(script_result) != 4) return m.jump(behind_branch(m, base + 5), 11);
    m.cpu.a = m.get(next_film); m.come_back_to(base + 12); return m.jump(behind_branch(m, base + 10), 20);
}
// @= ad d9 ff 44 .. 60 20 1e 3b goes back early
inline bool ended_early(Core& m) { const int base = here(m); m.cpu.a = m.get(0xFFD9); m.come_back_to(base + 5); return m.jump(behind_branch(m, base + 3), 13); }
// @= 20 .. .. 44 .. 60 48 20 end without picture, wait
inline bool end_wait(Core& m) { return call_at(m, 0); }
// @= 44 .. 60 48 20 .. .. 20 end without picture, over
inline bool end_over(Core& m) { const int base = here(m); m.come_back_to(base + 2); return m.jump(behind_branch(m, base), 8); }
// @20 68:40c8+10 film ends
inline bool film_ends(Core& m) { m.push(m.cpu.a); return call_at(m, 1, 10); }
// What comes next: the film's own choice, or what the state asks for.
// @20 68:40d2+18 what comes next
inline bool what_comes_next(Core& m) {
    m.put(0x20F5, 0); const int state = m.get(story_state) & 0x8F; m.put(story_state, state);
    if (!(state & 1) || state & 0x80) { if (state & 1) m.put(story_state, state & 0x7F); m.result(m.pop()); return m.done(40); }
    m.pop(); m.pop(); m.pop(); m.result(m.get(0xFFDA)); return m.done(50);
}

// --- the interrupt at the end of a picture

// @20 68:40f2+16 !interrupt
inline bool interrupt(Core& m) {
    m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); const int status = m.get(0); m.put(0x20F6, status); m.cpu.a = std::uint8_t(status);
    if (!(status & 0x20)) return jump_at(m, 11, 30);
    m.video(0, 7); m.video(1, m.get(0x220C)); m.video(2, m.get(0x220D)); m.video(0, 8); m.video(1, m.get(0x2210)); m.video(2, m.get(0x2211));
    return call_at(m, 42, 90);
}
// @20 68:4125+14 !interrupt ends
inline bool interrupt_ends(Core& m) {
    const int collected = m.word(called(m, 0) + 4); m.put(collected, m.get(collected) | m.get(pressed)); m.add(0x2241, 1); m.add(0x2249, 1); m.spend(45);
    return kernel::screen_interrupt_ends(m);
}
inline bool back_to_program(Core& m) { m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.a = m.pop(); m.spend(13); return kernel::leave_interrupt(m); }
// @= ! 7a fa 68 40 60 60 87 2e 60 other interrupt
inline bool other_interrupt(Core& m) { return back_to_program(m); }
// @= ! a5 f7 8d 00 00 7a fa 68 40 line interrupt ends
// @= ! e6 8f a5 f7 8d 00 00 7a fa 68 40 line interrupt ends, counted
inline bool line_interrupt_ends(Core& m) { if (m.get(here(m)) == 0xE6) m.add(0x208F, 1); m.video(0, m.get(0x20F7)); return back_to_program(m); }
// @= ! 6f 2e 13 a4 8e c0 ef b0 .. a5 2e 29 07 0a aa 7c line interrupt
inline bool line_interrupt(Core& m) {
    const int base = here(m); if (!(m.get(screen_state) & 0x40)) return m.jump(base + 3 + 0x13, 8);
    m.cpu.y = m.get(0x208E); if (m.cpu.y >= 0xEF) return m.jump(behind_branch(m, base + 7), 16);
    m.cpu.x = std::uint8_t((m.get(screen_state) & 7) * 2); m.cpu.a = m.cpu.x; return m.jump(m.word(m.word(base + 16) + m.cpu.x), 35);
}

// What such an interrupt does is in a list, three bytes for each: here a colour behind everything, and when the next one is due.
// @= ! a9 1a 48 68 3a d0 fb a5 8f 85 90 0a 18 65 90 aa bd .. .. bc .. .. 9c 02 04 9c 03 04 8d 04 04 8c 05 04 bd .. .. 4c line's colour
inline bool colour_of_line(Core& m) {
    const int base = here(m), entry = m.get(0x208F) * 3; m.put(0x2090, m.get(0x208F)); m.cpu.x = std::uint8_t(entry); m.spend(330);          // until the line has ended
    const int low = m.get(m.word(base + 17) + entry); m.cpu.y = m.get(m.word(base + 20) + entry);
    m.put(0x0402, 0); m.put(0x0403, 0); m.put(0x0404, low); m.put(0x0405, m.cpu.y); m.cpu.a = m.get(m.word(base + 35) + entry); return jump_at(m, 37, 70);
}
// The Japanese version looks for the end of the list right there, the translation somewhere else.
// @= ! a9 1a 48 68 3a d0 fb a5 8f 85 90 0a 18 65 90 aa bd .. .. bc .. .. 9c 02 04 9c 03 04 8d 04 04 8c 05 04 bd .. .. c9 ff f0 .. a8 80 line's colour, and the next
inline bool colour_of_line_and_next(Core& m) {
    const int base = here(m); colour_of_line(m); const int next = m.cpu.a; m.cpu.nz(next);
    if (next == 0xFF) return m.jump(behind_branch(m, base + 39), 8);
    m.cpu.y = std::uint8_t(next); return m.jump(behind_branch(m, base + 42), 12);
}
// @= e7 2e 60 67 2e 60 9c .. colours of lines on
inline bool line_colours_on(Core& m) { m.put(screen_state, m.get(screen_state) | 0x40); return m.done(14); }
// @= 67 2e 60 9c .. .. 60 80 colours of lines off
inline bool line_colours_off(Core& m) { m.put(screen_state, m.get(screen_state) & ~0x40); return m.done(14); }
inline void line_wanted(Core& m, int line) { m.put(0x208E, line); m.video(0, 6); m.video_word(line + 0x40); m.spend(36); }
// Every line of the picture moved by itself: up or down from one list, to the side from another.
// This happens in every line, so it has to be over before the next one: `in_time` counts the original's cycles, whatever was written.
inline bool in_time(Core& m, unsigned owed_before, int to, unsigned cycles) { if (m.owed) *m.owed = owed_before; return m.jump(to, cycles); }
// @= ! b9 .. .. c9 ff f0 .. 03 08 18 6d 10 22 8d 02 00 62 6d 11 22 8d 03 00 03 07 82 b9 line is moved, or the end
inline bool line_moves_or_ends(Core& m) {
    const unsigned before = m.owed ? *m.owed : 0; const int base = here(m), y = m.cpu.y, down = m.get(m.word(base + 1) + y); m.cpu.a = std::uint8_t(down); if (down == 0xFF) return m.jump(m.word(base + 0x42), 16);
    m.video(0, 8); m.video_word(down + m.word(0x2210));
    const int aside = std::int8_t(m.get(m.word(base + 0x1B) + y)); m.cpu.x = aside < 0 ? 0xFF : 0; m.video(0, 7); m.video_word(aside + m.word(0x220C));
    m.cpu.y = std::uint8_t(y + 1); line_wanted(m, m.cpu.y); return in_time(m, before, m.word(base + 0x42), 115);
}
// @= ! 9c .. .. 60 e7 2e 60 67 its interrupt may come again
inline bool interrupt_may_come(Core& m) { m.put(m.word(here(m) + 1), 0); return m.done(12); }
// @= ! a8 80 .. 03 08 b9 .. .. next line is known
inline bool next_line_known(Core& m) { m.cpu.y = m.cpu.a; return branch(m, 1, 6); }
// @= ! 84 8e 03 06 98 18 69 40 8d 02 00 62 69 00 8d 03 00 80 next line
inline bool next_line(Core& m) { line_wanted(m, m.cpu.y); return branch(m, 17, 4); }
// A new list is taken over between two pictures.
// @= ! 64 8e 64 8f 7f 2e .. 73 .. .. .. .. .. .. 77 2e 03 06 13 40 23 00 60 lines from the top
inline bool lines_from_top(Core& m) {
    const int base = here(m);
    if (m.get(screen_state) & 0x80) {
        const int from = m.word(base + 8), to = m.word(base + 10), size = m.word(base + 12); for (int i = 0; i < size; ++i) m.put(to + i, m.get(from + i));
        m.put(screen_state, m.get(screen_state) & 0x7F); m.spend(unsigned(17 + 6 * size));
    }
    m.put(0x208F, 0); line_wanted(m, 0); return m.done(20);
}

// --- memory

// @20 68:42ef+9 packed picture begins here
inline bool packed_from(Core& m) { m.put(0x202A, m.cpu.a); m.put(0x2029, m.cpu.x); m.put(0x202D, 1); m.cpu.a = 1; return m.done(24); }
// @20 68:432b+24 unpacker is prepared
inline bool prepare_unpacker(Core& m) { PackedReader::begin(m, false, m.cpu.x | m.cpu.a << 8); m.cpu.a = 0xEF; m.cpu.x = 0; return m.done(2860); }
// @20 68:4341+16 picture byte ~1
inline bool picture_byte(Core& m) { return routines::film_picture_byte<false>(m); }
// @20 68:450f+16 stored picture byte ~2
inline bool stored_picture_byte(Core& m) { return routines::film_picture_byte<true>(m); }
// @20 68:44df+16 byte from the store
inline bool stored_byte(Core& m) {
    if (m.get(0x180B) & 3) { m.spend(60); return true; }
    const int at = m.get(0x2035); if (!at) PackedReader::next_page(m);
    m.put(0x2035, at + 1); m.result(m.get(0x2ADD + at)); return m.done(35);
}
// @20 68:43ef+21 all colours black
inline bool all_black(Core& m) { for (int i = 0; i < 0x400; ++i) m.put(0x3400 + i, 0); colours_from(m); m.put(colours_wait, 2); m.cpu.a = 2; return m.done(6300); }

// A place 24 KB from here on: shows the three banks from `bank` on that hold it.
inline int show_place(Core& m, int bank, int high) {
    bank += high >> 5; for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i);
    return (high & 0x1F) | 0x80;
}
// @20 68:415e+27 place in the banks ~12
inline bool place_in_banks(Core& m) { m.result(show_place(m, m.cpu.x, m.cpu.a)); return m.done(75); }
// A file is a chain: each entry starts with its length. $33 gets the place behind it.
inline void find_in_file(Core& m, int bank, int number) {
    bank += m.get(first_bank); for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i);
    int at = 0x8000;
    for (; number; --number) { const int next = (at - 0x8000 + m.word(at)) & 0xFFFF; at = show_place(m, m.cpu.mpr[4], next >> 8) << 8 | (next & 0xFF); m.spend(160); }
    at = (at + 2) & 0xFFFF; m.word(0x2033, at); m.cpu.x = std::uint8_t(at); m.result(at >> 8); m.spend(70);
}
// @20 68:445a+16 picture in a file
inline bool picture_in_file(Core& m) { find_in_file(m, m.cpu.a, m.cpu.x); return m.done(10); }
// The table at the bank's start tells where the entry is.
inline int table_entry(Core& m) {
    const int bank = m.cpu.a + m.get(first_bank); m.cpu.mpr[4] = std::uint8_t(bank); const int at = 0x8000 + (m.cpu.x * 2 & 0xFF), low = m.get(at), high = m.get(at + 1);
    m.result(show_place(m, bank, high)); m.cpu.x = std::uint8_t(low); m.spend(130); return m.cpu.a << 8 | low;
}
// @37 68:442a+12 entry of a table
inline bool entry_of_table(Core& m) { table_entry(m); return m.done(0); }

// @20 68:41c6+20 task is added
inline bool task_is_added(Core& m) {
    if (m.cpu.a == 0 || m.cpu.a == 0xFF) return false;
    const int address = m.word(0x2025); return add_task(m, m.cpu.a, address) >= 0 && m.done(10, address & 0xFF);
}
// @20 68:422b+19 task ends
inline bool this_task_ends(Core& m) {
    const int number = m.get(task); int before = 0x20; m.put(0x2028, number);
    while (m.get(0x2632 + before) != number) { before = m.get(0x2632 + before); if (before >= 0x20) return false; }
    m.cpu.x = std::uint8_t(number); m.cpu.y = std::uint8_t(before); m.result(m.get(0x2632 + number)); m.put(0x2632 + before, m.cpu.a); m.put(0x2654 + number, 0); m.flag(pce::C, false); return m.done(80);
}

// --- pictures are loaded, some pieces in each frame

// Goes on with it: banks as they were. $10 pieces left, $12 as many in this frame (0: all), $1f how many colours.
inline bool load_some(Core& m, int offset) {
    namespace its_ = loading_task; const int number = m.get(task), base = here(m) + offset; const auto its = [&](int column) { return m.get(own(column, number)); };
    m.word(0x2010, its(its_::pieces) | its(its_::pieces_high) << 8); m.put(0x2012, its(its_::at_once)); m.put(0x201F, its(its_::depth)); m.cpu.x = std::uint8_t(its(its_::place_high)); m.cpu.a = std::uint8_t(its(its_::place)); m.cpu.y = std::uint8_t(number);
    if (m.get(base + 0x1C) == 0x20) m.come_back_to(base + 0x1C + 3);                // some programs jump to a part of their own instead
    return m.jump(m.word(base + 0x1C + 1), 60);
}
// @20 68:459e+16 loading is ordered
inline bool order_loading(Core& m) { return call_at(m, 0); }                      // a place in the picture memory
// @20 68:459c+8 loading is ordered, place known
inline bool order_loading_there(Core& m) { return branch(m, 0, 4); }
// @20 68:45a1+24 loading is ordered, task
inline bool order_task(Core& m) {
    namespace its = loading_task; const int base = here(m), block = m.cpu.a, which = m.get(0x2001); m.put(0xE23B, block);
    const int number = add_task(m, m.get(base + 12), m.get(base + 4) | m.get(base + 8) << 8); if (number < 0) return false;
    const auto set = [&](int column, int value) { m.put(own(column, number), value); };
    set(its::place, 0); set(its::place_high, block); set(its::at_once, m.get(0x2000)); set(its::number, which); find_in_file(m, m.get(0x202F), which);
    const int at = m.word(0x2033), kind = m.get(at); set(its::figure, kind & 0x40 ? 1 : 0); set(its::depth, kind & 3); set(its::pieces, m.get(at + 1)); set(its::pieces_high, m.get(at + 2));
    m.word(0x2010, at + 3); PackedReader::begin(m, false, at + 3); m.add(loading, 1); m.cpu.x = 0; m.cpu.y = 2; m.result(block); return m.done(3000);
}
// @20 68:4609+13 loading begins
inline bool loading_begins(Core& m) {
    const int number = m.get(task), base = here(m); find_in_file(m, m.get(0x202F), m.get(own(loading_task::number, number)));
    m.spend(30); return load_some(m, behind_branch(m, base + 11) - base);
}
// @20 68:4616+25 loading goes on
inline bool loading_goes_on(Core& m) {
    const int number = m.get(task); for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(m.get(own(loading_task::bank + i, number)));
    m.spend(27); return load_some(m, 15);
}
// @= a5 12 d0 .. 4c .. .. a6 27 bd 16 28 d0 loading, how many
// @= 2c ae e0 a5 12 d0 .. 4c .. .. a6 27 bd 16 28 d0 loading, how many at once
inline bool how_many(Core& m) { const int at = m.get(here(m)) == 0x2C ? 3 : 0; return m.get(0x2012) ? branch(m, at + 2, 8) : jump_at(m, at + 4, 10); }
// @= a6 27 bd 16 28 d0 .. 20 .. .. 20 .. .. a5 10 d0 02 c6 11 loading, which kind
inline bool which_kind(Core& m) { m.cpu.x = m.get(task); return m.get(own(loading_task::figure, m.cpu.x)) ? branch(m, 5, 13) : on(m, 7, 11); }
// @= a6 27 4c .. .. d0 .. 20 loading, own part
inline bool loading_own_part(Core& m) { m.cpu.x = m.get(task); m.cpu.nz(m.cpu.x); return jump_at(m, 2, 8); }
// @= d0 .. 20 .. .. 20 .. .. a5 10 d0 02 c6 11 loading, which kind of it
inline bool which_kind_known(Core& m) { return m.cpu.p & pce::Z ? on(m, 2, 2) : branch(m, 0, 4); }
// The unpacker reads through a window of three banks.
inline void next_bank(Core& m) {
    const int high = m.get(0x202A); if (!((high - 0xDC) & 0x80)) { const int bank = m.cpu.mpr[6]; for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i); m.put(0x202A, high - 0x40); m.spend(35); }
    m.spend(12);
}
// @20 68:47a6+16 next bank
inline bool bank_moves_on(Core& m) { next_bank(m); m.cpu.a = m.get(0x202A); return m.done(5); }
inline void send_piece(Core& m, bool figure) {
    m.spaced = true;
    PackedReader reader(m, false); const int depth = m.get(0x201F); const auto word = [&] { const int low = reader.next(); m.video(1, low); m.video(2, reader.next()); };
    const auto half = [&] { const int low = reader.next(); m.video(1, low); m.video(2, 0); }; const auto none = [&] { m.video(1, 0); m.video(2, 0); };
    if (figure) {                                                                   // four planes of sixteen lines
        for (int i = 0; i < 32; ++i) word();
        for (int i = 0; i < 32; ++i) { if (!depth || (depth == 1 ? false : i < 16)) word(); else none(); }
    } else for (int i = 0; i < 16; ++i) { if (i < 8 || !depth) word(); else if (depth == 1) none(); else half(); }
    reader.keep(); m.cpu.y = 0; m.spend((figure ? 6500u : 1500u) + 24 * reader.read);
}
// One piece, and round again until this frame's share is done or everything is there.
// @20 68:4655+24 pieces of the background
// @20 68:466f+24 pieces of a figure
// @20 68:4778+22 whole background
// @20 68:478f+22 whole figure
inline bool send_pieces(Core& m) {
    const int base = here(m); const bool figure = m.get(called(m, 3)) == 0x20; const int left = (m.word(0x2010) - 1) & 0xFFFF;
    next_bank(m); send_piece(m, figure); m.word(0x2010, left); m.spend(45);
    if (m.get(base + 18) == 0xD0) return left ? m.jump(behind_branch(m, base + 18), 0) : m.jump(m.word(base + 21), 4);
    if (!left) return m.jump(behind_branch(m, base + 18), 4);
    m.add(0x2012, -1); return m.get(0x2012) ? m.jump(behind_branch(m, base + 22), 8) : m.jump(base + 24, 8);
}
// @= 80 .. 20 .. .. 20 .. .. a5 10 d0 02 loading, background is done
inline bool this_frame_done(Core& m) { return branch(m, 0, 4); }
// @20 68:4687+15 share is loaded
inline bool share_is_loaded(Core& m) {
    namespace its = loading_task; const int number = m.get(task), base = here(m), size = m.get(own(its::figure, number)) ? 64 : 16;
    const int place_now = m.get(own(its::place, number)) + (m.get(own(its::place_high, number)) << 8) + m.get(own(its::at_once, number)) * size;
    m.put(own(its::place, number), place_now); m.put(own(its::place_high, number), place_now >> 8); m.put(own(its::pieces, number), m.get(0x2010)); m.put(own(its::pieces_high, number), m.get(0x2011));
    for (int i = 0; i < 3; ++i) m.put(own(its::bank + i, number), m.cpu.mpr[std::size_t(4 + i)]);
    const int end = base + 0x46; m.cpu.x = std::uint8_t(number); m.cpu.a = m.get(end + 1); m.cpu.y = m.get(end + 3); return m.jump(m.word(end + 5), 170);
}
// @= ce 3a e2 4c .. .. a0 04 20 .. picture is loaded, then
inline bool picture_is_loaded(Core& m) { m.add(loading, -1); return jump_at(m, 3, 9); }

// --- the picture memory is cleared

// @= a9 .. 85 10 a9 .. 85 11 62 82 20 .. .. everything is cleared
inline bool clear_everything(Core& m) { m.word(0x2010, m.get(here(m) + 1) | m.get(here(m) + 5) << 8); m.cpu.a = 0; m.cpu.x = 0; return call_at(m, 10, 27); }
// @= a9 .. 85 10 4c .. .. .. everything is cleared, own part
inline bool clear_own_part(Core& m) { m.put(0x2010, m.get(here(m) + 1)); m.cpu.a = m.get(0x2010); return jump_at(m, 4, 9); }
// @= 62 82 20 .. .. 2c ae e0 13 .. 23 .. clearing, from the start
inline bool from_the_start(Core& m) { m.cpu.a = 0; m.cpu.x = 0; return call_at(m, 2, 11); }
// @= 82 62 20 1e 3b 2c ae e0 a9 00 85 00 a9 .. 85 01 background is cleared
inline bool clear_background(Core& m) { m.cpu.a = 0; m.cpu.x = 0; return call_at(m, 2, 11); }
// @= 2c ae e0 13 .. 23 .. a5 10 clearing begins
// @= 13 .. 23 .. a5 10 d0 02 clearing begins at once
// @= 2c ae e0 a9 00 85 00 a9 .. 85 01 13 .. 23 .. clearing of the background begins
// @= a9 00 85 00 a9 .. 85 01 13 .. 23 .. a5 00 clearing of the background goes on
inline bool clearing_begins(Core& m) {
    int at = here(m) + (m.get(here(m)) == 0x2C ? 3 : 0);
    if (m.get(at) == 0xA9) { m.word(0x2000, m.get(at + 1) | m.get(at + 5) << 8); at += 8; }
    m.video(1, m.get(at + 1)); return m.jump(at + 2, 20);
}
// The last word; film_routines.hpp sends the ones before.
// @= 23 .. a5 10 d0 02 c6 11 c6 10 a5 11 cleared
// @= 23 .. a5 00 d0 02 c6 01 c6 00 a5 01 background is cleared, end
inline bool cleared(Core& m) {
    const int base = here(m), count = 0x2000 | m.get(base + 3), left = (m.word(count) - 1) & 0xFFFF; m.video(2, m.get(base + 1)); m.word(count, left); m.cpu.a = std::uint8_t(left >> 8);
    if (m.get(base + 12) == 0x4C) return m.jump(m.word(base + 13), 33);
    m.result((left >> 8) | (left & 0xFF)); return left ? m.jump(behind_branch(m, base + 14), 33) : m.jump(base + 16, 31);
}

// --- the background is drawn: rows of tile numbers, packed as differences

// @20 68:4915+34 place on the background
inline bool place_on_background(Core& m) { m.word(0x2010, (m.get(0x2010) << 6) + m.get(0x2011)); m.cpu.x = std::uint8_t(m.get(0x2011)); m.cpu.a = m.get(0x2011); return m.done(85); }
// @20 68:488b+9 stored background without palette
inline bool no_palette(Core& m) { m.put(m.word(here(m) + 1), 0); m.put(m.word(here(m) + 4), 0); return m.done(17); }
// The first tile's number, then how many rows and columns.
// @20 68:48a1+31 first row
inline bool first_row(Core& m) {
    PackedReader reader(m, called(m, 0) == 0x450F); if (reader.busy()) { m.spend(60); return true; } if (!reader.fine) return false;
    int value = reader.next(); value |= reader.next() << 8; reader.keep(); m.word(0x2012, m.word(0x2012) + value);
    const int place = ((m.get(0x2010) << 6) + m.get(0x2011)) & 0xFFFF; m.word(0x2010, place); m.put(0x2014, m.get(0x2000)); m.put(0x2015, m.get(0x2001));
    m.cpu.x = std::uint8_t(place >> 8); m.cpu.a = std::uint8_t(place); return call_at(m, 0x20, 330);
}
// @= a5 12 8d 02 00 a5 13 18 69 .. 8d 03 00 c6 15 80 first tile
// @= 2c ae e0 a5 12 8d 02 00 a5 13 18 69 .. 8d 03 00 c6 15 80 first tile of the background
inline bool first_tile(Core& m) {
    const int at = m.get(here(m)) == 0x2C ? 3 : 0; m.video(1, m.get(0x2012)); m.video(2, m.get(0x2013) + m.get(here(m) + at + 9)); m.add(0x2015, -1); return branch(m, at + 15, 40);
}
// @= a6 11 a5 10 20 1e 3b 2c ae e0 20 .. .. 18 65 12 next row
inline bool next_row(Core& m) { m.cpu.x = m.get(0x2011); m.cpu.a = m.get(0x2010); return call_at(m, 4, 15); }
// @= a9 40 18 65 10 85 10 62 65 11 85 11 a5 01 85 15 row is drawn
inline bool row_is_drawn(Core& m) {
    const int base = here(m); m.word(0x2010, m.word(0x2010) + 0x40); m.put(0x2015, m.get(0x2001)); m.cpu.a = m.get(0x2001);
    if (m.get(base + 16) == 0x4C) return m.jump(m.word(base + 17), 34);
    m.add(0x2014, -1); return m.get(0x2014) ? m.jump(behind_branch(m, base + 18), 40) : m.jump(base + 20, 38);
}

// --- colours

// @= ad 62 e2 f0 08 a9 02 8d 1f 22 9c 62 e2 60 changed colours are sent
inline bool send_colours(Core& m) { if (m.get(colours_changed)) { m.put(colours_wait, 2); m.put(colours_changed, 0); } m.cpu.a = m.get(colours_wait); return m.done(20); }
// @= a9 01 8d d9 ff a9 40 8d d0 ff 60 film may be ended, nothing else
inline bool may_only_be_ended(Core& m) { m.put(0xFFD9, 1); m.put(story_state, 0x40); m.cpu.a = 0x40; return m.done(20); }
// @= a9 01 8d d9 ff ad d0 ff 09 40 8d d0 ff 60 film may be ended
inline bool may_be_ended(Core& m) { m.put(0xFFD9, 1); m.put(story_state, m.get(story_state) | 0x40); m.cpu.a = std::uint8_t(m.get(story_state)); return m.done(25); }
// @= a9 01 8d 62 e2 60 .. .. colours have changed
inline bool colours_have_changed(Core& m) { m.put(colours_changed, 1); m.cpu.a = 1; return m.done(14); }
// @= f0 08 a9 02 8d 1f 22 9c 62 e2 60 changed colours are sent, end
inline bool send_colours_if(Core& m) { if (!(m.cpu.p & pce::Z)) { m.put(colours_wait, 2); m.put(colours_changed, 0); } return m.done(18); }
// The next step of a fade: 0 to 7, up or down.
// @20 68:4b87+18 fade goes up
// @20 68:4b7e+16 fade goes down
// @20 68:4b6a+16 fade goes up, white
// @20 68:4b75+16 fade goes down, white
inline bool next_step(Core& m) {
    const int base = here(m); const bool up = m.get(base + 4) == 0x1A; const int step = m.get(0x2000 | m.get(base + 3)) + (up ? 1 : -1); m.cpu.x = m.get(task);
    if (up ? step == 8 : step < 0) return m.jump(behind_branch(m, base + (up ? 7 : 5)), 16);
    const int number = m.cpu.x; m.put(own(fade_task::step, number), step); m.cpu.a = m.get(own(fade_task::frames_per_step, number)); m.put(0x26D6 + number, m.cpu.a); m.add(colours_changed, 1); return m.done(45);
}
// @= ee 62 e2 20 .. .. ce 61 e2 4c fade is over
inline bool fade_is_over(Core& m) { m.add(colours_changed, 1); return call_at(m, 3, 13); }
// @= ce 61 e2 4c .. .. bd 56 fade signs off
inline bool fade_signs_off(Core& m) { m.add(fades, -1); return jump_at(m, 3, 9); }
inline void palette_place(Core& m) { m.word(0x2012, 0xE263 + m.cpu.a * 32); m.cpu.a = m.get(0x2013); m.spend(75); }
// @20 68:44ab+9 place in the store
inline bool place_in_store(Core& m) { m.word(0x2ADB, m.cpu.x | m.cpu.a << 8); m.put(0x2035, 0); return m.done(21); }
inline void from_list(Core& m, int list) { const int at = m.word(list + (m.cpu.x * 2 & 0xFF)); m.cpu.x = std::uint8_t(at); m.result(at >> 8); m.spend(28); }
// @20 68:4442+13 list of colours
// @20 68:444e+13 list of backgrounds
inline bool from_store_list(Core& m) { from_list(m, m.word(here(m) + 4)); return m.done(3); }
// @20 68:4ddd+14 colours from the store
inline bool colours_from_store(Core& m) {
    palette_place(m); from_list(m, m.word(called(m, 3) + 4)); m.word(0x2ADB, m.cpu.x | m.cpu.a << 8); m.put(0x2035, 0); return on(m, 9, 40);
}
// Which of the 32 palettes are meant: a bit for each in $e23c, a byte for each in $e241.
inline void palettes_meant(Core& m) { for (int i = 0; i < 4; ++i) { const int bits = m.get(0xE23C + i); for (int b = 0; b < 8; ++b) m.put(0xE241 + i * 8 + b, bits >> b & 1); m.put(0xE23C + i, 0); } m.spend(1300); }
// @34 68:4bc1+16 palettes that are meant
inline bool palettes_that_are_meant(Core& m) { palettes_meant(m); m.cpu.y = 32; m.flag(pce::C, true); return m.done(0); }
// @34 68:4d60+18 chosen colours are shown
inline bool show_chosen(Core& m) {
    const int base = here(m); m.word(0x2010, m.get(base + 1) | m.get(base + 5) << 8); m.word(0x2012, m.get(base + 9) | m.get(base + 13) << 8); return m.jump(behind_branch(m, base + 16), 28);
}
// @34 68:4d90+12 chosen colours, copy
inline bool copy_chosen(Core& m) { palettes_meant(m); m.cpu.x = 0; return on(m, 4, 2); }
// @20 68:4dc1+28 place of a palette
inline bool place_of_palette(Core& m) { palette_place(m); return m.done(0); }
// @20 68:4e16+16 colours from a table
inline bool colours_from_table(Core& m) {
    palette_place(m); m.cpu.a = m.get(0x2030); const int at = table_entry(m); m.word(0x2010, at + 2); m.cpu.x = m.get(at + 1); m.cpu.a = m.cpu.x; return on(m, 0x1B, 60);
}
// Colours from the store: a byte nobody needs, how many palettes, then the palettes.
// @20 68:4de6+10 stored colours begin
inline bool stored_colours_begin(Core& m) { return call_at(m, 0); }
// @20 68:4de9+8 stored colours go on
inline bool to_the_palettes(Core& m) { return branch(m, 0, 4); }
// @20 68:4df7+11 number of stored palettes
inline bool stored_palettes(Core& m) {
    if (m.get(0x180B) & 3) { m.spend(60); return true; }
    const int at = m.get(0x2035); if (!at) PackedReader::next_page(m);
    m.put(0x2035, at + 1); m.cpu.x = m.get(0x2ADD + at); m.cpu.a = m.cpu.x; m.cpu.y = 0; return on(m, 4, 48);
}

// --- figures

// @20 68:514e+26 animation begins
inline bool animation_begins(Core& m) {
    using namespace animation_task; const int number = m.cpu.x; const auto its = [&](int column) { return m.get(own(column, number)); };
    if (!its(animation_task::on)) return m.done(9);
    m.put(0x2073, its(slot)); m.put(0xE666, its(pictures)); m.word(0x2051, its(place) | its(place_high) << 8); m.cpu.a = std::uint8_t(its(place_high)); return core::on(m, 26, 42);
}
inline void place_of_figure(Core& m) { for (int i = 0; i < 6; ++i) m.put(0x2080 + i, m.get(own(figure_task::x + i, m.cpu.x))); m.cpu.a = m.get(0x2085); m.spend(54); }
// @20 68:5401+11 figure is shown
inline bool show_figure(Core& m) { place_of_figure(m); return core::on(m, 3, 14); }
// @20 68:5451+31 place of a figure
inline bool figure_place(Core& m) { place_of_figure(m); return m.done(7); }

// --- the script

// @20 68:560a+10 script, what to do
inline bool script_job(Core& m) { const int job = m.get(script_state); m.cpu.x = std::uint8_t(job); return job >= 0x20 ? branch(m, 5, 11) : m.jump(m.word(m.word(here(m) + 8) + job), 16); }
// @20 68:5614+8 script goes on
inline bool script_goes_on(Core& m) { m.put(script_result, 0); return jump_at(m, 5, 11); }
// @20 68:5678+16 place in the script
inline bool script_place(Core& m) { const int number = m.get(task); m.cpu.x = std::uint8_t(number); m.word(0x208A, m.get(own(0, number)) | m.get(own(1, number)) << 8); return on(m, 12, 22); }
// Commands that film_routines.hpp leaves to the film. Their table is behind the loop.
// @20 68:5684+20 next command
inline bool next_command(Core& m) {
    if (routines::film_command_at({m.bus.bytes->data(), m.bus.bytes->size()}, false)) return false;       // that one is C++ as a whole
    const int base = here(m), place = m.word(0x208A), command = m.get(place);
    if (command == 0xFF) { m.put(script_state, 0); m.put(script_result, 4); m.put(next_film, m.get(place + 1)); return m.jump(m.word(base + 0x3F), 40); }
    m.word(0x208A, place + 1); const int choose = m.word(base + 14); m.cpu.x = std::uint8_t(command); m.cpu.y = 1; m.cpu.a = m.get(place + 1); m.come_back_to(base + 16);
    return m.jump(m.word(m.word(choose + 5) + command), 55);
}
// @= aa e6 8a d0 02 e6 8b 20 .. .. a6 27 18 command is known
inline bool command_known(Core& m) {
    const int base = here(m), command = m.cpu.a, place = m.word(0x208A) + 1, choose = m.word(base + 8);
    m.word(0x208A, place); m.cpu.x = std::uint8_t(command); m.cpu.y = 1; m.cpu.a = m.get(place); m.come_back_to(base + 10); return m.jump(m.word(m.word(choose + 5) + command), 45);
}
// @20 68:5694+14 behind the command
inline bool behind_command(Core& m) { m.cpu.x = m.get(task); m.word(0x208A, m.word(0x208A) + m.cpu.a); return branch(m, 12, 30); }
// Calls a routine of the film. Its address goes into the call, as in the original.
// @20 68:584f+13 command: call
inline bool command_call(Core& m) {
    const int base = here(m), to = m.cpu.a | m.get(m.word(0x208A) + 1) << 8; m.word(m.word(base + 1), to); m.come_back_to(base + 11); return m.jump(to, 28);
}
// @= 8d .. .. b1 8a c8 8d .. .. b1 8a c8 aa b1 8a c8 48 b1 8a 7a 20 command: call with numbers
// @20 68:585d+24 command: call with numbers
inline bool command_call_with(Core& m) {
    const int base = here(m), place = m.word(0x208A); m.word(m.word(base + 1), m.cpu.a | m.get(place + 1) << 8); m.cpu.x = m.get(place + 2); m.push(m.get(place + 3)); m.cpu.y = 4; m.cpu.a = m.get(place + 3);
    if (m.get(base + 17) == 0x4C) return jump_at(m, 17, 60);                       // the English version's own part
    m.cpu.y = m.pop(); m.cpu.a = m.get(place + 4); return call_at(m, 20, 75);
}
// Two commands load a picture: the place is found for it, or is known. Where it is kept, how much at once, which one, how large or where.
inline int numbers_of_loading(Core& m) {
    const int place = m.word(0x208A); m.word(0x208C, m.cpu.a | m.get(place + 1) << 8); m.put(0x2000, m.get(place + 2)); m.put(0x2001, m.get(place + 3)); m.cpu.y = 4; m.spend(60); return m.get(place + 4);
}
// @20 68:5909+12 command: load
inline bool command_load(Core& m) { m.cpu.a = std::uint8_t(numbers_of_loading(m)); return call_at(m, 3); }
// @20 68:58fe+13 command: load there
inline bool command_load_there(Core& m) { numbers_of_loading(m); m.cpu.a = m.get(m.word(0x208C)); return call_at(m, 5, 14); }
// @= 92 8c a9 05 60 .. .. .. command: load, place is kept
inline bool place_is_kept(Core& m) { m.put(m.word(0x208C), m.cpu.a); m.cpu.a = 5; return m.done(18); }
// @20 68:5877+8 command: the card
// @24 68:5877+14 command: the card, called
inline bool command_card(Core& m) {
    const int base = here(m); m.put(m.word(base + 1), m.cpu.a); m.cpu.a = m.get(m.word(0x208A) + 1);
    if (m.get(base + 5) == 0x4C) return jump_at(m, 5, 16);
    m.put(m.word(base + 6), m.cpu.a); return call_at(m, 8, 26);
}

// table made by tools/make_patterns.py
inline const std::vector<Routine> table{
    {"film: start", {"64 2e a9 16 18 65 21 53 10 20 .. .."}, kernel::live<start>},
    {"film: variables, colours only", {"a9 00 8d 14 22 a9 7f 8d 15 22 a9 00 8d 20 22 a9 34 8d 21 22 a9 00 8d 23 22 a9 36 8d 24 22 a9 10 8d 22 22 8d 25 22 a9 01 8d .."}, kernel::live<colour_variables>},
    {"film: variables", {"20 .. .. ea ea a9 7f 8d 15 22 a9 00 8d 20 22 a9 34 8d 21 22 a9 00 8d .."}, kernel::live<clear_variables>},
    {"film: interrupts are set", {"a9 .. a2 .. a0 .. 20 1e 3b 2c 5d e0"}, kernel::live<set_interrupt>},
    {"film: screen off", {"20 1e 3b 2c 99 e0 62 a2 20 a0 1e"}, kernel::live<call_first>},
    {"film: colours are prepared", {"20 1e 3b 2c 84 e0 58 20"}, kernel::live<call_first>},
    {"film: first wait", {"20 .. .. 20 1e 3b 2c 78 e0 43 04"}, kernel::live<call_first>},
    {"film: start of the voice", {"20 1e 3b 2c 78 e0 43 04 1a 53 08"}, kernel::live<call_first>},
    {"film: scrolling is shown", {"20 .. .. 20 .. .. ad d0 ff 89 80"}, kernel::live<call_first>},
    {"film: wait for a picture", {"20 .. .. ad d0 ff 89 80 d0 .. 89 42"}, kernel::live<call_first>},
    {"film: colours are shown", {"20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0"}, kernel::live<call_first>},
    {"film: the player ends it", {"20 1e 3b 2c 99 e0 20 .. .. ad d9 ff"}, kernel::live<call_first>},
    {"film: the player ends it, wait", {"20 .. .. ad d9 ff 44 .. 60"}, kernel::live<call_first>},
    {"film: end without picture", {"20 1e 3b 2c 99 e0 20 .. .. 44 .. 60"}, kernel::live<call_first>},
    {"film: disc is stopped", {"20 1e 3b 2c 81 e0 64 f5 ad d0 ff"}, kernel::live<call_first>},
    {"film: call, then elsewhere", {"20 .. .. 4c .. .. .. .. .."}, kernel::live<call_first>},
    {"film: interrupt, own part", {"20 .. .. 20 63 e0 20 .. .. ee 41 22"}, kernel::live<call_first>, true},
    {"film: interrupt, sound", {"20 63 e0 20 .. .. ee 41 22 ee 49 22"}, kernel::live<call_first>, true},
    {"film: page from the store", {"20 1e 3b 2c 36 e0 aa d0"}, kernel::live<call_first>},
    {"film: the card, for the script", {"20 1e 3b 2c .. .. a9 02 60"}, kernel::live<call_first>},
    {"film: command: call with numbers, call", {"20 .. .. a9 05 60 .. .."}, kernel::live<call_first>},
    {"film: size of the background", {"62 a2 20 a0 1e 20 1e 3b 2c 6f e0"}, kernel::live<background_size>},
    {"film: size of the sprites' memory", {"a9 .. 20 1e 3b 2c 69 e0"}, kernel::live<number_for_card>},
    {"film: size of the picture", {"a9 .. 20 1e 3b 2c 6c e0"}, kernel::live<number_for_card>},
    {"film: usual size of the picture", {"62 20 1e 3b 2c 6c e0 60"}, kernel::live<usual_size>},
    {"film: nothing left to do", {"60 .. .. .. .. .. .. .."}, kernel::live<nothing_left>, true},
    {"film: goes on elsewhere", {"4c .. .. .. .. .. .. .."}, kernel::live<goes_on_at>},
    {"film: goes on elsewhere, behind the card", {"2c ae e0 4c .. .. .. .."}, kernel::live<goes_on_behind>},
    {"film: answer", {"a9 .. 60 .. .. .. .. .."}, kernel::live<answer>},
    {"film: start goes on", {"20 .. .. 20 .. .. 20 .. .. 20 .. .. 20 .. .. a9"}, kernel::live<first_calls>},
    {"film: start, screen", {"20 .. .. 20 .. .. 20 .. .. 20 .. .. a9 d2 85 f5"}, kernel::live<start_screen>},
    {"film: start, first picture", {"20 .. .. 20 .. .. 20 .. .. a9 d2 85 f5 20 1e 3b 2c .."}, kernel::live<start_first_picture>},
    {"film: picture into the store", {"a9 17 18 65 21 85 fa a9 00 85 10 a9 00 85 11 a5 10 85 fc a5 11 85 fd a9 04 85 ff a9 ff 85 f8 a9 ff 85 f9 20 1e 3b 2c 39 e0"}, kernel::live<first_store>},
    {"film: start, interrupts", {"a9 d2 85 f5 20 1e 3b 2c 81 e0"}, kernel::live<allow_interrupts>},
    {"film: start, on", {"58 20 .. .. 20 .. .. 20 1e 3b 2c 78 e0"}, kernel::live<interrupts_on>},
    {"film: start, tasks", {"43 04 1a 53 08 20 .. .. 20 .. .. 20 .. .. 20 .. .. 20 .. .. 20 .. .."}, kernel::live<start_tasks>},
    {"film: task that scrolls", {"a9 .. 85 25 a9 .. 85 26 a9 01 20 .. .. a9 00 9d"}, kernel::live<add_scroller>},
    {"film: task that scrolls, shaking", {"a9 .. 85 25 a9 .. 85 26 a9 01 20 .. .. a9 00 9d"}, kernel::live<add_scroller>},
    {"film: start, figures", {"20 .. .. a9 .. 8d 6e e6 a9 .. 8d 6f e6 20 .. .."}, kernel::live<start_figures>},
    {"film: task of the script", {"a9 02 a9 .. 85 25 a9 .. 85 26 20 .. .. ad 6e e6"}, kernel::live<add_script>},
    {"film: sprites are sent", {"a9 00 8d 14 22 a9 7f 8d 15 22 20 1e 3b 2c a2 e0"}, kernel::live<send_sprites>},
    {"film: sprites are sent, none left", {"9c 16 22 60 .. .. .. .."}, kernel::live<no_sprites_left>},
    {"film: pass begins", {"64 2e a9 .. d0 03 20 .. .. 20 .. .."}, kernel::live<pass_begins>},
    {"film: pass begins again", {"a9 .. d0 03 20 .. .. 20 .. .. 20 .. .. a9"}, kernel::live<pass_again>},
    {"film: tasks", {"20 .. .. 20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0"}, kernel::live<pass_tasks>},
    {"film: before the tasks", {"20 .. .. 20 .. .. 20 .. .. a9 .. d0 06 20 1e 3b 2c 9f e0"}, kernel::live<before_tasks>},
    {"film: sprites are shown", {"a9 .. d0 06 20 1e 3b 2c 9f e0 20 .. .. 20 .. .. ad d0 ff"}, kernel::live<show_sprites>},
    {"film: buttons of a film", {"ad d0 ff 89 80 d0 18 89 42 f0 07 ad 28 22 89 08 d0 1d 93 04 d0 ff f0 07 ad 28 22 29 01 d0 de 20 .. .."}, kernel::live<film_buttons>},
    {"film: picture begins to move", {"5a c2 a6 4f a5 00 9d b6 28 a5 01 9d 76 27 c9 80 90 01 88 98 9d 96 27 c2 a5 02 9d d6 28 a5 03 9d b6 27 c9 80 90 01 88 98 9d d6 27 a5 04 9d .."}, kernel::live<begin_to_move>},
    {"film: place of the picture, sideways", {"a6 4f a5 00 85 47 9d f6 27 a5 01 85 48 9d 16 28 9e 76 28 e6 50 60"}, kernel::live<place_one_way>},
    {"film: place of the picture, upwards", {"85 03 86 02 a6 4f a5 02 85 49 9d 36 28 a5 03 85 4a 9d 56 28 9e 96 28 e6 50 60"}, kernel::live<place_one_way>},
    {"film: edges, width", {"85 45 87 44 60 85 46 97"}, kernel::live<new_edge>},
    {"film: edges, height", {"85 46 97 44 60 0f 44 27"}, kernel::live<new_edge>},
    {"film: edges as usual", {"20 .. .. a9 0a 85 f7 03 0a"}, kernel::live<usual_edges>},
    {"film: edges as usual, sides", {"a9 0a 85 f7 03 0a 13 02 23 02 a9 0b"}, kernel::live<usual_sides>},
    {"film: place of the picture", {"a6 4f a5 00 85 47 9d f6 27 a5 01 85 48 9d 16 28 a5 02 85 49 9d 36 28 a5 03 85 4a 9d 56 28 9e 76 28 9e"}, kernel::live<place_of_picture>},
    {"film: edges of the picture", {"0f 44 27 a9 20 38 e5 45 4a 18 69 02 a8 69 02 aa"}, kernel::live<set_edges>},
    {"film: pass is over", {"ad 6d e6 c9 04 d0 ba ad 71 e6 44 1c 60"}, kernel::live<pass_is_over>},
    {"film: goes back early", {"ad d9 ff 44 .. 60 20 1e 3b"}, kernel::live<ended_early>},
    {"film: end without picture, wait", {"20 .. .. 44 .. 60 48 20"}, kernel::live<end_wait>},
    {"film: end without picture, over", {"44 .. 60 48 20 .. .. 20"}, kernel::live<end_over>},
    {"film: film ends", {"48 20 0f 3b 20 1e 3b 2c 81 e0"}, kernel::live<film_ends>},
    {"film: what comes next", {"64 f5 ad d0 ff 29 8f 8d d0 ff 89 01 f0 10 89 80 d0 07"}, kernel::live<what_comes_next>},
    {"film: interrupt", {"48 da 5a ad 00 00 85 f6 df f6 03 4c .. .. 03 07"}, kernel::live<interrupt>, true},
    {"film: interrupt ends", {"20 .. .. ee 41 22 ee 49 22 03 05 a5 f3 8d"}, kernel::live<interrupt_ends>, true},
    {"film: other interrupt", {"7a fa 68 40 60 60 87 2e 60"}, kernel::live<other_interrupt>, true},
    {"film: line's colour, and the next", {"a9 1a 48 68 3a d0 fb a5 8f 85 90 0a 18 65 90 aa bd .. .. bc .. .. 9c 02 04 9c 03 04 8d 04 04 8c 05 04 bd .. .. c9 ff f0 .. a8 80"}, kernel::live<colour_of_line_and_next>, true},
    {"film: line is moved, or the end", {"b9 .. .. c9 ff f0 .. 03 08 18 6d 10 22 8d 02 00 62 6d 11 22 8d 03 00 03 07 82 b9"}, kernel::live<line_moves_or_ends>, true},
    {"film: its interrupt may come again", {"9c .. .. 60 e7 2e 60 67"}, kernel::live<interrupt_may_come>, true},
    {"film: colours of lines on", {"e7 2e 60 67 2e 60 9c .."}, kernel::live<line_colours_on>},
    {"film: colours of lines off", {"67 2e 60 9c .. .. 60 80"}, kernel::live<line_colours_off>},
    {"film: line interrupt ends", {"a5 f7 8d 00 00 7a fa 68 40"}, kernel::live<line_interrupt_ends>, true},
    {"film: line interrupt ends, counted", {"e6 8f a5 f7 8d 00 00 7a fa 68 40"}, kernel::live<line_interrupt_ends>, true},
    {"film: line interrupt", {"6f 2e 13 a4 8e c0 ef b0 .. a5 2e 29 07 0a aa 7c"}, kernel::live<line_interrupt>, true},
    {"film: line's colour", {"a9 1a 48 68 3a d0 fb a5 8f 85 90 0a 18 65 90 aa bd .. .. bc .. .. 9c 02 04 9c 03 04 8d 04 04 8c 05 04 bd .. .. 4c"}, kernel::live<colour_of_line>, true},
    {"film: next line is known", {"a8 80 .. 03 08 b9 .. .."}, kernel::live<next_line_known>, true},
    {"film: next line", {"84 8e 03 06 98 18 69 40 8d 02 00 62 69 00 8d 03 00 80"}, kernel::live<next_line>, true},
    {"film: lines from the top", {"64 8e 64 8f 7f 2e .. 73 .. .. .. .. .. .. 77 2e 03 06 13 40 23 00 60"}, kernel::live<lines_from_top>, true},
    {"film: packed picture begins here", {"85 2a 86 29 a9 01 85 2d 60"}, kernel::live<packed_from>},
    {"film: unpacker is prepared", {"20 .. .. 9c .. .. 82 9e 00 e0 e8 d0 fa a9 ef 8d .. .. 9c .. .. 60 a9 00"}, kernel::live<prepare_unpacker>},
    {"film: picture byte", {"a9 .. d0 31 46 2d 90 0c 66 2d b2 29 e6 29 d0 02"}, kernel::live<picture_byte>},
    {"film: stored picture byte", {"5a a9 .. d0 63 46 37 90 13 66 37 a8 a6 35 d0 04"}, kernel::live<stored_picture_byte>},
    {"film: byte from the store", {"5a a4 35 d0 06 da 20 .. .. fa c2 b9 dd 2a e6 35"}, kernel::live<stored_byte>},
    {"film: all colours black", {"9c 00 34 73 00 34 01 34 ff 03 a9 00 8d 20 22 a9 34 8d 21 22 a9"}, kernel::live<all_black>},
    {"film: place in the banks", {"8e .. .. 48 2a 2a 2a 2a 29 07 18 69 .. 53 10 1a 53 20 1a 53 40 68 29 1f 09 80 60"}, kernel::live<place_in_banks>},
    {"film: picture in a file", {"18 65 21 53 10 1a 53 20 1a 53 40 8e .. .. a9 00"}, kernel::live<picture_in_file>},
    {"film: entry of a table", {"18 65 21 53 10 8a 0a aa bd .. .. 48"}, kernel::live<entry_of_table>},
    {"film: task is added", {"1a f0 fc 3a f0 f9 85 28 82 bd 54 26 f0 06 e8 e0 20 90 f6 00"}, kernel::live<task_is_added>},
    {"film: task ends", {"a6 27 86 28 a0 20 b9 32 26 c5 28 f0 06 a8 c0 20 90 f4 00"}, kernel::live<this_task_ends>},
    {"film: loading is ordered", {"20 .. .. 8d 3b e2 a9 .. 85 25 a9 .. 85 26 a9 0a"}, kernel::live<order_loading>},
    {"film: loading is ordered, place known", {"80 03 20 .. .. 8d 3b e2"}, kernel::live<order_loading_there>},
    {"film: loading is ordered, task", {"8d 3b e2 a9 .. 85 25 a9 .. 85 26 a9 0a 20 .. .. ad 3b e2 9e 76 27 9d .."}, kernel::live<order_task>},
    {"film: loading begins", {"bc 76 28 a5 2f 02 20 .. .. a6 27 80 0f"}, kernel::live<loading_begins>},
    {"film: loading goes on", {"bd 96 28 53 10 bd b6 28 53 20 bd d6 28 53 40 bd 36 27 85 10 bd 56 27 85 11"}, kernel::live<loading_goes_on>},
    {"film: loading, how many", {"a5 12 d0 .. 4c .. .. a6 27 bd 16 28 d0"}, kernel::live<how_many>},
    {"film: loading, how many at once", {"2c ae e0 a5 12 d0 .. 4c .. .. a6 27 bd 16 28 d0"}, kernel::live<how_many>},
    {"film: loading, which kind", {"a6 27 bd 16 28 d0 .. 20 .. .. 20 .. .. a5 10 d0 02 c6 11"}, kernel::live<which_kind>},
    {"film: loading, own part", {"a6 27 4c .. .. d0 .. 20"}, kernel::live<loading_own_part>},
    {"film: loading, which kind of it", {"d0 .. 20 .. .. 20 .. .. a5 10 d0 02 c6 11"}, kernel::live<which_kind_known>},
    {"film: next bank", {"a5 2a c9 dc 30 11 43 40 53 10 1a 53 20 1a 53 40"}, kernel::live<bank_moves_on>},
    {"film: pieces of the background", {"20 .. .. 20 .. .. a5 10 d0 02 c6 11 c6 10 a5 11 05 10 f0 6b c6 12 d0 e8"}, kernel::live<send_pieces>},
    {"film: pieces of a figure", {"20 .. .. 20 .. .. a5 10 d0 02 c6 11 c6 10 a5 11 05 10 f0 51 c6 12 d0 e8"}, kernel::live<send_pieces>},
    {"film: whole background", {"20 .. .. 20 .. .. a5 10 d0 02 c6 11 c6 10 a5 11 05 10 d0 ec 4c .."}, kernel::live<send_pieces>},
    {"film: whole figure", {"20 .. .. 20 .. .. a5 10 d0 02 c6 11 c6 10 a5 11 05 10 d0 ec 4c .."}, kernel::live<send_pieces>},
    {"film: loading, background is done", {"80 .. 20 .. .. 20 .. .. a5 10 d0 02"}, kernel::live<this_frame_done>},
    {"film: share is loaded", {"a6 27 bd 16 27 64 13 b3 ff 16 28 f0 06 0a 26"}, kernel::live<share_is_loaded>},
    {"film: picture is loaded, then", {"ce 3a e2 4c .. .. a0 04 20 .."}, kernel::live<picture_is_loaded>},
    {"film: everything is cleared", {"a9 .. 85 10 a9 .. 85 11 62 82 20 .. .."}, kernel::live<clear_everything>},
    {"film: everything is cleared, own part", {"a9 .. 85 10 4c .. .. .."}, kernel::live<clear_own_part>},
    {"film: clearing, from the start", {"62 82 20 .. .. 2c ae e0 13 .. 23 .."}, kernel::live<from_the_start>},
    {"film: background is cleared", {"82 62 20 1e 3b 2c ae e0 a9 00 85 00 a9 .. 85 01"}, kernel::live<clear_background>},
    {"film: clearing begins", {"2c ae e0 13 .. 23 .. a5 10"}, kernel::live<clearing_begins>},
    {"film: clearing begins at once", {"13 .. 23 .. a5 10 d0 02"}, kernel::live<clearing_begins>},
    {"film: clearing of the background begins", {"2c ae e0 a9 00 85 00 a9 .. 85 01 13 .. 23 .."}, kernel::live<clearing_begins>},
    {"film: clearing of the background goes on", {"a9 00 85 00 a9 .. 85 01 13 .. 23 .. a5 00"}, kernel::live<clearing_begins>},
    {"film: cleared", {"23 .. a5 10 d0 02 c6 11 c6 10 a5 11"}, kernel::live<cleared>},
    {"film: background is cleared, end", {"23 .. a5 00 d0 02 c6 01 c6 00 a5 01"}, kernel::live<cleared>},
    {"film: place on the background", {"62 06 10 2a 06 10 2a 06 10 2a 06 10 2a 06 10 2a 06 10 2a a6 11 85 11 8a 65 10 85 10 62 65 11 85 11 60"}, kernel::live<place_on_background>},
    {"film: stored background without palette", {"9c .. .. 9c .. .. 60 da 20"}, kernel::live<no_palette>},
    {"film: first row", {"20 .. .. 18 65 12 85 12 08 20 .. .. 28 65 13 85 13 20 .. .. a5 00 85 14 a5 01 85 15 a6 11 a5"}, kernel::live<first_row>},
    {"film: first tile", {"a5 12 8d 02 00 a5 13 18 69 .. 8d 03 00 c6 15 80"}, kernel::live<first_tile>},
    {"film: first tile of the background", {"2c ae e0 a5 12 8d 02 00 a5 13 18 69 .. 8d 03 00 c6 15 80"}, kernel::live<first_tile>},
    {"film: next row", {"a6 11 a5 10 20 1e 3b 2c ae e0 20 .. .. 18 65 12"}, kernel::live<next_row>},
    {"film: row is drawn", {"a9 40 18 65 10 85 10 62 65 11 85 11 a5 01 85 15"}, kernel::live<row_is_drawn>},
    {"film: changed colours are sent", {"ad 62 e2 f0 08 a9 02 8d 1f 22 9c 62 e2 60"}, kernel::live<send_colours>},
    {"film: film may be ended, nothing else", {"a9 01 8d d9 ff a9 40 8d d0 ff 60"}, kernel::live<may_only_be_ended>},
    {"film: film may be ended", {"a9 01 8d d9 ff ad d0 ff 09 40 8d d0 ff 60"}, kernel::live<may_be_ended>},
    {"film: colours have changed", {"a9 01 8d 62 e2 60 .. .."}, kernel::live<colours_have_changed>},
    {"film: changed colours are sent, end", {"f0 08 a9 02 8d 1f 22 9c 62 e2 60"}, kernel::live<send_colours_if>},
    {"film: fade goes up", {"a6 27 a5 3b 1a c9 08 f0 0d 9d 16 28 bd d6 28 9d d6 26"}, kernel::live<next_step>},
    {"film: fade goes down", {"a6 27 a5 3b 3a 30 18 80 09 a6 27 a5 3b 1a c9 08"}, kernel::live<next_step>},
    {"film: fade goes up, white", {"a6 27 a5 3c 1a c9 08 f0 2a 80 1b a6 27 a5 3c 3a"}, kernel::live<next_step>},
    {"film: fade goes down, white", {"a6 27 a5 3c 3a 30 21 80 12 a6 27 a5 3b 3a 30 18"}, kernel::live<next_step>},
    {"film: fade is over", {"ee 62 e2 20 .. .. ce 61 e2 4c"}, kernel::live<fade_is_over>},
    {"film: fade signs off", {"ce 61 e2 4c .. .. bd 56"}, kernel::live<fade_signs_off>},
    {"film: place in the store", {"8e db 2a 8d dc 2a 64 35 60"}, kernel::live<place_in_store>},
    {"film: list of colours", {"8a 0a aa bd .. .. 48 bd .. .. fa 60 8a"}, kernel::live<from_store_list>},
    {"film: list of backgrounds", {"8a 0a aa bd .. .. 48 bd .. .. fa 60 18"}, kernel::live<from_store_list>},
    {"film: colours from the store", {"20 .. .. 20 .. .. 20 .. .. 20 .. .. 80 0c"}, kernel::live<colours_from_store>},
    {"film: palettes that are meant", {"02 82 9e 41 e2 4e 3f e2 6e 3e e2 6e 3d e2 6e .."}, kernel::live<palettes_that_are_meant>},
    {"film: chosen colours are shown", {"a9 63 85 10 a9 e2 85 11 a9 00 85 12 a9 34 85 13 80 1e"}, kernel::live<show_chosen>},
    {"film: chosen colours, copy", {"20 .. .. 82 bd 41 e2 f0 0a c2 b1 10"}, kernel::live<copy_chosen>},
    {"film: place of a palette", {"64 13 0a 26 13 0a 26 13 0a 26 13 0a 26 13 0a 26 13 69 63 85 12 a5 13 69 e2 85 13 60"}, kernel::live<place_of_palette>},
    {"film: colours from a table", {"20 .. .. a5 30 20 .. .. 85 11 86 10 e6 10 d0 02"}, kernel::live<colours_from_table>},
    {"film: stored colours begin", {"20 .. .. 80 0c 20 .. .. 20 .."}, kernel::live<stored_colours_begin>},
    {"film: stored colours go on", {"80 0c 20 .. .. 20 .. .."}, kernel::live<to_the_palettes>},
    {"film: number of stored palettes", {"20 .. .. aa c2 20 .. .. 91 12 c8"}, kernel::live<stored_palettes>},
    {"film: animation begins", {"bd 16 27 f0 3e bd 76 27 85 73 bd 56 27 8d 66 e6 bd d6 27 85 51 bd f6 27 85 52"}, kernel::live<animation_begins>},
    {"film: figure is shown", {"20 .. .. bd 16 2a f0 05 20 .. .."}, kernel::live<show_figure>},
    {"film: place of a figure", {"bd d6 27 85 80 bd f6 27 85 81 bd 16 28 85 82 bd 36 28 85 83 bd 56 28 85 84 bd 76 28 85 85 60"}, kernel::live<figure_place>},
    {"film: script, what to do", {"ae 6c e6 e0 20 b0 08 7c .. .."}, kernel::live<script_job>},
    {"film: script goes on", {"a9 00 8d 6d e6 4c .. .."}, kernel::live<script_goes_on>},
    {"film: place in the script", {"a6 27 bd 16 27 85 8a bd 36 27 85 8b b2 8a c9 ff"}, kernel::live<script_place>},
    {"film: next command", {"b2 8a c9 ff f0 29 aa e6 8a d0 02 e6 8b 20 .. .. a6 27 18 65"}, kernel::live<next_command>},
    {"film: command is known", {"aa e6 8a d0 02 e6 8b 20 .. .. a6 27 18"}, kernel::live<command_known>},
    {"film: behind the command", {"a6 27 18 65 8a 85 8a 62 65 8b 85 8b 80 e2"}, kernel::live<behind_command>},
    {"film: command: call", {"8d .. .. b1 8a 8d .. .. 20 .. .. a9 02"}, kernel::live<command_call>},
    {"film: command: call with numbers", {"8d .. .. b1 8a c8 8d .. .. b1 8a c8 aa b1 8a c8 48 b1 8a 7a 20"}, kernel::live<command_call_with>},
    {"film: command: call with numbers", {"8d .. .. b1 8a c8 8d .. .. b1 8a c8 aa b1 8a c8 48 4c .. .. 20 .. .. a9"}, kernel::live<command_call_with>},
    {"film: command: load", {"20 .. .. 20 .. .. 92 8c a9 05 60 85"}, kernel::live<command_load>},
    {"film: command: load there", {"20 .. .. b2 8c 20 .. .. a9 05 60 20 .."}, kernel::live<command_load_there>},
    {"film: command: load, place is kept", {"92 8c a9 05 60 .. .. .."}, kernel::live<place_is_kept>},
    {"film: command: the card", {"8d .. .. b1 8a 4c .. .."}, kernel::live<command_card>},
    {"film: command: the card, called", {"8d .. .. b1 8a 8d .. .. 20 1e 3b 2c .. .."}, kernel::live<command_card>},
};

} // namespace ed::moved::core
