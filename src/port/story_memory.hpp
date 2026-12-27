// Connects the script engine and the text decoder to the original's memory.
#pragma once
#include "../rules/letters.hpp"
#include "../rules/script.hpp"
#include "../rules/text.hpp"
#include "../rules/translation.hpp"
#include "battle_memory.hpp"
#include "language.hpp"
#include "mod_scripts.hpp"
#include "party_memory.hpp"
#include "../rules/turns.hpp"
#include "pce/runtime.hpp"
#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ed {

// The 64 KB the processor sees. With `keep` set, writes are collected instead of
// made, so a command can be tried without touching the game.
class MappedMemory : public ScriptMemory {
public:
    MappedMemory(std::span<std::uint8_t> ram, std::array<std::uint8_t, 8> map, bool keep) : map(map), ram(ram), keep(keep) {}
    std::uint32_t where(std::uint16_t at) const { return std::uint32_t(map[at >> 13]) << 13 | (at & 0x1FFF); }
    std::uint8_t read(std::uint16_t at) const override {
        const auto place = where(at);
        if (keep) for (auto w = kept.rbegin(); w != kept.rend(); ++w) if (w->first == place) return w->second;
        return ram[place];
    }
    void write(std::uint16_t at, std::uint8_t value) override {
        if (keep) kept.emplace_back(where(at), value); else ram[where(at)] = value;
    }
    void show(int bank) override { for (int i = 0; i < 3; ++i) map[4 + i] = std::uint8_t(bank + i); }
    int shown() const override { return map[4]; }
    std::span<const std::uint8_t> memory() const { return ram; }
    std::optional<ScriptPlace> instead_of(std::uint16_t table, std::uint8_t id) override { return keep ? std::nullopt : mod_scripts::instead_of(ram, table, id); }
    std::optional<ScriptPlace> named(std::uint32_t key) override { return keep ? std::nullopt : mod_scripts::named(ram, key); }
    void next_line(std::uint32_t text, int line, int times) override { if (!keep) mod_scripts::next_line(ram, text, line, times); }

    std::array<std::uint8_t, 8> map;
    std::vector<std::pair<std::uint32_t, std::uint8_t>> kept;
private:
    std::span<std::uint8_t> ram;
    bool keep;
};

namespace story {

inline constexpr std::uint16_t next_command = 0x609D;            // the script engine's main loop, in bank $6E
inline constexpr std::uint16_t prepare_checked = 0x7D18, prepare_unchecked = 0x7D1B;

inline bool in_engine(const pce::Cpu& cpu, std::span<const std::uint8_t> ram) {
    return cpu.mpr[3] == 0x6E && cpu.mpr[1] == 0xF8 && cpu.mpr[7] == 0x87 && ram[memory::in_code(0x6E, 0x609D)] == 0xA0 && ram[memory::in_code(0x6E, 0x609F)] == 0xB2;
}

// The randomizer: chests and people name what they give here, for the text and for the bag.
inline const Tuning* tuning = nullptr;                               // the player's settings
inline constexpr std::uint16_t gift = 0x3261; inline constexpr std::uint8_t set_byte = 0xD5;
inline int gift_here(std::span<const std::uint8_t> ram, int item) {      // what `item` is in this room; the field guide asks too
    if (!tuning || !tuning->random.on(tuning->random.items)) return item;
    const auto room = std::uint32_t(ram[memory::work(0x263A)] << 8 | ram[memory::work(0x263B)]);
    return other_item(memory::read_tables(ram), item, shuffled(tuning->random.seed, room, std::uint32_t(item)), false);
}

// Runs one command on `m`. The generator's state lives in the game's memory.
inline bool step(MappedMemory& m) {
    Random random{m.read(0x2249), m.read(0x224A), m.read(0x224B)};
    const auto before = random;
    ScriptMachine machine(m, random);
    const int place = m.word(0x2093); const bool gives = m.read(std::uint16_t(place)) == set_byte && m.read(std::uint16_t(place + 1)) == 0x2F;
    if (!machine.step()) return false;
    if (gives) m.write(gift, std::uint8_t(gift_here(m.memory(), m.read(gift))));
    m.show(m.read(std::uint16_t(0x2ABC + m.read(0x2097))));      // the main loop brings the script back into view
    if (random.low != before.low) m.write(0x2249, random.low);
    if (random.high != before.high) m.write(0x224A, random.high);
    return true;
}

// ---- other languages (see translation.hpp): what the player reads instead of a text

inline std::string letter_group(std::span<const std::uint8_t> ram, std::uint8_t code) {
    const auto* entry = &ram[memory::in_code(0x71, 0x6E74) + (code - 0x80) * 4]; std::string out;
    for (int i = 0; i < 4 && entry[i]; ++i) out += char(entry[i]);
    return out;
}
// Common letters that stand together become one byte, as the game's own long texts have it.
inline std::string with_letter_groups(std::span<const std::uint8_t> ram, const std::string& text) {
    std::vector<std::string> groups; for (int c = 0x80; c < 0x100; ++c) groups.push_back(spell_out(std::string(1, char(c)), [&](std::uint8_t g) { return letter_group(ram, g); }));
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        const auto c = std::uint8_t(text[i]); if (c < 0x20) { const auto all = std::size_t(1 + translation::bytes_after(c)); out += text.substr(i, all); i += all; continue; }
        std::size_t best = 128, length = 1; for (std::size_t g = 0; g < groups.size(); ++g) if (groups[g].size() > length && text.compare(i, groups[g].size(), groups[g]) == 0) { best = g; length = groups[g].size(); }
        if (best == 128) out += text[i]; else out += char(0x80 + best);
        i += length;
    }
    return out;
}
inline std::function<void(const std::string&)> untranslated;         // for whoever wants to know what is missing
inline const std::string* other_words(std::span<const std::uint8_t> ram, std::string_view text) {
    if (!translation::now || text.empty() || text.find(translation::own_letters) != std::string_view::npos) return nullptr;
    const auto name = translation::readable(text, [&](std::uint8_t c) { return letter_group(ram, c); });
    const auto* found = translation::now->find(name);
    if (!found && untranslated && translation::plain(name).find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != std::string::npos) untranslated(name);
    return found;
}
// Up to the closing zero. A zero can also belong to a code. Empty if it doesn't end.
template <class Get> std::string whole_text(Get get, int at) {
    std::string out;
    for (int guard = 0; guard < 600; ++guard) {
        const std::uint8_t c = get(at++); if (!c) return out;
        out += char(c); if (c < 0x20) for (int i = translation::bytes_after(c); i > 0; --i) out += char(get(at++));
    }
    return {};
}

