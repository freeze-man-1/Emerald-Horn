#include "translation.hpp"
#include <algorithm>
#include <map>

namespace ed::translation {
namespace {

// ---- codes

struct Tag { std::uint8_t code; const char* name; int bytes; };
constexpr Tag tags[] = {
    {0x01, "choice", 0}, {0x02, "x", 1}, {0x03, "y", 1}, {0x04, "normal", 0}, {0x05, "small", 0}, {0x06, "narrow", 0}, {0x07, "/font", 0},
    {0x08, "right", 0}, {0x09, "left", 0}, {0x0A, "down", 0}, {0x0B, "up", 0}, {0x0C, "clear", 0}, {0x0E, "b", 0}, {0x0F, "/b", 0},
    {0x10, "speed", 1}, {0x11, "pause", 1}, {0x12, "wait", 0}, {0x13, "name", 1}, {0x14, "/c", 0}, {0x15, "c", 1}, {0x16, "box", 4}, {0x18, "window", 4},
    {0x19, "close", 0}, {0x1A, "text", 0}, {0x1B, "number", 0}, {0x1C, "smallnumber", 0}, {0x1D, "text", 1}, {0x1E, "number", 1},
};
// Signs of the game's fonts that aren't what ASCII says, and what to type for them.
constexpr struct { char ours; char32_t letter; } signs[] = {
    {'^', 0x2026}, {'_', 0x2014}, {'{', 0x201C}, {'}', 0x201D}, {'\'', 0x2019}, {'[', '<'}, {']', '>'}, {'%', 0x203B},
};
// These are gaps or have no picture. They keep a name.
constexpr std::string_view gaps = "`\"#$+<>@|~*\\";

bool digit(char c) { return c >= '0' && c <= '9'; }

// The number as it is written in a file, and back.
int shown_number(std::uint8_t code, std::uint8_t byte) {
    switch (code) {
    case 0x02: case 0x03: return byte & 0x40 ? byte : byte & 0x7F;
    case 0x13: case 0x16: case 0x18: return byte & 0x7F;
    case 0x15: return byte & 7;
    default: return byte;
    }
}
char stored_number(std::uint8_t code, int number) {
    switch (code) {
    case 0x02: case 0x03: return char(number & 0x40 ? number : number | 0x80);
    case 0x13: case 0x15: case 0x16: case 0x18: return char(number | 0x80);
    default: return char(number);
    }
}

// ---- letters

enum class Mark { grave, acute, circumflex, tilde, macron, breve, dot, two_dots, hook, ring, double_acute, caron, dot_below, comma_below, cedilla, ogonek, beside };
struct Accent { char32_t letter; char base; Mark mark; };
constexpr Accent accents[] = {
#include "accents.inc"
};
struct Drawn { char32_t letter; char like; std::uint8_t width; std::uint8_t rows[11]; };
constexpr Drawn drawn[] = {
#include "extra_letters.inc"
};
const Accent* accent_of(char32_t letter) { const auto* a = std::find_if(std::begin(accents), std::end(accents), [&](const Accent& x) { return x.letter == letter; }); return a == std::end(accents) ? nullptr : a; }
const Drawn* drawn_of(char32_t letter) { const auto* d = std::find_if(std::begin(drawn), std::end(drawn), [&](const Drawn& x) { return x.letter == letter; }); return d == std::end(drawn) ? nullptr : d; }

// Up to two rows of dots above a letter; the highest of `wide` bits is the leftmost.
struct Above { int wide; std::uint8_t rows[2]; };
Above above(Mark mark) {
    switch (mark) {
    case Mark::grave: return {2, {0b10, 0b01}};
    case Mark::acute: return {2, {0b01, 0b10}};
    case Mark::circumflex: return {3, {0b010, 0b101}};
    case Mark::caron: return {3, {0b101, 0b010}};
    case Mark::tilde: return {4, {0b0101, 0b1010}};
    case Mark::macron: return {3, {0, 0b111}};
    case Mark::breve: return {4, {0b1001, 0b0110}};
    case Mark::dot: return {1, {0, 1}};
    case Mark::two_dots: return {3, {0, 0b101}};
    case Mark::hook: return {2, {0b11, 0b01}};
    case Mark::ring: return {2, {0b11, 0b11}};
    case Mark::double_acute: return {4, {0b0101, 0b1010}};
    default: return {0, {0, 0}};
    }
}

Shape compose(const Accent& a, const GameLetter& game) {
    Shape s = game(a.base); auto& r = s.rows;                        // the font's ten rows are 1 to 10, the line is under row 9
    if (a.base == 'i' || a.base == 'j') if (a.mark < Mark::dot_below) r[1] = r[2] = r[3] = 0;
    int left = 8, right = -1; for (const auto row : r) for (int x = 0; x < 8; ++x) if (row & 0x80 >> x) { left = std::min(left, x); right = std::max(right, x); }
    if (right < 0) return s;
    const auto below = [&](int row, int bits, int wide, int x) { for (int i = 0; i < wide; ++i) if (bits >> (wide - 1 - i) & 1 && x + i >= 0 && x + i < 8) r[std::size_t(row)] |= std::uint8_t(0x80 >> (x + i)); };
    const int middle = (left + right) / 2;
    switch (a.mark) {
    case Mark::beside: { const int x = std::min(right + 2, 7); r[1] |= std::uint8_t(0x80 >> x); r[2] |= std::uint8_t(0x80 >> x); r[3] |= std::uint8_t(0x80 >> std::max(x - 1, 0)); s.width = std::max(s.width, std::min(x + 2, 9)); return s; }
    case Mark::cedilla: below(10, 0b01, 2, middle); below(11, 0b11, 2, middle); return s;
    case Mark::comma_below: below(10, 1, 1, middle); below(11, 0b10, 2, middle - 1); return s;
    case Mark::dot_below: below(11, 1, 1, middle); return s;
    case Mark::ogonek: below(10, 0b10, 2, right - 1); below(11, 0b11, 2, right - 1); return s;
    default: break;
    }
    // Tall letters give up two rows, so that there is room above them.
    const bool tall = r[1] || r[2];
    if (tall) { const std::array<std::uint8_t, 7> kept{r[1], r[2], r[4], r[5], r[6], r[8], r[9]}; r[1] = r[2] = 0; std::copy(kept.begin(), kept.end(), r.begin() + 3); }
    const auto mark = above(a.mark); int x = (left + right + 1 - mark.wide) / 2 + (a.mark == Mark::acute && (right - left) % 2 == 0);
    if (x < 0) { for (auto& row : r) row >>= -x; s.width = std::min(s.width - x, 9); x = 0; }
    const int top = tall ? 0 : 1;
    for (int i = 0; i < 2; ++i) for (int b = 0; b < mark.wide; ++b) if (mark.rows[i] >> (mark.wide - 1 - b) & 1 && x + b < 8) r[std::size_t(top + i)] |= std::uint8_t(0x80 >> (x + b));
    s.width = std::max(s.width, std::min(x + mark.wide + 1, 9));
    return s;
}

std::uint64_t hash_of(std::string_view s) { std::uint64_t h = 14695981039346656037u; for (const char c : s) { h ^= std::uint8_t(c); h *= 1099511628211u; } return h; }

std::string with_marks_for_numbers(const std::string& s, std::vector<std::string>* numbers) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        if (!digit(s[i])) { out += s[i++]; continue; }
        std::string n; while (i < s.size() && digit(s[i])) n += s[i++];
        out += '#'; if (numbers) numbers->push_back(n);
    }
    return out;
}

} // namespace

