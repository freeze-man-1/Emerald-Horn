// Around the script engine (rules/script.*): how scripts take turns, how
// commands are entered and left, and how the place's own scripts are found.
#pragma once
#include "direction_routines.hpp"
#include "live_routine.hpp"

namespace ed::glue {

// The game's tasks take turns. One gives way by noting where it goes on and
// returning to the loop that runs them all.
inline void give_way(Machine& m, int go_on_at) {
    const int task = m.get(0x202C), column = task & 1 ? 0x26B9 : 0x2694;
    m.put(column + task, go_on_at); m.put(column + 1 + task, go_on_at >> 8);
    m.cpu.x = std::uint8_t(task); m.go_back();
}
inline bool ready(const Machine& m) { return m.cpu.mpr[1] == 0xF8 && m.cpu.mpr[2] == 0x68 && m.cpu.mpr[7] == 0x87; }
inline void show(Machine& m, int bank, int pages = 2) { for (int i = 0; i < pages; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i); }
inline void call(Machine& m, int address, int back) { pce::push(m.bus, m.cpu, std::uint8_t((back - 1) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(back - 1)); m.cpu.pc = std::uint16_t(address); }

namespace scripts {
// The engine's variables, and those a task keeps for its script.
enum : int { position = 0x2093, stack_used = 0x2092, thread = 0x2097, acting_as = 0x20A4, wanted = 0x20A8, waiting = 0x20A1, modes = 0x2081, people_modes = 0x2083, quiet = 0x2084,
    stack = 0x2100, go_back_low = 0x29B2, go_back_high = 0x29D8, asked_by = 0x29FE, answer = 0x2A24, beside = 0x2A4A, place_low = 0x2A70, place_high = 0x2A96, bank = 0x2ABC, depth = 0x2AE2, busy = 0x2B08, actor = 0x2B2E };

inline void remember_place(Machine& m, int x) {
    m.put(place_low + x, m.get(position)); m.put(place_high + x, m.get(position + 1)); m.put(actor + x, m.get(acting_as));
}
inline void find_place(Machine& m, int x) {
    m.put(position, m.get(place_low + x)); m.put(position + 1, m.get(place_high + x)); m.put(acting_as, m.get(actor + x));
}

// Between two commands. A script with a message or another errand of its own
// still going on gives way, and so do all of them while one waits for the rest.
inline bool between(Machine m) {
    if (!ready(m)) return false;
    const int x = m.get(thread); m.cpu.x = std::uint8_t(x);
    show(m, m.get(bank + x));
    m.spend(40);
    if (!m.get(busy + x) && (!m.get(waiting) || m.get(people_modes) & 0x20)) { m.cpu.pc = 0x609D; return true; }
    remember_place(m, x);
    m.spend(60); give_way(m, 0x609B);
    return true;
}
inline bool next_turn(Machine m) {
    if (!ready(m)) return false;
    find_place(m, m.cpu.x); m.put(thread, m.cpu.x);
    return between(m);
}

// A command that isn't part of the language: finds its routine. $B0 ends the script itself.
inline bool command(Machine m) {
    if (!ready(m) || m.cpu.mpr[3] != 0x6E) return false;
    const int code = m.get(m.word(position)), x = m.get(thread);
    if (code == 0xB0) {
        if (m.get(depth + x) != 1) return false;
        m.put(depth + x, 0); m.cpu.x = std::uint8_t(x); m.spend(60);
        const bool own_task = m.get(beside + x);
        if (!own_task && m.get(waiting)) { m.cpu.pc = 0x60EF; return true; }
        m.cpu.pc = 0x60EC;                                       // ends the task
        if (own_task) return true;
        m.put(modes, m.get(modes) & 0xFE);
        if (!(m.get(quiet) & 4) && !(m.get(people_modes) & 1)) { if (m.get(0x3121)) m.cpu.pc = 0x60E9; else m.put(0x49AD, 0); }     // closes the windows
        return true;
    }
    // The first commands of a script run in the turn of whoever started it. One that takes its time would
    // put that one's place aside, and the console goes astray. The game's own scripts never begin with
    // one; for those of mods it waits for the script's own first turn.
    if (mod_scripts::here(m.get(bank + x)) && x != m.get(0x202C)) { remember_place(m, x); m.spend(60); give_way(m, 0x609B); return true; }
    int entry, back;
    if (code < 0xA0) { entry = (code & 0x80 ? 0x7A3A : 0x6894) + (code & 0x7F) * 2; back = 0x60C3; }
    else if (code < 0xB0) { entry = 0x6173 + (code & 15) * 2; back = 0x614C; }
    else if (code < 0xC0) { entry = 0x6196 + (code & 15) * 2; back = 0x612D; }
    else return false;
    m.cpu.a = m.cpu.x = std::uint8_t((code < 0xA0 ? code : code & 15) * 2); m.cpu.y = 1; m.cpu.p &= std::uint8_t(~pce::T);
    m.spend(70); call(m, m.word(entry), back);
    return true;
}
// The script is over; whoever started it may be waiting for that.
inline bool script_ends(Machine m) {
    m.put(quiet, m.get(quiet) & 0xFB);
    const int x = m.get(asked_by + m.get(thread)); m.put(answer + x, m.get(answer + x) + 1);
    m.cpu.x = std::uint8_t(x); m.spend(40); m.go_back();
    return true;
}
// Commands end by moving on over their own bytes.
template <int length> bool move_on(Machine m) {
    m.word(position, m.word(position) + (length ? length : m.cpu.a));
    m.spend(30); m.go_back();
    return true;
}
// Values go on the script's own stack.
inline bool push_byte(Machine m) { const int used = m.get(stack_used); m.word(stack + used, m.cpu.a); m.put(stack_used, used + 2); m.cpu.x = std::uint8_t(used + 2); m.spend(40); m.go_back(); return true; }
inline bool push_word(Machine m) { const int used = m.get(stack_used); m.word(stack + used, m.cpu.a | m.cpu.x << 8); m.put(stack_used, used + 2); m.spend(45); m.go_back(); return true; }
inline bool pop_word(Machine m) {
    const int used = m.get(stack_used) - 2; m.put(stack_used, used); const int value = m.word(stack + (used & 0xFF));
    m.cpu.x = std::uint8_t(value >> 8); m.result(value); m.spend(45); m.go_back();
    return true;
}

// The stack is shared by all tasks, so a command that waits leaves nothing
// there: its way back and the script's place go into the task ...
inline bool set_aside(Machine m) {
    if (!ready(m)) return false;
    const int low = pce::pop(m.bus, m.cpu), here = (low | pce::pop(m.bus, m.cpu) << 8) + 1, x = m.get(thread);
    m.put(go_back_low + x, pce::pop(m.bus, m.cpu)); m.put(go_back_high + x, pce::pop(m.bus, m.cpu));
    remember_place(m, x); m.put(bank + x, m.cpu.mpr[4]);
    m.cpu.x = std::uint8_t(x); m.cpu.y = 1; m.cpu.pc = std::uint16_t(here); m.spend(120);
    return true;
}
// ... and come back when it is through.
inline bool take_up(Machine m) {
    if (!ready(m)) return false;
    const int low = pce::pop(m.bus, m.cpu), here = (low | pce::pop(m.bus, m.cpu) << 8) + 1, x = m.get(0x202C);
    m.put(thread, x); pce::push(m.bus, m.cpu, m.get(go_back_high + x)); pce::push(m.bus, m.cpu, m.get(go_back_low + x));
    find_place(m, x); show(m, m.get(bank + x));
    m.cpu.x = std::uint8_t(x); m.cpu.pc = std::uint16_t(here); m.spend(120);
    return true;
}

// The place has lists of scripts: for being entered or left, for its doors and so
// on, each with one group of tables. Group n is for room n; a table lists numbers
// of scripts and where they begin. Offsets into the place's data are 13 bits
// and, above, the number of the 8 KB block.
struct Offset { int blocks, at; };
inline Offset offset(int high, int low = 0) { return {high >> 5, 0x8000 | (high & 0x1F) << 8 | low}; }

inline void open_group(Machine& m, int group) {
    const int area = m.get(0x203F);
    m.put(0x327A, group);
    show(m, area, 1);
    const int blocks = area + m.get(0x8009), low = m.get(0x800A); const auto list = offset(m.get(0x800B), low);
    m.put(0x2040, blocks); m.put(0x2F49, blocks); m.word(0x2043, list.at);
    show(m, blocks + list.blocks, 3);
    const int entry = list.at + (group * 2 & 0xFF); const auto tables = offset(m.get(entry + 1), m.get(entry));
    m.word(0x20A5, tables.at); m.put(0x20A7, blocks + tables.blocks);
    m.spend(350);
}
inline bool open_group_of_room(Machine m) { if (!ready(m)) return false; open_group(m, m.get(0x263B)); m.go_back(); return true; }
inline bool open_group_given(Machine m) { if (!ready(m)) return false; open_group(m, m.cpu.a); m.go_back(); return true; }

// Starts the script at A:X in a task of its own. If it is one that freezes the
// scene the caller doesn't wait, otherwise its first commands run at once.
inline bool start(Machine m) {
    if (!ready(m)) return false;
    if (m.get(modes) & 1) { m.go_back(); return true; }          // one scene at a time
    { stage_memory::Loaded stage(directions::game(m)); const int me = stage.now;
      const auto task = directions::script_task(stage, {m.cpu.mpr[4], std::uint16_t(m.cpu.a | m.cpu.x << 8)}, m.get(acting_as), me); if (!task) return false;
      stage.tasks[std::size_t(*task)].stride_so_far = 0; stage.me().answer = 0; directions::keep(m, stage); m.cpu.x = std::uint8_t(*task); }
    m.put(position, m.cpu.a); m.put(position + 1, m.get(place_high + m.cpu.x)); m.put(stack_used, 0); m.put(0x20AC, 0); m.put(0xEDB9, 0);
    m.put(0x3279, m.get(0x322B)); m.put(waiting, 0); m.put(modes, m.get(modes) | 1);
    m.spend(700);
    if (m.get(0x3273)) { m.go_back(); return true; }
    m.put(thread, m.cpu.x);
    return between(m);
}

// Runs the script with the wanted number, in the first table that has it or in
// every table from this one on.
inline constexpr int only_first = 0x79AC;                        // stored in the code
inline constexpr int every_step = 0x27;                          // the number of the script that a room runs then
inline bool run_wanted_from(Machine& m, int table) {
    const int wanted_number = m.get(wanted), lists = m.word(0x20A5);
    for (;; ++table) {
        m.put(acting_as, table); show(m, m.get(0x20A7));
        const int entry = lists + (table * 2 & 0xFF), low = m.get(entry), high = m.get(entry + 1);
        m.put(0x20A2, low); m.spend(80);
        if ((!low && !high) || table > 0x7F) { m.go_back(); return true; }
        const auto place = offset(high, low); auto game = directions::game(m);
        auto other = mod_scripts::instead_of(game, low | high << 8, wanted_number);
        if (!table && wanted_number == every_step && mod_scripts::wanted_scene) other = mod_scripts::named(game, std::exchange(mod_scripts::wanted_scene, 0));
        if (other) { show(m, other->bank, 3); m.cpu.a = std::uint8_t(other->at); m.cpu.x = std::uint8_t(other->at >> 8); m.spend(100); call(m, 0x6011, 0x79AB); return true; }
        m.put(0x20A3, place.at >> 8); show(m, m.get(0x2F49) + place.blocks, 3);
        for (int i = 0; i < 85; ++i) {
            const int at = place.at + i * 3, number = m.get(at);
            if (!number) break;
            if (number != wanted_number) continue;
            const auto script = offset(m.get(at + 2), m.get(at + 1));
            show(m, m.get(0x2F49) + script.blocks, 3); m.cpu.a = std::uint8_t(script.at); m.cpu.x = std::uint8_t(script.at >> 8);
            m.spend(100); call(m, 0x6011, 0x79AB);
            return true;
        }
        m.spend(100);
    }
}
inline bool run_wanted(Machine m) { return ready(m) && run_wanted_from(m, m.cpu.a); }
inline bool run_next_wanted(Machine m) {
    if (!ready(m)) return false;
    if (m.get(only_first)) { m.go_back(); return true; }
    return run_wanted_from(m, m.get(acting_as) + 1);
}
// In group A, script X.
template <bool scene> bool run_in_group(Machine m) {
    if (!ready(m)) return false;
    m.put(0x3273, scene); m.put(only_first, scene); m.put(wanted, m.cpu.x);
    open_group(m, m.cpu.a); m.put(quiet, m.get(quiet) | 4);
    return run_wanted_from(m, 0);
}
// Script A of the group that is open.
template <bool scene, bool first> bool run_in_this_group(Machine m) {
    if (!ready(m)) return false;
    m.put(wanted, m.cpu.a); m.put(0x3273, scene); m.put(only_first, first);
    return run_wanted_from(m, 0);
}

// A choice from a list of things for sale: the script gets the number of the
// thing, $80 if there isn't enough gold, or $FF.
inline bool thing_chosen(Machine m) {
    if (!ready(m)) return false;
    const int choice = m.get(answer + m.cpu.x); int result = 0xFF;
    if (!choice) { m.spend(20); give_way(m, 0x7599); return true; }
    if (choice < 0x80) {
        const int thing = choice - 1, price = m.get(0xEBE4 + thing) | m.get(0xEBEC + thing) << 8;
        for (int i = 0; i < 3; ++i) m.put(0x3471 + i, price >> 8 * i);
        const int gold = m.word(0xE7AE) | m.get(0xE7B0) << 16;
        result = gold >= price ? m.get(0xEBD4 + thing) : 0x80;
        if (gold >= price) m.put(0x327D, result);
    }
    const int used = m.get(stack_used); m.word(stack + used, result); m.put(stack_used, used + 2);
    m.put(0x2082, m.get(0x2082) & 0x7F); m.put(waiting, m.get(waiting) - 1);
    m.spend(200); m.cpu.pc = 0x54E1;                             // ends the task
    return true;
}
} // namespace scripts

inline constexpr auto script_table = std::to_array<LiveRoutine>({
    {"script's turn",       0x6E, 0x6062, {0xBD,0x70,0x2A,0x85,0x93,0xBD,0x96,0x2A}, scripts::next_turn},
    {"script's next turn",  0x6E, 0x609B, {0x80,0xC5,0xA0,0x01,0xB2,0x93,0xC9,0xE0}, scripts::next_turn},
    {"between commands",    0x6E, 0x6073, {0xA6,0x97,0xBD,0xBC,0x2A,0x53,0x10,0x1A}, scripts::between},
    {"after a command",     0x6E, 0x60C3, {0x80,0xAE,0xA6,0x97,0xDE,0xE2,0x2A,0xF0}, scripts::between},
    {"after a jump",        0x6E, 0x612D, {0x4C,0x73,0x60,0x29,0x1F,0x0A,0x48,0x20}, scripts::between},
    {"after a call",        0x6E, 0x614C, {0x4C,0x73,0x60,0x29,0x0F,0xC9,0x0E,0x90}, scripts::between},
    {"command",             0x6E, 0x609D, {0xA0,0x01,0xB2,0x93,0xC9,0xE0,0x90,0x03}, scripts::command},
    {"script ends",         0x6E, 0x60EF, {0x27,0x84,0xA4,0x97,0xBE,0xFE,0x29,0xFE}, scripts::script_ends},
    {"over 6 bytes",        0x6E, 0x6449, {0xA9,0x06,0x80,0x1A,0xA9,0x05,0x80,0x16}, scripts::move_on<6>},
    {"over 5 bytes",        0x6E, 0x644D, {0xA9,0x05,0x80,0x16,0xA9,0x04,0x80,0x12}, scripts::move_on<5>},
    {"over 4 bytes",        0x6E, 0x6451, {0xA9,0x04,0x80,0x12,0xE6,0xA1,0xA9,0x03}, scripts::move_on<4>},
    {"over 3 bytes",        0x6E, 0x6457, {0xA9,0x03,0x80,0x0C,0xE6,0xA1,0xA9,0x02}, scripts::move_on<3>},
    {"over 2 bytes",        0x6E, 0x645D, {0xA9,0x02,0x80,0x06,0xE6,0xA1,0xA9,0x01}, scripts::move_on<2>},
    {"over 1 byte",         0x6E, 0x6463, {0xA9,0x01,0x89,0x98,0x18,0x65,0x93,0x85}, scripts::move_on<1>},
    {"over some bytes",     0x6E, 0x6467, {0x18,0x65,0x93,0x85,0x93,0x90,0x02,0xE6}, scripts::move_on<0>},
    {"push byte",           0x6E, 0x6471, {0xA6,0x92,0x9D,0x00,0x21,0xE8,0x9E,0x00}, scripts::push_byte},
    {"push word",           0x6E, 0x6483, {0xDA,0xA6,0x92,0x9D,0x00,0x21,0xE8,0x68}, scripts::push_word},
    {"pop word",            0x6E, 0x6497, {0xA6,0x92,0xCA,0xBD,0x00,0x21,0x48,0xCA}, scripts::pop_word},
    {"set script aside",    0x6E, 0x66DC, {0x68,0x18,0x69,0x01,0x8D,0x08,0x67,0x68}, scripts::set_aside},
    {"take script up",      0x6E, 0x670A, {0x68,0x18,0x69,0x01,0x8D,0x3B,0x67,0x68}, scripts::take_up},
    {"scripts of the room", 0x6E, 0x7927, {0xAD,0x3B,0x26,0x8D,0x7A,0x32,0x0A,0x48}, scripts::open_group_of_room},
    {"scripts of group",    0x6E, 0x792A, {0x8D,0x7A,0x32,0x0A,0x48,0xA9,0x03,0x20}, scripts::open_group_given},
    {"start script",        0x6E, 0x6011, {0x8F,0x81,0xEC,0x85,0x93,0x86,0x94,0x64}, scripts::start},
    {"scene in group",      0x6E, 0x7947, {0xA0,0x01,0x89,0xC2,0x8C,0x73,0x32,0x8C}, scripts::run_in_group<true>},
    {"scripts in group",    0x6E, 0x794A, {0xC2,0x8C,0x73,0x32,0x8C,0xAC,0x79,0x86}, scripts::run_in_group<false>},
    {"scripts here",        0x6E, 0x7959, {0x85,0xA8,0x9C,0x73,0x32,0x9C,0xAC,0x79}, scripts::run_in_this_group<false, false>},
    {"scene here",          0x6E, 0x7963, {0x85,0xA8,0xA9,0x01,0x80,0x03,0x85,0xA8}, scripts::run_in_this_group<true, true>},
    {"other scripts here",  0x6E, 0x7969, {0x85,0xA8,0x62,0x8D,0x73,0x32,0x8D,0xAC}, scripts::run_in_this_group<false, false>},
    {"next wanted script",  0x6E, 0x79AB, {0xA9,0x00,0xD0,0x05,0xA5,0xA4,0x1A,0x80}, scripts::run_next_wanted},
    {"thing chosen",        0x6E, 0x7599, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x04,0xA9}, scripts::thing_chosen},
    {"run wanted scripts",  0x6E, 0x7973, {0x85,0xA4,0x0A,0xA8,0xA5,0xA7,0x53,0x10}, scripts::run_wanted},
});

} // namespace ed::glue
