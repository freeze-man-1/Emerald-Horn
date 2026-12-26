#include "menu_window.hpp"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <utility>

namespace ed::window {
namespace {

// The colours of the game's windows.
constexpr Colour navy{0, 0, 72}, blue{0, 0, 109}, white{255, 255, 255}, gold{255, 218, 0}, cyan{109, 255, 255}, dim{146, 146, 182}, bright{218, 218, 182}, middle{182, 182, 109}, dark{109, 109, 72}, black{0, 0, 0},
    emerald{36, 255, 72}, deep_emerald{0, 109, 36};
constexpr int columns = 4;
constexpr float tab_row = 15, line_row = 15.5f, heading_row = 14, letter = 9.6f;

std::vector<std::string> wrapped(Letters& letters, const std::string& text, float size, float room) {
    std::vector<std::string> lines(1); std::size_t at = 0;
    while (at < text.size()) {
        const auto end = std::min(text.find(' ', at), text.size()); const auto word = text.substr(at, end - at); auto longer = lines.back().empty() ? word : lines.back() + ' ' + word;
        if (!lines.back().empty() && letters.width(longer, size) > room) lines.push_back(word); else lines.back() = std::move(longer);
        at = end + 1;
    }
    return lines;
}
std::string cut_to(Letters& letters, std::string text, float size, float room) {
    if (letters.width(text, size) <= room) return text;
    while (!text.empty() && letters.width(text + "...", size) > room) { do text.pop_back(); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80); if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back(); }
    return text + "...";
}

// The mark of the original game's value: a small golden gem.
void gem(Canvas& c, int cx, int cy, int r) {
    for (int v = -r; v <= r; ++v) { const int w = r - std::abs(v); c.fill({cx - w, cy + v, 2 * w + 1, 1}, v < 0 ? gold : Colour{218, 145, 0}); }
    c.fill({cx - r / 3, cy - r / 2, std::max(1, r / 2), std::max(1, r / 3)}, white, 200);
}

} // namespace

// Everything is measured in units that are about a dot of the console: a window as
// high as a television's picture has 266 of them.
std::string say(const std::string& s) {
    static std::FILE* const list = std::getenv("ED_WORDS") ? std::fopen(std::getenv("ED_WORDS"), "a") : nullptr;
    if (list && !s.empty()) { std::fprintf(list, "%s\n", s.c_str()); std::fflush(list); }
    return in_other_words && !s.empty() ? in_other_words(s) : s;
}

MenuWindow::Layout MenuWindow::lay_out(int width, int height, const Page& page) const {
    Layout l; l.unit = std::max(1.0f, std::min(float(height) / 266, float(width) / 330)); l.dot = std::max(1, int(l.unit));
    const auto px = [&](float units) { return int(std::lround(units * l.unit)); };
    const int wide = std::min(width - px(8), px(470)), left = (width - wide) / 2, top = px(5), bottom = height - px(5), gap = px(3);
    const bool panels = wide > px(338); const int side = panels ? px(92) : 0;
    if (panels) { l.logo = {left, top, side, px(66)}; l.party = {left, top + px(66) + gap, side, bottom - top - px(66) - gap}; }
    const int x = left + (panels ? side + gap : 0), w = wide - (panels ? side + gap : 0), rows = (int(page.tabs.size()) + columns - 1) / columns;
    l.tabs = {x, top, w, rows ? px(8 + tab_row * float(rows)) : 0}; l.help = {x, bottom - px(43), w, px(43)};
    const int under = rows ? top + l.tabs.h + gap : top; l.list = {x, under, w, l.help.y - gap - under};
    return l;
}
Area MenuWindow::room_for_picture(int width, int height, const Page& page) const {
    const auto l = lay_out(width, height, page); const int edge = int(8 * l.unit); auto a = l.list.inside(edge); a.y += int(heading_row * l.unit); a.h -= int(heading_row * l.unit);
    a.w = std::max(16, a.w - int(96 * l.unit)); a.h = std::max(16, a.h); return a;
}
int MenuWindow::lines_beside_picture(int width, int height, const Page& page) const { return int(float(room_for_picture(width, height, page).h) / (11 * lay_out(width, height, page).unit)); }

