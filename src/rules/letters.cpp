#include "letters.hpp"
#include <algorithm>
#include <bit>
#include <iterator>

namespace ed {

int PagePool::take(int pages, bool pair) {
    if (start[most - 1]) return 0;
    int at = 0, from = first;
    const auto line_up = [&](int page) { return pair ? (page + 1) & 0xFE : page; };
    for (from = line_up(from); start[at]; from = line_up(end[at - 1])) {
        if (start[at] >= from + pages) break;                    // there is a gap before this block
        if (++at == most) return 0;
    }
    if (from + pages > last_page) return 0;
    std::copy_backward(start.begin() + at, start.end() - 1, start.end());
    std::copy_backward(end.begin() + at, end.end() - 1, end.end());
    start[at] = std::uint8_t(from); end[at] = std::uint8_t(from + pages); used += std::uint8_t(pages);
    return from;
}

bool PagePool::give_back(int page) {
    if (!page) return true;
    const auto found = std::find(start.begin(), start.end(), page);
    if (found == start.end()) return false;
    const auto at = found - start.begin();
    used -= std::uint8_t(end[at] - start[at]);
    std::copy(start.begin() + at + 1, start.end(), start.begin() + at); std::copy(end.begin() + at + 1, end.end(), end.begin() + at);
    start.back() = end.back() = 0;
    return true;
}

bool TilePool::owns(int tile) const {
    const auto found = std::find(page.begin(), page.end(), tile >> 4 & 0xFF);
    if (found == page.end()) return false;
    const auto at = found - page.begin();
    return (tile & 8 ? high : low)[at] >> (tile & 7) & 1;
}

int TilePool::take() {
    for (std::size_t at = 0; at < page.size(); ++at) {
        if (!page[at]) {
            page[at] = std::uint8_t(pages.take(1, even)); even = false;
            if (!page[at]) return 0;
            low[at] = high[at] = 0;
        }
        for (int i = 0; i < 16; ++i) {
            auto& bits = i < 8 ? low[at] : high[at];
            if (bits >> (i & 7) & 1) continue;
            bits |= std::uint8_t(1 << (i & 7)); ++used;
            return page[at] << 4 | i;
        }
    }
    return 0;
}

bool TilePool::give_back(int tile) {
    const auto found = std::find(page.begin(), page.end(), tile >> 4 & 0xFF);
    if (found == page.end()) return true;
    const auto at = found - page.begin();
    --used; (tile & 8 ? high : low)[at] &= std::uint8_t(~(1 << (tile & 7)));
    if (low[at] | high[at]) return true;
    if (!pages.give_back(page[at])) return false;
    // The original leaves the last entry's bits behind; they mean nothing without a page.
    std::copy(page.begin() + at + 1, page.end(), page.begin() + at); std::copy(low.begin() + at + 1, low.end(), low.begin() + at); std::copy(high.begin() + at + 1, high.end(), high.begin() + at);
    page.back() = 0;
    return true;
}

char32_t unicode_of(const LetterName& name) {
    if (name.unicode) return name.code;
    static constexpr std::uint16_t jis[] = {
#include "jis_letters.inc"
    };
    if (name.code >= 0x100) {                                    // Shift-JIS
        const int high = name.code >> 8, low = name.code & 0xFF; if (high < 0x81 || low < 0x40 || low == 0x7F || low > 0xFC) return 0;
        const int row = (high - (high >= 0xE0 ? 0xC1 : 0x81)) * 2 + (low >= 0x9F), cell = low >= 0x9F ? low - 0x9F : low - 0x40 - (low > 0x7F);
        const auto at = std::size_t(row * 94 + cell); return at < std::size(jis) ? jis[at] : 0;
    }
    if (name.code >= 0xA1 && name.code <= 0xDF) return char32_t(0xFF61 + name.code - 0xA1);      // half-width kana
    if (name.code <= 0x20 || name.code >= 0x7F) return 0;
    if (name.font == LetterName::normal || name.font == LetterName::narrow) switch (name.code) {   // the translation's fonts have their own signs here
        case '%': return 0x203B; case '\'': return 0x2019; case '`': return 0x2018; case '{': return 0x201C; case '}': return 0x201D;
        case '^': return 0x2026; case '_': return 0x2014; case '\\': return 0x2014; case '[': return '<'; case ']': return '>'; case '*': return 0;
        case '"': case '#': case '$': case '+': case '<': case '>': case '@': case '|': case '~': return 0;
    }
    return name.code;
}

LetterShape thicken(const LetterShape& letter, const Thickening& how) {
    auto out = letter;
    for (auto& row : out.rows) {
        const int dots = row, right_ends = ~dots << 1 & dots & 0xFF, before_gap = right_ends >> 2 & dots;
        row = std::uint8_t((dots | (how.to_the_left ? dots << 1 : dots >> 1)) & (how.fill_gaps ? 0xFF : ~(before_gap << how.kept_clear)));
    }
    if (!how.to_the_left) ++out.width;
    return out;
}

bool draw_letter(TextScreen& screen, TilePool& pool, const LetterShape& letter, int x, int y, const Ink& ink) {
    const int shift = x & 7, tiles_across = shift + letter.width > 8 ? 2 : 1;
    // The dots that belong to this letter, over two tiles: they are cleared first.
    const bool wide = letter.width > 10;                              // a bold dash of the other fonts goes on for ten, but only clears eight
    const int area = (wide ? 0xFFFF << (16 - letter.width) & 0xFFFF : 0xFF00 << (8 - std::min(letter.width, 8)) & 0xFF00) >> shift;
    for (int row = 0, rows = 0; row < letter.height; row += rows) {
        const int top = (y + row) & 7; rows = std::min(8 - top, letter.height - row);
        for (int across = 0; across < tiles_across; ++across) {
            const int column = (x >> 3) + across, line = (y + row) >> 3;
            const auto old = screen.place(column, line); int number = old & 0xFFF; Tile tile{};
            if (pool.owns(number)) { tile = screen.tile(number); screen.note_tile(number, number); }
            else {                                               // a picture, or empty: text gets its own tile
                const bool copy = (old & 0xF000) == ink.copied_look;
                if (copy) tile = screen.tile(number); else if (!ink.see_through) std::fill_n(tile.begin(), 8, 0x00FF);
                const int from = copy ? number : -1;
                if (!(number = pool.take())) return false;
                screen.note_tile(number, from);
            }
            const int here = area >> (across ? 0 : 8) & 0xFF;
            for (int i = 0; i < rows; ++i) {
                const int dots = (letter.rows[row + i] << 8 | (wide ? letter.right[row + i] : 0)) >> shift >> (across ? 0 : 8) & 0xFF;
                const auto part = [&](int bits, bool on) { return (bits & ~here) | (on ? dots : 0); };
                auto &first = tile[top + i], &second = tile[top + i + 8];
                first = std::uint16_t((ink.see_through ? part(first & 0xFF, true) : (first & 0xFF) | here) | part(first >> 8, ink.number & 1) << 8);
                second = std::uint16_t(part(second & 0xFF, ink.number & 2) | part(second >> 8, ink.number & 4) << 8);
            }
            screen.note_letter(number, (x & 7) - across * 8, top - row);
            screen.set_tile(number, tile);
            screen.set_place(column, line, std::uint16_t(number | ink.look));
        }
    }
    return true;
}

std::uint64_t LetterFinder::mixed(const std::uint16_t* rows, int step, int size, int width) {
    std::uint64_t h = std::uint64_t(size + 100 * width); for (int i = 0; i < size; ++i) h = (h ^ rows[i * step]) * 0x9E3779B97F4A7C15u, h ^= h >> 29;
    return h;
}

void LetterFinder::learn(std::uint16_t code, std::span<const std::uint16_t> rows) {
    const int size = int(rows.size()); if (size != 12 && size != 16) return;
    Shape s{code, size, 0, {}}; for (int i = 0; i < size; ++i) { s.rows[std::size_t(i)] = rows[std::size_t(i)]; s.dots += std::popcount(rows[std::size_t(i)]); }
    if (s.dots < 3) return;                                          // a full stop is all over the place
    s.width = size; const auto h = mixed(rows.data(), 1, size, size); shapes_[h] = s; likely_[h >> 48] = true; sizes_[size == 16] = true;
    if (size == 12) learn_tight(s);                                  // as text set tightly has it. Not for the large size.
}
void LetterFinder::learn_narrow(std::uint16_t code, std::span<const std::uint8_t> rows) {
    if (rows.size() != 12) return;
    Shape s{code, 12, 0, {}, 8, 0, true}; for (int i = 0; i < 12; ++i) { s.rows[std::size_t(i)] = rows[std::size_t(i)]; s.dots += std::popcount(rows[std::size_t(i)]); }
    if (s.dots >= 5) { sizes_[0] = true; learn_tight(s); }
}
void LetterFinder::learn_tight(Shape s) {
    std::uint16_t all = 0; for (int i = 0; i < s.size; ++i) all |= s.rows[std::size_t(i)];
    if (!all) return;
    const int cell = s.width, right = std::countr_zero(all); s.width = std::bit_width(all) - right; s.cut = cell - std::bit_width(all); if (s.width < 3 || s.width == s.size) return;
    for (auto& row : s.rows) row = std::uint16_t(row >> right);
    const auto t = mixed(s.rows.data(), 1, s.size, s.width); if (s.narrow) shapes_[t] = s; else shapes_.try_emplace(t, s);
    likely_[t >> 48] = true; widths_[s.width] = true;
}

std::vector<LetterFinder::Found> LetterFinder::find(std::span<const std::uint8_t> ink, int width, int height) const {
    struct Hit { Found found; const Shape* shape; }; std::vector<Hit> hits;
    struct Kind { int size, width; }; std::vector<Kind> kinds{{12, 12}, {16, 16}}; for (int w = 11; w > 2; --w) if (widths_[w]) kinds.push_back({12, w});
    for (const auto [size, wide] : kinds) {
        if (!sizes_[size == 16] || width < size || height < size) continue;
        // For every dot, the dots from there to the right as a number.
        const int across = width - wide + 1; std::vector<std::uint16_t> right(std::size_t(across) * std::size_t(height)); std::vector<int> below(std::size_t(across), 0);
        for (int y = 0; y < height; ++y) { std::uint32_t bits = 0; for (int x = 0; x < width; ++x) { bits = (bits << 1 | (ink[std::size_t(y * width + x)] != 0)) & ((1u << wide) - 1); if (x >= wide - 1) right[std::size_t(y * across + x - wide + 1)] = std::uint16_t(bits); } }
        for (int y = height - 1; y >= 0; --y) for (int x = 0; x < across; ++x) {
            const auto at = std::size_t(y * across + x); auto& empty = below[std::size_t(x)]; empty = right[at] ? 0 : empty + 1;      // empty rows from here on
            if (y > height - size || empty >= size - 1) continue;
            const auto h = mixed(&right[at], across, size, wide); if (!likely_[h >> 48]) continue;
            const auto it = shapes_.find(h); if (it == shapes_.end() || it->second.size != size || it->second.width != wide) continue;
            bool same = true; for (int i = 0; i < size && same; ++i) same = right[at + std::size_t(i * across)] == it->second.rows[std::size_t(i)];
            if (wide < size) for (int i = 0; i < size && same; ++i)      // nothing may touch it at the sides
                same = (!x || !ink[std::size_t((y + i) * width + x - 1)]) && (x + wide >= width || !ink[std::size_t((y + i) * width + x + wide)]);
            if (same) hits.push_back({{it->second.code, x, y, size, wide, it->second.cut, it->second.narrow}, &it->second});
        }
    }
    // Small letters can be found inside large ones: those with more dots come first.
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.shape->dots > b.shape->dots; });
    std::vector<std::uint8_t> taken(ink.size(), 0); std::vector<Found> out;
    for (const auto& [f, shape] : hits) {
        const auto each = [&](auto act) { for (int i = 0; i < f.height; ++i) for (int k = 0; k < f.width; ++k) if (shape->rows[std::size_t(i)] >> (f.width - 1 - k) & 1) act(taken[std::size_t((f.y + i) * width + f.x + k)]); };
        bool free = true; each([&](auto& t) { free = free && !t; }); if (!free) continue;
        each([](auto& t) { t = 1; }); out.push_back(f);
    }
    return out;
}

} // namespace ed
