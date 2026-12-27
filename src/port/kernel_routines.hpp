// The core loop: one pass per frame through the tasks and the sprites, the
// interrupt at the end of each picture, the pads, and the ways to call code in
// other banks. State stays where the original keeps it, so that a game saved in
// the original's code goes on here and the other way round.
#pragma once
#include "story_memory.hpp"
#include "direction_routines.hpp"
#include "live_routine.hpp"
#include "rewritten_routines.hpp"
#include <array>
#include <optional>

namespace ed::kernel {

namespace at {                                                       // the original's memory, by its own addresses
enum : int {
    // zero page
    result_high = 0x2000, factor = 0x2001, interrupt_flags = 0x20F5, video_status = 0x20F6, video_register = 0x20F7, video_control = 0x20F3,
    card_flags = 0x2020, card_bank = 0x2022, card_call = 0x2023, screen_part = 0x2028, task_start = 0x202A, this_task = 0x202C, new_task = 0x202D,
    call_depth = 0x203C, call_place = 0x203D, disc_request = 0x20F8, sound_request = 0x20FF,
    options = 0x2080, extra_buttons = 0x20B0, extra_before = 0x20B5, extra_pressed = 0x20BA,
    // pads: the five slots' buttons now, those just pressed, and as they were a frame ago
    pad_count = 0x2227, buttons = 0x2228, pressed = 0x222D, buttons_before = 0x2232, collected = 0x2633, pressed_this_pass = 0x2634,
    seconds = 0x2635, passes = 0x2639, frames = 0x2241, song_clock = 0x2249, colours_waiting = 0x221F,
    scroll_x = 0x220C, scroll_y = 0x2210, sprite_table = 0x2214, sprite_count = 0x2216,
    // tasks, in order of priority: a chain that starts and ends at `no_task`
    no_task = 0x26, next_task = 0x2644, task_priority = 0x266C, task_even = 0x2694, task_odd = 0x26B9, task_bank = 0x26E0, task_pause = 0x2706, task_stack = 0x2B55,
    task_figure = 0x298C, task_partner = 0x29FE, task_answer = 0x2A24,
    bank_stack = 0x2F29, pile_height = 0x208C, pile = 0xEB94, disc_request_copy = 0x2617,
    // variables inside the code of bank 68
    seen_frame = 0x419A, reset_hold = 0x41A8, screen_parts = 0x4154, scroll_latched = 0x4157, latched_x = 0x415E, latched_x_high = 0x4163, latched_y = 0x4168,
    shown_x = 0x416F, shown_x_high = 0x4171, shown_y = 0x4175, shown_y_high = 0x4177, ticks_left = 0x52BE, seconds_part = 0x52BF,
    call_target = 0x48B7, song_playing = 0x5EBC, card_target = 0x3D26,
};
}
namespace button { enum : int { one = 1, two = 2, select = 4, run = 8 }; }
inline constexpr std::uint32_t repeat_wait = memory::in_code(0x69, 0x6E5E), repeat_buttons = memory::in_code(0x69, 0x6E5F);

struct Core : Machine {
    explicit Core(Machine m) : Machine(m) {}
    std::uint8_t& ram(std::uint32_t physical) { return (*bus.bytes)[physical]; }
    void push(int value) { pce::push(bus, cpu, std::uint8_t(value)); }
    std::uint8_t pop() { return pce::pop(bus, cpu); }
    void come_back_to(int address) { push((address - 1) >> 8); push(address - 1); }
    void add(int at, int value) { put(at, get(at) + value); }
    void select(int reg) { put(at::video_register, reg); video(0, reg); }
    void bits(int at, int mask, bool on) { put(at, on ? get(at) | mask : get(at) & ~mask); }
    bool jump(int address, unsigned cycles) { cpu.pc = std::uint16_t(address); spend(cycles); return true; }
    bool done(unsigned cycles) { go_back(); spend(cycles); return true; }
    bool done(unsigned cycles, int result_in_a) { result(result_in_a); return done(cycles); }
    // Calls to other banks and to the System Card are followed by an instruction
    // that only holds the address: it tests a byte there and changes nothing else.
    void step_over_address() {
        const int code = get(cpu.pc); const bool with_mask = code == 0x93; if (code != 0x2C && !with_mask) return;
        const int value = get(word(cpu.pc + (with_mask ? 2 : 1)));
        flag(pce::Z, !(value & (with_mask ? get(cpu.pc + 1) : cpu.a))); flag(pce::N, value & 0x80); flag(pce::V, value & 0x40); cpu.pc = std::uint16_t(cpu.pc + (with_mask ? 4 : 3));
    }
};
inline int word_on_stack(Core& m) { return m.get(0x2100 | std::uint8_t(m.cpu.sp + 1)) | m.get(0x2100 | std::uint8_t(m.cpu.sp + 2)) << 8; }
template <bool (*Run)(Core&)> bool live(Machine m) { Core core(m); return Run(core); }

// --- calls

// The caller's address is on the stack; the wanted one is in the caller's code.
inline bool call_bank(Core& m, int bank) {
    const int from = word_on_stack(m), target = m.word(from + 2), depth = m.get(at::call_depth);
    m.word(at::call_place, from); m.word(at::call_target, target);
    m.put(at::call_depth, depth + 1); m.put(at::bank_stack + depth, m.cpu.mpr[3]);
    m.cpu.mpr[3] = std::uint8_t(bank); m.come_back_to(0x48B9);
    return m.jump(target, 90);
}
template <int Bank> bool call_bank(Core& m) { return call_bank(m, Bank ? Bank : m.get(0x203F)); }
// @68:488b dynamic bank call: the bank is in A and the target follows the JSR.
inline bool call_bank_from_a(Core& m) {
    const int bank = m.cpu.a, stack_index = std::uint8_t(m.cpu.sp - 3); // TSX after PHX, PHY, PHA
    const int from = m.get(0x2106 + stack_index) | m.get(0x2107 + stack_index) << 8;
    const int target = m.word(from + 2), depth = m.get(at::call_depth);
    m.word(at::call_place, from); m.word(at::call_target, target);
    m.put(at::call_depth, depth + 1); m.put(at::bank_stack + depth, m.cpu.mpr[3]);
    m.cpu.mpr[3] = std::uint8_t(bank); m.cpu.a = m.pop(); m.cpu.p = m.pop(); // caller's saved A and P
    m.come_back_to(0x48B9); return m.jump(target, 90);
}
inline bool back_from_bank(Core& m) {
    const int depth = m.get(at::call_depth) - 1;
    m.cpu.mpr[3] = m.get(at::bank_stack + depth); m.put(at::call_depth, depth); m.cpu.nz(m.cpu.a);
    m.go_back(); m.step_over_address(); m.spend(40);
    return true;
}
// The System Card, again and again until it works if `Insist`.
template <bool Insist> bool call_card(Core& m) {
    m.bits(at::card_flags, 4, Insist);
    const int from = word_on_stack(m), target = m.word(from + 2);
    m.word(at::card_call, from); m.word(at::card_target, target); m.cpu.mpr[7] = 0;
    if (Insist) for (int i = 0; i < 8; ++i) m.put(at::disc_request_copy + i, m.get(at::disc_request + i));
    m.cpu.nz(m.cpu.a); m.come_back_to(0x3D28);
    return m.jump(target, 80);
}
inline bool back_from_card(Core& m) {
    if (m.get(at::card_flags) & 4) {
        if (m.cpu.a) {
            for (int i = 0; i < 8; ++i) m.put(at::disc_request + i, m.get(at::disc_request_copy + i));
            m.result(m.get(at::disc_request)); m.cpu.x = 0xFF; m.flag(pce::C, true); m.come_back_to(0x3D28);
            return m.jump(m.word(at::card_target), 60);
        }
        m.flag(pce::C, true);
    }
    m.cpu.mpr[7] = m.get(at::card_bank); m.cpu.nz(m.cpu.a); m.go_back(); m.step_over_address(); m.spend(40);
    return true;
}
inline bool call_sound(Core& m) {
    m.put(at::sound_request, m.cpu.a); m.cpu.a = 0; m.cpu.mpr[7] = 0; m.come_back_to(0x3D5C);
    return m.jump(0xE0D8, 20);
}
inline bool back_from_sound(Core& m) { m.cpu.mpr[7] = m.get(at::card_bank); m.cpu.nz(m.cpu.a); return m.done(30); }

// --- the pads

// Two rounds of five slots each: the usual buttons, and what a pad with six
// buttons tells the second time.
inline void read_pads(Core& m, int extra_now = at::extra_buttons, int extra_before = at::extra_before, int extra_hit = at::extra_pressed) {
    m.put(at::pad_count, 0x1F);
    const auto round = [&](int now, int before) {
        m.put(0x1000, 1); m.put(0x1000, 3);
        for (int i = 0; i < 5; ++i) {
            m.put(before + i, m.get(now + i)); m.put(0x1000, 1); const int directions = m.get(0x1000) & 15; m.put(0x1000, 0);
            m.put(now + i, ~(directions << 4 | (m.get(0x1000) & 15)));
        }
    };
    round(at::buttons, at::buttons_before); round(extra_now, extra_before);
    const auto extra = [](int value) { return (value & 0x50) == 0x50; };              // up and down at once: these are the extra buttons
    for (int i = 0; i < 5; ++i) {
        const int first = m.get(at::buttons + i), second = m.get(extra_now + i);
        if (!extra(second)) { if (extra(first)) { m.put(at::buttons + i, second); m.put(extra_now + i, first); } else m.put(extra_now + i, 0); }
        for (const auto& [now, before, hit] : {std::array{int(at::buttons), int(at::buttons_before), int(at::pressed)}, std::array{extra_now, extra_before, extra_hit}})
            m.put(hit + i, (m.get(now + i) ^ m.get(before + i)) & m.get(now + i));
    }
}
// Buttons V and VI do the same as I and II.
inline void join_buttons(Core& m) {
    for (const auto& [main, more] : {std::array{int(at::buttons), int(at::extra_buttons)}, std::array{int(at::pressed), int(at::extra_pressed)}})
        m.put(main, m.get(main) | (m.get(more) & 8 ? button::one : 0) | (m.get(more) & 4 ? button::two : 0));
}
// Run and Select together, held for half a second, start the console again.
inline bool wants_reset(Core& m) {
    int held = m.get(at::reset_hold);
    const bool starts = m.get(at::pressed) & button::select;
    held = (held || starts) && m.get(at::buttons) == (button::run | button::select) ? held + 1 : 0;
    m.put(at::reset_hold, held);
    return held >= 30;
}
inline void count_time(Core& m) {
    m.add(at::ticks_left, -1); if (m.get(at::ticks_left)) return;
    m.put(at::ticks_left, 60); m.add(at::seconds_part, -1); if (m.get(at::seconds_part)) return;
    m.put(at::seconds_part, 60); m.word(at::seconds, std::min(m.word(at::seconds) + 1, 0xFFFF));
}

// --- the interrupt at the end of each picture

// The scroll position prepared by the main loop is used from the next picture on.
inline void show_scroll(Core& m) {
    m.put(at::screen_part, 0);
    if (m.get(at::scroll_latched)) {
        m.put(at::scroll_latched, 0); m.put(at::shown_x, m.get(at::latched_x)); m.put(at::shown_x_high, m.get(at::latched_x_high)); m.put(at::shown_y, m.get(at::latched_y));
    }
    m.video(0, 7); m.video(1, m.get(at::shown_x)); m.video(2, m.get(at::shown_x_high));
    m.video(0, 8); m.video(1, m.get(at::shown_y)); m.video(2, m.get(at::shown_y_high));
    m.add(at::screen_part, 1);
}
inline bool leave_interrupt(Core& m) {
    m.cpu.p = std::uint8_t(m.pop() & ~pce::B); const int low = m.pop(), high = m.pop();
    return m.jump(low | high << 8, 7);
}
inline bool screen_interrupt_ends(Core& m) {
    m.video(0, 5); m.video(1, m.get(at::video_control)); m.video(2, m.get(at::video_control + 1)); m.video(0, m.get(at::video_register));
    m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.a = m.pop(); m.spend(50);
    return leave_interrupt(m);
}
inline bool after_colours(Core& m) {
    read_pads(m); join_buttons(m); const bool reset = wants_reset(m); m.spend(1390);
    if (reset) { m.come_back_to(0x40F0); return m.jump(0xE000, 0); }
    m.put(at::collected, m.get(at::pressed) | m.get(at::collected)); count_time(m); show_scroll(m); m.add(at::frames, 1);
    if (!language::is_japanese() && m.get(at::song_playing)) { m.come_back_to(0x4105); return m.jump(0x5EA4, 0); }       // music made by the game itself
    m.add(at::song_clock, 1); m.spend(190);
    return screen_interrupt_ends(m);
}
inline bool screen_interrupt(Core& m) {
    constexpr int line_reached = 4, picture_done = 0x20;
    // Splitting the screen at a line is left to those scenes' own code.
    if ((m.bus.vdc.status | m.get(at::video_control)) & line_reached || m.word(at::screen_parts) != 0x4156) return false;
    m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); m.spend(9);
    const int status = m.get(0); m.put(at::video_status, status); m.spend(15);
    if (!(status & picture_done)) return screen_interrupt_ends(m);
    if (m.get(at::colours_waiting)) { m.come_back_to(0x40E8); return m.jump(0xE0E4, 7); }    // the card sends the colours
    return after_colours(m);
}
// Every interrupt first brings back the System Card, whose own part comes next.
inline void enter_card(Core& m) {
    m.push(m.cpu.a); m.push(m.cpu.mpr[7]); m.cpu.mpr[7] = 0; m.push(0x3C); m.push(0x88); m.result(0x88); m.push(m.cpu.p | pce::B);
}
inline bool screen_interrupt_begins(Core& m) {
    const bool own = m.get(at::interrupt_flags) & 2; enter_card(m); return m.jump(own ? m.word(0x2202) : 0xE889, 49);      // or the card does it all
}
inline bool timer_interrupt_begins(Core& m) { enter_card(m); return m.jump(0xE6CC, 34); }
inline bool disc_interrupt_begins(Core& m) {
    if (m.get(0x2100 | std::uint8_t(m.cpu.sp + 1)) & pce::B) return false;                  // not an interrupt: the game has crashed
    enter_card(m); return m.jump(0xE74F, 50);
}
inline bool leave_card(Core& m) { m.cpu.mpr[7] = m.pop(); m.cpu.a = m.pop(); m.spend(13); return leave_interrupt(m); }

