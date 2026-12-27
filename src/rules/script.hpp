// The event script engine: a small stack machine that runs the whole story.
//
// Every character and event is a script. Commands from 0xA0 up are the language
// itself: calls, jumps, constants, variables, story flags and arithmetic. Those
// below 0xA0 do things in the game. This class runs the language and the
// commands that only ask or remember something. Anything that moves, draws or
// waits is left to the original, one command at a time.
#pragma once
#include "random.hpp"
#include <cstdint>
#include <optional>

namespace ed {

// Where a script begins: a block of 8 KB, shown at $8000.
struct ScriptPlace { std::uint8_t bank; std::uint16_t at; };

// Script code and variables as the script engine sees them: 64 KB of which the
// upper half shows whatever part of the area data is needed.
class ScriptMemory {
public:
    virtual ~ScriptMemory() = default;
    virtual std::uint8_t read(std::uint16_t at) const = 0;
    virtual void write(std::uint16_t at, std::uint8_t value) = 0;
    virtual void show(int bank) = 0;                             // which part of the area data is at $8000
    virtual int shown() const = 0;
    // Scripts of mods, see port/mod_scripts.hpp: one that stands in for number `id` of a table, one by its
    // name, and the text of the next line.
    virtual std::optional<ScriptPlace> instead_of(std::uint16_t, std::uint8_t) { return std::nullopt; }
    virtual std::optional<ScriptPlace> named(std::uint32_t) { return std::nullopt; }
    virtual void next_line(std::uint32_t, int, int) {}
    std::uint16_t word(std::uint16_t at) const { return std::uint16_t(read(at) | read(std::uint16_t(at + 1)) << 8); }
    void write_word(std::uint16_t at, std::uint16_t value) { write(at, std::uint8_t(value)); write(std::uint16_t(at + 1), std::uint8_t(value >> 8)); }
};

class ScriptMachine {
public:
    ScriptMachine(ScriptMemory& memory, Random& random) : m(memory), random(random) {}

    // Runs the next command. False if it is one the original has to run;
    // nothing has changed then.
    bool step();

private:
    ScriptMemory& m;
    Random& random;

    // --- where the script is
    std::uint16_t here() const;
    void go(std::uint16_t at);
    void advance(int bytes) { go(std::uint16_t(here() + bytes)); }
    std::uint8_t operand(int number = 1) const { return m.read(std::uint16_t(here() + number)); }
    std::uint16_t operand_word(int number = 1) const { return std::uint16_t(operand(number) | operand(number + 1) << 8); }
    std::uint16_t open(std::uint16_t offset);                    // brings part of the area data into view

    // --- the stack holds 16-bit values
    void push(std::uint16_t);
    std::uint16_t pop();
    std::uint16_t top() const;
    int depth() const;

    std::uint16_t result() const;                                // what the last command that asks something found
    void set_result(std::uint16_t);

    bool jump_near(bool really);
    bool jump_far();
    bool call(std::uint16_t table, std::uint8_t id, std::optional<std::uint8_t> as, int length);
    void enter(ScriptPlace);
    bool mod_command();
    bool finish();
    bool variable(std::uint8_t command);
    bool arithmetic(std::uint8_t command);
    bool flag(std::uint8_t command);
    bool game_command(std::uint8_t command);
    void answer(bool yes, int length) { push(yes); advance(length); }
    int thread() const;
    int character(std::uint8_t who) const;                       // the task that moves someone
};

} // namespace ed
