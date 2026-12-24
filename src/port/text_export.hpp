// Writes down every text that the player reads, from the player's own disc, as a file
// that translators' programs can open (.po): conversations with what they say in
// Japanese, names, menus, films and this port's own words. See languages/README.txt.
#pragma once
#include "../rules/describe.hpp"
#include "../rules/disc_difference.hpp"
#include "../rules/letters.hpp"
#include "story_memory.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ed::text_export {

using Bytes = std::vector<std::uint8_t>;
inline constexpr std::size_t area_step = 0x40000, area_offset = 0x1000, area_size = 0x20000, last_area = 0x1800000, one_with_pictures = 0x13C1000;

// The data track, of either version: the Japanese one is the English with some pieces replaced.
class DataTrack {
public:
    explicit DataTrack(const std::filesystem::path& iso) : in_(iso, std::ios::binary) {}
    void lay_over(DiscDifference d) { other_ = std::move(d); }
    bool ok() const { return bool(in_); }
    Bytes bytes(std::size_t at, std::size_t count) {
        Bytes b(count); in_.clear(); in_.seekg(std::streamoff(at)); in_.read(reinterpret_cast<char*>(b.data()), std::streamsize(count));
        if (in_.gcount() < std::streamsize(count)) b.resize(std::size_t(std::max<std::streamsize>(in_.gcount(), 0)));
        for (auto p = other_.pieces.lower_bound(std::uint32_t(at / 2048)); p != other_.pieces.end() && std::size_t(p->first) * 2048 < at + b.size(); ++p)
            for (std::size_t i = 0; i < 2048; ++i) { const auto place = std::size_t(p->first) * 2048 + i; if (place >= at && place < at + b.size()) b[place - at] = std::uint8_t(p->second[i]); }
        return b;
    }
private:
    std::ifstream in_; DiscDifference other_;
};

// All the texts of an area: by group, then by line, ready to be told.
inline std::map<int, std::vector<std::string>> area_texts(const Bytes& d) {
    std::map<int, std::vector<std::string>> out;
    const auto byte = [&](std::size_t at) -> std::uint8_t { return at < d.size() ? d[at] : 0; };
    const auto word = [&](std::size_t at) { return byte(at) | byte(at + 1) << 8; };
    if (d.size() < 16 || byte(0) != 0x4C || byte(3) != 0x4C || byte(6) != 0x4C) return out;
    const auto pointer = [&](std::size_t n) { return std::size_t(byte(n * 3)) * 0x2000 + std::size_t(word(n * 3 + 1)); };
    const auto scripts = pointer(3), table = pointer(4); if (scripts <= 15 || table <= scripts || table >= 0x18000) return out;
    const auto base = table - std::size_t(word(13)); std::vector<std::size_t> starts; auto end = table + 512;
    for (auto at = table; at < end; at += 2) { const auto v = std::size_t(word(at)); starts.push_back(v ? base + v : 0); if (v) end = std::min(end, std::max(base + v, at + 2)); }
    const auto shared = [&](int number) {
        std::string s; if (starts.size() < 2) return s; auto at = starts[1];
        for (int skip = number - 1; skip > 0 && at < d.size(); ++at) if (!d[at]) --skip;
        while (byte(at) && s.size() < 256) s += char(byte(at++));
        return s;
    };
    for (std::size_t group = 2; group < starts.size(); ++group) {
        const auto start = starts[group]; if (!start) continue;
        std::size_t stop = d.size(); for (const auto s : starts) if (s > start) stop = std::min(stop, s);
        const bool last = stop == d.size(); if (last) stop = std::min(start + 0x3000, d.size());
        auto from = start, before = start; Unpacker unpacker([&] { before = from; return byte(from++); }); auto& lines = out[int(group)];
        for (;;) {
            bool ended = false, odd = false; std::string raw;                    // first as it is packed, to see where it ends
            while (const auto c = unpacker.next()) { if (before >= stop || raw.size() > 1500) { ended = true; break; } raw += char(c); if (c == 4 || c == 5 || c == 6 || c == 8 || c == 9 || c == 11 || c == 12) odd = true; }
            if (ended || before >= stop) break;
            std::size_t at = 0; const auto line = prepare_text({[&] { return at < raw.size() ? std::uint8_t(raw[at++]) : std::uint8_t(0); }, shared});
            if (last && (line.size() > 230 || odd)) break;           // the last group's length isn't stored: what follows it isn't text
            lines.push_back(line);
        }
        while (!lines.empty() && lines.back().empty()) lines.pop_back();
        if (lines.empty()) out.erase(int(group));
    }
    return out;
}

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

