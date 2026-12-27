#include "script.hpp"
#include <algorithm>
#include <iterator>

namespace ed {
namespace {

// The engine's own variables.
enum : std::uint16_t {
    position = 0x2093, stack_used = 0x2092, thread_number = 0x2097, result_at = 0x2099, call_id = 0x20A8, acting_as = 0x20A4,
    lookup = 0x20A2, cast_table = 0x20A5, cast_bank = 0x20A7, stack_base = 0x2100, scripts_bank = 0x2F49, script_group = 0x327A,
    thread_bank = 0x2ABC, thread_depth = 0x2AE2,
    leader_x = 0x2068, leader_y = 0x206A, leader_pixel_x = 0x206C, leader_pixel_y = 0x206D,
    followed = 0x2FEF, tasks = 0xED54, sprites = 0x298C, enemy = 0x347A,
    byte_variables = 0x6740, byte_variables_high = 0x67B3, word_variables = 0x6826, word_variables_high = 0x6857,
};
constexpr std::uint16_t flag_sets[] = {0xECF4, 0xED14, 0xED34};
constexpr int byte_variable_count = 0x73, word_variable_count = 0x31;

} // namespace

std::uint16_t ScriptMachine::here() const { return m.word(position); }
void ScriptMachine::go(std::uint16_t at) { m.write_word(position, at); }
int ScriptMachine::thread() const { return m.read(thread_number); }
int ScriptMachine::depth() const { return m.read(stack_used); }
std::uint16_t ScriptMachine::result() const { return m.word(result_at); }
void ScriptMachine::set_result(std::uint16_t value) { m.write_word(result_at, value); }

void ScriptMachine::push(std::uint16_t value) {
    const auto used = m.read(stack_used);
    m.write_word(std::uint16_t(stack_base + used), value);
    m.write(stack_used, std::uint8_t(used + 2));
}
std::uint16_t ScriptMachine::pop() {
    const auto value = top();
    m.write(stack_used, std::uint8_t(m.read(stack_used) - 2));
    return value;
}
std::uint16_t ScriptMachine::top() const { return m.word(std::uint16_t(stack_base + m.read(stack_used) - 2)); }

std::uint16_t ScriptMachine::open(std::uint16_t offset) {
    m.show(m.read(scripts_bank) + (offset >> 13));
    return std::uint16_t(0x8000 | (offset & 0x1FFF));
}

// ---------------------------------------------------------------- jumps and calls

bool ScriptMachine::jump_near(bool really) {
    advance(really ? std::int8_t(operand()) : 2);
    return true;
}

bool ScriptMachine::jump_far() {
    go(open(operand_word()));
    m.write(std::uint16_t(thread_bank + thread()), std::uint8_t(m.shown()));
    return true;
}

// A table lists script numbers and where each begins. Without an entry for this
// one, the call does nothing.
bool ScriptMachine::call(std::uint16_t table, std::uint8_t id, std::optional<std::uint8_t> as, int length) {
    const int me = thread();
    advance(length);
    push(here());
    push(std::uint16_t(m.read(std::uint16_t(thread_bank + me)) | m.read(script_group) << 8));
    push(m.read(acting_as));
    if (as) m.write(acting_as, *as);
    if (const auto other = m.instead_of(table, id)) { enter(*other); return true; }

    std::uint16_t entry = open(table);
    m.write_word(lookup, entry);
    for (int i = 0; i < 85; ++i, entry = std::uint16_t(entry + 3)) {
        const auto found = m.read(entry);
        if (!found) break;
        if (found != id) continue;
        const auto at = open(m.word(std::uint16_t(entry + 1)));
        enter({std::uint8_t(m.shown()), at});
        return true;
    }
    return finish();
}
void ScriptMachine::enter(ScriptPlace place) {
    const auto depth = std::uint16_t(thread_depth + thread());
    m.show(place.bank); go(place.at);
    m.write(std::uint16_t(thread_bank + thread()), place.bank);
    m.write(depth, std::uint8_t(m.read(depth) + 1));
}

// Commands that the original doesn't have, only in scripts of mods (modding/builder.js.inc writes them):
//   fe 00 distance       goes on somewhere else in the same script, however far
//   fe 01 key            runs another script of a mod
//   fe 02 distance n k   the next k times, line n is the text that lies there
//   fe 05 offset         runs the game's own script that stood here before
bool ScriptMachine::mod_command() {
    const auto place = std::uint32_t(m.shown() + ((here() - 0x8000) >> 13)) << 13 | (here() & 0x1FFF);
    const auto away = [&] { return place + std::uint32_t(std::int32_t(std::int16_t(operand_word(2)))); };
    const auto call = [&](ScriptPlace to) {
        push(here());
        push(std::uint16_t(m.read(std::uint16_t(thread_bank + thread())) | m.read(script_group) << 8));
        push(m.read(acting_as));
        enter(to);
    };
    switch (operand()) {
    case 0: {
        const auto to = away(); const auto bank = std::uint8_t(to >> 13);
        m.show(bank); go(std::uint16_t(0x8000 | (to & 0x1FFF))); m.write(std::uint16_t(thread_bank + thread()), bank);
        return true;
    }
    case 1: { const auto other = m.named(operand_word(2) | std::uint32_t(operand_word(4)) << 16); advance(6); if (other) call(*other); return true; }
    case 2: m.next_line(away(), operand(4), operand(5)); advance(6); return true;
    case 5: {
        const auto offset = operand_word(2); advance(6);
        if (offset) call({std::uint8_t(m.read(scripts_bank) + (offset >> 13)), std::uint16_t(0x8000 | (offset & 0x1FFF))});
        return true;
    }
    }
    return false;
}

// Back to the caller.
bool ScriptMachine::finish() {
    const int me = thread();
    m.write(acting_as, std::uint8_t(pop()));
    const auto place = pop();
    m.write(std::uint16_t(thread_bank + me), std::uint8_t(place));
    m.write(script_group, std::uint8_t(place >> 8));
    m.show(place & 0xFF);
    go(pop());
    return true;
}

// ---------------------------------------------------------------- variables, flags, arithmetic

bool ScriptMachine::variable(std::uint8_t command) {
    const int what = command & 7; const bool wide = command & 8; const auto number = operand();
    if (what > 5 || number >= (wide ? word_variable_count : byte_variable_count)) return false;
    const auto at = std::uint16_t(m.read(std::uint16_t((wide ? word_variables : byte_variables) + number)) |
                                  m.read(std::uint16_t((wide ? word_variables_high : byte_variables_high) + number)) << 8);
    const auto get = [&]() -> std::uint16_t { return wide ? m.word(at) : m.read(at); };
    const auto set = [&](int value) { if (wide) m.write_word(at, std::uint16_t(value)); else m.write(at, std::uint8_t(value)); };
    switch (what) {
    case 0: push(get()); break;
    case 1: set(get() + 1); push(get()); break;                  // ++x
    case 2: push(get()); set(get() + 1); break;                  // x++
    case 3: set(get() - 1); push(get()); break;                  // --x
    case 4: push(get()); set(get() - 1); break;                  // x--
    case 5: set(top()); break;                                   // x = ..., which stays on the stack
    }
    advance(2);
    return true;
}

bool ScriptMachine::flag(std::uint8_t command) {
    const int what = command >> 2 & 3, set = command & 3;        // 1 set, 2 clear, 3 ask
    std::uint16_t at; std::uint8_t bit;
    if (set < 3) {
        at = std::uint16_t(flag_sets[set] + (operand() >> 3));
        bit = std::uint8_t(1 << (operand() & 7));
    } else {                                                     // the flag whose number is the last result
        constexpr std::uint8_t banks[] = {0, 0x20, 0x40, 0x40};
        at = std::uint16_t(flag_sets[0] + ((result() & 0xFF) >> 3 | banks[result() >> 8 & 3]));
        bit = std::uint8_t(1 << (result() & 7));
    }
    const auto old = m.read(at);
    if (what == 1) m.write(at, old | bit);
    else if (what == 2) m.write(at, old & ~bit);
    else push(old & bit);
    advance(2);
    return true;
}

bool ScriptMachine::arithmetic(std::uint8_t command) {
    if (command > 0xF1) return false;
    const int b = pop();
    if (command == 0xE0) { advance(1); return true; }            // forget it
    if (command == 0xE1) { push(!b); advance(1); return true; }
    if (command == 0xE2) { push(std::uint16_t(-b)); advance(1); return true; }
    const int a = pop(); int value = 0;
    switch (command) {
    case 0xE3: value = int(unsigned(a) * unsigned(b)); break;
    case 0xE4: value = b ? a / b : 0; break;                     // the System Card's answer for nothing, too
    case 0xE5: value = a + b; break;
    case 0xE6: value = a - b; break;
    case 0xE7: value = a && b; break;
    case 0xE8: value = a || b; break;
    case 0xE9: value = a & b; break;
    case 0xEA: value = a | b; break;
    case 0xEB: value = a ^ b; break;
    case 0xEC: value = a == b; break;
    case 0xED: value = a != b; break;
    case 0xEE: value = a >= b; break;
    case 0xEF: value = a > b; break;
    case 0xF0: value = a <= b; break;
    case 0xF1: value = a < b; break;
    }
    push(std::uint16_t(value));
    advance(1);
    return true;
}

// ---------------------------------------------------------------- commands that ask or remember

int ScriptMachine::character(std::uint8_t who) const {
    if (who & 0x80 && who != 0xFF) return m.read(followed);
    return m.read(std::uint16_t(tasks + (who == 0xFF ? m.read(acting_as) : who)));
}

bool ScriptMachine::game_command(std::uint8_t command) {
    // Numbers kept per fighter, per sprite and per task, by column.
    constexpr std::uint16_t people[] = {0xE80A, 0xE87F, 0xEABB, 0xE831, 0xE84B, 0xE865, 0xE899, 0xE8B3, 0xEA6D, 0xEA87, 0xEAA1, 0xEAD5, 0xEAEF};
    constexpr std::uint16_t sprite_columns[] = {0x2D01, 0x2D41, 0x2CC1, 0x2CA1};
    constexpr std::uint16_t task_columns[] = {0x2752, 0x279E, 0x28CE, 0x2940, 0x28F4, 0x285C, 0x2882, 0x2ABC, 0x2A96};
    // Reads or writes one of them. Bit 7 of the column: it is a word, whose high
    // byte is `apart` further on.
    const auto column = [&](const auto& columns, int row, int apart, bool store) {
        const int which = operand() & 0x7F; const bool wide = operand() & 0x80;
        if (which >= int(std::size(columns))) return false;
        const auto low = std::uint16_t(columns[which] + row), high = std::uint16_t(low + apart);
        if (store) { m.write(low, std::uint8_t(result())); if (wide) m.write(high, std::uint8_t(result() >> 8)); }
        else push(std::uint16_t(m.read(low) | (wide ? m.read(high) << 8 : 0)));
        advance(3);
        return true;
    };
    const auto within = [](int value, int from, int to) { return value >= from && value < to; };
    const auto leader = [&](std::uint16_t at) { return m.word(at); };

    switch (command) {
    // Where is the leader?
    case 0x03: answer(leader(leader_x) == operand(1) && leader(leader_y) == operand(2), 3); return true;
    case 0x04: answer(leader(leader_x) == operand_word(1) && leader(leader_y) == operand_word(3), 5); return true;
    case 0x05: answer(leader(leader_y) == operand_word(1) && std::uint16_t(leader(leader_x) - operand_word(3)) < operand(5), 6); return true;
    case 0x51: answer(leader(leader_x) == operand_word(1) && std::uint16_t(leader(leader_y) - operand_word(3)) < operand(5), 6); return true;
    case 0x0E: answer(within(m.read(leader_pixel_x), operand(1), operand(2)) && within(m.read(leader_pixel_y), operand(3), operand(4)), 5); return true;

    case 0x14: push(random.below(operand())); advance(2); return true;
    case 0x21: push(m.read(std::uint16_t(0xEBD3 + (result() & 0xFF)))); advance(1); return true;      // the answer to a menu

    case 0x22: return column(people, operand(2), 13, false);
    case 0x23: return column(people, operand(2), 13, true);
    case 0x33: return column(sprite_columns, m.read(std::uint16_t(sprites + character(operand(2)))), 0x20, false);
    case 0x34: return column(sprite_columns, m.read(std::uint16_t(sprites + character(operand(2)))), 0x20, true);
    case 0x44: return column(task_columns, character(operand(2)), 0x26, false);
    case 0x4A: return column(task_columns, character(operand(2)), 0x26, true);
    case 0x40: m.write(std::uint16_t(0x2882 + character(operand(1))), operand(2)); advance(3); return true;

    case 0x27: {                                                 // a number for the next message
        const int slot = m.read(0xEDB9);                         // the original doesn't look whether there is room for a tenth
        m.write(0xEDB9, std::uint8_t(slot + 1));
        for (int i = 0; i < 3; ++i) m.write(std::uint16_t(0xEDBA + 9 * i + slot), m.read(std::uint16_t(0x3471 + i)));
        m.write(std::uint16_t(0xEDD5 + slot), operand());
        advance(2);
        return true;
    }
    case 0x29: {                                                 // an amount of money: 25, 3 = 25000
        std::uint32_t amount = operand(1);
        for (int i = 0; i < operand(2); ++i) amount *= 10;
        for (int i = 0; i < 3; ++i) m.write(std::uint16_t(0x3471 + i), std::uint8_t(amount >> 8 * i));
        advance(3);
        return true;
    }
    case 0x5F: m.write(0x348D, operand()); advance(2); return true;
    case 0x67: m.write(0x323E, operand(1)); m.write(0x323F, operand(2)); advance(3); return true;

    // Enemies about to appear.
    case 0x81: {
        constexpr std::uint8_t order[] = {0, 7, 8, 1, 2, 3, 4, 5, 6};     // intelligence, agility, action points, attack, defense, HP
        for (int i = 0; i < 9; ++i) m.write(std::uint16_t(enemy + order[i]), operand(1 + i));
        advance(10);
        return true;
    }
    case 0x82: for (int i = 0; i < 4; ++i) m.write(std::uint16_t(enemy + 9 + i), operand(1 + i)); advance(5); return true;
    }
    return false;
}

// ---------------------------------------------------------------- one command

bool ScriptMachine::step() {
    const auto command = m.read(here());
    if (depth() > 0xF0) return false;
    if (command < 0xA0) return game_command(command);
    if (command == 0xFE) return mod_command();
    if (command >= 0xE0) return arithmetic(command);
    if (command >= 0xD0) return variable(command);
    if (command == 0xCF) { push(operand_word()); advance(3); return true; }
    if (command == 0xCE) { push(operand()); advance(2); return true; }
    if (command >= 0xC0) { push(command & 15); advance(1); return true; }
    switch (command) {
    case 0xA0: return call(operand_word(2), operand(1), {}, 4);
    case 0xA2: {                                                 // a script of someone else's, run as them
        const auto who = std::uint8_t(operand(2) & 0x80 ? result() : operand(2));
        const auto position_in_cast = std::uint16_t(m.word(cast_table) + who * 2);
        const auto before = m.shown(); m.show(m.read(cast_bank));
        const auto table = m.word(position_in_cast); m.show(before);
        return call(table, operand(1), who, 3);
    }
    case 0xB0: {
        const auto calls = std::uint16_t(thread_depth + thread());
        if (m.read(calls) == 1) return false;                    // the script itself is over
        m.write(calls, std::uint8_t(m.read(calls) - 1));
        return finish();
    }
    case 0xB1: return jump_far();
    case 0xB2: return jump_near(true);
    case 0xB3: return jump_near(!pop());
    case 0xB4: return jump_near(pop());
    case 0xB8: push(result()); advance(1); return true;
    case 0xB9: set_result(top()); advance(1); return true;
    }
    if (command >= 0xA4 && command <= 0xAF) return flag(command);
    return false;
}

} // namespace ed