// Jumps to one of several places, whose addresses follow the call.
inline bool choose_place(Core& m) {
    const int table = word_on_stack(m); m.pop(); m.pop(); m.cpu.x = std::uint8_t(m.cpu.a * 2 + 1); m.flag(pce::C, m.cpu.a & 0x80); m.word(0x4A82, table); m.result(table >> 8);
    return m.jump(m.word(table + m.cpu.x), 45);
}

// --- waiting for the next picture

inline constexpr int waiting = 0x419B;
inline void skip_quiet(Core& m) {
    if (m.bus.ticks_in_quiet(m.cpu) && !m.cpu.irq_sampled) { const auto round = 9ull * m.cpu.clock_divisor, rounds = (m.bus.quiet_until - 1 - m.cpu.ticks) / round; m.cpu.cycles += 9 * rounds; m.cpu.ticks += rounds * round; }
    m.flag(pce::C, true); m.flag(pce::Z, true); m.flag(pce::N, false);
}
inline bool wait_frame(Core& m) {
    if (m.get(at::frames) == m.cpu.a) {
        // Nothing can happen before the next event, so go there at once.
        skip_quiet(m);
        return m.jump(waiting, 9);
    }
    m.flag(pce::C, m.cpu.a >= m.get(at::frames)); m.result(m.get(at::frames)); m.put(at::seen_frame, m.cpu.a);
    return m.done(25);
}
inline bool next_frame(Core& m) { m.result(m.get(at::frames)); return m.jump(waiting, 9); }
inline bool frame_since_last(Core& m) { m.result(m.get(at::seen_frame)); return m.jump(waiting, 2); }

// --- the main loop

// Battle speed: everything a fight does counts passes, one for each picture. The
// music counts by a timer of its own. So a faster fight is simply several passes
// for a picture, except while the player has something to decide.
inline int battle_speed = 1;                                         // the setting
inline bool fight_plays_itself(Core& m) {
    if (!(m.get(0x2083) & 1) || !(m.get(0x20F3) & 0xC0) || m.get(0x3121) != 2) return false;       // in a fight, visible, and no menu over the panels and the messages
    for (int task = m.get(0x266A), guard = 0; task < 38 && guard < 38; task = m.get(at::next_task + task), ++guard) {
        const int bank = m.get(at::task_bank + task), goes_on = m.word((task & 1 ? at::task_odd : at::task_even) + task);
        if ((bank == 0x6F && (goes_on == 0x6447 || goes_on == 0x64AB || goes_on == 0x6A37 || goes_on == 0x6D22)) || (bank == 0x70 && (goes_on == 0x72AA || goes_on == 0x72EA))) return false;     // walking with the pad, the pointer
    }
    return true;
}
inline bool pass_begins(Core& m) {
    static int extra = 0;                                            // passes left for this picture
    if (battle_speed > 1 && extra > 0) { --extra; if (fight_plays_itself(m)) return m.jump(0x40A4, 7); }
    extra = battle_speed - 1;
    m.come_back_to(0x40A4); return m.jump(0x4194, 7);
}
// Buttons held down count as pressed again and again, first after 20 passes, then every 10.
inline void repeat_directions(Core& m) {
    const int held = m.get(at::buttons) & 0xF0; auto& wait = m.ram(repeat_wait); auto& before = m.ram(repeat_buttons); const bool same = held == before;
    before = std::uint8_t(held);
    if (!same) { wait = 20; return; }
    if (--wait) return;
    m.put(at::pressed, m.get(at::pressed) | held); m.put(at::collected, m.get(at::collected) | m.get(at::pressed)); wait = 10;
}
inline bool pass_goes_on(Core& m) {
    m.put(at::pressed_this_pass, m.get(at::collected)); m.put(at::collected, 0); m.add(at::passes, 1);
    if (m.get(at::options) & 0x80) repeat_directions(m);
    m.come_back_to(0x40BC); return m.jump(0x5446, 60);
}
inline bool tasks_are_through(Core& m) { m.come_back_to(0x40BF); return call_bank(m, 0x6B); }         // old masks
inline bool masks_are_gone(Core& m) { m.come_back_to(0x40C5); return m.jump(0x4CCF, 7); }              // sort figures
inline bool figures_are_sorted(Core& m) { m.come_back_to(0x40C8); return m.jump(0x5C3C, 7); }        // sprites

// --- tasks

// The field program and those of the films have the same task switcher at different places.
struct Switcher { int none, next, priority, even, odd, bank, pause, stack, now, newest, start, back; };
inline constexpr Switcher field_tasks{at::no_task, at::next_task, at::task_priority, at::task_even, at::task_odd, at::task_bank, at::task_pause, at::task_stack, at::this_task, at::new_task, at::task_start, 0x5458},
    film_tasks{0x20, 0x2632, 0x2654, 0x2676, 0x2695, 0x26B6, 0x26D6, 0x2A77, 0x2027, 0x2028, 0x2025, 0x41A2};
inline int continues_at(const Switcher& s, int task) { return (task & 1 ? s.odd : s.even) + task; }

inline bool run_tasks(Core& m, const Switcher& s, int task) {
    while (task < s.none) {
        m.put(s.now, task); const int pause = m.get(s.pause + task);
        if (!pause) {
            m.flag(pce::C, false); m.result(m.get(s.bank + task)); m.cpu.mpr[3] = m.cpu.a; m.cpu.x = std::uint8_t(task); m.come_back_to(s.back);
            return m.jump(m.word(continues_at(s, task)), 50);
        }
        if (pause != 0xFF) m.put(s.pause + task, pause - 1);
        m.cpu.y = std::uint8_t(task); task = m.get(s.next + task); m.spend(40);
    }
    m.cpu.x = std::uint8_t(task); m.flag(pce::C, true); m.cpu.nz(std::uint8_t(task - s.none)); return m.done(15);
}
template <const Switcher& S> bool run_all_tasks(Core& m) { m.put(S.stack, m.cpu.sp - 2); return run_tasks(m, S, m.get(S.next + S.none)); }
template <const Switcher& S> bool task_has_run(Core& m) { m.cpu.y = m.get(S.now); return run_tasks(m, S, m.get(S.next + m.cpu.y)); }
// A task gives up its turn. It goes on after the call, in the next pass.
inline bool rest(Core& m, const Switcher& s, int address) {
    const int task = m.get(s.now); m.cpu.x = std::uint8_t(task); m.word(continues_at(s, task), address);
    m.cpu.y = std::uint8_t(address); m.result(address & 0xFF); return m.done(50);
}
template <const Switcher& S> bool rest(Core& m) { const int low = m.pop(), high = m.pop(); m.flag(pce::C, (low | high << 8) == 0xFFFF); return rest(m, S, ((low | high << 8) + 1) & 0xFFFF); }
template <const Switcher& S> bool rest_longer(Core& m) { m.put(S.pause + m.get(S.now), m.cpu.a); return rest<S>(m); }
template <const Switcher& S> bool rest_and_go_on_at(Core& m) { return rest(m, S, m.cpu.y | m.cpu.a << 8); }

inline bool add_task(Core& m, int priority) {
    if (priority == 0 || priority == 0xFF) return false;
    int task = 0; while (task < at::no_task && m.get(at::task_priority + task)) ++task;
    if (task == at::no_task) return false;
    m.put(at::task_priority + task, priority);
    int after = at::no_task, before = m.get(at::next_task + after);
    for (int guard = 0; priority >= m.get(at::task_priority + before); ++guard) { if (guard > at::no_task) return false; after = before; before = m.get(at::next_task + before); }
    m.put(at::next_task + after, task); m.put(at::next_task + task, before); m.put(at::new_task, task); m.put(at::task_pause + task, 0); m.put(at::task_bank + task, m.cpu.mpr[3]);
    const int start = m.word(at::task_start); m.word((task & 1 ? at::task_odd : at::task_even) + task, start);
    m.cpu.x = std::uint8_t(task); m.cpu.y = std::uint8_t(start); m.result(start & 0xFF); m.flag(pce::C, false);
    return true;
}
inline bool room_for_task(Core& m) { for (int i = 0; i < at::no_task; ++i) if (!m.get(at::task_priority + i)) return true; return false; }
inline bool start_task(Core& m) { return room_for_task(m) && add_task(m, m.cpu.a) && m.done(150); }
// The address, and for the second kind the priority, are in the caller's code.
template <bool WithPriority> bool start_task_here(Core& m) {
    const int from = word_on_stack(m), priority = WithPriority ? m.get(from + 2) : m.get(at::task_priority + m.get(at::this_task));
    if (!room_for_task(m) || priority == 0 || priority == 0xFF) return false;
    m.word(at::call_place, from); m.word(at::task_start, m.word(from + (WithPriority ? 3 : 2)));
    add_task(m, priority); m.put(at::task_figure + m.cpu.x, 0xFF); m.result(0xFF); m.go_back(); m.step_over_address(); m.spend(250);
    return true;
}
inline bool end_this_task(Core& m) { m.cpu.x = m.get(at::this_task); return m.jump(0x54E3, 4); }
inline bool end_task_and_figure(Core& m) { m.cpu.x = m.get(at::this_task); m.result(m.get(at::task_figure + m.cpu.x)); m.come_back_to(0x4B5E); return m.jump(0x5C11, 20); }
inline bool figure_is_gone(Core& m) { return m.jump(0x54E3, 4); }
inline bool ask_partner(Core& m) { m.cpu.a = m.get(at::this_task); m.put(at::task_partner + m.cpu.x, m.cpu.a); m.cpu.y = m.cpu.a; m.put(at::task_answer + m.cpu.y, 0); m.cpu.nz(m.cpu.a); m.cpu.a = 0; return m.done(30); }
inline bool answer_and_end(Core& m) { m.cpu.y = m.get(at::task_partner + m.get(at::this_task)); m.put(at::task_answer + m.cpu.y, 1); return end_task_and_figure(m); }