std::string to_utf8(char32_t c) {
    std::string out;
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    return out;
}
char32_t next_letter(std::string_view text, std::size_t& at) {
    const auto first = std::uint8_t(text[at++]); if (first < 0x80) return first;
    if (first < 0xC0) return 0xFFFD;
    int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1; char32_t code = first & (0x3F >> more);
    while (more--) { if (at >= text.size() || (std::uint8_t(text[at]) & 0xC0) != 0x80) return 0xFFFD; code = code << 6 | (std::uint8_t(text[at++]) & 0x3F); }
    return code;
}

int bytes_after(std::uint8_t code) { for (const auto& t : tags) if (t.code == code) return t.bytes; return 0; }

std::string readable(std::string_view text, const Group& group) {
    std::string out;
    const auto letters = [&](const auto& self, std::string_view part, int depth) -> void {
        for (const char ch : part) {
            const auto c = std::uint8_t(ch);
            if (c >= 0x80) { if (depth < 8) self(self, group(c), depth + 1); continue; }
            if (c < 0x20) continue;
            if (gaps.find(ch) != std::string_view::npos) { out += '{'; out += ch == '`' ? '_' : ch; out += '}'; continue; }
            const auto* sign = std::find_if(std::begin(signs), std::end(signs), [&](const auto& s) { return s.ours == ch; });
            if (sign != std::end(signs)) out += to_utf8(sign->letter); else out += ch;
        }
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = std::uint8_t(text[i]);
        if (c >= 0x20) { letters(letters, text.substr(i, 1), 0); continue; }
        if (c == 0x0D) { out += '\n'; continue; }
        const auto* tag = std::find_if(std::begin(tags), std::end(tags), [&](const Tag& t) { return t.code == c; }); if (tag == std::end(tags)) continue;       // 0, 17 and 1F do nothing
        out += '{'; out += tag->name;
        for (int k = 0; k < tag->bytes && i + 1 < text.size(); ++k) { out += c == 0x15 ? "" : " "; out += std::to_string(shown_number(c, std::uint8_t(text[++i]))); }
        out += '}';
    }
    return out;
}

