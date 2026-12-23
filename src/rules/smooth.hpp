// The smooth picture: every dot of the game becomes 2 x 2, 3 x 3 or 4 x 4, and
// staircases become slanted lines.
//
// It looks at each corner of each dot. If the two neighbours that touch the
// corner look alike and the dot itself doesn't fit in, a line goes through there,
// and the corner is cut off in the neighbours' colour. Looking one dot further
// tells whether the line is flat, steep or runs at 45 degrees. (The idea was
// published by Hyllian as "xBR"; this is our own version of it.) Where nothing is
// slanted, the dots stay the squares they were, with hard edges.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ed {

class SmoothPicture {
public:
    static constexpr int least = 2, most = 4;
    // `dots`: red, green and blue of width x height dots. `out` becomes `scale`
    // times as large each way. Pass the same `out` every time and leave its
    // contents alone: only rows that changed since the last picture are drawn again.
    void draw(std::span<const std::uint8_t> dots, int width, int height, int scale, std::vector<std::uint8_t>& out);
    int rows_drawn() const { return rows_drawn_; }                   // by the last call, of the original's rows
private:
    void draw_row(int y, std::uint8_t* out);
    int width_ = 0, height_ = 0, scale_ = 0, rows_drawn_ = 0;
    std::vector<std::uint32_t> now_, before_;                        // one number per dot, with two more dots around the picture
    std::vector<std::uint16_t> falls_, rises_;                       // how different a dot is from its lower right, and its right from its lower neighbour
    std::array<std::vector<std::uint8_t>, 4> found_;                 // corners with a line, for one row
    const void* drawn_into_ = nullptr;
};

} // namespace ed