// --- sprites

// The new sprite table is written beside the one on show.
inline bool begin_sprites(Core& m) {
    m.put(at::bank_stack + m.get(at::call_depth), m.cpu.mpr[3]); m.put(at::sprite_count, 0); m.select(0); m.video(1, m.get(at::sprite_table)); m.put(at::sprite_table + 1, m.get(at::sprite_table + 1) ^ 1); m.video(2, m.get(at::sprite_table + 1));
    m.select(2); if (language::is_japanese()) return m.jump(0x5C5A, 100);
    if (m.get(at::song_playing + 1)) { m.come_back_to(0x5C57); return call_bank(m, 0x69); }       // subtitles of speech are sprites, too
    m.put(0x5EC5, 0xFF); return m.jump(0x5C5A, 100);
}
inline bool finish_sprites(Core& m) {
    m.put(at::bank_stack + m.get(at::call_depth), m.cpu.mpr[3]);
    m.put(at::latched_x, m.get(at::scroll_x)); m.put(at::latched_x_high, m.get(at::scroll_x + 1)); m.put(at::latched_y, m.get(at::scroll_y)); m.put(at::scroll_latched, 1);
    m.select(0x13); m.video(1, m.get(at::sprite_table)); if (!language::is_japanese()) m.put(0x5EC5, 0); m.result(m.get(at::sprite_table + 1)); m.video(2, m.cpu.a);
    m.flag(pce::I, false); return m.done(100);
}

// --- arithmetic and small tools that everything uses

inline bool multiply(Core& m) {                                      // a * y: high byte in result_high, low byte in a
    const int factor = m.cpu.y; int a = 0, high = m.cpu.a; bool carry = false;
    for (int i = 0; i < 8; ++i) {
        a <<= 1; high = high << 1 | a >> 8; a &= 0xFF; carry = high & 0x100; high &= 0xFF;
        if (carry) { a += factor; carry = a > 0xFF; a &= 0xFF; high = (high + carry) & 0xFF; }
    }
    m.put(at::result_high, high); m.put(at::factor, factor); m.cpu.a = std::uint8_t(a); m.cpu.y = 0; m.cpu.nz(0); m.flag(pce::C, carry);
    return m.done(200);
}
inline bool divide(Core& m) {                                        // a / y: the rest in y
    const int by = m.cpu.y; int left = 0, result = m.cpu.a;
    for (int i = 0; i < 8; ++i) { left = left << 1 | result >> 7; result = result << 1 & 0xFF; left &= 0xFF; if (left >= by) { left -= by; result |= 1; } }
    m.put(at::result_high, result); m.put(at::factor, by); m.cpu.y = std::uint8_t(left); m.flag(pce::C, result & 1); return m.done(220, result);
}
// Numbers of up to three bytes at $00, lowest first. The rest of a division by ten in a.
inline int take_digit(Core& m, int most = 3) {
    const int bytes = most > 2 && m.get(0x2002) ? 3 : most > 1 && m.get(0x2001) ? 2 : 1; int number = 0;
    for (int i = 0; i < bytes; ++i) number |= m.get(0x2000 + i) << 8 * i;
    for (int i = 0; i < bytes; ++i) m.put(0x2000 + i, (number / 10) >> 8 * i);
    m.cpu.x = 0; m.flag(pce::C, number / 10 & 1); return number % 10;
}
template <int Bytes> bool divide_by_ten(Core& m) { m.cpu.a = std::uint8_t(take_digit(m, Bytes)); m.cpu.nz(0); return m.done(400); }
inline bool times_ten(Core& m) {
    const int number = m.get(0x2000) | m.get(0x2001) << 8 | m.get(0x2002) << 16, eight = number * 8 & 0xFFFFFF, two = number * 2 & 0xFFFFFF;
    for (int i = 0; i < 3; ++i) m.put(0x2000 + i, (eight + two) >> 8 * i);
    m.flag(pce::C, (eight + two) >> 24); return m.done(120, m.get(0x2002));
}
// A random number below a, or any byte. The System Card makes them.
inline bool random_byte(Core& m) { m.push(m.cpu.x); m.push(m.cpu.y); m.come_back_to(0x4A99); return call_card<false>(m); }
inline bool random_byte_there(Core& m) { m.cpu.y = m.pop(); m.cpu.x = m.pop(); m.cpu.nz(m.cpu.x); return m.done(15); }
inline bool random_below(Core& m) { m.push(m.cpu.y); m.push(m.cpu.a); m.come_back_to(0x4A89); return call_card<false>(m); }
inline bool random_below_there(Core& m) {
    m.cpu.y = m.pop(); m.come_back_to(0x4A90); multiply(m); m.result(m.get(at::result_high)); m.cpu.y = m.pop(); m.cpu.nz(m.cpu.y);
    return m.done(20);
}
// Single bytes put aside on a pile of their own.
inline void put_aside(Core& m, int value) { const int height = m.get(at::pile_height); m.put(at::pile_height, height + 1); m.put(at::pile + height, value); }
inline int take_back(Core& m) { const int height = m.get(at::pile_height) - 1; m.put(at::pile_height, height); return m.get(at::pile + (height & 0xFF)); }
inline bool put_byte_aside(Core& m) { put_aside(m, m.cpu.a); m.cpu.nz(m.cpu.x); return m.done(30); }
inline bool take_byte_back(Core& m) { m.cpu.a = std::uint8_t(take_back(m)); m.cpu.nz(m.cpu.x); return m.done(30); }

// Several banks of data in a row: remembered, chosen by the top bits of an address, and back.
inline bool remember_data_banks(Core& m) {
    const int depth = m.get(at::call_depth); for (int i = 0; i < 3; ++i) m.put(at::bank_stack + depth + i, m.cpu.mpr[std::size_t(4 + i)]);
    m.put(at::call_depth, depth + 3); return m.done(70);
}
inline bool data_banks_back(Core& m) {
    const int depth = m.get(at::call_depth) - 3; for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = m.get(at::bank_stack + depth + i);
    m.put(at::call_depth, depth); return m.done(70);
}
inline int show_data(Core& m, int high, int first) {                 // the high byte of the address where it can be seen
    const int bank = first + (high >> 5); for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i);
    m.flag(pce::C, bank > 0xFF); return (high & 0x1F) | 0x80;
}
template <int First> bool show_data(Core& m) { return m.done(50, show_data(m, m.cpu.a, m.get(First))); }
inline bool find_data(Core& m) {                                     // y: high byte of the address, a: bank
    for (int i = 0; i < 3; ++i) m.put(at::bank_stack + m.get(at::call_depth) + i, m.cpu.mpr[std::size_t(4 + i)]);
    const int high = m.cpu.a; m.cpu.y = std::uint8_t((high & 0x1F) | 0x80); m.cpu.nz(m.cpu.y); const int bank = m.get(0x2040) + (high >> 5);
    m.flag(pce::C, bank > 0xFF); m.cpu.a = std::uint8_t(bank); return m.done(230);
}
// An area's own table of contents: three bytes for each kind of data.
inline void find_kind(Core& m, int kind) {
    m.put(0x47A0, kind); const int entry = 0x8000 + (kind * 3 & 0xFF), base = m.get(0x203F); m.cpu.y = std::uint8_t(kind * 3); m.cpu.mpr[4] = std::uint8_t(base);
    m.put(0x2040, m.get(entry) + base); m.put(0x2043, m.get(entry + 1)); m.put(0x2044, show_data(m, m.get(entry + 2), m.get(0x2040)));
}
inline bool find_kind(Core& m) { find_kind(m, m.cpu.a); return m.done(130, m.get(0x2040)); }
// The table's entry number `entry` leads to another table, which begins with offsets.
inline bool find_in_kind(Core& m) {
    const int entry = m.cpu.a; find_kind(m, 5); m.cpu.a = std::uint8_t(entry); m.cpu.nz(m.cpu.a);
    int bank = m.cpu.mpr[4]; if (entry) m.put(0x47EF, bank);
    for (int i = 0; i < entry; ++i) {
        const int at = m.word(0x2043), sum = at + m.word(at), high = sum >> 8 & 0xFF; const int banks = bank + (((high - 0x80) & 0xFF) >> 5);
        m.put(0x2043, sum); m.put(0x2044, (high & 0x1F) | 0x80); m.cpu.x = std::uint8_t(high); m.cpu.y = 1;
        bank = banks & 0xFF; m.put(0x47EF, bank); m.cpu.mpr[4] = std::uint8_t(bank); m.cpu.mpr[5] = std::uint8_t(bank + 1); m.cpu.a = std::uint8_t(bank + 1); m.flag(pce::C, banks > 0xFF);
    }
    m.put(0x47C7, 0); m.cpu.nz(0); return m.done(unsigned(150 + entry * 88));
}
inline bool find_entry(Core& m) {                                    // y: where in the current table; $10: the entry
    const int before = m.cpu.mpr[4], table = m.word(0x2043), offset = m.word(table + m.cpu.y), sum = table + offset, high = sum >> 8;
    m.put(0x484A, before); m.put(0x2010, sum); m.put(0x2011, (high & 0x1F) | 0x80);
    int banks = ((high - 0x80) & 0xFF) >> 5; if ((offset & 0x8000) && banks) banks |= 0xF8;
    m.cpu.x = std::uint8_t(high); m.cpu.y = std::uint8_t(m.cpu.y + 1); m.flag(pce::C, banks + before > 0xFF); m.result(banks + before); m.cpu.mpr[4] = m.cpu.a; m.cpu.mpr[5] = std::uint8_t(m.cpu.a + 1); m.result(m.cpu.a + 1);
    return m.done(110);
}
// One of eight bits in a table of flags for places on the map: x byte, a mask; y picks another table.
inline bool flag_place(Core& m) { const int n = m.cpu.a; m.cpu.x = std::uint8_t(n >> 3); m.cpu.nz(m.cpu.x); m.flag(pce::C, n & 4); m.cpu.a = m.get(0x422C + (n & 7)); return m.done(55); }
inline bool flag_place_in_row(Core& m) {
    const int n = m.cpu.a, row = m.cpu.x << 5 & 0xFF, at = (n >> 3) + row; m.put(0x4AED, row); m.flag(pce::C, at > 0xFF); m.cpu.x = std::uint8_t(at); m.cpu.nz(m.cpu.x); m.cpu.a = m.get(0x422C + (n & 7));
    return m.done(95);
}

// --- places of figures and map cells

// 16-bit places plus a step whose sign the caller has just looked at.
template <int From, int To, bool ByFigure = false> bool add_step(Core& m) {
    const int step = m.cpu.a, low = m.get(From + (ByFigure ? m.cpu.y : 0)), high = m.get((ByFigure ? From + 0x20 : From + 1) + (ByFigure ? m.cpu.y : 0)), first = low + step;
    const int second = high + (m.cpu.p & pce::N ? 0xFF : 0) + (first >> 8); m.put(To, first); m.put(To + 1, second); m.flag(pce::C, second > 0xFF); return m.done(30, second);
}
template <int From, int Within, int To> bool to_tiles(Core& m) {     // of 8 dots
    const int sum = (m.word(From) + m.get(Within)) & 0xFFFF, tiles = std::int16_t(sum) >> 3; m.word(To, tiles); m.flag(pce::C, sum & 4); m.cpu.a = std::uint8_t(tiles >> 8); m.cpu.nz(std::uint8_t(tiles)); return m.done(70);
}
template <int From, int Within, int To> bool to_dots(Core& m) {
    const int dots = std::int8_t(m.get(From)) * 8, low = (dots & 0xFF) - m.get(Within);
    m.word(To, dots - m.get(Within)); m.result(low); m.flag(pce::C, low >= 0); if (low < 0) m.cpu.nz(m.get(To + 1));
    return m.done(90);
}
inline bool place_figure(Core& m) {
    const int figure = m.get(at::task_figure + m.cpu.x); m.cpu.y = std::uint8_t(figure);
    for (const auto& [from, to] : {std::array{0x205E, 0x2D01}, std::array{0x205F, 0x2D21}, std::array{0x2060, 0x2D41}, std::array{0x2061, 0x2D61}}) m.put(to + figure, m.get(from));
    return m.done(70, m.get(0x2061));
}

