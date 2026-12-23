// The two mini games. Each is a program of its own, loaded over the ordinary
// one like a film, and uses the film player's tasks, objects and colours.
#pragma once
#include "live_routine.hpp"
#include "film_routines.hpp"
#include "script_routines.hpp"
#include "../rules/casino.hpp"
#include "../rules/signs.hpp"
#include <algorithm>
#include <string>

namespace ed::glue::minigame {

using directions::to_picture;

// ---------------------------------------------------------------- tasks
enum : int { task_now = 0x2027, task_next = 0x2632, first_task = 0x2652, routine_even = 0x2676, routine_odd = 0x2695, task_bank = 0x26B6, task_rest = 0x26D6, pressed = 0x222D, fading = 0xE261 };
inline constexpr int most_tasks = 32;

inline int routine_of(int task) { return (task & 1 ? routine_odd : routine_even) + task; }
// This task goes on at `address` after so many frames (0: in the next one).
inline bool rest(Machine& m, int address, int frames = 0) {
    const int task = m.get(task_now);
    if (frames) m.put(task_rest + task, frames);
    m.word(routine_of(task), address); m.cpu.x = std::uint8_t(task); m.spend(60); m.go_back();
    return true;
}
// Runs whoever is next: once a frame, in the order of the list.
inline bool run_tasks(Machine& m, int task) {
    for (; task < most_tasks; task = m.get(task_next + task)) {
        m.put(task_now, task); m.spend(40);
        if (const int left = m.get(task_rest + task)) { if (left != 0xFF) m.put(task_rest + task, left - 1); continue; }
        m.cpu.mpr[3] = m.get(task_bank + task); m.cpu.x = std::uint8_t(task);
        call(m, m.word(routine_of(task)), 0x41A2);
        return true;
    }
    m.go_back();
    return true;
}
inline bool all_tasks(Machine m) { m.put(0x2A77, m.cpu.sp - 2); return run_tasks(m, m.get(first_task)); }
inline bool other_tasks(Machine m) { return run_tasks(m, m.get(task_next + m.get(task_now))); }
inline bool task_sleeps(Machine m) { const int task = m.get(task_now); m.put(task_rest + task, m.cpu.a); m.cpu.x = std::uint8_t(task); m.cpu.pc = 0x420E; return true; }
inline bool task_yields(Machine m) {
    const int low = pce::pop(m.bus, m.cpu);
    return rest(m, (low | pce::pop(m.bus, m.cpu) << 8) + 1);
}
// The new task's number, or -1 if all are in use.
inline int new_task(Machine& m, int priority, int address) {
    int task = 0; while (task < most_tasks && m.get(0x2654 + task)) ++task;
    if (task == most_tasks) return -1;
    m.put(0x2654 + task, priority);
    int before = most_tasks, next = m.get(first_task);
    while (priority >= m.get(0x2654 + next)) { before = next; next = m.get(task_next + before); }
    m.put(task_next + before, task); m.put(task_next + task, next); m.put(0x2028, task);
    m.put(task_rest + task, 0); m.put(task_bank + task, m.cpu.mpr[3]); m.word(routine_of(task), address);
    return task;
}
inline bool task_ends(Machine& m) { m.cpu.pc = 0x422B; return true; }
inline bool frame_over(Machine m) {                              // nothing to do until the next picture
    for (int i = 0; i < 100; ++i) {
        if (m.get(0x2241) != m.cpu.a) { m.go_back(); return true; }
        m.spend(9);
        if (m.cpu.irq_sampled) break;
    }
    return true;
}

// ---------------------------------------------------------------- objects
// Up to 64 pictures made of parts; a list keeps them in order, those in front first.
enum : int { object_list = 0x2D5E, object_count = 0x2D0D, object_order = 0x2DA0, object_frame = 0x2DE2, object_look = 0x2E22, object_x = 0x2EA2, object_y = 0x2F62, object_palette = 0x2FE2,
    set_tiles = 0x2D0E, set_shapes = 0x2D2E, set_palette = 0x2D4E, parts_drawn = 0x2216 };
inline constexpr int most_objects = 64;
// The shooting gallery has them a little further on; the drawing code tells where.
inline int moved(Machine& m) { return m.word(0x5AA9) - object_list; }
inline bool known(Machine& m) { const int by = moved(m); return by == 0 || by == 0x2B; }

// Its number, or -1 if there are 64 already.
inline int add_object(Machine& m, int order) {
    const int by = moved(m);
    if (m.get(by + object_count) >= most_objects) return -1;
    int object = 0; while (m.get(by + object_order + object)) ++object;
    m.put(by + object_order + object, order);
    int before = most_objects, next = m.get(by + object_list + before);
    while (order >= m.get(by + object_order + next)) { before = next; next = m.get(by + object_list + before); }
    m.put(by + object_list + before, object); m.put(by + object_list + object, next);
    m.put(by + object_frame + object, 0); m.put(by + object_look + object, 0); m.put(by + object_palette + object, 0xFF);
    m.put(by + object_count, m.get(by + object_count) + 1); m.put(0x208E, object);
    return object;
}
inline bool new_object(Machine m) {                              // A: how far back it is
    if (!known(m)) return false;
    const int object = add_object(m, m.cpu.a);
    if (object >= 0) m.cpu.a = std::uint8_t(object);
    m.flag(pce::C, object < 0); m.spend(180); m.go_back();
    return true;
}
inline void remove_object(Machine& m, int object) {
    if (object == 0xFF) return;
    const int by = moved(m);
    int before = most_objects; while (m.get(by + object_list + before) != object) { before = m.get(by + object_list + before); if (before & 0x80) return; }
    m.put(0x208E, object); m.put(by + object_order + object, 0); m.put(by + object_list + before, m.get(by + object_list + object)); m.put(by + object_count, m.get(by + object_count) - 1);
}
inline bool object_away(Machine m) { if (!known(m)) return false; remove_object(m, m.cpu.a); m.spend(100); m.go_back(); return true; }

// Makes sprites of them all. A shape is a number of parts and a palette, then for
// each part its place (y, x), picture and look.
inline bool draw_objects(Machine m) {
    if (!m.bus.vdc.enabled || !known(m)) return false;
    const int by = moved(m);
    int at = 0x7F00, drawn = 0; const auto sprite = [&](int value) { to_picture(m, at++, std::uint16_t(value)); };
    const auto signed_byte = [&](int from) { return int(std::int8_t(m.get(from))); };
    const auto draw = [&](int object) {
        const int look = m.get(by + object_look + object), set = look & 15, own_palette = m.get(by + object_palette + object);
        if (look & 0x10) return true;                            // hidden
        const int x = m.get(by + object_x + object) | m.get(0x2EE2 + by + object) << 8, y = m.get(by + object_y + object) | m.get(0x2FA2 + by + object) << 8;
        const int entry = (m.get(by + set_shapes + set) | m.get(0x2D3E + by + set) << 8) + m.get(by + object_frame + object) * 2, tiles = m.get(by + set_tiles + set) | m.get(0x2D1E + by + set) << 8;
        for (int part = m.word(entry); const int count = m.get(part);) {          // several shapes on top of each other, a zero at the end
            const int palette = ((own_palette == 0xFF ? m.get(part + 1) : own_palette) & 15) + m.get(by + set_palette + set);
            part += 2;
            for (int i = 0; i < count; ++i, part += 4) {
                const int top = (y + 64 + signed_byte(part)) & 0xFFFF, left = (x + 32 + signed_byte(part + 1)) & 0xFFFF;
                if (top >= 0x130 || left >= 0x120) continue;
                sprite(top); sprite(left); sprite(m.get(part + 2) * 2 + tiles); sprite(((palette & 0xFF) | (look & 0x80)) | m.get(part + 3) << 8);
                if (++drawn == most_objects) return false;
            }
        }
        return true;
    };
    for (int object = m.get(by + object_list + most_objects); object < most_objects; object = m.get(by + object_list + object)) if (!draw(object)) break;
    m.put(parts_drawn, drawn);
    for (int i = drawn; i < most_objects; ++i) for (int k = 0; k < 4; ++k) sprite(0);
    m.put(0x20F7, 2); m.video(0, 2); m.spend(3000);
    m.cpu.pc = 0x5ACC;                                           // tells the graphics chip
    return true;
}

// ---------------------------------------------------------------- signs and sound
// Line `text` of the program's messages at a column and row of the screen, with
// tiles from page `place` of a list on.
inline bool write_sign(Machine& m, int place, int text, int column, int row, int blocks) {
    int from = m.word(0x6B80 + text * 2); std::string line;
    while (const auto c = m.get(from++)) { line += char(c); if (line.size() > 60) return false; }
    Sign sign; const SignFont font{[&](std::uint8_t c) { return m.get(0x714C + c - 0x20); }, [&](std::uint8_t c, int y) { return m.get(0x6D8C + (c - 0x20) * letter_rows + y); }};
    if (!paint_sign(sign, line, font)) return false;
    const int page = m.get(0xE672 + place);
    for (int i = 0; i < blocks; ++i) for (int k = 0; k < 4; ++k) to_picture(m, (row + k / 2) * 64 + column + i * 2 + k % 2, std::uint16_t(0xF000 | ((page << 4) + i * 4 + k)));
    int at = page << 8;
    for (int block = 0; block < sign_width / 16; ++block) for (int k = 0; k < 4; ++k) {       // a block is four tiles; the paper is colour 14, letters 15
        for (int y = 0; y < 8; ++y) to_picture(m, at++, std::uint16_t(0xFF00 | sign.rows[std::size_t(k / 2 * 8 + y)][std::size_t(block * 2 + k % 2)]));
        for (int y = 0; y < 8; ++y) to_picture(m, at++, 0xFFFF);
    }
    m.put(0x20F7, 2); m.video(0, 2); m.spend(3000);
    return true;
}
inline bool sign_command(Machine m) { if (!write_sign(m, m.cpu.x, m.cpu.y, m.get(0x2011), m.get(0x2010), m.get(0x2012))) return false; m.go_back(); return true; }
// Plays sound A; the task goes on at `back`.
template <int routine> bool play_sound(Machine& m, int number, int back) { m.cpu.a = std::uint8_t(number); call(m, routine, back); return true; }

// The gold is a copy in this program's own memory.
enum : int { gold_at = 0xFFD1 };
inline std::uint32_t gold(Machine& m) { return std::uint32_t(m.word(gold_at) | m.get(gold_at + 2) << 16); }
inline void set_gold(Machine& m, std::uint32_t value) { for (int i = 0; i < 3; ++i) m.put(gold_at + i, int(value >> 8 * i)); }

// Eight digits; zeros in front are left empty.
struct Digits { int kept, place, tiles, zero, blank; };          // where the digits are remembered, on the map, and in the pictures
inline void show_gold(Machine& m, const Digits& d) {
    auto value = gold(m); const int base = m.get(d.tiles) << 4;
    for (int i = 0; i < 8; ++i, value /= 10) m.put(d.kept + i, int(value % 10));
    bool seen = false;
    for (int i = 7; i >= 0; --i) { const int digit = m.get(d.kept + i); seen |= digit != 0; to_picture(m, d.place + 7 - i, std::uint16_t(base + (seen ? d.zero + digit : d.blank))); }
    m.put(0x20F7, 2); m.video(0, 2); m.spend(2000);
}
// The goal is at `goal` in the program's own code. False if the most is reached.
inline bool set_goal(Machine& m, int goal, std::uint32_t prize) {
    const auto then = gold(m) + prize;
    if (then > most_gold) { set_gold(m, most_gold); return false; }
    for (int i = 0; i < 3; ++i) m.put(goal + i, int(then >> 8 * i));
    return true;
}
inline bool count_to_goal(Machine& m, int at) {                  // a hundred at a time; true at the end
    const auto goal = std::uint32_t(m.word(at) | m.get(at + 2) << 16), now = (gold(m) + 100) & most_gold;
    set_gold(m, std::min(now, goal));
    return now >= goal;
}

// ---------------------------------------------------------------- the slot machine
namespace slot {
// `stopping` counts the reels stopped so far, $FF when all of them stand still.
// Objects: the lever, then the three buttons.
enum : int { stopping = 0x2CF6, reel_tasks = 0x2CF7, prize_now = 0x2CFA, buttons = 0x2D07, standing = 0x2D0B, leave_game = 0xE682,
    reel_number = 0x26F6, reel_object = 0x28F6, reel_time = 0x27D6, reel_wanted = 0x2736, reel_waits = 0x2776, reel_waits_high = 0x2796, reel_passed = 0x27B6 };
enum Message { press_to_start, stop_the_reels, first_prize, no_prize = 7, no_gold_left };
enum Sound { reel_stopped, coin = 2, reels_start, first_prize_sound };

constexpr auto sound = play_sound<0x7341>;
inline bool message(Machine& m, int number) {
    for (int line = 0; line < 3; ++line) if (!write_sign(m, line, 0x16 + number * 3 + line, 7, 4 + line * 2, 9)) return false;
    return true;
}
inline bool message_command(Machine m) { if (!message(m, m.cpu.a)) return false; m.go_back(); return true; }
inline void show_gold(Machine& m) { minigame::show_gold(m, {0x63A8, 0x8F, 0xE675, 0xF0, 0x21}); }
inline bool show_gold_command(Machine m) { show_gold(m); m.go_back(); return true; }
inline void press(Machine& m, int button, int change) { const int object = m.get(buttons + button); m.put(object_frame + object, m.get(object_frame + object) + change); }

// Waiting for a player.
inline bool idle(Machine m) {
    const int keys = m.get(pressed);
    if (keys & 1) return sound(m, reels_start, 0x5FB9);
    if (keys & 2) { m.cpu.pc = 0x6076; return true; }            // leaves the game
    return rest(m, 0x5FA4);
}
inline bool start(Machine m) {
    set_gold(m, gold(m) - slot_price);                           // with less than that the original goes below zero, too
    show_gold(m);
    m.put(stopping, 0);
    Random random{m.get(0x2249), m.get(0x224A), m.get(0x224B)};
    const auto prize = spin(random); m.put(prize_now, prize);
    const auto faces = faces_for(prize, random, prize == 5 ? m.get(0x00FF) : 0);
    m.put(0x2249, random.low); m.put(0x224A, random.high);
    for (int i = 0; i < 3; ++i) m.put(reel_wanted + m.get(reel_tasks + i), faces.reel[i]);
    if (!message(m, stop_the_reels)) return false;
    press(m, 0, 1);
    return rest(m, 0x5FD8, 5);
}
inline bool wait_for_stop(Machine m) { return m.get(pressed) & 1 ? (m.put(stopping, m.get(stopping) + 1), sound(m, reel_stopped, 0x5FF0)) : rest(m, 0x5FE1); }
inline bool lever_back(Machine m) { press(m, 0, -1); return rest(m, 0x5FE1); }
inline bool button_pressed(Machine m) {
    const int reel = m.get(stopping); press(m, reel, 1);
    return rest(m, reel == 3 ? 0x6001 : 0x5FE1);
}
inline bool all_stopped(Machine m) {
    if (m.get(stopping) != 0xFF) return rest(m, 0x6001);
    const int prize = m.get(prize_now);
    if (!message(m, first_prize + prize)) return false;
    pce::push(m.bus, m.cpu, std::uint8_t(prize));
    return sound(m, first_prize_sound + prize, 0x601A);
}
inline bool celebrate(Machine m) { const int prize = pce::pop(m.bus, m.cpu); return rest(m, 0x6022, m.get(0x6141 + prize)); }
// The gold is counted up a hundred at a time.
inline constexpr int goal = 0x60A4;
inline bool pay_out(Machine m) {
    const auto prize = m.get(prize_now);
    return prize < slot_prizes.size() && set_goal(m, goal, slot_prizes[prize].gold) ? rest(m, 0x602A) : sound(m, coin, 0x603E);
}
inline bool count_up(Machine m) { const bool all = count_to_goal(m, goal); return sound(m, coin, all ? 0x603E : 0x6034); }
inline bool counted(Machine m) { show_gold(m); return rest(m, 0x602A); }
inline bool paid_out(Machine m) {
    show_gold(m);
    if (gold(m) < slot_price) { if (!message(m, no_gold_left)) return false; return rest(m, 0x605D, 180); }
    if (!message(m, press_to_start)) return false;
    for (int i = 1; i < 4; ++i) press(m, i, -1);
    m.put(standing, 0);
    return rest(m, 0x5FA4);
}

// A reel. All of them turn at the same speed, a face every fourth frame.
inline void next_face(Machine& m, int task) { const int object = m.get(reel_object + task), face = (m.get(object_palette + object) + 1) & 7; m.put(object_palette + object, face); m.put(object_frame + object, face); }
inline bool slow_down(Machine& m, int task) {                    // the waits get longer from face to face
    const int wait = m.get((m.get(reel_waits + task) | m.get(reel_waits_high + task) << 8) + m.get(reel_passed + task));
    if (wait) return rest(m, 0x61EE, wait);
    m.put(standing, m.get(standing) | 4 >> m.get(reel_number + task));
    return rest(m, 0x621A);
}
inline bool reel_rests(Machine m) {
    if (!m.get(leave_game)) return rest(m, 0x622C);
    if (m.get(stopping)) return rest(m, 0x6174);
    m.put(reel_time + m.get(task_now), 0);
    return rest(m, 0x6189);
}
inline bool reel_turns(Machine m) {
    const int task = m.get(task_now);
    if (m.get(reel_number + task) + 1 != m.get(stopping)) {
        const int time = m.get(reel_time + task) + 0x40; m.put(reel_time + task, time);
        if (time > 0xFF) next_face(m, task);
        return rest(m, 0x6189);
    }
    const int waits = m.word(0x623E + 2 * faces_to_go(m.get(reel_wanted + task), m.get(object_palette + m.get(reel_object + task))));
    m.put(reel_waits + task, waits); m.put(reel_waits_high + task, waits >> 8); m.put(reel_passed + task, 0);
    return slow_down(m, task);
}
inline bool reel_slows(Machine m) { const int task = m.get(task_now); next_face(m, task); m.put(reel_passed + task, m.get(reel_passed + task) + 1); return slow_down(m, task); }
inline bool reel_stands(Machine m) {                             // until all three do
    if (m.get(standing) != 7) return rest(m, 0x621A);
    m.put(stopping, 0xFF);
    return rest(m, 0x6174);
}
inline bool reel_leaves(Machine m) {
    if (m.get(fading)) return rest(m, 0x622C);
    remove_object(m, m.get(reel_object + m.get(task_now))); return task_ends(m);
}
} // namespace slot

// ---------------------------------------------------------------- the shooting gallery
namespace shooting {
using namespace gallery;
// `state` is 0 while aiming, 1 while a cork is on its way, $FF at the end.
// Tasks: this one for the gun, one per target, and one for each shot and each figure that falls.
enum : int { state = 0x2CDF, gun = 0x2CE0, needle = 0x2CE1, shots_left = 0x2CE2, swing = 0x2CDE, power = 0x2CDD, choosing = 0xE683, leave_game = 0xE682, held = 0x2228,
    condition = 0x2CE3 /* of each object: 1 can be hit, 2 has been hit */, struck = 0x2D28, times = 0x2D2D, prize_now = 0x2D35, fallen = 0x2D36,
    own_number = 0x26F6, own_timer = 0x2716, own_kind = 0x2736, own_object = 0x28F6,
    frame = 0x2E0D, look = 0x2E4D, x_rest = 0x2E8D, x_at = 0x2ECD, y_rest = 0x2F4D, y_at = 0x2F8D, palette = 0x300D };
enum Sound { choice_moves = 2, chosen, shot, target_hit, power_starts, question };
constexpr auto sound = play_sound<0x773F>;
inline bool over(Machine& m) { return m.get(state) == 0xFF; }
inline int mine(Machine& m) { return m.get(own_object + m.get(task_now)); }
inline void show_gold(Machine& m) { minigame::show_gold(m, {0x64CB, 0x1B * 64 + 0x17, 0xE672, 0x70, 0x60}); }
inline bool show_gold_command(Machine m) { show_gold(m); m.go_back(); return true; }
// Each kind is seen from the front, from both sides and falling.
constexpr int figure_from_front(int kind) { return kind * 4 + 0x23; }
constexpr int figure_walking(int kind, bool to_the_left) { return kind * 4 + (to_the_left ? 3 : 0x23); }
inline bool draw_new(Machine& m, int order, int x, int y, int picture, int colours, int looks) {
    const int object = add_object(m, order); if (object < 0) return false;
    m.put(own_object + m.get(task_now), object);
    m.put(look + object, looks); m.put(x_at + object, x); m.put(y_at + object, y); m.put(palette + object, colours); m.put(frame + object, picture); m.put(condition + object, 0);
    return true;
}
inline bool room_for(Machine& m, int objects) { return m.get(moved(m) + object_count) + objects <= most_objects; }

inline bool aim(Machine m) {
    if (over(m)) { remove_object(m, mine(m)); remove_object(m, m.get(needle)); return task_ends(m); }
    if (m.get(pressed) & 1 && !m.get(state)) { if (new_task(m, 0x10, 0x66FD) < 0) return false; m.put(state, 1); }
    const int keys = m.get(held);
    if (keys & 0xA0 && !m.get(state)) {
        const int object = mine(m), x = (m.get(x_at + object) + (keys & 0x20 ? 1 : -1)) & 0xFF;
        if (x >= leftmost && x <= rightmost) m.put(x_at + object, x);
    }
    return rest(m, 0x61FD);
}

// Targets 0 to 3 are on the lower shelf and go right, the others go left and more slowly.
inline bool target_moves(Machine& m, int task, int object) {     // true at the end of the shelf, where it starts again
    const int part = m.get(x_rest + object) + target_speed; m.put(x_rest + object, part);
    const bool to_the_left = m.get(own_number + task) & 4;
    const int x = (m.get(x_at + object) + (to_the_left ? 0xFF : 0) + (part >> 8)) & 0xFF, end = to_the_left ? 0 : lane;
    m.put(x_at + object, x == end ? lane - end : x);
    return x == end;
}
inline bool hidden_target(Machine& m) {                          // comes back as somebody else
    const int task = m.get(task_now), object = mine(m);
    if (!target_moves(m, task, object)) return rest(m, 0x639C);
    m.put(condition + object, 1);
    Random random{m.get(0x2249), m.get(0x224A), m.get(0x224B)}; const int kind = random.byte() & 7; m.put(0x2249, random.low); m.put(0x224A, random.high);
    m.put(own_kind + task, kind); m.put(palette + object, kind); m.put(frame + object, figure_walking(kind, m.get(own_number + task) & 4));
    m.put(look + object, m.get(look + object) & 0xEF);
    return rest(m, 0x62D1);
}
inline bool hidden_target_goes_on(Machine m) { return hidden_target(m); }
inline bool target(Machine m) {
    if (over(m)) return task_ends(m);
    const int task = m.get(task_now), object = mine(m);
    if (!(m.get(condition + object) & 2)) { target_moves(m, task, object); return rest(m, 0x62D1); }
    const int falling = new_task(m, 0x10, 0x63E5); if (falling < 0) return false;
    m.put(own_number + falling, task);
    return sound(m, target_hit, 0x6346);
}
inline bool target_vanishes(Machine m) {
    const int object = mine(m); m.put(condition + object, 0); m.put(look + object, m.get(look + object) | 0x10);
    return hidden_target(m);
}

// The figure turns, falls down and joins the others at the side.
inline bool figure_falls(Machine m) {
    if (!room_for(m, 1)) return false;
    const int from = m.get(own_object + m.get(own_number + m.get(task_now)));
    m.put(fallen, m.get(fallen) + 1);
    draw_new(m, 0x12, m.get(x_at + from), m.get(y_at + from), m.get(frame + from) + 1, m.get(palette + from), 0x80);
    return rest(m, 0x642A, 4);
}
template <int next> bool figure_turns(Machine m) { const int object = mine(m); m.put(frame + object, m.get(frame + object) + 1); return rest(m, next, 4); }
inline bool figure_turned(Machine m) { const int object = mine(m); m.put(frame + object, m.get(frame + object) - 3); m.put(own_timer + m.get(task_now), fall); return rest(m, 0x645C); }
inline bool figure_sinks(Machine m) {
    if (over(m)) return task_ends(m);
    const int task = m.get(task_now), object = mine(m), left = m.get(own_timer + task) - 1;
    m.put(y_at + object, m.get(y_at + object) + 1); m.put(own_timer + task, left);
    if (left) return rest(m, 0x645C);
    const int place = m.get(fallen); m.put(x_at + object, m.get(0x64A7 + place)); m.put(y_at + object, m.get(0x64AD + place));
    m.put(frame + object, figure_from_front(m.get(palette + object)));
    return rest(m, 0x6497);
}
inline bool figure_stays(Machine m) { if (m.get(fallen)) return rest(m, 0x6497); remove_object(m, mine(m)); return task_ends(m); }

// A shot: first the needle for the direction, then the bar for the power, then the cork flies.
inline bool shot_begins(Machine m) { if (new_task(m, 0x10, 0x6A01) < 0) return false; m.put(choosing, 1); return rest(m, 0x6712); }
inline bool shot_chosen(Machine m) { return m.get(choosing) ? rest(m, 0x6712) : sound(m, shot, 0x671C); }
inline bool cork_starts(Machine m) {
    const int from = m.get(gun);
    return room_for(m, 1) && draw_new(m, 0x0F, m.get(x_at + from), m.get(y_at + from), 1, 8, 0x80) && rest(m, 0x674D);
}
inline bool cork_flies(Machine m) {
    const int cork = mine(m); int hit = -1; bool on = false;
    // Its speeds are tables of steps for each mark of the needle and of the bar.
    const int x = m.word(0x6B1D + m.get(swing) * 2 % 256) + m.get(x_rest + cork); m.put(x_rest + cork, x); const int x_now = (x >> 8) + m.get(x_at + cork) & 0xFF;
    if (x_now >= 8 && x_now < 0xA8) {
        m.put(x_at + cork, x_now); m.put(0x2000, x_now);
        const int y = m.word(0x6AFD + m.get(power) * 2) + m.get(y_rest + cork); m.put(y_rest + cork, y); const int y_now = (y >> 8) + m.get(y_at + cork) & 0xFF;
        if (y_now >= 0x20) {
            m.put(y_at + cork, y_now); m.put(0x2001, y_now); on = true;
            const int list = moved(m) + object_list;
            for (int object = m.get(list + most_objects); object < most_objects && hit < 0; object = m.get(list + object))
                if (m.get(condition + object) & 1 && hits(x_now, y_now, m.get(x_at + object), m.get(y_at + object))) hit = object;
            if (hit >= 0) m.put(condition + hit, m.get(condition + hit) | 2);
        }
    }
    m.put(0x201E, hit >= 0); m.spend(400);
    if (on && hit < 0) return rest(m, 0x674D);
    const int left = m.get(shots_left); m.put(struck + shots - left, hit >= 0 ? m.get(palette + hit) : missed);
    m.put(x_at + m.get(needle), 0xD0); remove_object(m, cork); m.put(shots_left, left - 1);
    if (left != 1) { m.put(state, 0); return task_ends(m); }
    return rest(m, 0x6784, 30);
}
// The needle goes to and fro over twelve marks; bit 7: on the way back.
inline bool needle_begins(Machine m) { m.put(power, 0); m.put(swing, 0); m.put(own_timer + m.get(task_now), 7); return rest(m, 0x6A11); }
inline void light(Machine& m, int mark, int colour) { m.word(0x3400 + 32 + mark * 2, colour); m.put(0xE262, 1); }
inline void keep_colours(Machine& m) { if (const auto e = routines::film_copy_colours<true>(directions::game(m), {}, {})) for (const auto& w : e->writes) directions::game(m)[w.address] = w.value; }
inline bool empty_bar(Machine& m) {
    for (int mark = 2; mark < 15; ++mark) light(m, mark, 0);
    m.put(own_number + m.get(task_now), 2); keep_colours(m); m.spend(1500);
    return sound(m, power_starts, 0x6A6B);
}
inline bool needle_swings(Machine m) {
    const int task = m.get(task_now); int mark = m.get(own_timer + task);
    if (m.get(pressed) & 1) { m.put(swing, mark); return empty_bar(m); }
    const int time = m.get(own_kind + task) + needle_step; m.put(own_kind + task, time);
    if (time > 0xFF) return rest(m, 0x6A11);
    if (!(mark & 0x80)) { if (++mark == 12) mark |= 0x80; } else if (--mark == 0x80) mark = 0;
    m.put(own_timer + task, mark); m.put(x_at + m.get(needle), m.get(0x6AD7 + (mark & 0x7F)));
    return rest(m, 0x6A11);
}
inline bool bar_goes_on(Machine m) {
    const int task = m.get(task_now), mark = m.get(own_number + task);
    if (m.get(pressed) & 1) { m.put(power, mark); m.put(choosing, 0); return task_ends(m); }
    const int time = m.get(own_kind + task) + power_step; m.put(own_kind + task, time);
    if (time > 0xFF) return rest(m, 0x6A6E);
    light(m, mark, m.word(0x6B37 + mark * 2)); keep_colours(m); m.put(own_number + task, mark + 1); m.spend(1500);
    return mark + 1 == 16 ? empty_bar(m) : rest(m, 0x6A6E);
}

// The result: two lines of text at the side.
inline void write_line(Machine& m, int row, int& from) {         // up to an $FF
    const int base = m.get(0xE672) << 4;
    for (int at = row * 64 + 3;; ++at) { const int letter = m.get(from++); if (letter == 0xFF) return; to_picture(m, at, std::uint16_t(base + (letter + 0x40 & 0xFF))); }
}
inline void fill_line(Machine& m, int row, int tile) { const int base = m.get(0xE672) << 4; for (int i = 0; i < 18; ++i) to_picture(m, row * 64 + 3 + i, std::uint16_t(base + tile)); }
inline void picture_done(Machine& m) { m.put(0x20F7, 2); m.video(0, 2); m.spend(1500); }
inline bool last_shot_over(Machine m) {
    for (int kind = 1; kind <= kinds; ++kind) m.put(times + kind, 0);        // kind 0 is only cleared for a new game, as in the original
    int misses = 0;
    for (int i = 0; i < shots; ++i) { const int kind = m.get(struck + i); if (kind == missed) ++misses; else m.put(times + kind, m.get(times + kind) + 1); }
    std::array<std::uint8_t, kinds> count; for (int i = 0; i < kinds; ++i) count[std::size_t(i)] = m.get(times + i);
    const int prize = prize_for(count, misses); m.put(prize_now, prize);
    int from = m.word(0x6CED + prize * 2); write_line(m, 0x10, from); fill_line(m, 0x11, 0x60); write_line(m, 0x12, from); picture_done(m);
    return sound(m, m.get(0x689B + prize), 0x6793);
}
inline bool result_shown(Machine m) { return rest(m, 0x6798, 90); }
inline bool paid_out(Machine& m) {
    if (gold(m) < price) { m.put(leave_game, 0); m.put(state, 0xFF); return task_ends(m); }
    return rest(m, 0x67CE, 30);
}
inline constexpr int goal = 0x6B55;
inline bool pay_out(Machine m) {
    const int prize = m.get(prize_now);
    return prize != nothing && set_goal(m, goal, prizes[std::size_t(prize)]) ? rest(m, 0x67A0) : paid_out(m);
}
inline bool count_up(Machine m) { const bool all = count_to_goal(m, goal); return sound(m, choice_moves, all ? 0x67B4 : 0x67AA); }
inline bool counted(Machine m) { show_gold(m); return rest(m, 0x67A0); }
inline bool all_counted(Machine m) { show_gold(m); return paid_out(m); }
inline bool result_gone(Machine m) { for (int row = 0x10; row < 0x13; ++row) fill_line(m, row, 1); picture_done(m); return rest(m, 0x67D6, 10); }

// Once more?
inline bool ask_again(Machine m) {
    if (!room_for(m, 2)) return false;
    const int task = m.get(task_now); draw_new(m, 0x10, 0x20, 0x70, 0, 0, 0x81); const int text = mine(m);
    draw_new(m, 0x0F, 0x40, 0x88, 1, 0, 0x81); m.put(own_number + task, mine(m)); m.put(own_object + task, text); m.put(own_timer + task, 0);
    return sound(m, question, 0x6830);
}
inline bool answer(Machine m) {
    const int keys = m.get(pressed);
    return keys & 9 ? sound(m, chosen, 0x685E) : keys & 0xA0 ? sound(m, choice_moves, 0x6843) : rest(m, 0x6833);
}
inline bool answer_moves(Machine m) {
    const int task = m.get(task_now), choice = m.get(own_timer + task) ^ 1; m.put(own_timer + task, choice);
    m.put(x_at + m.get(own_number + task), m.get(0x6899 + choice));
    return rest(m, 0x6833);
}
inline bool answered(Machine m) {
    if (!m.get(own_timer + m.get(task_now))) return sound(m, chosen, 0x686A);
    m.put(leave_game, 0); m.put(state, 0xFF);
    return task_ends(m);
}
inline bool play_again(Machine m) {
    set_gold(m, gold(m) - price); show_gold(m);
    for (int i = 0; i < shots; ++i) m.put(struck + i, 0);
    for (int i = 0; i < kinds; ++i) m.put(times + i, 0);
    m.put(fallen, 0);
    remove_object(m, m.get(own_number + m.get(task_now))); remove_object(m, mine(m));
    m.put(shots_left, shots); m.put(state, 0);
    return task_ends(m);
}
} // namespace shooting

inline constexpr auto shared_table = std::to_array<LiveRoutine>({
    {"games: all tasks",     0x68, 0x4190, {0xBA,0xCA,0xCA,0x8E,0x77,0x2A,0xAE,0x52}, all_tasks},
    {"games: other tasks",   0x68, 0x41A2, {0xA4,0x27,0xBE,0x32,0x26,0x80,0xF0,0x60}, other_tasks},
    {"games: sleep",         0x68, 0x4209, {0xA6,0x27,0x9D,0xD6,0x26,0x68,0x18,0x69}, task_sleeps},
    {"games: give way",      0x68, 0x420E, {0x68,0x18,0x69,0x01,0xA8,0x68,0x69,0x00}, task_yields},
    {"games: frame over",    0x68, 0x4158, {0xCD,0x41,0x22,0xF0,0xFB,0x60,0x8E,0x6A}, frame_over},
    {"games: new object",    0x68, 0x5A2A, {0xDA,0x5A,0xAE,0x0D,0x2D,0xE0,0x40,0xB0}, new_object},
    {"games: object away",   0x68, 0x5A69, {0xC9,0xFF,0xF0,0x21,0xDA,0x5A,0x85,0x8E}, object_away},
    {"games: draw objects",  0x68, 0x5A8F, {0x9C,0x16,0x22,0xA9,0x00,0x85,0xF7,0x03}, draw_objects},
    {"games: sign",          0x69, 0x68CB, {0x9C,0xA2,0x30,0x5A,0xDA,0x64,0x00,0x20}, sign_command},
});
inline constexpr auto slot_table = std::to_array<LiveRoutine>({
    {"slot: message",        0x68, 0x5E03, {0x85,0x00,0x0A,0x18,0x65,0x00,0x18,0x69}, slot::message_command},
    {"slot: show gold",      0x69, 0x63B1, {0x20,0xB8,0x63,0x20,0xFB,0x63,0x60,0xAD}, slot::show_gold_command},
    {"slot: idle",           0x68, 0x5FA4, {0xAD,0x2D,0x22,0x89,0x01,0xD0,0x09,0x89}, slot::idle},
    {"slot: start",          0x68, 0x5FB9, {0x20,0x63,0x64,0x20,0xB1,0x63,0x9C,0xF6}, slot::start},
    {"slot: lever back",     0x68, 0x5FD8, {0xAE,0x07,0x2D,0xDE,0xE2,0x2D,0x20,0x0E}, slot::lever_back},
    {"slot: wait for stop",  0x68, 0x5FE1, {0xAD,0x2D,0x22,0x89,0x01,0xF0,0xF6,0xEE}, slot::wait_for_stop},
    {"slot: button",         0x68, 0x5FF0, {0xAD,0xF6,0x2C,0xA8,0xBE,0x07,0x2D,0xFE}, slot::button_pressed},
    {"slot: all stopped",    0x69, 0x6001, {0xAD,0xF6,0x2C,0xC9,0xFF,0xD0,0xF6,0xAD}, slot::all_stopped},
    {"slot: celebrate",      0x69, 0x601A, {0x68,0xAA,0xBD,0x41,0x61,0x20,0x09,0x42}, slot::celebrate},
    {"slot: pay out",        0x69, 0x6022, {0x20,0xA7,0x60,0xB0,0x12,0x20,0x0E,0x42}, slot::pay_out},
    {"slot: count up",       0x69, 0x602A, {0x20,0xDF,0x60,0xB0,0x0A,0xA9,0x02,0x20}, slot::count_up},
    {"slot: counted",        0x69, 0x6034, {0x20,0xB1,0x63,0x80,0xEE,0xA9,0x02,0x20}, slot::counted},
    {"slot: paid out",       0x69, 0x603E, {0x20,0xB1,0x63,0xAD,0xD1,0xFF,0xC9,0x64}, slot::paid_out},
    {"slot: reel rests",     0x69, 0x6174, {0xAD,0x82,0xE6,0xD0,0x03,0x4C,0x29,0x62}, slot::reel_rests},
    {"slot: reel turns",     0x69, 0x6189, {0xA6,0x27,0xBD,0xF6,0x26,0x1A,0xCD,0xF6}, slot::reel_turns},
    {"slot: reel slows",     0x69, 0x61EE, {0xA6,0x27,0xBC,0xF6,0x28,0xB9,0xE2,0x2F}, slot::reel_slows},
    {"slot: reel stands",    0x69, 0x621A, {0xAD,0x0B,0x2D,0xC9,0x07,0xD0,0xF6,0xA9}, slot::reel_stands},
    {"slot: reel leaves",    0x69, 0x622C, {0xAD,0x61,0xE2,0xD0,0xF8,0xA6,0x27,0xBD}, slot::reel_leaves},
});

inline constexpr auto shooting_table = std::to_array<LiveRoutine>({
    {"games: new object",    0x68, 0x5A2A, {0xDA,0x5A,0xAE,0x38,0x2D,0xE0,0x40,0xB0}, new_object},
    {"shooting: gold",          0x69, 0x64D4, {0x20,0xE6,0x64,0xA9,0x17,0x85,0x00,0xA9}, shooting::show_gold_command},
    {"shooting: aim",           0x69, 0x61FD, {0xAD,0xDF,0x2C,0xC9,0xFF,0xF0,0x46,0xAD}, shooting::aim},
    {"shooting: target",        0x69, 0x62D1, {0xAD,0xDF,0x2C,0xC9,0xFF,0xD0,0x03,0x4C}, shooting::target},
    {"shooting: target vanishes", 0x69, 0x6346, {0xA6,0x27,0xBC,0xF6,0x28,0x62,0x99,0xE3}, shooting::target_vanishes},
    {"shooting: hidden target", 0x69, 0x639C, {0xA6,0x27,0xBC,0xF6,0x28,0x80,0xB4,0xA6}, shooting::hidden_target_goes_on},
    {"shooting: figure falls",  0x69, 0x63E5, {0xEE,0x36,0x2D,0xA9,0x12,0x20,0x2A,0x5A}, shooting::figure_falls},
    {"shooting: figure turns",  0x69, 0x642A, {0xA4,0x27,0xBE,0xF6,0x28,0xFE,0x0D,0x2E}, shooting::figure_turns<0x6437>},
    {"shooting: figure turns on", 0x69, 0x6437, {0xA4,0x27,0xBE,0xF6,0x28,0xFE,0x0D,0x2E}, shooting::figure_turns<0x6444>},
    {"shooting: figure turned", 0x69, 0x6444, {0xA4,0x27,0xBE,0xF6,0x28,0xBD,0x0D,0x2E}, shooting::figure_turned},
    {"shooting: figure sinks",  0x69, 0x645C, {0xAD,0xDF,0x2C,0xC9,0xFF,0xD0,0x03,0x4C}, shooting::figure_sinks},
    {"shooting: figure stays",  0x69, 0x6497, {0xAD,0x36,0x2D,0xD0,0xF8,0xA6,0x27,0xBD}, shooting::figure_stays},
    {"shooting: shot begins",   0x69, 0x66FD, {0xA9,0x01,0x85,0x25,0xA9,0x6A,0x85,0x26}, shooting::shot_begins},
    {"shooting: shot chosen",   0x69, 0x6712, {0xAD,0x83,0xE6,0xD0,0xF8,0xA9,0x04,0x20}, shooting::shot_chosen},
    {"shooting: cork starts",   0x69, 0x671C, {0xA9,0x0F,0x20,0x2A,0x5A,0xA6,0x27,0x9D}, shooting::cork_starts},
    {"shooting: cork flies",    0x69, 0x674D, {0x20,0xAD,0x69,0xB0,0x0F,0xA9,0x06,0x85}, shooting::cork_flies},
    {"shooting: last shot over", 0x69, 0x6784, {0x20,0xA1,0x68,0x20,0x08,0x6C,0xAE,0x35}, shooting::last_shot_over},
    {"shooting: result shown",  0x69, 0x6793, {0xA9,0x5A,0x20,0x09,0x42,0x20,0x58,0x6B}, shooting::result_shown},
    {"shooting: pay out",       0x69, 0x6798, {0x20,0x58,0x6B,0xB0,0x1A,0x20,0x0E,0x42}, shooting::pay_out},
    {"shooting: count up",      0x69, 0x67A0, {0x20,0x90,0x6B,0xB0,0x0A,0xA9,0x02,0x20}, shooting::count_up},
    {"shooting: counted",       0x69, 0x67AA, {0x20,0xD4,0x64,0x80,0xEE,0xA9,0x02,0x20}, shooting::counted},
    {"shooting: all counted",   0x69, 0x67B4, {0x20,0xD4,0x64,0xAD,0xD2,0xFF,0x0D,0xD3}, shooting::all_counted},
    {"shooting: result gone",   0x69, 0x67CE, {0x20,0x8F,0x6C,0xA9,0x0A,0x20,0x09,0x42}, shooting::result_gone},
    {"shooting: ask again",     0x69, 0x67D6, {0xA9,0x10,0x20,0x2A,0x5A,0xA6,0x27,0x9D}, shooting::ask_again},
    {"shooting: answer",        0x69, 0x6833, {0xAD,0x2D,0x22,0x89,0x09,0xD0,0x1F,0x89}, shooting::answer},
    {"shooting: answer moves",  0x69, 0x6843, {0xA6,0x27,0xBD,0x16,0x27,0x49,0x01,0x9D}, shooting::answer_moves},
    {"shooting: answered",      0x69, 0x685E, {0xA6,0x27,0xBD,0x16,0x27,0xD0,0x29,0xA9}, shooting::answered},
    {"shooting: play again",    0x69, 0x686A, {0x20,0x8A,0x65,0x20,0xD4,0x64,0x20,0xF2}, shooting::play_again},
    {"shooting: needle begins", 0x69, 0x6A01, {0x9C,0xDD,0x2C,0x9C,0xDE,0x2C,0xA6,0x27}, shooting::needle_begins},
    {"shooting: needle swings", 0x69, 0x6A11, {0xAD,0x2D,0x22,0x29,0x01,0xD0,0x40,0x20}, shooting::needle_swings},
    {"shooting: bar goes on",   0x69, 0x6A6E, {0xAD,0x2D,0x22,0x29,0x01,0xD0,0x54,0x20}, shooting::bar_goes_on},
});

} // namespace ed::glue::minigame
