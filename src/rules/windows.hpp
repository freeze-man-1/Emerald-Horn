// Text and menu windows: the frame, scrolling, and what was behind them.
#pragma once
#include "letters.hpp"
#include <span>

namespace ed {

struct Window { int left = 0, top = 0, width = 0, height = 0; };     // in tiles, frame included

// The nine tiles a frame is built from, in the order of the picture they come from.
enum class FramePart { inside = 1, top_left, top, top_right, left, right, bottom_left, bottom, bottom_right };
struct Frame {
    std::uint16_t first = 0;                                         // map entry of part 0, colour set included
    int pictures = 0;                                                // tile number of part 0
    std::uint16_t part(FramePart p) const { return std::uint16_t(first + int(p)); }
};
struct FrameRow { FramePart left, middle, right; };
inline constexpr FrameRow top_row{FramePart::top_left, FramePart::top, FramePart::top_right}, inner_row{FramePart::left, FramePart::inside, FramePart::right},
    bottom_row{FramePart::bottom_left, FramePart::bottom, FramePart::bottom_right};

void draw_frame_row(TextScreen&, const Window&, const Frame&, int row, const FrameRow&);
void draw_frame(TextScreen&, const Window&, const Frame&);

// Gives the tiles of the letters in this row back; the row itself is not redrawn.
bool forget_row(const TextScreen&, TilePool&, const Window&, int row);
bool forget_all(const TextScreen&, TilePool&, const Window&);

// Moves the text by one line, which is two rows of tiles. The frame stays: tiles
// that hold half a line of text and half a piece of frame are put together anew.
// False: out of tiles.
bool scroll_up(TextScreen&, TilePool&, const Window&, const Frame&);
bool scroll_down(TextScreen&, TilePool&, const Window&, const Frame&);

// The map behind a window, kept in a free part of picture memory while it is open.
class PictureMemory {
public:
    virtual ~PictureMemory() = default;
    virtual std::uint16_t word(int at) const = 0;
    virtual void set_word(int at, std::uint16_t) = 0;
};
constexpr int pages_for(const Window& w) { return (w.width * w.height + 255) / 256; }
void keep_background(const TextScreen&, PictureMemory&, const Window&, int page);
void bring_back_background(TextScreen&, const PictureMemory&, const Window&, int page);

// A window just wide enough for one line of `dots`, in the middle of the screen.
// `indent` is how many dots further right the line has to start to be centred.
// The console counts in bytes: a line that is too long for the screen begins again
// at 0 and gets a narrow window, or, right before that, the narrowest one and no indent (-1).
struct Caption { int left, width, indent; };
constexpr Caption caption_for(int dots) {
    const int width = ((dots + 3 + (dots >= 4)) & 0xFF) / 8 + 1, left_over = (width - 1) * 8 - ((dots - 4) & 0xFF);
    return {(32 - width) / 2, width, left_over < 0 ? -1 : left_over / 2};
}

} // namespace ed