// The game's frame, dot by dot: a white line, a bright one, a dark one, and corners with a stud.
void MenuWindow::frame(Canvas& c, Area a, int d, Colour inside) const {
    c.fill({a.x + d, a.y + d, a.w - 2 * d, a.h - 2 * d}, inside);
    const auto ring = [&](int by, Colour colour) { const Area r{a.x + by * d, a.y + by * d, a.w - 2 * by * d, a.h - 2 * by * d}; c.fill({r.x, r.y, r.w, d}, colour); c.fill({r.x, r.y + r.h - d, r.w, d}, colour); c.fill({r.x, r.y, d, r.h}, colour); c.fill({r.x + r.w - d, r.y, d, r.h}, colour); };
    ring(0, white); ring(1, bright); ring(2, dark);
    const auto dot = [&](int cx, int cy, bool right, bool low, Colour colour) { c.fill({right ? a.x + a.w - (cx + 1) * d : a.x + cx * d, low ? a.y + a.h - (cy + 1) * d : a.y + cy * d, d, d}, colour); };
    for (const bool right : {false, true}) for (const bool low : {false, true}) {
        dot(0, 0, right, low, black);
        for (const auto& [x, y, colour] : {std::tuple{1, 1, middle}, {2, 1, dark}, {3, 1, dark}, {4, 1, middle}, {1, 2, dark}, {1, 3, dark}, {1, 4, middle}, {2, 2, white}, {3, 2, bright}, {4, 2, middle}, {2, 3, bright}, {2, 4, middle}}) dot(x, y, right, low, colour);
    }
}

void MenuWindow::draw_line(Canvas& c, const Layout& l, const Line& english, Area a, bool selected, int index) {
    Line line = english; line.label = say(line.label); line.value = say(line.value);
    const float u = l.unit, size = letter * u, y = float(a.y) + (float(a.h) - size) / 2; const int d = l.dot;
    if (selected) { c.fill(a, blue); const Area box = a; c.fill({box.x, box.y, box.w, d}, gold); c.fill({box.x, box.y + box.h - d, box.w, d}, gold); c.fill({box.x, box.y, d, box.h}, gold); c.fill({box.x + box.w - d, box.y, d, box.h}, gold); }
    if (line.kind != Line::note) places_.push_back({a, {-1, index, 0}});
    const Colour name = line.off ? dim : white; const float left = float(a.x) + 6 * u; const bool valued = line.kind != Line::action && line.kind != Line::note;
    const float middle_x = float(a.x) + float(a.w) * 0.56f;
    const float end = c.text(letters, left, y, size, name, cut_to(letters, line.label, size, (valued ? middle_x : float(a.x + a.w)) - left - 4 * u));
    if (line.changed) c.fill({a.x + int(2.5f * u), a.y + a.h / 2 - d, 2 * d, 2 * d}, emerald);
    if (line.later) { const float small = size * 0.72f; const std::string text = say("next start"); if (end + 6 * u + letters.width(text, small) < middle_x) c.text(letters, end + 5 * u, y + size * 0.2f, small, dim, text); }
    if (!valued) { if (!line.value.empty()) { const auto value = cut_to(letters, line.value, size, float(a.x + a.w) - 12 * u - end); c.text(letters, float(a.x + a.w) - 6 * u - letters.width(value, size), y, size, cyan, value); } return; }
    // The golden gems stand in a column of their own, so that a look down the page shows what isn't as it was.
    const float right = float(a.x + a.w) - 13 * u; const int half = a.y + a.h / 2;
    if (line.original >= 0 && line.at == line.original) gem(c, int(right + 6.5f * u), half, std::max(2, int(2.7f * u)));
    if (line.kind == Line::on_off) {                                 // a small emerald that is lit or not
        const bool on = line.at > 0; const int r = int(4.2f * u); const int cx = int(middle_x + 5 * u);
        for (int v = -r; v <= r; ++v) { const int w = r - std::max(0, std::abs(v) - r / 3) * 3 / 2; if (w > 0) c.fill({cx - w, half + v, 2 * w + 1, 1}, on ? bright : dark); }
        const int in = r - d; for (int v = -in; v <= in; ++v) { const int w = in - std::max(0, std::abs(v) - in / 3) * 3 / 2; if (w > 0) { c.fill({cx - w, half + v, 2 * w + 1, 1}, on ? emerald : navy); if (on && v > 0) c.fill({cx - w, half + v, 2 * w + 1, 1}, deep_emerald, 90); if (on && v < -in / 3) c.fill({cx - w / 2, half + v, w, 1}, white, 170); } }
        c.text(letters, float(cx) + 9 * u, y, size, on ? cyan : dim, line.value); return;
    }
    // Arrows at both ends, dim where there is nothing more.
    const int tall = int(3.2f * u);
    for (const int step : {-1, 1}) {
        const bool more = step < 0 ? line.at > 0 : line.at < line.last; const int tip = int(step < 0 ? middle_x + u : right - u);
        for (int v = -tall; v <= tall; ++v) { const int w = tall - std::abs(v) + 1; c.fill({step < 0 ? tip + std::abs(v) : tip - tall, half + v, w, 1}, more ? gold : dark); }
        places_.push_back({{step < 0 ? tip - int(3 * u) : tip - tall - int(4 * u), a.y, tall + int(8 * u), a.h}, {-1, index, step}});
    }
    float from = middle_x + 9 * u, to = right - 9 * u;
    if (line.kind == Line::amount && line.last > 0) {                // a bar like the one of hit points
        const int bar = int((to - from) * 0.5f), high = std::max(3 * d, int(4 * u)), x = int(from), full = (bar - 2 * d) * line.at / line.last;
        c.fill({x, half - high / 2 - d, bar, high + 2 * d}, dark); c.fill({x + d, half - high / 2, bar - 2 * d, high}, black); c.fade({x + d, half - high / 2, full, high}, emerald, deep_emerald);
        if (line.original >= 0) c.fill({x + d + (bar - 2 * d) * line.original / line.last - d / 2, half - high / 2 - 2 * d, d, high + 4 * d}, gold);      // where the original is
        from += float(bar) + 4 * u;
    }
    const auto value = cut_to(letters, line.value, size, to - from); c.text(letters, from + (to - from - letters.width(value, size)) / 2, y, size, cyan, value);
}

