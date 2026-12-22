// Recognises the moments when the original's battle code shows or plays
// something, so its behaviour can be compared with the C++ rules' cues.
#pragma once
#include "battle_memory.hpp"
#include <optional>

namespace ed {

struct Event {
    Cue cue; int value = 0, who = 0;
    bool operator==(const Event&) const = default;
};

// Messages that print a number or a fixed line don't use the name register.
inline int name_used(int message, int who) {
    if (message >= 0x1A && message < 0x2E) return 0;
    for (const int fixed : {0x16, 0x17, 0x5A, 0x5B, 0x5C, 0x5E, 5, 6}) if (message == fixed) return 0;
    return who;
}

// The same event as the C++ side would describe it, without details that don't matter.
inline Event plain(Event e) {
    if (e.cue == Cue::message) e.who = name_used(e.value, e.who);
    if (e.cue == Cue::sound || e.cue == Cue::wait || e.cue == Cue::show_number) e.who = 0;
    return e;
}

// `bank` is the bank mapped at $6000. Steps are not covered: they happen in a loop.
inline std::optional<Event> original_cue(std::span<const std::uint8_t> ram, int pc, int bank, int a, int x, int y) {
    using memory::in_code; using memory::work;
    const int target = ram[memory::target], actor = ram[memory::attacker], action = ram[work(0x35BC)];
    if (pc == 0x4ACD) return Event{Cue::sound, a};
    if (bank == 0x6C && pc == 0x66CB) return Event{Cue::speech};
    if (bank != 0x6F) return std::nullopt;
    switch (pc) {
    case 0x6CD7: return Event{Cue::message, a, name_used(a, y)};
    case 0x7E66: if (a) return Event{Cue::wait, a}; break;
    case 0x6CDF: return Event{Cue::wait_for_reader};
    case 0x6EA5: return Event{Cue::name_action, action, actor};
    case 0x6EC0: return Event{Cue::name_item, ram[in_code(0x6F, 0x6AA6)], ram[in_code(0x6F, 0x6AA5)]};
    case 0x7EFB: return Event{Cue::actor_glows};
    case 0x7F02: return Event{Cue::projectile, action, target};
    case 0x7F09: return Event{Cue::target_glows, action, target};
    case 0x7F10: return Event{Cue::finish_effects};
    case 0x7E3A: if (x < party_slots) return Event{Cue::refresh_panel, 0, x}; break;
    case 0x7E53: return Event{Cue::show_number, ram[memory::amount] | ram[memory::amount + 1] << 8};
    case 0x7F3D: return Event{Cue::shake, ram[in_code(0x6F, 0x7F42)] << 4 | ram[in_code(0x6F, 0x7F47)], target};
    case 0x7F62:
        if (a == reaction::knocked_back) a |= ram[work(0x2940 + ram[memory::stats(0xEB4A + target)])] << 4;
        return Event{Cue::flash, a, target};
    case 0x7C23: return Event{Cue::tremble, 0, target};
    case 0x7DB1: return Event{Cue::remove, 0, target};
    case 0x765F: case 0x7C74: return Event{Cue::create, action, ram[work(0x3225)]};
    }
    return std::nullopt;
}

} // namespace ed