// Texts of the menus and of battles lie one after the other in the program.
struct Stretch { const char* what; std::uint32_t bank, from, to; };
inline constexpr Stretch stretches[] = {
    {"a member's name", 0x71, 0x6AF6, 0x6B50}, {"an item", 0x71, 0x65C8, 0x6AF6}, {"a trap", 0x71, 0x65B7, 0x65C8}, {"a place", 0x71, 0x6BCF, 0x6E74}, {"a place", 0x71, 0x6595, 0x65B7}, {"magic", 0x71, 0x78AC, 0x7932},
    {"a battle", 0x71, 0x7090, 0x78AC}, {"the settings of the game", 0x71, 0x6B50, 0x6BCF},
    {"a menu", 0x6A, 0x6311, 0x6477}, {"a menu", 0x6A, 0x647B, 0x6494}, {"a menu", 0x6A, 0x7D40, 0x7D98}, {"a menu", 0x6A, 0x7D9E, 0x7F8E}, {"saving", 0x6B, 0x7776, 0x777D}, {"saving", 0x6B, 0x7887, 0x78F0}, {"saving", 0x6B, 0x79D6, 0x79E9},
    {"saving", 0x73, 0x66EF, 0x671D}, {"saving", 0x73, 0x6804, 0x6844}, {"what an item does", 0x69, 0x7E40, 0x7F35}, {"on or off", 0x69, 0x7517, 0x7522}, {"a shop", 0x6E, 0x7A94, 0x7AA8},
};

