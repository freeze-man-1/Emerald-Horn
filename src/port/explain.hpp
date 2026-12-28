// "Explain items and magic", an extra: the menus note what the cursor is on, and a
// line below the game's windows says what it does. Drawn on the finished picture.
#pragma once
#include "../rules/describe.hpp"
#include "language_files.hpp"
#include "party_memory.hpp"
#include "renderer.hpp"
#include "story_memory.hpp"
#include <span>
#include <string>
#include <vector>

namespace ed::explain {

enum What { nothing, item, story_item, magic, spell };               // magic: `number` is a member's slot; spell: one action
struct Note { What what = nothing; int number = 0, pictures = 0; };
inline Note note;
inline void on(What what, int number) { note = {what, number, 4}; }  // said again in every picture while it lasts

// For the next picture: nothing if no menu asked lately.
inline std::vector<std::string> lines(std::span<const std::uint8_t> ram, const Tuning& tuning) {
    if (note.pictures <= 0) return {};
    --note.pictures;
    auto tables = memory::read_tables(ram); apply_changes(tables, tuning.data);
    if (note.what == item || note.what == story_item) {
        auto out = describe_item(tables.items[std::size_t(note.number < item_count ? note.number : 0)], note.number, note.what == story_item); for (auto& line : out) line = language::say(line); return out;
    }
    std::vector<std::string> out;
    const auto spell_line = [&](int action, const std::string& what) { return story::listed_name(ram, 0x7090, action + 0x6C) + " (" + std::to_string(action_cost(action, tuning.data)) + "): " + language::say(what); };
    if (note.what == spell) { if (note.number == 1) out.push_back(language::say("Shoots or strikes, as far as the weapon reaches")); else if (const auto what = describe_action(note.number, tuning.data); !what.empty()) out.push_back(spell_line(note.number, note.number == 0x11 ? what + "; needs room in front" : what)); return out; }
    const auto party = memory::read_party(ram);
    if (note.what == magic && note.number < party_slots) for (const auto action : party.members[std::size_t(note.number)].actions)
        if (const auto what = describe_action(action, tuning.data); !what.empty()) {
            const auto line = spell_line(action, what);
            if (std::find(out.begin(), out.end(), line) == out.end()) out.push_back(line);
        }
    return out;
}

// The windows that are open, in dots. The one opened last is kept apart by the game.
inline std::vector<Explanation::Area> windows(std::span<const std::uint8_t> ram) {
    std::vector<Explanation::Area> all; const int open = ram[memory::work(0x3121)]; if (open < 1 || open > 8) return all;
    for (int i = 0; i < open; ++i) {
        const auto part = [&](std::uint32_t k) { return 8 * int(i == open - 1 ? ram[memory::work(0x2077 + k)] : ram[memory::in_code(0x6C, 0x77C2 + 8 * k + std::uint32_t(i))]); };
        all.push_back({part(0), part(1), part(2), part(3)});
    }
    return all;
}
// The list at the right with nothing below it: there is room for a window. Down to dot 224, which every screen shows.
inline bool find_room(std::span<const std::uint8_t> ram, Explanation& e, int needed) {
    const auto all = windows(ram);
    for (const auto& w : all) {
        if (w.x < 128 || w.x + w.w != 256 || w.w < 72 || w.y + w.h + needed > 224) continue;
        const Explanation::Area room{w.x, w.y + w.h, w.w, needed};
        const bool free = std::none_of(all.begin(), all.end(), [&](const auto& o) { return o.x < room.x + room.w && room.x < o.x + o.w && o.y < room.y + room.h && room.y < o.y + o.h; });
        if (free) { e.list = w; e.box = room; return true; }
    }
    return false;
}

inline Explanation explanation(std::span<const std::uint8_t> ram, const Tuning& tuning) {
    Explanation e; e.lines = lines(ram, tuning); if (e.lines.empty()) return e;
    for (std::size_t c = 0; c < e.letters.size(); ++c) {
        auto& l = e.letters[c]; l.width = std::min<int>(ram[memory::in_code(0x69, std::uint32_t(0x7483 + ' ' + c))], 8);
        for (std::size_t y = 0; y < 10; ++y) l.rows[y] = ram[memory::in_code(0x6C, std::uint32_t(0x699C + c * 10 + y))];
    }
    if (translation::now) for (const auto& line : e.lines) for (std::size_t at = 0; at < line.size();) {
        const auto letter = translation::next_letter(line, at); if (letter < 0x80 || e.others.contains(letter)) continue;
        const auto shape = translation::shape_of(letter, [&](char c) { translation::Shape s; const auto& l = e.letters[std::size_t(c - ' ')]; std::copy(l.rows.begin(), l.rows.end(), s.rows.begin() + 1); s.width = l.width; return s; });
        Explanation::Letter l; if (shape) { l.rows = translation::ten_rows(*shape); l.width = shape->width; } e.others[letter] = l;
    }
    e.letters['+' - ' '] = {{0, 0, 0, 0x40, 0x40, 0xE0, 0x40, 0x40, 0, 0}, 4};      // the game has none
    // Two short sentences share a line, so that less of the menu is hidden.
    const bool spells = note.what == spell || e.lines[0].find("):") != std::string::npos;
    const auto wide = [&](const std::string& line) { int n = 0; for (std::size_t i = 0; i < line.size();) n += e.letter(translation::next_letter(line, i)).width; return n; };
    if (!spells) {                                                    // in the corner below the list, a word at a time
        std::vector<std::string> narrow; const auto list = windows(ram); int width = 0; for (const auto& w : list) if (w.x >= 128 && w.x + w.w == 256) width = std::max(width, w.w);
        width -= 2 * Explanation::border + 2; bool fits = width > 60;
        for (const auto& line : e.lines) {
            std::string now;
            for (std::size_t at = 0; at < line.size();) {
                const auto end = std::min(line.find(' ', at), line.size()); const auto word = line.substr(at, end - at); at = end + 1;
                if (word.empty()) continue;
                if (wide(word) > width) fits = false;
                if (!now.empty() && wide(now + ' ' + word) > width) { narrow.push_back(now); now.clear(); }
                now += (now.empty() ? "" : " ") + word;
            }
            if (!now.empty()) narrow.push_back(now);
        }
        if (fits && find_room(ram, e, int(narrow.size()) * 10 + 2 * Explanation::border + 1)) { e.lines = narrow; return e; }
    }
    for (std::size_t i = 0; !spells && i + 1 < e.lines.size();) if (const std::string gap = e.lines[i].ends_with(',') ? " " : "  "; wide(e.lines[i] + gap + e.lines[i + 1]) <= 246) { e.lines[i] += gap + e.lines[i + 1]; e.lines.erase(e.lines.begin() + std::ptrdiff_t(i) + 1); } else ++i;
    return e;
}

} // namespace ed::explain