// The packed text of the area that is loaded.
class AreaText {
public:
    explicit AreaText(std::span<const std::uint8_t> ram) : ram(ram), area(std::uint32_t(ram[memory::work(0x203F)]) << 13) {
        base = area + (std::uint32_t(at(12)) << 13); table = base + (at(13) | at(14) << 8);
    }
    std::string prepare(int group, int number) const {
        const auto start = group_start(group); auto from = start;
        Unpacker unpacker([&] { return byte(from++); });
        TextSource source{[&] { return unpacker.next(); }, [&](int phrase) { return shared(phrase); }};
        for (int skip = number, guard = 0; skip > 0 && guard < 0x10000; ++guard) if (!unpacker.next()) --skip;
        return prepare_text(source);
    }
    // Phrases used by several strings are stored plainly in group 1, counted from 1.
    std::string shared(int number) const {
        auto from = group_start(1); std::string out;
        for (int skip = number - 1, guard = 0; skip > 0 && guard < 0x2000; ++guard) if (!byte(from++)) --skip;
        while (const auto c = byte(from++)) { out += char(c); if (out.size() > 255) break; }
        return out;
    }
    std::string letters(std::uint8_t code) const { return letter_group(ram, code); }
    std::string plain(const std::string& prepared) const { return spell_out(prepared, [&](std::uint8_t code) { return letters(code); }); }
private:
    std::span<const std::uint8_t> ram; std::uint32_t area, base = 0, table = 0;
    std::uint8_t byte(std::uint32_t place) const { return place < ram.size() ? ram[place] : 0; }
    std::uint8_t at(int offset) const { return byte(area + offset); }
    std::uint32_t group_start(int group) const { return base + (byte(table + group * 2) | byte(table + group * 2 + 1) << 8); }
};

