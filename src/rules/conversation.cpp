#include "conversation.hpp"
#include "translation.hpp"
#include <algorithm>
#include <istream>
#include <ostream>
#include <string_view>

namespace ed::talk {
namespace {

std::string_view last_letter(std::string_view text) {
    auto at = text.size(); while (at > 0 && (std::uint8_t(text[--at]) & 0xC0) == 0x80) {}
    return text.substr(at);
}
void trim(std::string& s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n')) s.pop_back();
    s.erase(0, std::min(s.find_first_not_of(" \n"), s.size()));
}
// No longer than `most` bytes, and no letter cut in two.
void shorten(std::string& s, std::size_t most) {
    if (s.size() <= most) return;
    while (most > 0 && (std::uint8_t(s[most]) & 0xC0) == 0x80) --most;
    s.resize(most);
}

} // namespace

bool ends_a_sentence(std::string_view text) {
    while (!text.empty() && (text.back() == ' ' || text.back() == '\n')) text.remove_suffix(1);
    const auto last = last_letter(text);
    for (const std::string_view end : {".", "!", "?", ")", "\"", "\u2026", "\u201d", "\u3002", "\uff01", "\uff1f", "\u300d", "\u300f"}) if (last == end) return true;
    return last.empty();
}

void LineMaker::letter(char32_t c) {
    if (!c || c == U' ' || c == 0x3000) { gap_ = true; return; }
    auto& text = now();
    if (text.empty()) broken_ = gap_ = false;
    if (broken_ && spaces_) {                                        // a list has its lines, a sentence goes on
        const bool begins = (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9');
        text += begins && !answering_ && !ends_a_sentence(text) ? '\n' : ' ';
    } else if (gap_) text += spaces_ ? " " : "\u3000";
    broken_ = gap_ = false; text += translation::to_utf8(c);
    if (colour_ != name_colour) only_a_name_ = false;
}
void LineMaker::line_ends() {
    if (answering_) { tidy_answer(); return; }
    if (!named_ && only_a_name_ && !line_.text.empty()) { line_.speaker = std::move(line_.text); line_.text.clear(); named_ = true; }
    broken_ = true;
}
void LineMaker::answer_begins() { if (answering_) tidy_answer(); else line_ends(); line_.answers.emplace_back(); answering_ = true; }
// They have their number in front, and some have signs around them.
void LineMaker::tidy_answer() {
    auto& a = line_.answers.back(); answering_ = false; trim(a);
    if (a.size() > 1 && a[0] >= '0' && a[0] <= '9' && a[1] == ':') a.erase(0, 2);
    while (!a.empty() && (a.back() == '/' || a.back() == ' ')) a.pop_back();
    trim(a); broken_ = true; gap_ = false;
}
Line LineMaker::finish() {
    if (answering_) tidy_answer();
    trim(line_.text); trim(line_.speaker);
    if (std::all_of(line_.answers.begin(), line_.answers.end(), [](const auto& a) { return a.empty(); })) line_.answers.clear();
    if (line_.text.empty() && line_.answers.empty()) std::swap(line_.text, line_.speaker);      // only a heading
    return std::move(line_);
}

void Log::add(Line line) {
    shorten(line.text, longest); shorten(line.speaker, 80); if (line.answers.size() > 20) line.answers.resize(20); for (auto& a : line.answers) shorten(a, 200);
    lines_.push_back(std::move(line)); ++changes;
    while (lines_.size() > most) { lines_.pop_front(); ++first_; }
}
void Log::say(Line line, const std::string& where, bool fresh) {
    if (line.empty() || (line.speaker.empty() && line.text == where && line.answers.empty())) return;      // a place's name as one arrives; the next conversation begins with it
    if (begin_ || fresh || lines_.empty()) {
        // Where nothing was said since the last such line, there is no need for two.
        if (!lines_.empty() && lines_.back().kind == Line::place) lines_.pop_back();
        begin_ = false; add({Line::place, {}, where, {}, -1});
    } else if (lines_.back() == line) return;                        // asked again, or told again at once
    // A shop asks the same again and again; once in a conversation is enough.
    if (line.kind == Line::said && line.speaker.empty() && line.answers.empty())
        for (auto l = lines_.rbegin(); l != lines_.rend() && l->kind != Line::place; ++l) if (*l == line) { waiting_ = false; return; }
    waiting_ = !line.answers.empty(); line.chosen = -1; add(std::move(line));
}
void Log::happened(const std::string& what) {
    if (!lines_.empty() && lines_.back().kind == Line::event) lines_.pop_back();
    add({Line::event, {}, what, {}, -1}); begin_ = true; waiting_ = false;
}
void Log::answer(int number) {
    if (!waiting_ || lines_.empty()) return;
    waiting_ = false; auto& line = lines_.back(); if (number > 0 && std::size_t(number) <= line.answers.size()) { line.chosen = number - 1; ++changes; }
}
void Log::back_to(std::uint64_t moment) {
    bool gone = false; while (!lines_.empty() && first_ + lines_.size() > moment) { lines_.pop_back(); gone = true; }
    if (gone) ++changes;
    waiting_ = !lines_.empty() && !lines_.back().answers.empty(); begin_ = lines_.empty() || lines_.back().kind == Line::event;
}

std::vector<Line> Log::lines() const {
    std::vector<Line> out;
    for (const auto& line : lines_) {
        const bool goes_on = line.kind == Line::subtitle && !out.empty() && out.back().kind == Line::subtitle && !ends_a_sentence(out.back().text) && out.back().text.size() < 400;
        if (goes_on) out.back().text += (std::uint8_t(line.text.empty() ? 0 : line.text[0]) >= 0xE3 ? "" : " ") + line.text; else out.push_back(line);
    }
    return out;
}

void Log::write(std::ostream& file) const {
    file << "# What people said while you played, the newest at the end. It is made of the game's own\n# words, so please keep it for yourself. You may delete it: a new one begins.\n";
    const auto put = [&](std::string_view text) { for (const char c : text) if (c == '\n') file << "\n\t"; else file << c; file << '\n'; };
    for (const auto& line : lines()) {
        switch (line.kind) {
        case Line::place: file << "== "; break;
        case Line::event: file << "-- "; break;
        case Line::subtitle: file << "~ "; break;
        case Line::said: if (!line.speaker.empty() || line.text.empty() || std::string_view("[=-~># \t").find(line.text[0]) != std::string_view::npos) { auto name = line.speaker; std::replace(name.begin(), name.end(), ']', ')'); file << '[' << name << "] "; }
        }
        put(line.text); for (std::size_t i = 0; i < line.answers.size(); ++i) { file << (int(i) == line.chosen ? "> " : "- "); put(line.answers[i]); }
    }
}
void Log::read(std::istream& file) {
    lines_.clear(); first_ = 0; begin_ = true; waiting_ = false; ++changes; bool answer = false; int n = 0;
    for (std::string l; n < 100000 && std::getline(file, l); ++n) {
        if (!n && l.starts_with("\xEF\xBB\xBF")) l.erase(0, 3);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.empty() || l[0] == '#') continue;
        const auto rest = [&](std::size_t from) { return l.substr(std::min(from, l.size())); };
        if (l[0] == '\t') { if (!lines_.empty()) { auto& to = answer ? lines_.back().answers.back() : lines_.back().text; if (to.size() < longest) to += '\n' + rest(1); } continue; }
        if (l.starts_with("> ") || l.starts_with("- ")) {
            if (lines_.empty() || lines_.back().kind != Line::said || lines_.back().answers.size() >= 20) continue;
            auto& to = lines_.back(); if (l[0] == '>') to.chosen = int(to.answers.size()); to.answers.push_back(rest(2)); answer = true; continue;
        }
        answer = false;
        if (l.starts_with("== ") || l == "==") add({Line::place, {}, rest(3), {}, -1});
        else if (l.starts_with("-- ")) add({Line::event, {}, rest(3), {}, -1});
        else if (l.starts_with("~ ")) add({Line::subtitle, {}, rest(2), {}, -1});
        else if (const auto end = l.find(']'); l[0] == '[' && end != l.npos) add({Line::said, l.substr(1, end - 1), rest(end + 2), {}, -1});
        else add({Line::said, {}, l, {}, -1});
    }
}

} // namespace ed::talk