// --- texts in memory

inline bool skip_texts_there(Core& m) {                              // a texts, each with a zero at the end
    int at = m.word(0x207C); const int count = m.cpu.a; bool carry = m.cpu.p & pce::C; unsigned time = 45;
    for (int i = 0; i < count; ++i) { int length = 0; while (length < 256 && m.get(at + length)) ++length; if (length == 256) return false; carry = (at & 0xFF) + length + 1 > 0xFF; at += length + 1; time += unsigned(length * 13 + 45); m.cpu.a = std::uint8_t(at); }
    m.word(0x207C, at); m.flag(pce::C, carry); m.cpu.nz(m.cpu.x); return m.done(time);
}
inline bool skip_texts(Core& m) {                                    // from x and y on
    const int before = m.word(0x207C); m.word(0x207C, m.cpu.x | m.cpu.y << 8);
    if (skip_texts_there(m)) return true;
    m.word(0x207C, before); return false;
}
inline bool start_inner_text(Core& m) {
    for (const int at : {0x207D, 0x207C, 0x2B5B, 0x2B57}) put_aside(m, m.get(at));
    m.cpu.a = m.get(0x2B57); m.add(0x2B56, 1); m.cpu.nz(m.get(0x2B56)); return m.done(220);
}
inline bool end_inner_text(Core& m) {
    for (const int at : {0x2B57, 0x2B5B, 0x207C, 0x207D}) { m.cpu.a = std::uint8_t(take_back(m)); m.put(at, m.cpu.a); }
    m.add(0x2B56, -1); m.cpu.nz(m.get(0x2B56)); return m.done(220);
}
inline bool next_letter(Core& m) {
    const auto before = m.cpu.mpr[3]; const int at = m.word(0x207C); m.cpu.mpr[3] = m.get(0x515A); m.cpu.x = m.get(at); m.cpu.mpr[3] = before;
    m.word(0x207C, at + 1); m.result(m.cpu.x); return m.done(70);
}
inline constexpr int text_buffer = 0x3123;
inline bool copy_text(Core& m, int to) {
    int from = m.word(0x207C), letter = 0;
    if (translation::now && from >= 0x4000) {
        const auto text = story::whole_text([&](int at) { return m.get(at & 0xFFFF); }, from);
        if (const auto* other = story::other_words({m.bus.bytes->data(), m.bus.bytes->size()}, text); other && to + other->size() < 0x3223) {
            for (const char c : *other) m.put(to++, std::uint8_t(c)); m.put(to, 0);
            m.word(0x207C, from + int(text.size()) + 1); m.word(0x207E, to); m.flag(pce::C, true); return m.done(300, 0);
        }
    }
    for (int guard = 0; guard < 0x2000; ++guard) { letter = m.get(from++); m.put(to, letter); if (!letter) break; ++to; }
    m.word(0x207C, from); m.word(0x207E, to); m.flag(pce::C, true); return m.done(300, 0);
}
inline bool copy_text_to_buffer(Core& m) { return copy_text(m, text_buffer); }
inline bool append_text(Core& m) { return copy_text(m, m.word(0x207E)); }
inline bool copy_text_here(Core& m) { const int from = word_on_stack(m); m.word(at::call_place, from); m.word(0x207C, m.word(from + 2)); m.cpu.x = m.cpu.sp; m.cpu.y = 3; m.go_back(); m.come_back_to(m.cpu.pc); return copy_text(m, text_buffer); }
// The number at $00 with y digits, at $7e, and a zero.
inline bool write_digits(Core& m) {
    if (m.cpu.y > 121) return false;
    const int to = m.word(0x207E); m.put(to + m.cpu.y, 0);
    for (int i = m.cpu.y; i-- > 0;) { m.cpu.a = std::uint8_t(take_digit(m) | '0'); m.put(to + i, m.cpu.a); }
    m.cpu.y = 0xFF; m.cpu.nz(0xFF); return m.done(1000);
}
template <bool TwoBytes> bool write_number(Core& m) { m.put(0x2000, m.cpu.a); m.put(0x2001, TwoBytes ? m.cpu.x : 0); m.put(0x2002, 0); m.cpu.y = 3; return write_digits(m); }
template <int Instead> bool hide_zeros(Core& m) {                    // those at the start
    m.put(0x51E7, Instead); const int to = m.word(0x207E); const auto digit = [&](int i) { const int c = m.get(to + i); return c >= '0' && c <= '9'; };
    int i = 0; while (digit(i + 1) && m.get(to + i) == '0') m.put(to + i++, Instead);
    const int next = m.get(to + i + 1); m.cpu.y = std::uint8_t(digit(i + 1) ? i : i + 1); m.result(m.get(to + m.cpu.y)); m.flag(pce::C, digit(i + 1) ? m.cpu.a >= '0' : next >= '0'); m.cpu.nz(std::uint8_t(m.cpu.a - (m.cpu.a > '9' ? '9' + 1 : '0')));
    return m.done(unsigned(40 + i * 40));
}
inline bool find_text_end(Core& m) { int at = m.word(0x207E); while (m.get(at)) ++at; m.word(0x207E, at); return m.done(60, 0); }
inline bool append_letter(Core& m) { const int at = m.word(0x207E); m.put(at, m.cpu.a); m.word(0x207E, at + 1); m.put(at + 1, 0); m.cpu.a = 0; m.cpu.nz(std::uint8_t((at + 1) & 0xFF ? at + 1 : (at + 1) >> 8)); return m.done(35); }
// Texts that are shown as they are typed; the text itself is named in the caller's code or is the one in the buffer.
inline bool show_text(Core& m, int speed) { m.cpu.a = std::uint8_t(speed); return m.jump(0x504D, 5); }
inline bool show_text_here(Core& m) { m.word(at::call_place, word_on_stack(m)); m.word(0x207C, m.word(word_on_stack(m) + 2)); return show_text(m, 0); }
inline bool show_text_at_once(Core& m) { return show_text(m, 0); }
inline bool show_buffer(Core& m) { m.word(0x207C, text_buffer); return show_text(m, 0); }
// Where a menu's hand is, in tiles from the window's corner.
inline void find_choice(Core& m) {
    const int entry = m.cpu.a * 2 + 1 + m.get(0x3251); m.cpu.y = std::uint8_t(entry); m.put(0x2073, m.get(0xEC54 + (entry & 0xFF))); m.result(m.get(0xEC55 + (entry & 0xFF))); m.put(0x2074, m.cpu.a);
    m.flag(pce::C, (m.cpu.a, ((entry - m.get(0x3251) - 1) & 0xFF) + 1 + m.get(0x3251) > 0xFF));
}
inline bool find_choice_place(Core& m) { find_choice(m); return m.done(45); }
inline bool put_figure_at_choice(Core& m) {
    const int figure = m.cpu.y; find_choice(m); m.cpu.y = std::uint8_t(figure);
    m.put(0x2D01 + figure, (m.get(0x2077) * 2 + m.get(0x2073)) << 2); const int y = ((m.get(0x2078) * 2 & 0xFF) + m.get(0x2074)) & 0xFF; m.put(0x2D41 + figure, y << 2);
    m.put(0x2D21 + figure, 0); m.put(0x2D61 + figure, 0); m.flag(pce::C, y & 0x40); m.cpu.a = 0; m.cpu.nz(std::uint8_t(y << 2)); return m.done(130);
}

// --- pieces of the background, by way of a buffer

inline constexpr int strip = 0x2EA6;
// The cell of the background that is at column x and row y of the screen.
inline bool find_cell(Core& m) {
    const int left = m.word(at::scroll_x) >> 3, top = m.word(at::scroll_y) >> 3; const int column = (left + m.cpu.x) & 63, row = (top + m.cpu.y) & 31;
    m.put(0x59C8, m.cpu.x); m.put(0x59E1, m.cpu.y); m.put(0x59EF, column); m.put(0x203B, row >> 2); m.cpu.x = std::uint8_t(top >> 8);
    m.flag(pce::C, false); m.put(0x203A, column | row << 6); return m.done(130, m.get(0x203A));
}
// A row or a column between the buffer and the screen, from cell $3a on; the background wraps around.
template <bool Column, bool Read, int Fixed = 0> bool move_strip(Core& m) {
    const int count = Fixed ? Fixed : m.cpu.a, cell = m.word(0x203A), position = Column ? cell >> 6 & 31 : cell & 63, room = (Column ? 32 : 64) - position;
    if (!count) return false;
    const auto step_down = [&](int bits) { m.select(5); m.put(at::video_control + 1, (m.get(at::video_control + 1) & 0xE7) | bits); m.video(2, m.get(at::video_control + 1)); };
    if (Column) step_down(0x10);
    int at = strip, left = count;
    for (int part = 0; left > 0; ++part) {
        const int now = part ? left : std::min(left, room); const int from = !part ? cell : Column ? cell & 0x3F : cell & 0x1FC0;
        m.select(Read ? 1 : 0); m.video(1, !part ? cell : from); m.video(2, (!part ? cell : from) >> 8); m.select(2);
        for (int i = 0; i < now; ++i, at += 2) if (Read) { m.put(at, m.get(2)); m.cpu.a = m.get(3); m.put(at + 1, m.cpu.a); } else { m.video(1, m.get(at)); m.cpu.a = m.get(at + 1); m.video(2, m.cpu.a); }
        left -= now; m.put(0x2EA5, now);
    }
    if (Column) { m.spend(20); step_down(0); m.result(m.get(at::video_control + 1)); } else m.cpu.nz(0);
    m.flag(pce::C, count >= room); m.cpu.x = 0; m.cpu.y = std::uint8_t(count * 2); m.spend(unsigned(60 + count * 14)); return m.done(0);
}
template <bool Read> bool move_words(Core& m) {                      // x of them, from y on in the buffer
    int count = m.cpu.x ? m.cpu.x : 256, i = m.cpu.y;
    for (; count; --count, i = (i + 2) & 0xFF) if (Read) { m.put(strip + i, m.get(2)); m.cpu.a = m.get(3); m.put(strip + 1 + i, m.cpu.a); } else { m.video(1, m.get(strip + i)); m.cpu.a = m.get(strip + 1 + i); m.video(2, m.cpu.a); }
    m.cpu.x = 0; m.cpu.y = std::uint8_t(i); m.cpu.nz(0); return m.done(20);
}

// --- colours