// The Japanese version writes kana in one byte, and 0E and 0F say whether they are
// katakana or hiragana. Kanji are Shift-JIS.
inline std::string japanese(std::string_view text) {
    std::string out; bool katakana = false;
    static constexpr const char32_t kana[] = U"。「」、・ヲァィゥェォャュョッーアイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワン゛゜";
    static constexpr std::u32string_view voiced_from = U"カキクケコサシスセソタチツテトハヒフヘホウ", voiced_to = U"ガギグゲゴザジズゼゾダヂヅデドバビブベボヴ", half_from = U"ハヒフヘホ", half_to = U"パピプペポ";
    std::u32string all;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = std::uint8_t(text[i]);
        if (c == 0x0E) { katakana = true; continue; }
        if (c == 0x0F) { katakana = false; continue; }
        if (c == 0x0D || c == 0x0C || c == 0x12) { if (!all.empty() && all.back() != U' ') all += U' '; continue; }
        if (c < 0x20) { if (c == 0x13) all += U"〔名〕"; else if (c >= 0x1A && c <= 0x1E) all += U"〔…〕"; i += std::size_t(translation::bytes_after(c)); continue; }
        // Kana with marks are the small letters of ASCII.
        if (c >= 'a' && c <= 'z') { const char32_t k = U"ガギグゲゴザジズゼゾダヂヅデドバビブベボパピプペポヴ"[c - 'a']; all += katakana || c == 'z' ? k : k - 0x60; continue; }
        if (c == 0x80 || c == 0xA0 || c == 0xE0) { all += U' '; continue; }        // gaps of several widths
        if (c < 0x80) { all += char32_t(c); continue; }
        if (c >= 0xA1 && c <= 0xDF) {
            char32_t k = kana[c - 0xA1];
            if ((k == U'゛' || k == U'゜') && !all.empty()) {
                auto& was = all.back(); const bool hira = was >= 0x3041 && was <= 0x3096; const char32_t kata = hira ? was + 0x60 : was; const auto& from = k == U'゛' ? voiced_from : half_from; const auto& to = k == U'゛' ? voiced_to : half_to;
                if (const auto at = from.find(kata); at != from.npos) { was = hira && to[at] != U'ヴ' ? to[at] - 0x60 : to[at]; continue; }
            }
            if (!katakana && k >= 0x30A1 && k <= 0x30F6) k -= 0x60;
            all += k; continue;
        }
        if (i + 1 < text.size()) { const auto letter = unicode_of({LetterName::full, std::uint16_t(c << 8 | std::uint8_t(text[i + 1])), false}); all += letter ? letter : U'〓'; ++i; }
    }
    for (const auto c : all) out += translation::to_utf8(c);
    return out;
}

// The nth name of a list in bank $71, in letters: as the English game has it, or in the player's language (UTF-8).
inline std::string listed_name(std::span<const std::uint8_t> game, std::uint32_t list, int number) {
    // The Japanese game has things, people and actions elsewhere; all else is asked in English.
    const std::uint32_t theirs = !language::is_japanese() ? 0 : list == 0x65C8 ? 0x65BD : list == 0x6AF6 ? 0x6C28 : list == 0x6BCF ? 0x6D30 : 0;
    const auto ram = theirs ? game : language::with_names(game); if (ram.empty()) return {};
    auto at = memory::in_code(0x71, theirs ? theirs : list); std::string packed;
    for (int skip = number, guard = 0; skip > 0 && guard < 0x1000; ++guard) if (!ram[at++]) --skip;
    while (ram[at] && packed.size() < 40) packed += char(ram[at++]);
    if (theirs) { auto text = japanese(packed); while (text.ends_with(' ')) text.pop_back(); return text; }
    if (const auto* other = other_words(ram, packed)) return translation::now->utf8(*other);
    auto text = AreaText(ram).plain(packed); std::erase_if(text, [](char c) { return c < ' ' || c > '~'; }); return text;
}

// What the original's text routine writes: the text at the pointer in $7E, which
// ends up at the closing zero. Nothing if the message buffer couldn't hold it.
struct Prepared { std::vector<std::pair<std::uint32_t, std::uint8_t>> writes; };
inline std::optional<Prepared> prepare(std::span<const std::uint8_t> ram, int number, bool checked, const TextChanges& changes, const std::optional<mod_scripts::OwnText>& own = {}) {
    const AreaText text(ram);
    // A mod's script can bring the text along. One that it has left as it was is told like any other, translated too.
    auto line = own && number == 0xFF ? std::string() : text.prepare(ram[memory::work(0x20AB)], number);
    if (own && (number == 0xFF || mod_scripts::number_of_text(translation::readable(line, [&](std::uint8_t c) { return letter_group(ram, c); })) != own->reads_like)) line = own->bytes.size() > 200 ? with_letter_groups(ram, own->bytes) : own->bytes;
    else if (const auto* other = other_words(ram, line)) line = *other;
    else if (!changes.empty()) if (const auto* other = changes.find(text.plain(line))) line = *other;
    const int to = ram[memory::work(0x207E)] | ram[memory::work(0x207F)] << 8, end = to + int(line.size());
    // Names for a message are put at $E200 first.
    const bool name = to >= 0xE000 && end < 0xE800 && !checked;
    if (!name && (to < 0x2000 || end >= 0x4000 || (checked && end >= 0x3223))) return std::nullopt;
    const auto place = [&](int at) { return name ? memory::stats(std::uint32_t(at)) : memory::work(std::uint32_t(at)); };
    Prepared out;
    for (int i = 0; i < int(line.size()); ++i) out.writes.emplace_back(place(to + i), std::uint8_t(line[i]));
    out.writes.emplace_back(place(end), 0);
    out.writes.emplace_back(memory::work(0x207E), std::uint8_t(end)); out.writes.emplace_back(memory::work(0x207F), std::uint8_t(end >> 8));
    return out;
}

} // namespace story
} // namespace ed