// Names are in the colour that the game's windows have for them. What somebody says
// goes on below the name's first letters, so that the names can be found quickly.
void MenuWindow::draw_reading(Canvas& c, const Layout& l, Reading& r, Area in) {
    using Piece = Reading::Piece; constexpr Colour name_colour{255, 218, 0}, pale{182, 190, 226};
    const float u = l.unit, size = letter * u, step = 11.5f * u, indent = 10 * u, left = float(in.x) + 4 * u, room = float(in.w) - 14 * u;
    if (r.rows.empty() || r.laid_out_for[0] != c.width || r.laid_out_for[1] != c.height) {
        r.rows.clear(); r.laid_out_for[0] = c.width; r.laid_out_for[1] = c.height;
        for (std::size_t i = 0; i < r.pieces.size(); ++i) {
            const auto& p = r.pieces[i]; const auto begin = r.rows.size(); const bool answer = p.kind == Piece::answer || p.kind == Piece::chosen;
            float at = p.kind == Piece::spoken ? letters.width(p.name, size) + 6 * u : answer ? indent + 9 * u : 0; std::string row; const float next = answer ? at : indent;
            if (p.kind == Piece::place || p.kind == Piece::event) { r.rows.push_back({i, true, true, cut_to(letters, p.text, size, room), 0}); continue; }
            const auto finish = [&] { r.rows.push_back({i, r.rows.size() == begin, false, std::exchange(row, {}), at}); at = next; };
            if (p.kind == Piece::spoken && at > room * 0.7f) { r.rows.push_back({i, true, false, {}, 0}); at = indent; }      // a very long name has its own row
            // Words stay whole where there are gaps between them; Japanese ends a row anywhere, but not before a sign that belongs to the letter in front.
            const auto add = [&](const std::string& piece) { if (!row.empty() && letters.width(row + piece, size) > room - at) { finish(); row = piece.substr(std::min(piece.find_first_not_of(' '), piece.size())); } else row += piece; };
            std::string word;
            for (std::size_t k = 0; k < p.text.size();) {
                const auto from = k; const auto one = next_letter(p.text, k); const bool wide = one >= 0x3000 && one < 0xFFF0;
                if (one == U'\n') { add(word); word.clear(); finish(); continue; }
                const bool sign = one == 0x3001 || one == 0x3002 || one == 0x300D || one == 0x300F || one == 0x30FC || one == 0x30FB || one == 0xFF01 || one == 0xFF1F || (one < 0x3000 && wide);
                if ((one == U' ' || wide) && !sign && !word.empty()) { add(word); word.clear(); }
                word += p.text.substr(from, k - from);
            }
            add(word); finish(); r.rows.back().last = true;
        }
    }
    const int all = int(r.rows.size()), fits = std::max(1, int((float(in.h) - u) / step)); r.page = std::max(1, fits - 1); r.most_up = std::max(0, all - fits); r.up = std::clamp(r.up, 0, r.most_up);
    if (!all) return;
    const int first = std::max(0, all - fits - r.up); float y = float(in.y) + u;
    for (int i = first; i < std::min(all, first + fits); ++i, y += step) {
        const auto& row = r.rows[std::size_t(i)]; const auto& p = r.pieces[row.piece]; float x = left + row.in;
        if (p.kind == Piece::place || p.kind == Piece::event) {      // a line across the page, with the words in it
            const float s = size * 0.88f, wide = row.text.empty() ? 0 : letters.width(row.text, s) + 8 * u, middle_y = y + size * 0.55f, whole = float(in.w) - 8 * u; const float from = left + (whole - wide) / 2;
            c.fill({int(left), int(middle_y), int(from - left), l.dot}, dark); c.fill({int(from + wide), int(middle_y), int(left + whole - from - wide), l.dot}, dark);
            c.text(letters, from + 4 * u, y + (size - s) / 2, s, p.kind == Piece::place ? middle : emerald, row.text); continue;
        }
        if (p.kind == Piece::spoken && row.first) c.text(letters, left, y, size, name_colour, p.name);
        if (p.kind == Piece::chosen && row.first) gem(c, int(x - 5 * u), int(y + size * 0.55f), std::max(2, int(2.6f * u)));
        c.text(letters, x, y, size, p.kind == Piece::answer ? dim : p.kind == Piece::told || p.kind == Piece::subtitle ? pale : white, row.text);
    }
    if (r.most_up) {
        const int track = in.h - int(4 * u), knob = std::max(int(12 * u), track * fits / all), at = (track - knob) * first / r.most_up; const Area bar{in.x + in.w - int(3 * u), in.y + int(2 * u), int(2 * u), track};
        c.fill(bar, blue); c.fill({bar.x, bar.y + at, bar.w, knob}, middle);
    }
}

