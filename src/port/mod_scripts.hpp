// Scripts that mods bring along: which of the game's they stand in for, and where they lie
// while they run.
//
// They are the game's own bytecode (made by modding/js_mods.cpp), and the ordinary script
// engine runs them. Their room is a stretch of the console's address space where the original
// console has nothing: each script is copied there when it is wanted. That stretch belongs to
// the machine, so saved states, rewinding and the film theater carry a scene of a mod along,
// even into a game where that mod is switched off. The room is used round and round.
//
// Nothing here knows about JavaScript, and without mods nothing here is ever done.
#pragma once
#include "../rules/script.hpp"
#include "battle_memory.hpp"
#include "language.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ed::mod_scripts {

inline constexpr int first_bank = 0x90, last_bank = 0xEF;        // 768 KB
inline constexpr bool here(int bank) { return bank >= first_bank && bank <= last_bank; }

struct Script {
    std::string id, mod;                                         // "03/13/02/2a", or a name that a mod has chosen
    std::uint32_t key = 0;                                       // stands for the name in the bytecode
    int area = -1, group = 0, table = 0, number = 0;             // -1: only run by name
    std::vector<std::uint8_t> code;                              // with its texts behind it
    std::vector<std::string> calls;                              // names of scripts that it runs
    std::vector<int> originals;                                  // where in it what stood there before is run
    const Script* before = nullptr;                              // the same place, changed by an earlier mod
    std::uint32_t lies_at = 0;                                   // where its copy was put last
};
inline std::vector<std::unique_ptr<Script>> all;                 // of all mods that are on; later ones win
inline std::uint32_t wanted_scene = 0;                           // a hook wants this script to begin at the next step
inline std::uint32_t key_of(std::string_view name) { std::uint32_t h = 2166136261u; for (const unsigned char c : name) h = (h ^ c) * 16777619u; return h ? h : 1; }

using Ram = std::span<const std::uint8_t>;
using Memory = std::span<std::uint8_t>;

// ---------------------------------------------------------------- the room

struct Header { char name[4]; std::uint32_t next, text; std::uint8_t line, times; };       // text: what the next line says instead
inline constexpr std::uint32_t room = std::uint32_t(first_bank) << 13, room_end = std::uint32_t(last_bank + 1) << 13, first_place = room + 64;
inline Header header(Ram ram) { Header h; std::memcpy(&h, ram.data() + room, sizeof h); if (std::memcmp(h.name, "EDJS", 4) || h.next < first_place || h.next > room_end) h = {{'E', 'D', 'J', 'S'}, first_place, 0, 0, 0}; return h; }
inline void keep(Memory ram, const Header& h) { std::memcpy(ram.data() + room, &h, sizeof h); }

// The area's lists of scripts: where a table begins, as scripts count, or 0.
inline int table_of(Ram ram, int group, int table) {
    const auto byte = [&](std::uint32_t at) { return at < ram.size() ? int(ram[at]) : 0; }; const auto word = [&](std::uint32_t at) { return byte(at) | byte(at + 1) << 8; };
    const auto area = std::uint32_t(ram[memory::work(0x203F)]) << 13, base = area + (std::uint32_t(byte(area + 9)) << 13);
    const int list = word(base + std::uint32_t(word(area + 10) + 2 * group)); return list ? word(base + std::uint32_t(list + 2 * table)) : 0;
}
inline int area_now(Ram ram) { return ram[memory::work(0x2643)]; }
// Where the game's own script begins, or 0 if it has none there.
inline int own_script(Ram ram, const Script& s) {
    if (s.area != area_now(ram)) return 0;
    const int table = table_of(ram, s.group, s.table); if (!table) return 0;
    const auto base = std::uint32_t(ram[memory::work(0x2F49)]) << 13;
    for (int i = 0; i < 85; ++i) { const auto at = base + std::uint32_t(table + 3 * i); if (at + 2 >= ram.size() || !ram[at]) break; if (ram[at] == s.number) return ram[at + 1] | ram[at + 2] << 8; }
    return 0;
}

// Copies a script into the room, unless it is there already, and says where it begins.
inline ScriptPlace place(Memory ram, Script& s) {
    auto code = s.code;
    for (const int at : s.originals) {                           // "what was here before" is the earlier mod's, or the game's
        const auto put = [&](int kind, std::uint32_t value) { code[std::size_t(at + 1)] = std::uint8_t(kind); for (int i = 0; i < 4; ++i) code[std::size_t(at + 2 + i)] = std::uint8_t(value >> 8 * i); };
        if (s.before) put(1, s.before->key); else put(5, std::uint32_t(own_script(ram, s)));
    }
    const auto size = std::uint32_t(code.size());
    if (!s.lies_at || s.lies_at + size > room_end || std::memcmp(ram.data() + s.lies_at, code.data(), size)) {
        auto h = header(ram); auto at = (h.next + 15) & ~15u; if (at + size > room_end) at = first_place;
        std::memcpy(ram.data() + at, code.data(), size); h.next = at + size; keep(ram, h); s.lies_at = at;
    }
    return {std::uint8_t(s.lies_at >> 13), std::uint16_t(0x8000 | (s.lies_at & 0x1FFF))};
}

// Asked at every place where the game looks for a script in a table of the area.
inline std::optional<ScriptPlace> instead_of(Memory ram, int table, int number) {
    if (all.empty() || language::is_japanese()) return std::nullopt;      // the numbers and texts are those of the English version
    const int area = area_now(ram);
    for (auto s = all.rbegin(); s != all.rend(); ++s) if ((*s)->number == number && (*s)->area == area && table_of(ram, (*s)->group, (*s)->table) == table) return place(ram, **s);
    return std::nullopt;
}
inline std::optional<ScriptPlace> named(Memory ram, std::uint32_t key) {
    for (auto s = all.rbegin(); s != all.rend(); ++s) if ((*s)->key == key) return place(ram, **s);
    return std::nullopt;
}

// ---------------------------------------------------------------- texts

// In front of a line that has a text of its own; the line itself is unpacked a moment later.
inline void next_line(Memory ram, std::uint32_t text, int line, int times) { auto h = header(ram); h.text = text; h.line = std::uint8_t(line); h.times = std::uint8_t(times); keep(ram, h); }
struct OwnText { std::uint64_t reads_like; std::string bytes; };   // `reads_like`: which text the mod's file has, as a number
inline constexpr int text_head = 10;                             // that number and the length
inline std::optional<OwnText> own_text(Memory ram, int line) {
    if (std::memcmp(ram.data() + room, "EDJS", 4)) return std::nullopt;
    auto h = header(ram); if (!h.times || h.line != line || h.text < room || h.text + text_head > room_end) return std::nullopt;
    --h.times; keep(ram, h);
    OwnText t; std::memcpy(&t.reads_like, ram.data() + h.text, 8); const auto size = std::uint32_t(ram[h.text + 8] | ram[h.text + 9] << 8);
    if (size > 0x400 || h.text + text_head + size > room_end) return std::nullopt;
    t.bytes.assign(reinterpret_cast<const char*>(ram.data()) + h.text + text_head, size); return t;
}
inline std::uint64_t number_of_text(std::string_view text) { std::uint64_t h = 14695981039346656037u; for (const unsigned char c : text) { h ^= c; h *= 1099511628211u; } return h; }

} // namespace ed::mod_scripts
