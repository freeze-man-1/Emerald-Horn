// Drawing letters. The console's screen is a map of 8 x 8 tiles, so a letter of
// any width is painted into the tiles it touches. Tiles for text are taken from
// a pool when a letter first needs them and given back when the text goes away.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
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
    std::array<std::uint8_t, 12> right{};                        // Japanese letters are 12 dots wide: the rest of each row
    int width = 8, height = 12;                                  // up to where the next letter starts
};

// Which letter it was, for a renderer that wants to draw it in its own way.
struct LetterName {
    // tag: five dots high, for "Manual" and "Auto" on the panels.
    // full: the System Card's Japanese letters, as large as the shape is high; the code is Shift-JIS.
    enum Font : std::uint8_t { normal, narrow, small, full, tag } font = normal;
    std::uint16_t code = 0;                                      // as in ASCII, for nearly all of them
    bool bold = false;
    bool unicode = false;                                        // a letter of another language: the code is its Unicode
};
// As Unicode, or 0 if an outline font can't have it: then its dots are shown.
char32_t unicode_of(const LetterName&);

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
    // Both come before the tile itself.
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
    struct Piece { LetterName letter; std::uint8_t number; bool see_through; int x, y, width = 8, height = 12; };     // colour as in Ink; the letter's upper left corner, seen from the tile's
    struct Note { Tile dots; std::vector<Piece> pieces; bool mixed = false, finished = false; };                       // mixed: also holds a piece of a picture or a frame
    void start(int tile, int from) {
        Note fresh; if (from >= 0) if (const auto* old = latest(from)) fresh = *old;
        fresh.mixed = from >= 0; fresh.finished = false; push(tile, std::move(fresh));
    }
    // Something else drew in the tile: its note is no longer true.
    void check(int tile, const Tile& now) { if (const auto* n = latest(tile); n && n->dots != now) notes_.erase(tile); }
    void add(int tile, const Piece& piece) {
        const auto it = notes_.find(tile); if (it == notes_.end() || it->second.empty()) return;
        if (it->second.back().finished) { Note next = it->second.back(); next.finished = false; push(tile, std::move(next)); }
        auto& pieces = notes_[tile].back().pieces;
        // A new letter wipes its place first. What it mostly covers is gone.
        std::erase_if(pieces, [&](const Piece& p) { return shared(p.x, p.width, piece.x, piece.width) * 2 >= p.width && shared(p.y, p.height, piece.y, piece.height) * 2 >= p.height; });
        pieces.push_back(piece);
    }
    void finish(int tile, const Tile& dots) { if (const auto it = notes_.find(tile); it != notes_.end() && !it->second.empty()) { it->second.back().dots = dots; it->second.back().finished = true; } }
    // `now` is what the tile looks like: nothing is found once something else was drawn there.
    // The picture shown is a little older than the memory, so earlier states are kept too.
    const Note* find(int tile, const Tile& now) const {
        const auto it = notes_.find(tile); if (it == notes_.end()) return nullptr;
        for (auto n = it->second.rbegin(); n != it->second.rend(); ++n) if (n->finished && n->dots == now) return n->pieces.empty() ? nullptr : &*n;
        return nullptr;
    }
    void clear() { notes_.clear(); }
private:
    static constexpr std::size_t kept = 24;
    std::unordered_map<int, std::vector<Note>> notes_;           // the newest last
    static int shared(int a, int size_a, int b, int size_b) { return std::max(0, std::min(a + size_a, b + size_b) - std::max(a, b)); }
    const Note* latest(int tile) const { const auto it = notes_.find(tile); return it == notes_.end() || it->second.empty() ? nullptr : &it->second.back(); }
    void push(int tile, Note note) { auto& all = notes_[tile]; if (!all.empty() && !all.back().finished) { all.back() = std::move(note); return; } if (all.size() == kept) all.erase(all.begin()); all.push_back(std::move(note)); }
};

// Finds letters by their dots, for text that code of the original has drawn, such
// as the Japanese version's. Whoever fetches a letter's shape tells `learn`; it can
// then be recognised anywhere on the screen. Costs nothing before the first one.
class LetterFinder {
public:
    // The box is as wide as high, but for a letter set tightly only the part with dots: `cut` is what is missing at its left.
    struct Found { std::uint16_t code; int x, y, height, width = 0, cut = 0; bool narrow = false; };
    // Rows from the top, the highest of `size` bits is the leftmost dot. 12 or 16 dots.
    void learn(std::uint16_t code, std::span<const std::uint16_t> rows);
    // The game's own narrow letters: 12 rows of 8 dots. `code` is still the full-width letter's.
    void learn_narrow(std::uint16_t code, std::span<const std::uint8_t> rows);
    bool knows_any() const { return !shapes_.empty(); }
    // `ink`: 1 for every dot that belongs to a letter, one line after another.
    std::vector<Found> find(std::span<const std::uint8_t> ink, int width, int height) const;
private:
    struct Shape { std::uint16_t code; int size, dots; std::array<std::uint16_t, 16> rows; int width = 0, cut = 0; bool narrow = false; };      // `width` below `size`: without its empty sides
    bool widths_[17]{};
    std::unordered_map<std::uint64_t, Shape> shapes_; std::vector<bool> likely_ = std::vector<bool>(1 << 16); bool sizes_[2]{};
    void learn_tight(Shape s);                                       // without its empty sides
    static std::uint64_t mixed(const std::uint16_t* rows, int step, int size, int width);
};
inline LetterFinder letter_finder;

// The pen counts dots in one byte: behind 255 it begins again at the window's left side.
constexpr int pen_dots(int fours, int rest) { return (fours * 4 & 0xFF) + rest; }
// Where the pen stands after a letter. A letter that ends exactly behind 255 loses a dot more there.
constexpr int pen_after(int fours, int rest, int width) { const int to = (fours * 4 & 0xFF) + width; return (to + (to >> 8) + rest) & 0xFF; }
// Whether a word still fits on the line; `x` and `width` in dots, the window in tiles.
// In a window wider than the picture everything does.
constexpr bool word_fits(int x, int width, int window_width, bool wide_margin) { const int half_tiles = (2 * window_width - 1 - wide_margin) & 0xFF; return half_tiles & 0x40 || x + width <= (half_tiles * 4 & 0xFF); }

} // namespace ed
