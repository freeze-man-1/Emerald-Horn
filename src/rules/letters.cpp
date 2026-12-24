#include "letters.hpp"
#include <algorithm>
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
    const int area = (0xFF00 << (8 - std::min(letter.width, 8)) & 0xFF00) >> shift;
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
                const int dots = letter.rows[row + i] << 8 >> shift >> (across ? 0 : 8) & 0xFF;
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

} // namespace ed
