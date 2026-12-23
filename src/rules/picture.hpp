// Draws the picture: a background made of tiles and, before or behind it, the
// figures. This replaces the console's graphics chip. What it draws from still
// has the console's format, because the game's data on the disc has it:
//
// - Picture memory: 32,768 words of 16 bits. It starts with the background, a
//   table with one word for each place of 8 x 8 dots: bits 0-11 number of the
//   tile, bits 12-15 which 16 colours. The table is larger than the screen and
//   goes round at its edges, so the game scrolls by moving the view.
// - A tile is 16 words. A dot has 4 bits, each from another "plane": word y holds
//   planes 0 (low byte) and 1 (high byte) of row y, word y + 8 planes 2 and 3.
//   The leftmost dot is the highest bit. Dots with number 0 are see-through.
// - Figures are built from pieces of 16 x 16 dots, 64 words each: one word for a
//   row of a plane. Up to 64 parts, each of 1 or 2 pieces across and 1, 2 or 4 down.
// - 512 colours of 3 bits each for green, red and blue: the first half is the
//   background's, the second half the figures'.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ed::screen {

inline constexpr int memory_words = 0x8000, most_parts = 64, colours = 512;

struct Source { std::span<const std::uint16_t> memory, parts, colours; };       // parts: 4 words each

// A part of a figure, readable. In memory: y + 64, x + 32, picture, look.
struct Part {
    int x, y, piece;                         // piece: which 64 words of the picture memory
    int across, down;                        // in pieces of 16 dots
    int colours;                             // 0-15
    bool before_background, mirrored, upside_down;
};
Part part(std::span<const std::uint16_t> parts, int number);

struct View {
    int scroll_x = 0, scroll_y = 0;          // the dot of the background in this line's left corner
    int places_across = 64, places_down = 32;// size of the background's table
    bool background = true, figures = true;
    // The console could show 16 pieces of figures in a line and left the rest
    // out. The films count on that: their subtitle bar is made of see-through
    // pieces that use up the 16. 0: no limit.
    int pieces_in_a_line = 16;
};

// One line of the picture, as numbers of colours (0-255 background, 256-511 figures).
void draw_line(const Source&, const View&, int row, std::span<std::uint16_t> line);          // at most 1024 dots

struct Rgb { std::uint8_t r, g, b; };
constexpr Rgb rgb(std::uint16_t colour) {
    const auto level = [](int three_bits) { return std::uint8_t((three_bits & 7) * 255 / 7); };
    return {level(colour >> 3), level(colour >> 6), level(colour)};
}

} // namespace ed::screen
