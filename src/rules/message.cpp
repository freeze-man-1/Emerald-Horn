#include "message.hpp"
#include <algorithm>

namespace ed::glue {
namespace {

// While measuring a word: codes that end it, are followed as usual, or are
// skipped together with some bytes after them.
enum : std::int8_t { ends = -1, follow = -2 };
constexpr std::int8_t in_a_word[32] = {follow, ends, ends, ends, follow, ends, follow, follow, ends, ends, ends, ends, ends, ends, follow, follow,
    1, 1, 0, follow, 0, 1, ends, follow, ends, ends, follow, follow, ends, follow, follow, 0};
constexpr bool breaks_after(std::uint8_t c) { return c == '-' || c == '^' || c == '_'; }

} // namespace

std::string digits_of(std::uint32_t value, int digits, char instead_of_zeros) {
    std::string out(std::size_t(digits), '0');
    for (int i = digits; i-- > 0; value /= 10) out[std::size_t(i)] = char('0' + value % 10);
    if (value % 10 == 0) for (int i = 0; i + 1 < digits && out[std::size_t(i)] == '0'; ++i) out[std::size_t(i)] = instead_of_zeros;
    return out;
}

void Storyteller::go_inside(std::uint16_t text) {
    for (const int byte : {t.from >> 8, t.from & 0xFF, int(t.style), int(t.speed)}) w.remember(t.pile++, std::uint8_t(byte));
    ++t.inside;
    t.style &= std::uint8_t(~Telling::own_letters);
    t.from = text;
}
void Storyteller::go_back_out() {
    const auto top = [&] { return w.recall(--t.pile); };
    t.speed = top(); t.style = top();
    const int low = top(); t.from = std::uint16_t(low | top() << 8);
    --t.inside;
}

// Bytes from 0x80 stand for up to four letters, some of which can be such groups too.
std::uint8_t Storyteller::spell(std::uint8_t c) {
    if (!c && t.in_group()) { t.group = 0; t.from = t.after_group; c = next(); }
    if (c < 0x80) return c;
    if (t.style & Telling::own_letters) {
        const auto letters = w.own_group(c); if (letters.empty()) return c;
        t.group = c; t.after_group = t.from; const auto length = std::min(letters.size(), t.spelled.size() - 1);
        std::copy_n(letters.begin(), length, t.spelled.begin()); t.spelled[length] = 0; t.from = w.spelled_place();
        return next();
    }
    t.group = c; t.after_group = t.from;
    std::size_t length = 0;
    const auto add = [&](const auto& self, std::uint8_t code, int depth) -> void {
        for (const auto letter : w.group(code)) {
            if (!letter) break;
            if (letter & 0x80) { if (depth < 8) self(self, letter, depth + 1); }
            else if (length + 1 < t.spelled.size()) t.spelled[length++] = letter;
        }
    };
    add(add, c, 0);
    t.spelled[length] = 0;
    t.from = w.spelled_place();
    return next();
}
std::uint8_t Storyteller::next() {
    if (w.japanese()) return w.text(t.from++);
    const auto at = std::uint16_t(t.from++ - w.spelled_place());
    return at < t.spelled.size() ? t.spelled[at] : w.text(std::uint16_t(t.from - 1));
}
std::uint8_t Storyteller::next_letter() { return spell(next()); }
std::uint8_t Storyteller::peek() { const auto here = t; const auto c = next_letter(); t = here; return c; }

// How many dots from here to the end of the word, plus `first`; -1 if unknown.
int Storyteller::rest_of_word(int first) {
    const auto here = t; int dots = first; bool known = true, left = false;
    for (int guard = 0; guard < 500; ++guard) {
        auto c = next();
        while (!c && t.in_group()) c = spell(0);
        if (!c) { if (!t.inside) break; left = true; go_back_out(); continue; }
        if (c < 0x20) {
            const int what = in_a_word[c];
            if (what == ends) break;
            // Another text inside would go where the way back out of this one is remembered.
            if (left && here.inside && c >= 0x1A && what == follow) break;
            if (what == follow) { if (code(c) == Told::unable) { known = false; break; } }
            else for (int i = 0; i < what; ++i) next();
            continue;
        }
        c = spell(c);
        if (c == '`') break;
        const int width = c < 0x80 || t.style & Telling::own_letters ? w.width(c, t) : -1;
        if (width < 0) { known = false; break; }
        if (c == ' ') break;
        dots = (dots + width) & 0xFF;
        if (breaks_after(c)) if (const auto after = peek(); after != '?' && after != '!') break;
    }
    const auto speed = t.speed, old_style = t.old_style, letters = t.letters;
    t = here; t.speed = speed; t.old_style = old_style; t.letters = letters;
    return known ? dots : -1;
}

Told Storyteller::step_in_japanese() {
    const auto c = next();
    if (!c) return Told::over;
    if (c < 0x20) return code(c);
    if (c == '`') { w.move_pen(1, 0); return Told::more; }
    const auto second = MessageWorld::one_byte(c) ? std::uint8_t(0) : next();
    ++t.letters;
    return w.japanese_letter(c, second, t) ? Told::more : Told::unable;
}

Told Storyteller::step() {
    if (w.japanese()) return step_in_japanese();
    const auto c = next_letter();
    if (!c) { t.style &= std::uint8_t(~Telling::own_letters); return Told::over; }
    if (t.font() != Telling::small && !w.at_any_place() && !w.only_measuring()) {
        // Before a space and after a hyphen: is there room for the next word?
        bool gap = c == ' ';
        if (breaks_after(c)) { const auto after = peek(); gap = after != '?' && after != '!'; }
        if (gap) {
            const int first = w.width(c, t), word = first < 0 ? -1 : rest_of_word(first);
            if (word < 0) return Told::unable;
            if (!w.fits(word)) {
                if (c != ' ' && tell(c) == Told::unable) return Told::unable;
                return code(0x0D);
            }
        }
    }
    return tell(c);
}

Told Storyteller::tell(std::uint8_t c) {
    if (c < 0x20) return code(c);
    if (c == '`') { w.move_pen(1, 0); return Told::more; }
    if (c >= 0x80 && !(t.style & Telling::own_letters)) return Told::unable;
    ++t.letters;
    return w.letter(c, t) ? Told::more : Told::unable;
}

Told Storyteller::code(std::uint8_t c) {
    const auto inside = [&](const std::string& text) { go_inside(w.write_down(text)); return Told::more; };
    // Digits begin after a code for their font: 04 normal, 05 small.
    // Instead of leading zeros: 7E, an empty digit, or 1F, nothing.
    const auto number = [&](int which, char font) {
        const auto n = w.number(which);
        const int digits = n.digits ? n.digits : 6;
        if (digits > 120) return Told::unable;                   // the place for it ends there, and the party begins
        return inside(font + digits_of(n.value, digits, n.digits ? w.japanese() ? ' ' : '~' : '\x1F'));
    };
    const char number_font = w.japanese() ? 6 : 4;
    switch (c) {
    case 0x00: case 0x1F: return Told::more;
    case 0x17: if (w.japanese()) return Told::more; { const auto here = t; if (next() == 0x17) t.style |= Telling::own_letters; else t = here; return Told::more; }
    case 0x01: w.mark_choice(); if (!w.only_measuring()) t.speed = 0; return Told::more;
    case 0x02: case 0x03: { const auto n = next(); const int to = n & 0x40 ? n : n & 0x7F; if (c == 2) w.pen_column(to); else w.pen_line(to); return Told::more; }
    case 0x04: case 0x05: case 0x06: t.old_style = t.style; t.style = std::uint8_t((t.style & 0xC0) | (c - 4)); return Told::more;
    case 0x07: t.style = std::uint8_t((t.old_style & ~Telling::own_letters) | (t.style & Telling::own_letters)); return Told::more;
    case 0x08: w.move_pen(1, 0); return Told::more;
    case 0x09: w.move_pen(-1, 0); return Told::more;
    case 0x0A: w.move_pen(0, 1); return Told::more;
    case 0x0B: w.move_pen(0, -1); return Told::more;
    case 0x0C: return w.empty_window() ? Told::more : Told::unable;
    case 0x0D: return w.new_line() ? Told::more : Told::unable;
    case 0x0E: t.style |= 0x80; return Told::more;
    case 0x0F: t.style &= 0x7F; return Told::more;
    case 0x10: { const auto speed = next(); if (w.own_speed() && !w.only_measuring()) t.speed = speed; return Told::more; }
    case 0x11: { const auto frames = next(); if (!w.own_speed() || w.only_measuring()) return Told::more; w.sleep(frames); return Told::pause; }
    case 0x12: if (!w.only_measuring() && w.waits_for_keys()) ++t.keys; return Told::more;
    case 0x13: {
        const auto who = next(); std::string name;
        if (!w.name(who & 0x7F, name)) return Told::unable;
        return inside("\x15\x82" + name + '\x14');               // names have colour 2
    }
    case 0x14: w.colour(-1); return Told::more;
    case 0x15: w.colour(next() & 7); return Told::more;
    case 0x16: case 0x18: { int at[4]; for (auto& n : at) n = next() & 0x7F; w.window(at[0], at[1], at[2], at[3], c == 0x16); return Told::errand; }
    case 0x19: w.close_window(); return Told::errand;
    case 0x1A: go_inside(w.listed_text(t.next_text++)); return Told::more;
    case 0x1D: go_inside(w.listed_text(next() - 1)); return Told::more;
    case 0x1B: return number(t.next_number++, number_font);
    case 0x1C: return number(t.next_number++, 5);
    case 0x1E: return number(next() - 1, number_font);
    }
    return Told::unable;
}

} // namespace ed::glue
