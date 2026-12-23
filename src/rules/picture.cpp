#include "picture.hpp"
#include <algorithm>

namespace ed::screen {

Part part(std::span<const std::uint16_t> parts, int number) {
    const auto* w = &parts[std::size_t(number) * 4]; const int look = w[3];
    Part p{};
    p.x = (w[1] & 0x3FF) - 32; p.y = (w[0] & 0x3FF) - 64;
    p.across = look & 0x100 ? 2 : 1; p.down = look & 0x2000 ? 4 : look & 0x1000 ? 2 : 1;
    // Large parts start at pieces whose number can be divided by their size.
    p.piece = (w[2] >> 1 & 0x3FF) & ~(p.across - 1) & ~(p.down == 4 ? 6 : p.down == 2 ? 2 : 0);
    p.colours = look & 15; p.before_background = look & 0x80; p.mirrored = look & 0x800; p.upside_down = look & 0x8000;
    return p;
}

namespace {

// The eight bits of a plane, four places apart: four planes next to each other are a tile's row of dots.
constexpr auto spread = [] { std::array<std::uint32_t, 256> t{}; for (std::uint32_t i = 0; i < 256; ++i) for (int b = 0; b < 8; ++b) t[i] |= (i >> b & 1) << b * 4; return t; }();

void draw_background(const Source& from, const View& view, std::span<std::uint16_t> line) {
    const int y = view.scroll_y & (view.places_down * 8 - 1), wide = view.places_across * 8 - 1;
    for (int at = 0, x = view.scroll_x & wide; at < int(line.size()); x = (x + 8 - x % 8) & wide) {
        const int place = from.memory[std::size_t(y / 8 * view.places_across + x / 8)];
        const auto word = [&](int i) { const int a = (place & 0xFFF) * 16 + i; return a < memory_words ? int(from.memory[std::size_t(a)]) : 0; };
        const int low = word(y % 8), high = word(y % 8 + 8), colour_set = place >> 12 << 4;
        const std::uint32_t dots = spread[low & 0xFF] | spread[low >> 8] << 1 | spread[high & 0xFF] << 2 | spread[high >> 8] << 3;
        for (int bit = 7 - x % 8; bit >= 0 && at < int(line.size()); --bit) {
            const int dot = int(dots >> bit * 4 & 15);
            line[std::size_t(at++)] = std::uint16_t(dot ? colour_set | dot : 0);
        }
    }
}

// The first part in the list wins where figures overlap, even when it is behind
// the background: the game cuts holes into figures with that.
void draw_figures(const Source& from, const View& view, int row, std::span<std::uint16_t> line) {
    std::array<bool, 1024> taken{}; int pieces = 0;
    for (int i = 0; i < most_parts; ++i) {
        const int top = (from.parts[std::size_t(i) * 4] & 0x3FF) - 64; if (row < top || row >= top + 64) continue;      // most parts are elsewhere
        const Part p = part(from.parts, i); const int height = p.down * 16; int y = row - p.y;
        if (y < 0 || y >= height) continue;
        if (p.upside_down) y = height - 1 - y;
        for (int column = 0; column < p.across; ++column) {
            if (view.pieces_in_a_line && pieces == view.pieces_in_a_line) return;
            ++pieces;
            if (p.x + column * 16 >= int(line.size()) || p.x + column * 16 <= -16) continue;
            const int piece = p.piece + y / 16 * 2 + (p.mirrored ? p.across - 1 - column : column), at = piece * 64 + y % 16;
            std::array<int, 4> planes{}; for (int k = 0; k < 4; ++k) if (at + k * 16 < memory_words) planes[std::size_t(k)] = from.memory[std::size_t(at + k * 16)];
            for (int dx = 0; dx < 16; ++dx) {
                const int x = p.x + column * 16 + dx, bit = p.mirrored ? dx : 15 - dx;
                if (x < 0 || x >= int(line.size())) continue;
                const int dot = (planes[0] >> bit & 1) | (planes[1] >> bit & 1) << 1 | (planes[2] >> bit & 1) << 2 | (planes[3] >> bit & 1) << 3;
                if (!dot || taken[std::size_t(x)]) continue;
                taken[std::size_t(x)] = true;
                auto& shown = line[std::size_t(x)];
                if (p.before_background || !shown) shown = std::uint16_t(256 | p.colours << 4 | dot);
            }
        }
    }
}

} // namespace

void draw_line(const Source& from, const View& view, int row, std::span<std::uint16_t> line) {
    if (view.background) draw_background(from, view, line); else std::fill(line.begin(), line.end(), std::uint16_t(0));
    if (view.figures) draw_figures(from, view, row, line);
}

} // namespace ed::screen