// Sets of 16 colours at $10, packed: how many, then eight highest bits and eight low bytes in turn.
inline void find_colours(Core& m, int set) { const int at = set * 32 + m.word(0x2220); m.word(0x2012, at); m.cpu.x = std::uint8_t(set >> 3); m.flag(pce::C, at > 0xFFFF); m.result(at >> 8); }
inline bool find_colours(Core& m) { find_colours(m, m.cpu.a); return m.done(60); }
inline bool unpack_colours(Core& m, int set) {
    int from = m.word(0x2010); const int sets = m.get(from++); if (!sets) return false;
    find_colours(m, set); int to = m.word(0x2012);
    for (int eight = 0; eight < sets * 2; ++eight) {
        const int high = m.get(from++);
        for (int i = 0; i < 8; ++i, to += 2) { m.put(to, m.get(from++)); m.put(to + 1, high >> (7 - i) & 1); }
    }
    m.flag(pce::C, (from & 0xFF) < 9); m.word(0x2010, from); m.word(0x2012, to); m.put(0x2014, 0); m.put(0x2015, 0); m.cpu.x = 16; m.cpu.y = 0; m.result(0); m.spend(unsigned(sets * 900));
    return true;
}
inline bool unpack_colours(Core& m) { return unpack_colours(m, m.cpu.a) && m.done(20); }
// Room for some sets, for figures (32-47) or the background (0-15).
template <bool Figures> std::optional<int> take_colours(Core& m, int sets) {
    directions::Loaded stage({m.bus.bytes->data(), m.bus.bytes->size()}); auto& all = Figures ? stage.figure_palettes : stage.scenery_palettes;
    const auto place = all.take(sets, 1); if (place) directions::keep(m, stage);
    return place;
}
template <bool Figures> bool take_colours(Core& m) { const auto place = take_colours<Figures>(m, m.cpu.a); if (!place) return false; m.cpu.a = std::uint8_t(*place); m.cpu.nz(m.cpu.x); m.flag(pce::C, false); return m.done(250); }
template <bool Figures> bool give_colours_back(Core& m) {
    if (!(m.cpu.a & 0x80)) {
        directions::Loaded stage({m.bus.bytes->data(), m.bus.bytes->size()}); if (!(Figures ? stage.figure_palettes : stage.scenery_palettes).give_back(m.cpu.a)) return false;
        directions::keep(m, stage); m.cpu.a = 0xFF;
    }
    m.cpu.nz(m.cpu.x); m.flag(pce::C, false); return m.done(250);
}
template <bool Figures> bool load_colours(Core& m) {
    const int from = m.word(0x2010); if (!m.get(from)) return false;
    const auto place = take_colours<Figures>(m, m.get(from)); if (!place) return false;
    m.put(0x2F28, *place); unpack_colours(m, *place | (Figures ? 16 : 0)); if (m.get(at::video_control) & (Figures ? 0x40 : 0x80)) m.put(at::colours_waiting, 2);
    return m.done(300, *place);
}

// --- packed data

// One byte for original code that unpacks: a bit says whether it comes as it is
// or repeats what came up to 256 bytes ago. Pictures use two such memories.
template <int Code, int Memory> bool unpack_byte(Core& m) {          // Code: how many bytes are still to be repeated
    constexpr int bits_left = 0x2035, bits = 0x2033, input = 0x2031, half_used = 0x551D, two_counts = 0x5535, from = Code + 0x35, to = Code + 0x3E;
    // While data comes straight from the disc, its code is changed.
    for (const int place : {0x5520, Code + 0x09, Code + 0x17, Code + 0x21}) if (m.get(place) != 0xB2) return false;
    const auto next = [&] { const int at = m.word(input), value = m.get(at); m.word(input, at + 1); return value; };
    int left = m.get(Code), value;
    bool copy = left;
    if (!copy) {
        const int markers = m.get(bits_left); if (markers & 1) { m.put(bits_left, 0x80 | markers >> 2); m.put(bits, next()); } else m.put(bits_left, markers >> 1);
        copy = !(m.get(bits) & 0x80); m.put(bits, m.get(bits) << 1);
        if (copy) {
            m.put(from, next());
            if (!m.get(half_used)) { m.put(two_counts, next()); m.put(half_used, 1); left = m.get(two_counts) >> 4; } else { m.put(half_used, 0); left = m.get(two_counts) & 15; }
            left += 2; m.put(Code, left);
        }
    }
    if (copy) { value = m.get(Memory + m.get(from)); m.put(from, m.get(from) + 1); m.put(Code, left - 1); } else value = next();
    m.put(Memory + m.get(to), value); m.put(to, m.get(to) + 1); m.cpu.a = std::uint8_t(value); m.cpu.nz(m.get(to)); return m.done(60);
}
inline bool begin_unpacking(Core& m) {                               // from x and a on
    m.put(0x2032, m.cpu.a); m.put(0x2031, m.cpu.x); m.put(0x2035, 1); m.put(0x551D, 0); for (int i = 0; i < 256; ++i) m.put(0xE000 + i, 0);
    m.cpu.x = 0; m.put(0x5591, 0xEF); m.put(0x5553, 0); return m.done(3200, 0xEF);
}
// How high every tile of the map is, and which of its dots hide what is behind.
inline bool load_tile_heights(Core& m) {
    const auto ram = directions::game(m); const int number = m.get(0x2FE3); auto byte = directions::bytes_from(ram, directions::contents(ram, number));
    const int low = byte(), size = low | byte() << 8; if (!size || size > 0xC00 || number & 0x80) return false;
    m.cpu.a = std::uint8_t(number); m.come_back_to(0x6121); if (!directions::point_at_data(m)) { m.pop(); m.pop(); return false; }
    m.ram(memory::in_code(0x6B, 0x64F8)) = 0xF8; m.ram(memory::in_code(0x6B, 0x64F1)) = 0; PictureReader reader(byte);
    for (int i = 0; i < size; ++i) m.ram(memory::stats(0xF400 + std::uint32_t(i))) = reader.next();
    m.word(at::result_high, 0); m.cpu.y = std::uint8_t(size); return m.done(unsigned(size) * 110, 0);
}
// All colours, to the copy that fades start from or back.
inline bool copy_colours(Core& m) {
    const int from = m.cpu.a, to = from ^ 0xC6; if (m.cpu.pc != 0x6C77) return false;
    m.cpu.x = m.cpu.y = 0; for (int i = 0; i < 0x400; ++i) { m.cpu.a = m.get((from << 8) + i); m.put((to << 8) + i, m.cpu.a); }
    m.ram(memory::in_code(0x69, 0x6C84)) = std::uint8_t(from + 4); m.ram(memory::in_code(0x69, 0x6C87)) = std::uint8_t(to + 4); m.cpu.nz(0); return m.done(1500);
}
template <int From> bool copy_colours(Core& m) { m.cpu.a = From; m.cpu.pc = 0x6C77; return copy_colours(m); }

// The window with an item's details waits for another item to be chosen.
inline bool details_wait(Core& m) {
    const int wanted = m.ram(memory::in_code(0x69, 0x7C49)); if (wanted != m.ram(memory::in_code(0x69, 0x7C4B))) return false;
    return rest(m, field_tasks, 0x7C42);
}

// --- the films' own core, which is older

inline constexpr int film_waiting = 0x4158;
inline bool film_wait_frame(Core& m) {
    if (m.get(at::frames) == m.cpu.a) { skip_quiet(m); return m.jump(film_waiting, 9); }
    m.flag(pce::C, m.cpu.a >= m.get(at::frames)); m.cpu.nz(std::uint8_t(m.cpu.a - m.get(at::frames))); return m.done(14);
}
inline bool film_next_frame(Core& m) { m.result(m.get(at::frames)); return m.jump(film_waiting, 5); }

// Some of the films' programs read the pads themselves. Theirs is the same code
// with other places for the extra buttons, which are found in it.
inline bool film_reads_pads(Core& m, int routine) {
    if (m.word(routine) != 0x1FA9 || m.get(routine + 2) != 0x8D || m.get(routine + 0x7C) != 0xBD) return false;
    const int extra = m.word(routine + 0x7D); read_pads(m, extra, extra + 5, extra + 10); m.cpu.x = 5; m.flag(pce::C, true); m.flag(pce::Z, true); m.flag(pce::N, false); m.spend(1390);
    return true;
}
inline bool film_pads(Core& m) { const int routine = m.cpu.pc; if (!film_reads_pads(m, routine)) return false; m.cpu.a = m.get(m.word(routine + 0x7D) + 14); return m.done(10); }
inline bool film_interrupt_ends(Core& m) { m.put(0x4143, m.get(at::pressed) | m.get(0x4143)); m.add(at::frames, 1); m.add(at::song_clock, 1); m.spend(50); return screen_interrupt_ends(m); }
inline bool film_after_colours(Core& m) {
    const int more = m.word(0x4120), pads = m.word(0x4123);
    if (m.get(more) != 0x60 || !film_reads_pads(m, pads)) return false;
    return film_interrupt_ends(m);
}
inline bool film_interrupt(Core& m) {
    if (!(m.bus.vdc.status & 0x20)) return false;
    m.push(m.cpu.a); m.push(m.cpu.x); m.push(m.cpu.y); m.spend(9); m.put(at::video_status, m.get(0)); m.spend(18);
    for (const auto& [reg, value] : {std::array{7, int(at::scroll_x)}, std::array{8, int(at::scroll_y)}}) { m.video(0, reg); m.video(1, m.get(value)); m.spend(10); m.video(2, m.get(value + 1)); m.spend(10); }
    m.come_back_to(0x411F);
    if (m.get(at::colours_waiting)) return m.jump(0xE0E4, 7);        // the card sends the colours
    return m.done(20);
}

// All sprites of a film's scene. A picture is made of groups: how many pieces,
// their colours, then for each piece where it is, its tiles and how it is turned.
inline bool film_sprites(Core& m) {
    constexpr int first = 0x5A8F; const auto table = [&](int place, int code) { return m.get(place - 1) == code ? m.word(place) : -1; };
    const int next = table(0x5AA9, 0xBC), look = table(0x5AD4, 0xBD), left = table(0x5AEA, 0x7D), left_high = table(0x5AF0, 0x7D), top = table(0x5AF8, 0x7D), top_high = table(0x5AFE, 0x7D), picture = table(0x5B03, 0xBD),
        pictures = table(0x5B10, 0x79), pictures_high = table(0x5B17, 0x79), own_colours = table(0x5B30, 0xBD), colours = table(0x5B40, 0x79), tiles = table(0x5BA9, 0x79), tiles_high = table(0x5BB1, 0x79);
    if (m.cpu.pc != first) return false;
    for (const int t : {next, look, left, left_high, top, top_high, picture, pictures, pictures_high, own_colours, colours, tiles, tiles_high}) if (t < 0) return false;
    int count = 0; m.select(0); m.video(1, 0); m.video(2, 0x7F); m.select(2);
    const auto word = [&](int value) { m.video(1, value); m.video(2, value >> 8); };
    for (int figure = m.get(next + 0x40), guard = 0; figure < 0x40 && guard < 0x40 && count < 0x40; figure = m.get(next + figure), ++guard) {
        const int looks = m.get(look + figure), set = looks & 15; if (looks & 0x10) continue;                       // hidden
        const int x = ((m.get(left + figure) | m.get(left_high + figure) << 8) + 0x20) & 0xFFFF, y = ((m.get(top + figure) | m.get(top_high + figure) << 8) + 0x40) & 0xFFFF;
        int at = m.word((m.get(picture + figure) * 2 + (m.get(pictures + set) | m.get(pictures_high + set) << 8)) & 0xFFFF);
        for (int pieces = m.get(at); pieces && count < 0x40; pieces = m.get(at)) {
            const int wanted = m.get(own_colours + figure), front = ((wanted == 0xFF ? m.get(at + 1) : wanted) & 15) + m.get(colours + set);
            at += 2;
            for (; pieces && count < 0x40; --pieces, at += 4) {
                const int py = (y + std::int8_t(m.get(at))) & 0xFFFF, px = (x + std::int8_t(m.get(at + 1))) & 0xFFFF; if (py >= 0x130 || px >= 0x120) continue;
                word(py); word(px); word(m.get(at + 2) * 2 + (m.get(tiles + set) | m.get(tiles_high + set) << 8)); word(((front | (looks & 0x80)) & 0xFF) | m.get(at + 3) << 8); ++count;
            }
        }
    }
    m.put(at::sprite_count, count); for (int i = count * 4; i < 0x100; ++i) word(0);
    m.cpu.y = 0; m.result(0x40 - count); m.flag(pce::C, true); return m.jump(0x5ACC, unsigned(300 + count * 200));
}