std::string plain(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{') { const auto end = text.find('}', i + 1); if (end == std::string_view::npos) break; i = end; if (i + 1 < text.size() && text[i + 1] == '}') ++i; continue; }
        out += text[i] == '\n' ? ' ' : text[i];
    }
    return out;
}

std::optional<Shape> shape_of(char32_t letter, const GameLetter& game) {
    if (const auto* a = accent_of(letter)) return compose(*a, game);
    if (const auto* d = drawn_of(letter)) {
        if (d->like) return game(d->like);
        Shape s; std::copy(std::begin(d->rows), std::end(d->rows), s.rows.begin() + 1); s.width = d->width; return s;
    }
    return std::nullopt;
}
std::array<std::uint8_t, 10> ten_rows(const Shape& s) {
    std::array<std::uint8_t, 10> out; std::copy_n(s.rows.begin() + 1, 10, out.begin());
    if (s.rows[0]) { out[0] = s.rows[0]; out[1] = s.rows[1]; }       // a mark over a tall letter: the gap below it goes
    return out;
}
char stand_in(char32_t letter) { if (const auto* a = accent_of(letter)) return a->base; const auto* d = drawn_of(letter); return d ? d->like : '\0'; }
bool can_be_drawn(char32_t letter) { return accent_of(letter) || drawn_of(letter); }

std::string code_of(std::string_view text) { constexpr char hex[] = "0123456789abcdef"; auto h = hash_of(text); std::string out = "#"; for (int i = 60; i >= 0; i -= 4) out += hex[h >> i & 15]; return out; }
unsigned number_of(const std::string& name) { unsigned h = 2166136261u; for (const unsigned char c : name) h = (h ^ c) * 16777619u; return 100 + h % (last_number - 99); }

// ---- the file

