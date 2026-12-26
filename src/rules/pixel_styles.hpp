// The game's dots drawn 2, 3 or 4 times as large, in one of several styles.
//
// Pictures come in layers: the ground, and everybody on it with nothing around
// them. Each layer is scaled on its own, so the outline of a figure is smoothed as
// an outline, whatever happens to be behind it. The work is done in squares of 8 x 8
// dots. A square that looks the same as an earlier one, with the dots around it,
// is copied: while walking nearly all of them are.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace ed {

// 0xAABBGGRR. Alpha is 255, or 0 for nothing there (then all of it is 0). Scaled dots
// can lie between; their colours are multiplied by alpha already.
using Dot = std::uint32_t;
inline constexpr Dot solid = 0xFF000000u;
constexpr Dot dot_of(std::uint8_t r, std::uint8_t g, std::uint8_t b) { return solid | Dot(b) << 16 | Dot(g) << 8 | r; }

enum class PixelStyle : unsigned {
    sharp,                                           // squares, exactly the dots
    clean_lines,                                     // finer steps, no new colours (after Mazzoleni's Scale2x and Scale3x)
    smooth_edges,                                    // slanted lines (after Hyllian's xBR)
    rounded,                                         // the same, and corners and single dots become round
    painted,                                         // patterns of dots become mixed colours, gentle steps gentle slopes
    long_slopes,                                     // as smooth_edges, and a line that climbs one dot in up to eight is straight
    count
};
inline constexpr int least_scale = 2, most_scale = 4;

// Width x height dots with room around them, so that nobody has to ask where the edge is.
struct DotImage {
    static constexpr int square = 8, reach = 8, border = square + reach;      // a style looks at most `reach` dots away
    int width = 0, height = 0; std::vector<Dot> dots;
    void resize(int w, int h) { width = w; height = h; dots.assign(std::size_t(line()) * std::size_t(h + 2 * border), 0); }
    std::ptrdiff_t line() const { return width + 2 * border; }
    Dot* row(int y) { return dots.data() + (y + border) * line() + border; }
    const Dot* row(int y) const { return dots.data() + (y + border) * line() + border; }
    void extend();                                   // the edge goes on outside; for layers that fill the picture
};

// `width` x `height` dots from `from` on, `line` dots from row to row, with `reach` more
// of them all around. `to` has width * scale dots in each row.
void scale_dots(const Dot* from, std::ptrdiff_t line, int width, int height, int scale, PixelStyle style, Dot* to, std::ptrdiff_t to_line);

struct Canvas { std::uint8_t* rgb; int width, height; };              // in small dots

class LayerPainter {
public:
    void choose(PixelStyle style, int scale);
    PixelStyle style() const { return style_; }
    int scale() const { return scale_; }
    // Lays the image on the canvas, its first dot at (x, y) in small dots. Squares begin
    // at the dots (first_x, first_y): give a map's own places, and they stay the same when it scrolls.
    void draw(const DotImage& image, int first_x, int first_y, int x, int y, const Canvas& canvas);
    struct Counts { long long squares = 0, made = 0; } counts;        // for tests
private:
    enum Kind : std::uint8_t { empty, full, mixed };
    struct Entry { std::uint64_t key = 0; std::int32_t place = -1; Kind kind = empty; };
    // What was used lately, and what was used before that: when the first is full, it becomes the second.
    struct Store {
        static constexpr int most = 6144, table = 16384, in_a_piece = 128;
        std::vector<Entry> entries = std::vector<Entry>(table); std::vector<std::unique_ptr<Dot[]>> pieces; int used = 0;
        Entry* find(std::uint64_t key); Entry* add(std::uint64_t key); void clear();
        Dot* dots(int place, int size) const { return pieces[std::size_t(place / in_a_piece)].get() + std::ptrdiff_t(place % in_a_piece) * size; }
    };
    const Entry& square(const Dot* from, std::ptrdiff_t line, const Dot*& dots);
    PixelStyle style_ = PixelStyle::sharp; int scale_ = 0; Store now_, before_;
};

} // namespace ed