// --- from one program to the next

// Which program a script's command starts. Numbers from 80 on are the mini games.
inline bool program_wanted(Core& m) {
    constexpr int films = 0x740E, games = 0x742A;
    m.cpu.y = m.pop(); const int wanted = m.get(m.word(0x2093) + m.cpu.y); int program = wanted, place = 0;
    if (wanted >= 0x80) { const int entry = std::uint8_t(wanted * 2); program = m.get(games + entry); place = m.get(games + 1 + entry); }
    else for (int i = 0; i < 0x1C; i += 2) if (m.get(films + i) == wanted) { place = m.get(films + 1 + i); if (!(m.get(0x2086) & 0x20)) program = 1; break; }
    m.put(0x261F, place); for (int i = 0; i < 3; ++i) m.put(0xFFD1 + i, m.get(0xE7AE + i));     // the gold goes along
    m.put(0xFFD0, 2); m.put(0xFFD8, 0); m.put(0xFFD9, 1); m.put(0xFFDA, 1); m.cpu.a = std::uint8_t(program); m.cpu.y = std::uint8_t(place);
    return m.jump(0x40CA, 151);
}
inline bool leave_program(Core& m) { m.push(m.cpu.a); m.put(at::video_control, m.get(at::video_control) & ~4); m.put(at::interrupt_flags, 0); m.come_back_to(0x40D2); return m.jump(0x4869, 21); }
inline bool program_left(Core& m) { m.result(m.pop()); m.cpu.x = m.get(0x40D7); m.cpu.sp = m.cpu.x; return m.done(15); }
// Its place on the disc: 64 sectors for each program, after the first two. How many sectors is in a table.
inline void find_program(Core& m, int number) {
    m.put(0x2616, number); m.cpu.y = std::uint8_t(number); const int sector = number * 0x80 + 2; m.put(0x20FC, 0); m.put(0x20FD, sector >> 8); m.put(0x20FE, sector); m.cpu.a = m.get(0x3C28 + number); m.put(0x20F8, m.cpu.a); m.spend(60);
}
inline bool program_place(Core& m) { find_program(m, m.cpu.a); return m.done(7); }
// Songs and speech are further back, behind sector $3000.
inline bool song_place(Core& m) { const int sector = (m.get(0x20FD) << 8 | m.get(0x20FE)) + 0x3002; m.put(0x20FE, sector); m.put(0x20FD, sector >> 8); m.put(0x20FC, sector >> 16); m.cpu.a = std::uint8_t(sector >> 16); return m.done(35); }
inline bool program_place_of(Core& m) { return m.jump(0x3C07, 4); }
inline bool load_program(Core& m) { m.come_back_to(0x3B30); return m.jump(0x3B55, 7); }
inline bool program_loaded(Core& m) { m.cpu.x = m.cpu.a; m.cpu.nz(m.cpu.a); return m.jump(m.cpu.a & 0x80 ? 0x3B33 : 0x3B2D, 6); }
inline bool read_program(Core& m) {
    find_program(m, m.cpu.a); m.put(0x20FF, 2); m.cpu.a = m.get(0x2021); m.push(m.cpu.a); m.put(0x20FA, m.cpu.a); m.come_back_to(0x3B67); return m.jump(0x3CFB, 45);
}
inline bool start_program(Core& m) { const int bank = m.pop(); for (int i = 0; i < 5; ++i) m.cpu.mpr[std::size_t(2 + i)] = std::uint8_t(bank + i); m.cpu.a = std::uint8_t(bank + 4); return m.jump(0x4000, 40); }

// The settings are kept with the console's saves; before a program changes they are written if they are not there yet.
inline void request_from(Core& m, int from, int to) { for (int i = 0; i < 8; ++i) m.put(to + i, m.get(from + i)); m.spend(65); }
inline bool ask_entry(Core& m, int number) { m.push(number); m.put(0x20F8, number); m.word(0x20FA, 0x78EB); m.cpu.a = 0x78; m.come_back_to(0x7935); return m.jump(0xE057, 40); }
inline bool keep_file(Core& m) { request_from(m, 0x20F8, 0x2617); m.come_back_to(0x7902); return ask_entry(m, 1); }
inline bool entry_known(Core& m) {
    if (m.cpu.a) { m.pop(); m.flag(pce::C, false); return m.done(16); }                                     // no more of them
    request_from(m, 0x2617, 0x20F8); const int name = m.word(0x20F8); bool same = true;
    for (int i = 11; i >= 0 && same; --i) { same = m.get(name + i) == m.get(0x78EB + i); m.spend(24); }
    const int number = m.pop(); if (!same) return ask_entry(m, number + 1);
    m.cpu.a = std::uint8_t(number); m.flag(pce::C, true); return m.done(20);
}
inline bool write_file(Core& m) { request_from(m, 0x2617, 0x20F8); m.come_back_to(0x7921); return m.jump(0xE051, 7); }
inline bool file_room(Core& m) { if (m.cpu.p & pce::C) return write_file(m); m.come_back_to(0x7907); return m.jump(0xE04B, 9); }
inline bool room_known(Core& m) { if (m.cpu.a) return m.done(12); if (m.word(0x20FC) < m.word(0x261B)) { m.cpu.a = 1; return m.done(30); } return write_file(m); }

// --- tables