std::vector<Entry> read_po(std::string_view file, std::vector<Problem>& problems) {
    std::vector<Entry> all; Entry e; std::string* to = nullptr; int number = 0; bool has_id = false, has_text = false;
    const auto end = [&] { if (has_id) all.push_back(std::move(e)); e = {}; to = nullptr; has_id = has_text = false; };
    if (file.starts_with("\xEF\xBB\xBF")) file.remove_prefix(3);
    while (!file.empty()) {
        const auto cut = file.find('\n'); auto line = file.substr(0, cut); file.remove_prefix(cut == std::string_view::npos ? file.size() : cut + 1); ++number;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
        if (line.empty()) { end(); continue; }
        if (line[0] == '#') {
            if (has_text) end();
            if (line.starts_with("#~")) continue;                    // what a program has put aside
            if (line.starts_with("#,")) { if (line.find("fuzzy") != std::string_view::npos) e.unsure = true; }
            else if (line.starts_with("#.") || line.starts_with("#:")) e.notes.emplace_back(line);
            else if (!line.starts_with("#|")) e.notes.emplace_back(line);
            continue;
        }
        const auto field = [&](std::string_view word, std::string& where) { if (!line.starts_with(word)) return false; line.remove_prefix(word.size()); while (!line.empty() && line.front() == ' ') line.remove_prefix(1); to = &where; return true; };
        if (line.starts_with("msgctxt") || (line.starts_with("msgid") && has_text)) if (has_text) end();
        if (field("msgctxt", e.context)) {}
        else if (field("msgid", e.id)) { has_id = true; e.line = number; }
        else if (field("msgstr", e.text)) has_text = true;
        if (!to || line.size() < 2 || line.front() != '"' || line.back() != '"') { problems.push_back({number, "this line can't be read. Texts stand in \"quotation marks\", and one inside a text is written \\\""}); continue; }
        line = line.substr(1, line.size() - 2);
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] != '\\' || i + 1 == line.size()) { *to += line[i]; continue; }
            const char c = line[++i]; if (c == 'n') *to += '\n'; else if (c == 't') *to += ' '; else if (c != 'r') *to += c;
        }
    }
    end();
    return all;
}

std::string write_po(const Entry& e) {
    std::string out; for (const auto& n : e.notes) out += n + "\n";
    if (e.unsure) out += "#, fuzzy\n";
    const auto field = [&](const char* word, const std::string& s) {
        std::string line; std::vector<std::string> lines;
        for (const char c : s) { if (c == '\n') { line += "\\n"; lines.push_back(std::move(line)); line.clear(); } else { if (c == '"' || c == '\\') line += '\\'; line += c; } }
        if (!line.empty() || lines.empty()) lines.push_back(line);
        out += word; if (lines.size() > 1) out += " \"\"\n"; else out += " ";
        for (const auto& l : lines) out += "\"" + l + "\"\n";
    };
    if (!e.context.empty()) field("msgctxt", e.context);
    field("msgid", e.id); field("msgstr", e.text);
    return out + "\n";
}