void MenuWindow::draw(Canvas& c, const Page& page) {
    const auto l = lay_out(c.width, c.height, page); const float u = l.unit, size = letter * u; const int d = l.dot; places_.clear();
    const auto px = [&](float units) { return int(std::lround(units * u)); };
    if (page.scene) { c.copy(page.scene, page.scene_width, page.scene_height, {0, 0, c.width, c.height}); c.fill({0, 0, c.width, c.height}, {0, 0, 24}, 130); }
    else if (page.pattern && !page.pattern->empty()) {
        const int w = page.pattern->width * d, h = page.pattern->height * d;
        // every other one is turned round, so that no edge shows
        for (int y = c.height - h, down = 0; y > -h; y -= h, ++down) for (int x = 0, across = 0; x < c.width; x += w, ++across) c.picture(*page.pattern, {x, y, w, h}, across & 1, down & 1);
    } else c.fade({0, 0, c.width, c.height}, {0, 36, 146}, {0, 0, 36});

    if (l.logo.w) {
        const auto shadow = [&](Area a) { c.fill({a.x + 2 * d, a.y + 2 * d, a.w, a.h}, black, 110); };
        shadow(l.logo); frame(c, l.logo, d, blue);
        const auto in = l.logo.inside(3 * d);
        if (!art.logo.empty()) { const int zoom = std::max(1, std::min(in.w / art.logo.width, in.h / art.logo.height)); c.picture(art.logo, {in.x + (in.w - art.logo.width * zoom) / 2, in.y + (in.h - art.logo.height * zoom) / 2, art.logo.width * zoom, art.logo.height * zoom}); }
        else { float y = float(in.y) + 12 * u; for (const char* word : {"EMERALD", "DRAGON"}) { const float s = 19 * u, x = float(in.x) + (float(in.w) - letters.width(word, s)) / 2;
            for (int e = 0; e < 8; ++e) c.text(letters, x + std::cos(float(e) * 0.785f) * u, y + std::sin(float(e) * 0.785f) * u, s, {218, 145, 0}, word);
            c.text(letters, x, y, s, emerald, word); y += 19 * u; } }
        const int one = px(33); int y = l.party.y;
        for (const auto& m : page.party) {
            const Area a{l.party.x, y, l.party.w, one}; if (a.y + a.h > l.party.y + l.party.h) break;
            shadow(a); frame(c, a, d, navy); const float s = size * 0.96f;
            const float level = letters.width(m.level, s); c.text(letters, float(a.x) + 6 * u, float(a.y) + 5 * u, s, gold, cut_to(letters, m.name, s, float(a.w) - 14 * u - level)); c.text(letters, float(a.x + a.w) - 6 * u - level, float(a.y) + 5 * u, s, white, m.level);
            c.text(letters, float(a.x + a.w) - 6 * u - letters.width(m.hp, s), float(a.y) + 17 * u, s, white, m.hp); y += one + px(1);
        }
        if (!page.party_note.empty()) {
            const float s = size * 0.8f; const auto lines = wrapped(letters, say(page.party_note), s, float(l.party.w) - 12 * u); const Area a{l.party.x, y, l.party.w, int(9 * u + float(lines.size()) * s * 1.05f)};
            if (a.y + a.h <= l.party.y + l.party.h) { shadow(a); frame(c, a, d, navy); float at = float(a.y) + 4.5f * u; for (const auto& t : lines) { c.text(letters, float(a.x) + 6 * u, at, s, bright, t); at += s * 1.05f; } }
        }
    }
    const auto window = [&](Area a) { c.fill({a.x + 2 * d, a.y + 2 * d, a.w, a.h}, black, 110); frame(c, a, d, navy); };
    if (l.tabs.h) {
        window(l.tabs); const int cell = (l.tabs.w - px(8)) / columns;
        for (int i = 0; i < int(page.tabs.size()); ++i) {
            const Area a{l.tabs.x + px(4) + i % columns * cell, l.tabs.y + px(4) + int(float(i / columns) * tab_row * u), cell - px(1), int(tab_row * u)};
            places_.push_back({a, {i, -1, 0}}); const bool here = i == page.tab;
            if (here) { c.fill(a, blue); c.fill({a.x, a.y, a.w, d}, gold); c.fill({a.x, a.y + a.h - d, a.w, d}, gold); c.fill({a.x, a.y, d, a.h}, gold); c.fill({a.x + a.w - d, a.y, d, a.h}, gold); }
            c.text(letters, float(a.x) + 6 * u, float(a.y) + (float(a.h) - size) / 2, size, white, say(page.tabs[std::size_t(i)]));
        }
    }

    window(l.list); auto in = l.list.inside(px(5)); 
    if (!page.title.empty()) { const auto title = say(page.title); c.text(letters, float(in.x) + 4 * u, float(in.y), size, gold, title); const float end = float(in.x) + 9 * u + letters.width(title, size); c.fill({int(end), in.y + int(size * 0.55f), std::max(0, in.x + in.w - int(end) - px(3)), d}, dark); in.y += px(heading_row); in.h -= px(heading_row); }
    if (page.reading) draw_reading(c, l, *page.reading, in);
    else if (page.side && page.side->big) {
        const auto a = room_for_picture(c.width, c.height, page); const auto& p = page.side->picture; if (!p.empty()) c.picture(p, {a.x, a.y, p.width, p.height});
        const float s = 8 * u, x = float(a.x + a.w) + 6 * u; float y = float(a.y);
        for (const auto& t : page.side->lines) { std::string_view text = t; float at = x;
            if (text.size() > 1 && text[0] == '@') { const Colour k = text[1] == 'r' ? Colour{255, 72, 72} : text[1] == 'g' ? emerald : text[1] == 'y' ? gold : dim; c.fill({int(x), int(y + s * 0.2f), int(s * 0.6f), int(s * 0.6f)}, k); at += s; text.remove_prefix(2); while (!text.empty() && text[0] == ' ') text.remove_prefix(1); }
            c.text(letters, at, y, s, white, cut_to(letters, say(std::string(text)), s, float(l.list.x + l.list.w) - 5 * u - at)); y += 11 * u; }
    } else {
        if (page.side) {
            const Area a{in.x + in.w * 62 / 100, in.y, in.w - in.w * 62 / 100, in.h}; in.w = in.w * 62 / 100 - px(5); float y = float(a.y); const auto& p = page.side->picture;
            if (!p.empty()) { const int w = std::min(a.w, a.h * 6 / 10 * p.width / p.height), h = w * p.height / p.width; c.fill({a.x - d, a.y, w + 2 * d, h + 2 * d}, bright); c.picture(p, {a.x, a.y + d, w, h}); y += float(h) + 6 * u; }
            for (const auto& t : page.side->lines) { if (y + size > float(a.y + a.h)) break; c.text(letters, float(a.x), y, size * 0.88f, white, cut_to(letters, say(t), size * 0.88f, float(a.w))); y += 11 * u; }
        }
        if (page.progress) in.h -= px(20);
        // Where every line goes, then as much of it as fits, with the chosen one in view.
        std::vector<int> tops; int total = 0; std::string heading;
        for (const auto& line : page.lines) { if (!line.heading.empty() && line.heading != heading) total += px(heading_row); heading = line.heading; tops.push_back(total); total += px(line_row); }
        const int chosen = page.lines.empty() ? 0 : std::clamp(page.selected, 0, int(page.lines.size()) - 1);
        if (total > in.h && !tops.empty()) {
            const int above = tops[std::size_t(chosen)] - px(heading_row + 3), below = tops[std::size_t(chosen)] + px(line_row * 2);
            if (float(above) < scroll_) scroll_ = float(above); if (float(below - in.h) > scroll_) scroll_ = float(below - in.h);
            scroll_ = std::clamp(scroll_, 0.0f, float(total - in.h));
            const int track = in.h - px(4), knob = std::max(px(12), track * in.h / total), at = int(float(track - knob) * scroll_ / float(total - in.h)); const int x = in.x + in.w - px(3);
            c.fill({x, in.y + px(2), px(2), track}, blue); c.fill({x, in.y + px(2) + at, px(2), knob}, middle); in.w -= px(6);
        } else scroll_ = 0;
        heading.clear();
        for (std::size_t i = 0; i < page.lines.size(); ++i) {
            const auto& line = page.lines[i]; const int y = in.y + tops[i] - int(scroll_); const bool headed = !line.heading.empty() && line.heading != heading; heading = line.heading;
            if (headed && y + px(line_row) <= in.y + in.h + d) { const int hy = y - px(heading_row); if (hy >= in.y - d && hy + px(heading_row) <= in.y + in.h) { const float s = size * 0.88f; const float end = c.text(letters, float(in.x) + 4 * u, float(hy) + 2 * u, s, gold, say(line.heading)); c.fill({int(end + 5 * u), hy + int(2 * u + s * 0.55f), std::max(0, in.x + in.w - int(end + 5 * u) - px(2)), d}, dark); } }
            if (y < in.y - d || y + px(line_row) > in.y + in.h + d) continue;
            draw_line(c, l, line, {in.x, y, in.w, px(line_row)}, int(i) == chosen && line.kind != Line::note, int(i));
        }
        if (page.progress) {
            const float room = page.progress_note.empty() ? 0 : float(in.w) * 0.5f;
            if (room > 0) c.text(letters, float(in.x) + 6 * u, float(in.y + in.h) + 6 * u, size, white, cut_to(letters, say(page.progress_note), size, room - 10 * u));
            const Area bar{in.x + px(4) + int(room), in.y + in.h + px(6), in.w - px(8) - int(room), px(10)}; frame(c, bar, std::max(1, d - 1), black);
            const auto fill = bar.inside(3 * std::max(1, d - 1)); c.fade({fill.x, fill.y, int(float(fill.w) * std::clamp(*page.progress, 0.0f, 1.0f)), fill.h}, emerald, deep_emerald);
        }
    }

    window(l.help); const auto h = l.help.inside(px(6)); float y = float(l.help.y) + 5 * u; int shown = 0;
    const auto help = wrapped(letters, page.note.empty() ? say(page.help) : page.note, size, float(h.w));
    for (const auto& t : help) { if (shown++ == 2) break; c.text(letters, float(h.x), y, size, page.note.empty() ? white : emerald, t); y += 11 * u; }
    float keys_room = float(h.w); const float s = size * 0.8f, keys_y = float(l.help.y + l.help.h) - 5 * u - s;
    // What the original has, in words: below a short explanation, at the end of a long one, or beside the keys.
    if (page.note.empty() && page.selected >= 0 && page.selected < int(page.lines.size())) if (const auto& line = page.lines[std::size_t(page.selected)]; line.original >= 0) {
        const auto text = line.at == line.original ? say("As in the original") : say("Original") + ": " + say(line.original_name); const float wide = letters.width(text, size) + 9 * u;
        const bool beside = help.size() > 1 && letters.width(help[1], size) + wide + 6 * u > float(h.w) - 2 * u; const float tall = beside ? s : size, w = beside ? letters.width(text, s) + 9 * u : wide;
        const float x = help.size() < 2 ? float(h.x) : float(h.x + h.w) - w, at = help.size() > 1 ? (beside ? keys_y : float(l.help.y) + 16 * u) : help.empty() || help[0].empty() ? float(l.help.y) + 5 * u : float(l.help.y) + 16 * u;
        gem(c, int(x + 3 * u), int(at + tall * 0.55f), std::max(2, int(2.4f * u))); c.text(letters, x + 9 * u, at, tall, gold, text); if (beside) keys_room -= w + 6 * u;
    }
    if (!page.keys.empty()) c.text(letters, float(h.x), keys_y, s, middle, cut_to(letters, say(page.keys), s, keys_room));
}

