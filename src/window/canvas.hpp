// A picture in memory and the few things the launcher and the in-game menu draw
// into it: areas, pictures made of dots, and letters from outlines.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace ed::window {

struct Colour { std::uint8_t r, g, b; };
struct Area {
    int x = 0, y = 0, w = 0, h = 0;
    bool holds(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Area inside(int by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
};
struct Picture { int width = 0, height = 0; std::vector<std::uint8_t> rgba; bool empty() const { return rgba.empty(); } };

// An outline font (.ttf or .otf). The bytes stay with the caller.
class Letters {
public:
    explicit Letters(const unsigned char* font);
    ~Letters();
    bool ok() const;
    float width(std::string_view text, float size);                  // `size`: from line to line, in pixels
    struct Shape { int left = 0, top = 0, width = 0, height = 0; std::vector<std::uint8_t> cover; float advance = 0; };
    const Shape& shape(char32_t letter, float size, int quarter);    // quarter: which fourth of a pixel it begins at
private:
    struct Font; std::unique_ptr<Font> font_;
    std::map<std::tuple<char32_t, int, int>, Shape> shapes_;
};
char32_t next_letter(std::string_view text, std::size_t& at);        // UTF-8

class Canvas {
public:
    Canvas(int width, int height) : width(width), height(height), rgb(std::size_t(width) * std::size_t(height) * 3) {}
    int width, height;
    std::vector<std::uint8_t> rgb;

    void fill(Area, Colour, int strength = 255);                     // 255 covers what is there
    void fade(Area, Colour top, Colour bottom);
    void picture(const Picture&, Area to, bool mirrored = false, bool upside_down = false);                           // every dot stays a square
    void copy(const std::uint8_t* rgb_dots, int w, int h, Area to, int strength = 255);
    // `y` is the upper edge of the line. Returns where the text ends.
    float text(Letters&, float x, float y, float size, Colour, std::string_view, int strength = 255);
private:
    Area cut(Area) const;
};

} // namespace ed::window