std::optional<std::string> Pack::bytes_of(std::string_view text, std::string& wrong) {
    std::string out; bool own = false;
    const auto letter = [&](char32_t c) {
        if (c == 0xA0 || c == 0x202F) { out += '`'; return true; }   // a space where no line may end
        if (c == '"') { out += out.empty() || out.back() == ' ' || out.back() == '\r' ? '{' : '}'; return true; }
        if (c == 0x2018) c = 0x2019;
        for (const auto& s : signs) if (s.letter == c) { out += s.ours; return true; }
        if (c >= 0x20 && c < 0x7F && c != '%' && gaps.find(char(c)) == std::string_view::npos) { out += char(c); return true; }
        auto it = numbers_.find(c);
        if (it == numbers_.end()) {
            if (!can_be_drawn(c)) { wrong = "there is no picture for the letter \"" + to_utf8(c) + "\""; return false; }
            if (letters.size() == 128) { wrong = "more than 128 different letters"; return false; }
            it = numbers_.emplace(c, int(letters.size())).first; letters.push_back(c);
        }
        own = true; out += char(0x80 + it->second); return true;
    };
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\n') { out += '\r'; ++i; continue; }
        if (text[i] != '{') { if (!letter(next_letter(text, i))) return std::nullopt; continue; }
        const auto end = text.find('}', i + 1);
        if (end == std::string_view::npos) { wrong = "a { without its }"; return std::nullopt; }
        auto inside = text.substr(i + 1, end - i - 1); i = end + 1;
        if (inside.size() == 1 && (inside[0] == '_' || gaps.find(inside[0]) != std::string_view::npos)) { out += inside[0] == '_' ? '`' : inside[0]; continue; }
        std::string word; std::vector<int> given; bool fine = true;
        for (std::size_t k = 0; k < inside.size();) {
            if (inside[k] == ' ') { ++k; continue; }
            if (digit(inside[k])) { int n = 0; while (k < inside.size() && digit(inside[k])) n = std::min(n * 10 + inside[k++] - '0', 999); given.push_back(n); if (n > 255) fine = false; continue; }
            if (!given.empty()) fine = false;
            word += inside[k++];
        }
        const auto* tag = std::find_if(std::begin(tags), std::end(tags), [&](const Tag& t) { return t.name == word && t.bytes == int(given.size()); });
        if (!fine || tag == std::end(tags)) { wrong = "{" + std::string(inside) + "} means nothing"; return std::nullopt; }
        out += char(tag->code); for (const int n : given) { const char byte = stored_number(tag->code, n); if (!byte && tag->code >= 0x1D) { wrong = "{" + std::string(inside) + "}: counts from 1"; return std::nullopt; } out += byte; }
    }
    return own ? own_letters + out : out;
}

std::optional<std::string> Pack::in_the_games_letters(std::string_view text, std::string& wrong) {
    Pack alone; auto bytes = alone.bytes_of(text, wrong);
    if (bytes && !alone.letters.empty()) { wrong = "the game's font has no \"" + to_utf8(alone.letters.front()) + "\""; return std::nullopt; }
    return bytes;
}

// The game keeps the line that is being told in 255 bytes. Its own long lines fit because
// common letter groups are one byte. The same is done here for those that need it, with the
// codes that no letter uses: the most frequent neighbours become one, again and again.
void Pack::shorten(std::vector<std::pair<std::uint64_t, int>>& long_ones) {
    std::vector<std::vector<int>> all;                               // letters as numbers; others get 256 added and never join
    for (const auto& [key, line] : long_ones) {
        std::vector<int> t; const auto& s = entries_[key].bytes; const bool own = s.starts_with(own_letters);
        for (std::size_t i = own ? 2 : 0; i < s.size(); ++i) { const auto c = std::uint8_t(s[i]); if (c >= 0x20) { t.push_back(c); continue; } t.push_back(256 + c); for (int k = bytes_after(c); k > 0 && i + 1 < s.size(); --k) t.push_back(256 + std::uint8_t(s[++i])); }
        all.push_back(std::move(t));
    }
    const auto length = [&](int c) { return c < 0x80 || c - 0x80 < int(letters.size()) ? std::size_t(1) : groups[std::size_t(c - 0x80) - letters.size()].size(); };
    const auto spelled = [&](int c) { return length(c) == 1 && (c < 0x80 || c - 0x80 < int(letters.size())) ? std::string(1, char(c)) : groups[std::size_t(c - 0x80) - letters.size()]; };
    while (letters.size() + groups.size() < 128) {
        std::unordered_map<int, int> count; int best = 0, most = 2;
        for (const auto& t : all) for (std::size_t i = 0; i + 1 < t.size(); ++i) if (t[i] < 256 && t[i + 1] < 256 && length(t[i]) + length(t[i + 1]) < 20) { const int pair = t[i] << 8 | t[i + 1], n = ++count[pair]; if (n > most || (n == most && pair < best)) { most = n; best = pair; } }
        if (!best) break;
        const int code = 0x80 + int(letters.size() + groups.size()); groups.push_back(spelled(best >> 8) + spelled(best & 255));
        for (auto& t : all) { std::size_t to = 0; for (std::size_t i = 0; i < t.size(); ++i) if (i + 1 < t.size() && t[i] == best >> 8 && t[i + 1] == (best & 255)) { t[to++] = code; ++i; } else t[to++] = t[i]; t.resize(to); }
    }
    for (std::size_t n = 0; n < all.size(); ++n) {
        std::string s = own_letters; for (const int c : all[n]) s += char(c & 255);
        auto& entry = entries_[long_ones[n].first];
        if (s.size() <= 250) { entry.bytes = std::move(s); continue; }
        problems.push_back({long_ones[n].second, "too long: about " + std::to_string(s.size() - 250) + " letters have to go"}); entries_.erase(long_ones[n].first); --translated;
    }
}