inline std::vector<translation::Entry> all_texts(const std::filesystem::path& english_disc, const std::filesystem::path& difference, const std::function<void(double)>& part = {}) {
    std::vector<translation::Entry> out; std::map<std::string, std::size_t> known;
    DataTrack english(english_disc), other(english_disc); bool both = false;
    if (std::ifstream in(difference, std::ios::binary); in) if (auto d = DiscDifference::read(in)) { other.lay_over(std::move(*d)); both = true; }
    const auto program = english.bytes(0x41000, 12 * 0x2000); if (program.size() < 12 * 0x2000) return out;
    Bytes ram(0x100 * 0x2000); std::copy(program.begin(), program.end(), ram.begin() + 0x68 * 0x2000);
    const auto name_of = [&](std::string_view text) { return translation::readable(text, [&](std::uint8_t c) { return story::letter_group(ram, c); }); };
    const auto add = [&](const std::string& context, std::string id, std::string note, std::string place) {
        const auto letters = translation::plain(id); if (std::none_of(letters.begin(), letters.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }) && context != "story") return;
        if (id.empty() || id.find("ususus") != std::string::npos) return;
        const auto [it, fresh] = known.emplace(id, out.size());
        if (!fresh) { auto& notes = out[it->second].notes; if (notes.size() < 6 && !note.empty() && std::find(notes.begin(), notes.end(), "#. " + note) == notes.end()) notes.push_back("#. " + note); return; }
        translation::Entry e; e.context = context; e.id = std::move(id); if (!note.empty()) e.notes.push_back("#. " + note); if (!place.empty()) e.notes.push_back("#: " + place); out.push_back(std::move(e));
    };
    // Names first: they turn up everywhere else.
    for (const auto& s : stretches) for (std::uint32_t at = s.from; at < s.to;) {
        const auto text = story::whole_text([&](int place) { return ram[memory::in_code(s.bank, std::uint32_t(place))]; }, int(at));
        if (!text.empty()) add(s.what, name_of(text), "", "");
        const auto start = at; at += std::uint32_t(text.size()) + 1; if (at <= start) break;
    }
    for (std::size_t at = area_offset; at < last_area; at += area_step) {
        if (part) part(double(at) / double(0x1C00000));
        if (at == one_with_pictures) continue;
        const auto texts = area_texts(english.bytes(at, area_size)); if (texts.empty()) continue;
        const auto originals = both ? area_texts(other.bytes(at, area_size)) : std::map<int, std::vector<std::string>>{}; char place[40];
        for (const auto& [group, lines] : texts) for (std::size_t i = 0; i < lines.size(); ++i) {
            std::string note; if (const auto g = originals.find(group); g != originals.end() && g->second.size() == lines.size()) note = japanese(g->second[i]);
            std::snprintf(place, sizeof place, "area%02x/%d:%d", unsigned(at >> 18), group, int(i)); add("story", name_of(lines[i]), note, place);
        }
    }
    // The films: a small script of its own beside each, see src/rules/subtitles.hpp.
    for (std::size_t film = 0x20; film < 0x80; ++film) {
        const auto head = english.bytes(film * area_step + area_offset, 4); if (head != Bytes{0x64, 0x2E, 0xA9, 0x16}) continue;
        if (part) part(0.86 + 0.14 * double(film - 0x20) / 0x60);
        const auto d = english.bytes(film * area_step + area_offset + 0x2C20D, 0x17F0); constexpr int first = 0xE800; const auto byte = [&](int at) { return at >= first && std::size_t(at - first) < d.size() ? int(d[std::size_t(at - first)]) : 0; };
        int at = 0; for (std::size_t i = 0; i + 10 < d.size(); ++i) if (d[i] == 0xAD && d[i + 3] == 0x85 && d[i + 4] == 0xDA && d[i + 5] == 0xAD && d[i + 8] == 0x85 && d[i + 9] == 0xDB) { const int p = d[i + 1] | d[i + 2] << 8; at = byte(p) | byte(p + 1) << 8; break; }
        constexpr int bytes[] = {1, 3, 1, 1, 1, 1, 1, 1, 2, 5, 6, 3, 2, 5, 8, 3, 7, 7, 7, 3, 3, 3, 1, 6, 3}; std::set<int> seen; std::string text;
        while (at >= first && at < first + int(d.size()) && seen.insert(at).second) {
            const int c = byte(at), word = byte(at + 1) | byte(at + 2) << 8; if (c >= 0x19 && c < 0x20) break;
            if (c >= 0x80) { text += char(byte(first + (c & 0x7F) * 2)); text += char(byte(first + (c & 0x7F) * 2 + 1)); ++at; continue; }
            if (c >= 0x20) { text += char(c); ++at; continue; }
            if (c == 0x02) text += '\r';
            if (c == 0x07 || c == 0x0B) { if (!text.empty()) { char place[24]; std::snprintf(place, sizeof place, "film%02x", unsigned(film)); add("a film", name_of(text), "", place); } text.clear(); }
            at = c == 0x0F ? (at + word) & 0xFFFF  : at + bytes[c] + (c == 0x0D ? word : 0);
        }
    }
    // What the port says about items and magic.
    const auto tables = memory::read_tables(ram); const auto ours = [&](const std::string& line) { std::string marked; for (std::size_t i = 0; i < line.size(); ++i) if (line[i] < '0' || line[i] > '9') marked += line[i]; else if (marked.empty() || marked.back() != '#') marked += '#'; add("port", marked, "", ""); };
    for (int i = 1; i < item_count; ++i) for (const auto& line : describe_item(tables.items[std::size_t(i)], i, false)) ours(line);
    ours(describe_item({}, 0, true)[0]);
    for (int i = 0; i < action_count; ++i) ours(describe_action(i, {}));
    static constexpr const char* own_words[] = {
#include "../window/words.inc"
    };
    for (const char* w : own_words) if (*w) add("port", w, "", "");
    return out;
}

inline std::string head(const std::string& language) {
    return "# Emerald Dragon, texts for a translation. How it works: README.txt in the folder \"languages\".\nmsgid \"\"\nmsgstr \"\"\n\"Project-Id-Version: Emerald Horn\\n\"\n\"Language: " + language + "\\n\"\n\"MIME-Version: 1.0\\n\"\n\"Content-Type: text/plain; charset=UTF-8\\n\"\n\"Content-Transfer-Encoding: 8bit\\n\"\n\n";
}

} // namespace ed::text_export
