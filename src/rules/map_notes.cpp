#include "map_notes.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>
#include <tuple>

namespace ed::notes {
namespace {
std::string trimmed(std::string_view s) {
    const auto from = s.find_first_not_of(" \t"); if (from == s.npos) return {};
    return std::string(s.substr(from, s.find_last_not_of(" \t") - from + 1));
}
// note 0d 1f 34 20 chest | Name of the place | Chest I can't reach
std::optional<Note> note_in(const std::string& line) {
    std::istringstream text(line); std::string kind, sign, rest; Note n;
    if (!(text >> kind) || kind != "note" || !(text >> std::hex >> n.area >> n.room >> std::dec >> n.x >> n.y >> sign)) return std::nullopt;
    if (n.area < 0 || n.area > 255 || n.room < 0 || n.room > 255 || n.x < 0 || n.y < 0 || n.x >= 2032 || n.y >= 2032) return std::nullopt;
    std::getline(text, rest); if (const auto bar = sign.find('|'); bar != sign.npos) { rest = sign.substr(bar) + rest; sign.resize(bar); }
    const auto known = std::find(sign_words.begin(), sign_words.end(), sign); if (known != sign_words.end()) n.sign = Sign(known - sign_words.begin()); else n.other_sign = sign;
    if (rest = trimmed(rest); !rest.empty() && rest[0] == '|') {
        rest.erase(0, 1); if (const auto bar = rest.find('|'); bar != rest.npos) { n.place = trimmed(rest.substr(0, bar)); rest.erase(0, bar + 1); }
    }
    n.words = trimmed(rest); return n;
}
constexpr const char* heading = "# Your notes on the maps, a line for each. Change the words here if you like, or delete a line.";
}

std::optional<std::size_t> phrase_number(std::string_view words) {
    for (std::size_t i = 0; i < phrases.size(); ++i) if (words == phrases[i].words) return i;
    return std::nullopt;
}

void Book::write(std::ostream& out) const {
    if (lines_.empty() || lines_[0].note || !lines_[0].text.starts_with('#')) out << heading << '\n';
    for (const auto& l : lines_) {
        if (!l.note) { out << l.text << '\n'; continue; }
        const auto& n = *l.note;
        out << "note " << std::hex << n.area << ' ' << n.room << std::dec << ' ' << n.x << ' ' << n.y << ' ' << (n.other_sign.empty() ? sign_words[std::size_t(n.sign)] : n.other_sign) << " | " << n.place << " | " << n.words << '\n';
    }
}
void Book::read(std::istream& in) {
    lines_.clear(); ++changes;
    for (std::string line; std::getline(in, line);) {
        if (lines_.empty() && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);      // some editors put that in front
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines_.push_back({note_in(line), line});
    }
}
std::vector<int> Book::all() const {
    std::vector<int> out; for (int i = 0; i < int(lines_.size()); ++i) if (lines_[std::size_t(i)].note) out.push_back(i);
    const auto place = [&](int i) { const auto& n = *lines_[std::size_t(i)].note; return std::tuple(n.area, n.room, n.y, n.x); };
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return place(a) < place(b); }); return out;
}
std::vector<int> Book::in(int area, int room) const {
    std::vector<int> out; for (int i = 0; i < int(lines_.size()); ++i) if (const auto* n = find(i); n && n->area == area && n->room == room) out.push_back(i);
    return out;
}
int Book::nearest(int area, int room, double x, double y, double within) const {
    int best = -1; for (const int i : in(area, room)) { const auto* n = find(i); if (const double far = std::hypot(n->x + 1 - x, n->y + 1 - y); far <= within) { best = i; within = far; } }
    return best;
}
int Book::put(Note n, int instead_of) {
    ++changes; for (auto* s : {&n.words, &n.place}) { std::erase_if(*s, [](char c) { return static_cast<unsigned char>(c) < ' ' || c == 127; }); *s = trimmed(*s); }
    std::replace(n.place.begin(), n.place.end(), '|', '/');
    if (find(instead_of)) { lines_[std::size_t(instead_of)].note = std::move(n); return instead_of; }
    lines_.push_back({std::move(n), {}}); return int(lines_.size()) - 1;
}
void Book::remove(int number) { if (find(number)) { ++changes; lines_.erase(lines_.begin() + number); } }

void add_letters(std::string& to, std::string_view more, std::size_t most) {
    const auto starts = [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; };
    std::size_t have = std::size_t(std::count_if(to.begin(), to.end(), starts));
    for (const char c : more) { if (static_cast<unsigned char>(c) < ' ' || c == 127) continue; if (starts(c) && ++have > most) return; to += c; }
}
void drop_letter(std::string& s) { while (!s.empty()) { const bool whole = (static_cast<unsigned char>(s.back()) & 0xC0) != 0x80; s.pop_back(); if (whole) return; } }

} // namespace ed::notes