inline constexpr std::array<Routine, 0> table{};
inline constexpr LiveRoutine live_table[] = {
    {"program wanted", 0x6E, 0x73A3, {0x7A,0xB1,0x93,0xC9,0x80,0xB0,0x04,0x44}, live<program_wanted>},
    {"program is left", 0x68, 0x40CA, {0x48,0x27,0xF3,0x64,0xF5,0x20,0x69,0x48}, live<leave_program>},
    {"program is left, end", 0x68, 0x40D5, {0x68,0xA2,0x00,0x9A,0x60,0x48,0xDA,0x5A}, live<program_left>, false, 2},
    {"file is kept", 0x6B, 0x78F9, {0x73,0xF8,0x20,0x17,0x26,0x08,0x00,0x44}, live<keep_file>, true},
    {"file, room", 0x6B, 0x7902, {0xB0,0x13,0x20,0x4B,0xE0,0xC9,0x00,0xD0}, live<file_room>, true},
    {"file, room is known", 0x6B, 0x7907, {0xC9,0x00,0xD0,0x19,0xA5,0xFC,0xCD,0x1B}, live<room_known>, true},
    {"file is written", 0x6B, 0x7917, {0x73,0x17,0x26,0xF8,0x20,0x08,0x00,0x20}, live<write_file>, true},
    {"file, entry", 0x6B, 0x7935, {0xC9,0x00,0xD0,0x17,0x73,0x17,0x26,0xF8}, live<entry_known>, true},
    {"song, place on the disc", 0xF8, 0x3B12, {0x4C,0xD1,0x3B,0x4C,0x63,0x3D,0x4C,0x81}, live<song_place>, true},
    {"song, place on the disc", 0xF8, 0x3BD1, {0xA9,0x02,0x18,0x65,0xFE,0x85,0xFE,0xA9}, live<song_place>, true},
    {"program, its place", 0xF8, 0x3B09, {0x4C,0x07,0x3C,0x4C,0xE4,0x3B,0x4C,0xF1}, live<program_place_of>, true},
    {"program is loaded", 0xF8, 0x3B2D, {0x20,0x55,0x3B,0xAA,0x10,0xFA,0x29,0x03}, live<load_program>, true},
    {"program is there", 0xF8, 0x3B30, {0xAA,0x10,0xFA,0x29,0x03,0x48,0x62,0x53}, live<program_loaded>, true},
    {"program is read", 0xF8, 0x3B55, {0x20,0x07,0x3C,0xA9,0x02,0x85,0xFF,0xA9}, live<read_program>, true},
    {"program starts", 0xF8, 0x3B6A, {0x68,0x53,0x04,0x1A,0x53,0x08,0x1A,0x53}, live<start_program>, true},
    {"program on the disc", 0xF8, 0x3C07, {0x8D,0x16,0x26,0xA8,0x85,0xFD,0x64,0xFE}, live<program_place>, true},
    {"frame interrupt begins", 0xF8, 0x3CB1, {0x48,0x43,0x80,0x48,0x62,0x53,0x80,0xA9}, live<screen_interrupt_begins>},
    {"timer interrupt begins", 0xF8, 0x3CC2, {0x48,0x43,0x80,0x48,0x62,0x53,0x80,0xA9}, live<timer_interrupt_begins>},
    {"disc interrupt begins", 0xF8, 0x3C8D, {0xDA,0xBA,0xB3,0x10,0x02,0x21,0xF0,0x0A}, live<disc_interrupt_begins>},
    {"interrupt ends", 0xF8, 0x3C88, {0x68,0x53,0x80,0x68,0x40,0xDA,0xBA,0xB3}, live<leave_card>, true},
    {"frame interrupt", 0x68, 0x40DA, {0x48,0xDA,0x5A,0xAD,0x00,0x00,0x85,0xF6}, live<screen_interrupt>, true},
    {"frame interrupt, pads", 0x68, 0x40E8, {0x20,0x6D,0x53,0x44,0x1A,0x20,0xA7,0x41}, live<after_colours>, true},
    {"frame interrupt ends", 0x68, 0x4136, {0x03,0x05,0xA5,0xF3,0x8D,0x02,0x00,0xA5}, live<screen_interrupt_ends>, true},
    {"next frame", 0x68, 0x4194, {0xAD,0x41,0x22,0x80,0x02,0xA9,0xFA,0xCD}, live<next_frame>, false, 6},
    {"frame since last", 0x68, 0x4199, {0xA9,0xFA,0xCD,0x41,0x22,0xF0,0xFB,0xAD}, live<frame_since_last>, false, 1},
    {"wait for frame", 0x68, 0x419B, {0xCD,0x41,0x22,0xF0,0xFB,0xAD,0x41,0x22}, live<wait_frame>},
    {"pass begins", 0x68, 0x40A1, {0x20,0x94,0x41,0xAD,0x33,0x26,0x9C,0x33}, live<pass_begins>},
    {"pass goes on", 0x68, 0x40A4, {0xAD,0x33,0x26,0x9C,0x33,0x26,0x8D,0x34}, live<pass_goes_on>},
    {"tasks are through", 0x68, 0x40BC, {0x20,0x63,0x48,0x2C,0x53,0x60,0x20,0xCF}, live<tasks_are_through>},
    {"masks are gone", 0x68, 0x40C2, {0x20,0xCF,0x4C,0x20,0x3C,0x5C,0x80,0xD7}, live<masks_are_gone>},
    {"figures are sorted", 0x68, 0x40C5, {0x20,0x3C,0x5C,0x80,0xD7,0x48,0x27,0xF3}, live<figures_are_sorted>},
    {"pass ends", 0x68, 0x40C8, {0x80,0xD7,0x48,0x27,0xF3,0x64,0xF5,0x20}, live<pass_begins>},
    {"run tasks", 0x68, 0x5446, {0xBA,0xCA,0xCA,0x8E,0x55,0x2B,0xAE,0x6A}, live<run_all_tasks<field_tasks>>},
    {"task has run", 0x68, 0x5458, {0xA4,0x2C,0xBE,0x44,0x26,0x80,0xF0,0x60}, live<task_has_run<field_tasks>>},
    {"rest", 0x68, 0x54C4, {0x68,0x18,0x69,0x01,0xA8,0x68,0x69,0x00}, live<rest<field_tasks>>},
    {"rest longer", 0x68, 0x54BF, {0xA6,0x2C,0x9D,0x06,0x27,0x68,0x18,0x69}, live<rest_longer<field_tasks>>},
    {"rest longer, by number", 0x68, 0x4042, {0x4C,0xBF,0x54,0x4C,0xE1,0x54,0x4C,0xB1}, live<rest_longer<field_tasks>>},
    {"rest and go on", 0x68, 0x54CC, {0xA6,0x2C,0x8F,0x2C,0x08,0x9D,0x95,0x26}, live<rest_and_go_on_at<field_tasks>>},
    {"start task", 0x68, 0x547C, {0x1A,0xF0,0xFC,0x3A,0xF0,0xF9,0x85,0x2D}, live<start_task>},
    {"start equal task", 0x68, 0x4B16, {0xBA,0xBD,0x01,0x21,0x85,0x3D,0xBD,0x02}, live<start_task_here<false>>},
    {"start task here", 0x68, 0x4B33, {0xBA,0xBD,0x01,0x21,0x85,0x3D,0xBD,0x02}, live<start_task_here<true>>},
    {"start equal task, by number", 0x68, 0x403F, {0x4C,0x16,0x4B,0x4C,0xBF,0x54,0x4C,0xE1}, live<start_task_here<false>>},
    {"start task here, by number", 0x68, 0x4060, {0x4C,0x33,0x4B,0x4C,0xE3,0x54,0x4C,0x81}, live<start_task_here<true>>},
    {"end this task", 0x68, 0x54E1, {0xA6,0x2C,0x86,0x2D,0xA0,0x26,0xB9,0x44}, live<end_this_task>},
    {"end this task, by number", 0x68, 0x4045, {0x4C,0xE1,0x54,0x4C,0xB1,0x68,0x4C,0xC7}, live<end_this_task>},
    {"end task and figure", 0x68, 0x4B56, {0xA6,0x2C,0xBD,0x8C,0x29,0x20,0x11,0x5C}, live<end_task_and_figure>},
    {"ask partner", 0x68, 0x4B61, {0xA5,0x2C,0x9D,0xFE,0x29,0xA8,0x62,0x99}, live<ask_partner>},
    {"answer and end", 0x68, 0x4B6C, {0xA9,0x01,0xA6,0x2C,0xBC,0xFE,0x29,0x99}, live<answer_and_end>},
    {"begin sprites", 0x68, 0x5C3C, {0x9C,0x16,0x22,0x64,0xF7,0x03,0x00,0xAD}, live<begin_sprites>},
    {"finish sprites", 0x68, 0x5C80, {0x78,0x20,0x7B,0x41,0xA9,0x13,0x85,0xF7}, live<finish_sprites>},
    {"call this bank", 0x68, 0x4851, {0x08,0x48,0xA5,0x3F,0x80,0x34,0x08,0x48}, live<call_bank<0>>},
    {"dynamic bank call", 0x68, 0x488B, {0xDA,0x5A,0x48,0xBA,0xBD,0x06,0x21,0x85}, live<call_bank_from_a>},
    {"back from bank", 0x68, 0x48B9, {0x48,0xDA,0xA6,0x3C,0xCA,0xBD,0x29,0x2F}, live<back_from_bank>},
    {"call card", 0xF8, 0x3CFF, {0x27,0x20,0x48,0xDA,0x5A,0xBA,0xBD,0x04}, live<call_card<false>>},
    {"call card until done", 0xF8, 0x3CFB, {0xA7,0x20,0x80,0x02,0x27,0x20,0x48,0xDA}, live<call_card<true>>},
    {"call card, by number", 0xF8, 0x3B1E, {0x4C,0xFF,0x3C,0x4C,0xFB,0x3C,0x4C,0x54}, live<call_card<false>>},
    {"call card until done, by number", 0xF8, 0x3B21, {0x4C,0xFB,0x3C,0x4C,0x54,0x3D,0x20,0x00}, live<call_card<true>>},
    {"back from card", 0xF8, 0x3D28, {0xAF,0x20,0x0B,0x48,0xA5,0x22,0x53,0x80}, live<back_from_card>, true},
    {"sound call", 0xF8, 0x3D54, {0x85,0xFF,0x62,0x53,0x80,0x20,0xD8,0xE0}, live<call_sound>},
    {"sound call, by number", 0xF8, 0x3B24, {0x4C,0x54,0x3D,0x20,0x00,0x40,0x20,0x57}, live<call_sound>},
    {"back from sound call", 0xF8, 0x3D5C, {0x48,0xA5,0x22,0x53,0x80,0x68,0x60,0x20}, live<back_from_sound>, true},
    {"call bank 69", 0x68, 0x4857, {0x08,0x48,0xA9,0x69,0x80,0x2E,0x08,0x48}, live<call_bank<0x69>>},
    {"call bank 69, by number", 0x68, 0x4003, {0x4C,0x57,0x48,0x4C,0x5D,0x48,0x4C,0x63}, live<call_bank<0x69>>},
    {"call bank 6A", 0x68, 0x485D, {0x08,0x48,0xA9,0x6A,0x80,0x28,0x08,0x48}, live<call_bank<0x6A>>},
    {"call bank 6A, by number", 0x68, 0x4006, {0x4C,0x5D,0x48,0x4C,0x63,0x48,0x4C,0x69}, live<call_bank<0x6A>>},
    {"call bank 6B", 0x68, 0x4863, {0x08,0x48,0xA9,0x6B,0x80,0x22,0x08,0x48}, live<call_bank<0x6B>>},
    {"call bank 6B, by number", 0x68, 0x4009, {0x4C,0x63,0x48,0x4C,0x69,0x48,0x4C,0x6F}, live<call_bank<0x6B>>},
    {"call bank 6C", 0x68, 0x4869, {0x08,0x48,0xA9,0x6C,0x80,0x1C,0x08,0x48}, live<call_bank<0x6C>>},
    {"call bank 6C, by number", 0x68, 0x400C, {0x4C,0x69,0x48,0x4C,0x6F,0x48,0x4C,0x75}, live<call_bank<0x6C>>},
    {"call bank 6D", 0x68, 0x486F, {0x08,0x48,0xA9,0x6D,0x80,0x16,0x08,0x48}, live<call_bank<0x6D>>},
    {"call bank 6D, by number", 0x68, 0x400F, {0x4C,0x6F,0x48,0x4C,0x75,0x48,0x4C,0x7B}, live<call_bank<0x6D>>},
    {"call bank 6E", 0x68, 0x4875, {0x08,0x48,0xA9,0x6E,0x80,0x10,0x08,0x48}, live<call_bank<0x6E>>},
    {"call bank 6E, by number", 0x68, 0x4012, {0x4C,0x75,0x48,0x4C,0x7B,0x48,0x4C,0x81}, live<call_bank<0x6E>>},
    {"call bank 6F", 0x68, 0x487B, {0x08,0x48,0xA9,0x6F,0x80,0x0A,0x08,0x48}, live<call_bank<0x6F>>},
    {"call bank 6F, by number", 0x68, 0x4015, {0x4C,0x7B,0x48,0x4C,0x81,0x48,0x4C,0x0F}, live<call_bank<0x6F>>},
    {"call bank 70", 0x68, 0x4881, {0x08,0x48,0xA9,0x70,0x80,0x04,0x08,0x48}, live<call_bank<0x70>>},
    {"call bank 70, by number", 0x68, 0x4018, {0x4C,0x81,0x48,0x4C,0x0F,0x4B,0x4C,0xFE}, live<call_bank<0x70>>},
    {"call bank 71", 0x68, 0x4887, {0x08,0x48,0xA9,0x71,0xDA,0x5A,0x48,0xBA}, live<call_bank<0x71>>},
    {"multiply", 0x68, 0x45BB, {0x85,0x00,0x84,0x01,0x62,0xA0,0x08,0x0A}, live<multiply>},
    {"multiply, by number", 0x68, 0x4075, {0x4C,0xBB,0x45,0x4C,0x81,0x40,0x4C,0x81}, live<multiply>},
    {"divide by ten", 0x68, 0x45FC, {0xA5,0x02,0xF0,0xE4,0x62,0xA2,0x18,0x06}, live<divide_by_ten<3>>},
    {"times ten", 0x68, 0x4616, {0x06,0x00,0x26,0x01,0x26,0x02,0xA5,0x02}, live<times_ten>},
    {"random byte", 0x68, 0x4A94, {0xDA,0x5A,0x20,0x1E,0x3B,0x2C,0xBA,0xE0}, live<random_byte>},
    {"random byte there", 0x68, 0x4A9C, {0x7A,0xFA,0x60,0xA5,0x73,0xF0,0x06,0x20}, live<random_byte_there>},
    {"random below", 0x68, 0x4A84, {0x5A,0x48,0x20,0x1E,0x3B,0x2C,0xBA,0xE0}, live<random_below>},
    {"random below there", 0x68, 0x4A8C, {0x7A,0x20,0xBB,0x45,0xA5,0x00,0x7A,0x60}, live<random_below_there>},
    {"random below, by number", 0x68, 0x4024, {0x4C,0x84,0x4A,0x4C,0x81,0x40,0x4C,0x81}, live<random_below>},
    {"put byte aside", 0x68, 0x456D, {0xDA,0xA6,0x8C,0xE6,0x8C,0x9D,0x94,0xEB}, live<put_byte_aside>},
    {"take byte back", 0x68, 0x4577, {0xDA,0xA6,0x8C,0xCA,0xBD,0x94,0xEB,0xC6}, live<take_byte_back>},
    {"remember data banks", 0x68, 0x4709, {0x08,0x48,0xDA,0xA5,0x3C,0xAA,0x18,0x69}, live<remember_data_banks>},
    {"data banks back", 0x68, 0x4729, {0x08,0x48,0xDA,0xA6,0x3C,0xCA,0xBD,0x29}, live<data_banks_back>},
    {"show data", 0x68, 0x4746, {0x48,0x2A,0x2A,0x2A,0x2A,0x29,0x07,0x18}, live<show_data<0x2040>>},
    {"show data there", 0x68, 0x475E, {0x48,0x2A,0x2A,0x2A,0x2A,0x29,0x07,0x18}, live<show_data<0x2F49>>},
    {"find data", 0x68, 0x4777, {0x20,0x09,0x47,0x20,0x46,0x47,0xA8,0x43}, live<find_data>},
    {"find kind", 0x68, 0x479A, {0x8D,0xA0,0x47,0x0A,0x18,0x69,0x04,0xA8}, live<find_kind>, false, 6},
    {"find entry", 0x68, 0x480D, {0x43,0x10,0x8D,0x4A,0x48,0xB1,0x43,0x18}, live<find_entry>},
    {"flag place", 0x68, 0x4AF0, {0xAA,0x4A,0x4A,0x4A,0x48,0x8A,0x29,0x07}, live<flag_place>},
    {"flag place in row", 0x68, 0x4ADE, {0x22,0x0A,0x0A,0x0A,0x0A,0x0A,0x8D,0xED}, live<flag_place_in_row>},
    {"skip texts", 0x68, 0x4582, {0x86,0x7C,0x84,0x7D,0xDA,0x5A,0xAA,0xF0}, live<skip_texts>},
    {"start inner text", 0x68, 0x5122, {0xA5,0x7D,0x20,0x6D,0x45,0xA5,0x7C,0x20}, live<start_inner_text>},
    {"end inner text", 0x68, 0x513C, {0x20,0x77,0x45,0x8D,0x57,0x2B,0x20,0x77}, live<end_inner_text>},
    {"next letter", 0x68, 0x5156, {0x43,0x08,0x48,0xA9,0x6F,0x53,0x08,0xB2}, live<next_letter>, false, 4},
    {"copy text here", 0x68, 0x516B, {0xA9,0x23,0x85,0x7E,0xA9,0x31,0x85,0x7F}, live<copy_text_here>},
    {"copy text", 0x68, 0x518B, {0xA9,0x23,0x85,0x7E,0xA9,0x31,0x85,0x7F}, live<copy_text_to_buffer>},
    {"append text", 0x68, 0x519B, {0xB2,0x7C,0xE6,0x7C,0xD0,0x02,0xE6,0x7D}, live<append_text>},
    {"write number", 0x68, 0x51AA, {0xA0,0x03,0x85,0x00,0x86,0x01,0x80,0x06}, live<write_number<true>>},
    {"write small number", 0x68, 0x51B2, {0xA0,0x03,0x85,0x00,0x64,0x01,0x64,0x02}, live<write_number<false>>},
    {"hide zeros", 0x68, 0x51CA, {0xA9,0x1F,0x80,0x02,0xA9,0x7E,0x8D,0xE7}, live<hide_zeros<0x1F>>},
    {"hide zeros too", 0x68, 0x51CE, {0xA9,0x7E,0x8D,0xE7,0x51,0xC2,0xC8,0xB1}, live<hide_zeros<0x7E>>},
    {"find text end", 0x68, 0x51F3, {0xB2,0x7E,0xD0,0xF6,0x60,0x92,0x7E,0xE6}, live<find_text_end>},
    {"append letter", 0x68, 0x51F8, {0x92,0x7E,0xE6,0x7E,0xD0,0x02,0xE6,0x7F}, live<append_letter>},
    {"figure at choice", 0x68, 0x5204, {0x5A,0x20,0x27,0x52,0x7A,0xA5,0x77,0x0A}, live<put_figure_at_choice>},
    {"choice place", 0x68, 0x5227, {0x0A,0x38,0x6D,0x51,0x32,0xA8,0xB9,0x54}, live<find_choice_place>},
    {"find cell", 0x68, 0x59AF, {0x8E,0xC8,0x59,0x8C,0xE1,0x59,0xAD,0x0D}, live<find_cell>},
    {"write two cells", 0x68, 0x59F5, {0xA9,0x02,0x8D,0xA5,0x2E,0x64,0xF7,0x03}, live<move_strip<false, false, 2>>},
    {"write row", 0x68, 0x59F7, {0x8D,0xA5,0x2E,0x64,0xF7,0x03,0x00,0xA5}, live<move_strip<false, false>>},
    {"write two cells down", 0x68, 0x5A46, {0xA9,0x02,0x8D,0xA5,0x2E,0xA9,0x05,0x85}, live<move_strip<true, false, 2>>},
    {"write column", 0x68, 0x5A48, {0x8D,0xA5,0x2E,0xA9,0x05,0x85,0xF7,0x03}, live<move_strip<true, false>>},
    {"read two cells", 0x68, 0x5AC0, {0xA9,0x02,0x8D,0xA5,0x2E,0xA9,0x01,0x85}, live<move_strip<false, true, 2>>},
    {"read row", 0x68, 0x5AC2, {0x8D,0xA5,0x2E,0xA9,0x01,0x85,0xF7,0x03}, live<move_strip<false, true>>},
    {"read two cells down", 0x68, 0x5B15, {0xA9,0x02,0x8D,0xA5,0x2E,0xA9,0x05,0x85}, live<move_strip<true, true, 2>>},
    {"read column", 0x68, 0x5B17, {0x8D,0xA5,0x2E,0xA9,0x05,0x85,0xF7,0x03}, live<move_strip<true, true>>},
    {"write words", 0x68, 0x5B93, {0xB9,0xA6,0x2E,0x8D,0x02,0x00,0xB9,0xA7}, live<move_words<false>>},
    {"read words", 0x68, 0x5BA5, {0xAD,0x02,0x00,0x99,0xA6,0x2E,0xAD,0x03}, live<move_words<true>>},
    {"find colours", 0x68, 0x5994, {0x64,0x12,0x4A,0x66,0x12,0x4A,0x66,0x12}, live<find_colours>},
    {"unpack colours", 0x68, 0x5940, {0x20,0x94,0x59,0xB2,0x10,0xA0,0x01,0x48}, live<unpack_colours>},
    {"take figure colours", 0x68, 0x57E8, {0xDA,0x5A,0xA2,0x20,0xA0,0x30,0x80,0x05}, live<take_colours<true>>},
    {"take scenery colours", 0x68, 0x57F0, {0xDA,0x5A,0x82,0xA0,0x10,0x8E,0xE6,0x57}, live<take_colours<false>>},
    {"give figure colours back", 0x68, 0x58B2, {0xDA,0x5A,0xA2,0x20,0xA0,0x30,0x80,0x05}, live<give_colours_back<true>>},
    {"give scenery colours back", 0x68, 0x58BA, {0xDA,0x5A,0x82,0xA0,0x10,0x8E,0xE6,0x57}, live<give_colours_back<false>>},
    {"load figure colours", 0x68, 0x5909, {0xB2,0x10,0x20,0xE8,0x57,0x8D,0x28,0x2F}, live<load_colours<true>>},
    {"load scenery colours", 0x68, 0x5929, {0xB2,0x10,0x20,0xF0,0x57,0x8D,0x28,0x2F}, live<load_colours<false>>},
    {"figure is gone", 0x68, 0x4B5E, {0x4C,0xE3,0x54,0xA5,0x2C,0x9D,0xFE,0x29}, live<figure_is_gone>},
    {"film: next frame", 0x68, 0x4155, {0xAD,0x41,0x22,0xCD,0x41,0x22,0xF0,0xFB}, live<film_next_frame>},
    {"film: wait for frame", 0x68, 0x4158, {0xCD,0x41,0x22,0xF0,0xFB,0x60,0x8E,0x6A}, live<film_wait_frame>},
    {"film: run tasks", 0x68, 0x4190, {0xBA,0xCA,0xCA,0x8E,0x77,0x2A,0xAE,0x52}, live<run_all_tasks<film_tasks>>},
    {"film: task has run", 0x68, 0x41A2, {0xA4,0x27,0xBE,0x32,0x26,0x80,0xF0,0x60}, live<task_has_run<film_tasks>>},
    {"film: rest longer", 0x68, 0x4209, {0xA6,0x27,0x9D,0xD6,0x26,0x68,0x18,0x69}, live<rest_longer<film_tasks>>},
    {"film: rest", 0x68, 0x420E, {0x68,0x18,0x69,0x01,0xA8,0x68,0x69,0x00}, live<rest<film_tasks>>},
    {"film: rest and go on", 0x68, 0x4216, {0xA6,0x27,0x8F,0x27,0x08,0x9D,0x77,0x26}, live<rest_and_go_on_at<film_tasks>>},
    {"film: frame interrupt", 0x68, 0x40F2, {0x48,0xDA,0x5A,0xAD,0x00,0x00,0x85,0xF6}, live<film_interrupt>, true},
    {"film: after colours", 0x68, 0x411F, {0x20,0x90,0x45,0x20,0x98,0x5E,0x20,0x4B}, live<film_after_colours>, true},
    {"film: interrupt ends", 0x68, 0x4125, {0x20,0x4B,0x41,0xEE,0x41,0x22,0xEE,0x49}, live<film_interrupt_ends>, true},
    {"film: pads", 0x68, 0x5E98, {0xA9,0x1F,0x8D,0x27,0x22,0xA9,0x01,0x8D}, live<film_pads>, true},
    {"film: pads, elsewhere", 0x68, 0x5C83, {0xA9,0x1F,0x8D,0x27,0x22,0xA9,0x01,0x8D}, live<film_pads>, true},
    {"film: sprites", 0x68, 0x5A8F, {0x9C,0x16,0x22,0xA9,0x00,0x85,0xF7,0x03}, live<film_sprites>},
    {"unpack byte", 0x68, 0x5552, {0xA9,0x00,0xD0,0x31,0x46,0x35,0x90,0x0C}, live<unpack_byte<0x5553, 0xE000>>, false, 1},
    {"unpack second byte", 0x68, 0x5627, {0xA9,0x00,0xD0,0x31,0x46,0x35,0x90,0x0C}, live<unpack_byte<0x5628, 0xE100>>, false, 1},
    {"tile heights", 0x69, 0x611B, {0xAD,0xE3,0x2F,0x20,0xFE,0x47,0xA2,0x00}, live<load_tile_heights>},
    {"save colours", 0x69, 0x6C75, {0xA9,0x36,0x8D,0x84,0x6C,0x49,0xC6,0x8D}, live<copy_colours<0x36>>},
    {"bring colours back", 0x69, 0x6C71, {0xA9,0xF0,0x80,0x02,0xA9,0x36,0x8D,0x84}, live<copy_colours<0xF0>>},
    {"details wait", 0x69, 0x7C42, {0x44,0x04,0xD0,0xAC,0x80,0xF7,0xA9,0x00}, live<details_wait>, false, -1, -1, 6},
    {"find in kind", 0x68, 0x47BE, {0x8D,0xC7,0x47,0xA9,0x05,0x20,0x9A,0x47}, live<find_in_kind>, false, 1},
    {"divide short by ten", 0x68, 0x45E4, {0xA5,0x01,0xF0,0xEA,0x62,0xA2,0x10,0x06}, live<divide_by_ten<2>>},
    {"divide byte by ten", 0x68, 0x45D2, {0x62,0xA2,0x08,0x06,0x00,0x2A,0xC9,0x0A}, live<divide_by_ten<1>>},
    {"camera plus x", 0x68, 0x4D95, {0x30,0x16,0x18,0x65,0x46,0x85,0x4C,0x62}, live<add_step<0x2046, 0x204C>>},
    {"camera plus y", 0x68, 0x4DCB, {0x30,0x0B,0x18,0x65,0x48,0x85,0x4E,0x62}, live<add_step<0x2048, 0x204E>>},
    {"figure plus x", 0x68, 0x4EB4, {0x30,0x0D,0x18,0x79,0x01,0x2D,0x85,0x5E}, live<add_step<0x2D01, 0x205E, true>>},
    {"figure plus y", 0x68, 0x4ED1, {0x30,0x0D,0x18,0x79,0x41,0x2D,0x85,0x60}, live<add_step<0x2D41, 0x2060, true>>},
    {"tiles from x", 0x68, 0x4EEE, {0xA5,0x5E,0x18,0x65,0x25,0x85,0x62,0xA5}, live<to_tiles<0x205E, 0x2025, 0x2062>>},
    {"tiles from y", 0x68, 0x4F0B, {0xA5,0x60,0x18,0x65,0x26,0x85,0x64,0xA5}, live<to_tiles<0x2060, 0x2026, 0x2064>>},
    {"x from tiles", 0x68, 0x4F28, {0xA5,0x62,0x85,0x5E,0x62,0x10,0x01,0x3A}, live<to_dots<0x2062, 0x2025, 0x205E>>},
    {"y from tiles", 0x68, 0x4F47, {0xA5,0x64,0x85,0x60,0x62,0x10,0x01,0x3A}, live<to_dots<0x2064, 0x2026, 0x2060>>},
    {"place figure", 0x68, 0x4F66, {0xBC,0x8C,0x29,0xA5,0x5E,0x99,0x01,0x2D}, live<place_figure>},
    {"write digits", 0x68, 0x51BA, {0x62,0x91,0x7E,0x80,0x07,0x20,0xFC,0x45}, live<write_digits>},
    {"show text here", 0x68, 0x500A, {0x62,0x5A,0x48,0xBA,0xBD,0x03,0x21,0x85}, live<show_text_here>},
    {"show text at once", 0x68, 0x504C, {0x62,0x8C,0x81,0x2B,0x8D,0x57,0x2B,0xBA}, live<show_text_at_once>},
    {"show buffer", 0x68, 0x5044, {0xA9,0x23,0x85,0x7C,0xA9,0x31,0x85,0x7D}, live<show_buffer>},
    {"choose place", 0x68, 0x4A76, {0x38,0x2A,0xAA,0x68,0x8D,0x82,0x4A,0x68}, live<choose_place>},
    {"skip texts there", 0x68, 0x4586, {0xDA,0x5A,0xAA,0xF0,0x14,0xA0,0xFF,0xC8}, live<skip_texts_there>},
    {"divide", 0x68, 0x45A2, {0x85,0x00,0x84,0x01,0x62,0xA0,0x08,0x06}, live<divide>},
    {"begin unpacking", 0x68, 0x553C, {0x20,0x00,0x55,0x9C,0x1D,0x55,0x82,0x9E}, live<begin_unpacking>},
};

} // namespace ed::kernel