void Pack::read(std::string_view file) {
    std::vector<std::pair<std::uint64_t, int>> long_ones;
    for (const auto& e : read_po(file, problems)) {
        if (e.id.empty()) continue;
        ++texts; if (e.text.empty() || e.unsure) continue;
        const bool coded = e.id.size() == 17 && e.id[0] == '#' && std::all_of(e.id.begin() + 1, e.id.end(), [](char c) { return digit(c) || (c >= 'a' && c <= 'f'); });
        std::uint64_t key = 0; if (coded) for (std::size_t i = 1; i < 17; ++i) key = key << 4 | std::uint64_t(digit(e.id[i]) ? e.id[i] - '0' : e.id[i] - 'a' + 10); else key = hash_of(e.id);
        Entry entry; entry.text = e.text;
        if (e.context != "port") {                                   // our own words are never told by the game, and can have any letter
            std::string wrong; auto bytes = bytes_of(e.text, wrong);
            if (!bytes) { problems.push_back({e.line, wrong}); continue; }
            if (bytes->size() > 250 && !entries_.contains(key)) long_ones.push_back({key, e.line});
            entry.bytes = std::move(*bytes);
        }
        if (entries_.emplace(key, std::move(entry)).second) ++translated; else --texts;
    }
    if (!long_ones.empty()) shorten(long_ones);
    std::sort(problems.begin(), problems.end(), [](const Problem& a, const Problem& b) { return a.line < b.line; });
}

const std::string* Pack::find(std::string_view text) const {
    if (text.empty()) return nullptr;
    const auto it = entries_.find(hash_of(text)); return it == entries_.end() || it->second.bytes.empty() ? nullptr : &it->second.bytes;
}
std::optional<std::string> Pack::words(const std::string& english) const {
    if (english.empty()) return std::nullopt;
    if (const auto it = entries_.find(hash_of(english)); it != entries_.end()) return it->second.bytes.empty() ? it->second.text : plain(it->second.text);
    std::vector<std::string> numbers; const auto marked = with_marks_for_numbers(english, &numbers); if (numbers.empty()) return std::nullopt;
    const auto it = entries_.find(hash_of(marked)); if (it == entries_.end()) return std::nullopt;
    std::string out; std::size_t next = 0; for (const char c : it->second.text) if (c == '#' && next < numbers.size()) out += numbers[next++]; else out += c;
    return out;
}
std::string Pack::utf8(std::string_view bytes) const {
    std::string out; bool own = false;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto c = std::uint8_t(bytes[i]);
        if (c == 0x17) { own = true; continue; }
        if (c < 0x20) { i += std::size_t(bytes_after(c)); continue; }
        if (c >= 0x80) { if (own && c - 0x80u < letters.size()) out += to_utf8(letters[c - 0x80u]); continue; }
        const auto* sign = std::find_if(std::begin(signs), std::end(signs), [&](const auto& s) { return s.ours == char(c); });
        if (c == '`') out += ' '; else if (sign != std::end(signs)) out += to_utf8(sign->letter); else if (gaps.find(char(c)) == std::string_view::npos) out += char(c);
    }
    return out;
}

} // namespace ed::translation
