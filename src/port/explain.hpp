// "Explain items and magic", an extra: the menus note what the cursor is on, and a
// line below the game's windows says what it does. Drawn on the finished picture.
#pragma once
#include "../rules/describe.hpp"
#include "party_memory.hpp"
#include "renderer.hpp"
#include "story_memory.hpp"
#include <span>
#include <string>
#include <vector>

namespace ed::explain {

enum What { nothing, item, story_item, magic };                      // magic: `number` is a member's slot
struct Note { What what = nothing; int number = 0, pictures = 0; };
inline Note note;
inline void on(What what, int number) { note = {what, number, 4}; }  // said again in every picture while it lasts

// The nth of the game's names, spelled out.
inline std::string name(std::span<const std::uint8_t> ram, int bank, int list, int number) {
    auto at = memory::in_code(std::uint8_t(bank), std::uint32_t(list)); std::string packed;
    for (int skip = number, guard = 0; skip > 0 && guard < 0x1000; ++guard) if (!ram[at++]) --skip;
    while (ram[at] && packed.size() < 40) packed += char(ram[at++]);
    auto text = story::AreaText(ram).plain(packed); std::erase_if(text, [](char c) { return c < ' ' || c > '~'; }); return text;
}

// For the next picture: nothing if no menu asked lately.
inline std::vector<std::string> lines(std::span<const std::uint8_t> ram, const Tuning& tuning) {
    if (note.pictures <= 0) return {};
    --note.pictures;
    auto tables = memory::read_tables(ram); apply_changes(tables, tuning.data);
    if (note.what == item || note.what == story_item) return describe_item(tables.items[std::size_t(note.number < item_count ? note.number : 0)], note.number, note.what == story_item);
    std::vector<std::string> out;
    if (note.what == magic && note.number < party_slots) for (const auto action : memory::read_party(ram).members[std::size_t(note.number)].actions)
        if (const auto what = describe_action(action, tuning.data); !what.empty()) {
            const auto line = name(ram, 0x71, 0x6BCF, action + 0x6C) + " (" + std::to_string(action_cost(action, tuning.data)) + "): " + what;
            if (std::find(out.begin(), out.end(), line) == out.end()) out.push_back(line);
        }
    return out;
}

inline Explanation explanation(std::span<const std::uint8_t> ram, const Tuning& tuning) {
    Explanation e; e.lines = lines(ram, tuning); if (e.lines.empty()) return e;
    for (std::size_t c = 0; c < e.letters.size(); ++c) {
        auto& l = e.letters[c]; l.width = std::min<int>(ram[memory::in_code(0x69, std::uint32_t(0x7483 + ' ' + c))], 8);
        for (std::size_t y = 0; y < 10; ++y) l.rows[y] = ram[memory::in_code(0x6C, std::uint32_t(0x699C + c * 10 + y))];
    }
    e.letters['+' - ' '] = {{0, 0, 0, 0x40, 0x40, 0xE0, 0x40, 0x40, 0, 0}, 4};      // the game has none
    return e;
}

} // namespace ed::explain