Area MenuWindow::strip(int width, int height, bool at_the_top) const {
    const float u = lay_out(width, height, {}).unit; const int w = std::min(width - int(8 * u), int(340 * u)), h = int(49 * u); return {(width - w) / 2, at_the_top ? int(5 * u) : height - h - int(5 * u), w, h};
}
void MenuWindow::draw_strip(Canvas& c, const Page& page, int width, int height) {
    const auto l = lay_out(width, height, {}); const float u = l.unit, size = letter * u, s = size * 0.8f; places_.clear(); frame(c, {0, 0, c.width, c.height}, l.dot, navy);
    if (page.selected < 0 || page.selected >= int(page.lines.size())) return;
    const Area in = Area{0, 0, c.width, c.height}.inside(int(5 * u)); draw_line(c, l, page.lines[std::size_t(page.selected)], {in.x, in.y, in.w, int(line_row * u)}, true, page.selected);
    const float x = float(in.x) + 4 * u, room = float(in.w) - 8 * u; c.text(letters, x, float(in.y) + 17 * u, size * 0.94f, page.note.empty() ? white : emerald, cut_to(letters, page.note.empty() ? say(page.help) : page.note, size * 0.94f, room));
    c.text(letters, x, float(in.y + in.h) - s - 0.5f * u, s, middle, cut_to(letters, say(page.keys), s, room));
}
Area MenuWindow::label(const std::string& text, int width, int height) { const float u = lay_out(width, height, {}).unit; return {0, 0, int(letters.width(say(text), letter * u) + 12 * u), int(15 * u)}; }
void MenuWindow::draw_label(Canvas& c, const std::string& text, int width, int height) {
    const auto l = lay_out(width, height, {}); const float size = letter * l.unit; const Area a{0, 0, c.width, c.height}; c.fill(a, bright); c.fill(a.inside(l.dot), navy);
    const auto t = say(text); c.text(letters, (float(a.w) - letters.width(t, size)) / 2, (float(a.h) - size) / 2, size, white, t);
}

MenuWindow::Spot MenuWindow::at(int x, int y) const {
    for (auto p = places_.rbegin(); p != places_.rend(); ++p) if (p->area.holds(x, y)) return p->spot;      // the arrows come after their line
    return {};
}

} // namespace ed::window
