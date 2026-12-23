// Drawing letters. The console's screen is a map of 8 x 8 tiles, so a letter of
// any width is painted into the tiles it touches. Tiles for text are taken from
// a pool when a letter first needs them and given back when the text goes away.
#pragma once
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace ed {

// 256-word pages of picture memory, handed out from the lowest free place.
struct PagePool {
    static constexpr int most = 96, last_page = 0x80;
    std::array<std::uint8_t, most> start{}, end{};               // blocks in use, in order; a start of 0 ends the list
    std::uint8_t used = 0, first = 0x10;
    int take(int pages, bool even = false);                      // the first page, or 0 if there is no room
    bool give_back(int page);                                    // false: nobody has that page
};

// Single tiles, sixteen to a page.
struct TilePool {
    PagePool pages;
    bool even = false;                                           // the next page has to be an even one
    std::array<std::uint8_t, 64> page{}, low{}, high{};          // and which of its 16 tiles are in use
    std::uint16_t used = 0;
    bool owns(int tile) const;
    int take();                                                  // a tile number, or 0 if there is no room
    bool give_back(int tile);                                    // other tiles are ignored; false: the tables are broken
};

// Sixteen words: eight rows of colour bits 0 and 1, then eight rows of bits 2 and 3.
using Tile = std::array<std::uint16_t, 16>;

struct LetterShape {
    std::array<std::uint8_t, 12> rows{};                         // the highest bit is the leftmost dot
    int width = 8, height = 12;                                  // up to where the next letter starts
};

// Which letter it was, for a renderer that wants to draw it in its own way.
struct LetterName {
    enum Font : std::uint8_t { normal, narrow, small } font = normal;
    std::uint8_t code = 0;                                       // as in ASCII, for nearly all of them
    bool bold = false;
};

// Dots of the letter get colour 1 + 2 * number, and the paper colour 1. On
// see-through paper the paper is colour 0, so the picture behind stays visible.
struct Ink {
    std::uint8_t number = 0;                                     // 0-7
    bool see_through = false;
    std::uint16_t look = 0;                                      // colour set of tiles with text, in the map's highest 4 bits
    std::uint16_t copied_look = 0;                               // tiles with this colour set keep their picture under the text
};

// The screen as the text code sees it. Columns and rows are counted from the
// corner of the visible screen, wherever the map is scrolled to.
class TextScreen {
public:
    virtual ~TextScreen() = default;
    virtual std::uint16_t place(int column, int row) const = 0;  // tile number, colour set above
    virtual void set_place(int column, int row, std::uint16_t) = 0;
    virtual Tile tile(int number) const = 0;
    virtual void set_tile(int number, const Tile&) = 0;
    // Only for renderers, see TextNotes: tile `number` starts empty (from = -1), as
    // a copy, or goes on as it was (from = number); and which letter is where in it.
    virtual void note_tile(int /*number*/, int /*from*/) {}
    virtual void note_letter(int /*number*/, int /*x*/, int /*y*/) {}
};

// Bold letters: every dot is doubled, to the right or to the left. Where two dots
// have one empty dot between them, the dot `kept_clear` places to the left of the
// right one stays empty, so that the letter doesn't fill up; which one looks best
// differs from letter to letter.
struct Thickening { bool to_the_left = false; int kept_clear = 1; bool fill_gaps = false; };
LetterShape thicken(const LetterShape&, const Thickening&);

// Draws at a dot of the screen. False: out of tiles, and only part was drawn.
bool draw_letter(TextScreen&, TilePool&, const LetterShape&, int x, int y, const Ink&);

// Remembers which letters are in which tile, so that a renderer can draw them
// from a better font. A tile keeps its number wherever the map shows it, so
// scrolling and hidden windows need no extra work: when drawing a tile of the
// map, ask `find`, draw the paper, then every letter at its place, cut off at the
// tile's edges. Without an answer, or if it is mixed, the tile's own dots are right.
class TextNotes {
public:
    struct Piece { LetterName letter; std::uint8_t number; bool see_through; int x, y; };     // colour as in Ink; the letter's upper left corner, seen from the tile's
    struct Note { Tile dots; std::vector<Piece> pieces; bool mixed = false; };               // mixed: also holds a piece of a picture or a frame
    void start(int tile, int from) {
        Note fresh; const auto old = notes_.find(from);
        if (old != notes_.end()) fresh = old->second;
        fresh.mixed = from >= 0;
        notes_[tile] = std::move(fresh);
    }
    // Something else drew in the tile: its note is no longer true.
    void check(int tile, const Tile& now) { if (const auto it = notes_.find(tile); it != notes_.end() && it->second.dots != now) notes_.erase(it); }
    void add(int tile, const Piece& piece) { if (const auto it = notes_.find(tile); it != notes_.end()) it->second.pieces.push_back(piece); }
    void finish(int tile, const Tile& dots) { if (const auto it = notes_.find(tile); it != notes_.end()) it->second.dots = dots; }
    // `now` is what the tile looks like: nothing is found once something else was drawn there.
    const Note* find(int tile, const Tile& now) const { const auto it = notes_.find(tile); return it != notes_.end() && !it->second.pieces.empty() && it->second.dots == now ? &it->second : nullptr; }
    void clear() { notes_.clear(); }                             // after loading a saved state
private:
    std::unordered_map<int, Note> notes_;
};

// Whether a word still fits on the line; `x` and `width` in dots, the window in tiles.
constexpr bool word_fits(int x, int width, int window_width, bool wide_margin) { return x + width <= 4 * (2 * window_width - 1 - wide_margin); }

} // namespace ed
