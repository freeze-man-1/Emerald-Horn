// The maps the player can bring up while walking: where the floor is, where chests stand
// and where ways lead, drawn as outlines. This part knows plans and pictures only; what
// is in the game's memory is read by port/live_map.hpp.
#pragma once
#include "../window/canvas.hpp"
#include "map_notes.hpp"
#include <cmath>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ed::atlas {

struct Chest { int x = 0, y = 0; bool open = false; bool operator==(const Chest&) const = default; };            // in tiles; it is 2 x 2 tiles large
struct Way { int x = 0, y = 0, area = 0, room = 0; bool operator==(const Way&) const = default; };               // its middle, in tiles

struct Plan {
    int width = 0, height = 0;                                       // in tiles
    std::vector<bool> floor;
    std::vector<Chest> chests; std::vector<Way> ways;
    bool walkable(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && floor[std::size_t(y * width + x)]; }
    bool operator==(const Plan&) const = default;
};

// Of all the free tiles only those that can be reached from a place where somebody was,
// a way or a chest. The rest is the inside of walls and roofs.
void keep_reachable(Plan&, std::vector<std::pair<int, int>> from);
// Trees, posts and the like, up to so many tiles in one, would only be specks on a map.
void fill_specks(Plan&, int most);

// The plans of the rooms that were visited, by area and room, in a small text file.
class Book {
public:
    std::map<std::pair<int, int>, Plan> plans;
    void write(std::ostream&) const;
    void read(std::istream&);                                        // skips what it can't use
};

// ---------------------------------------------------------------- drawing

using window::Area; using window::Colour;

// A picture that can be laid over another one: colour and how much it covers.
struct Layer {
    int width = 0, height = 0; std::vector<std::uint8_t> rgba;
    Layer() = default;
    Layer(int w, int h) : width(w), height(h), rgba(std::size_t(w) * std::size_t(h) * 4) {}
    void put(int x, int y, Colour, int cover);                       // over what is there
    void fill(Area, Colour, int cover = 255);
    float text(window::Letters& letters, float x, float y, float size, Colour c, std::string_view words) {      // here, since only a program with a window has letters
        for (std::size_t i = 0; i < words.size();) {
            const auto letter = window::next_letter(words, i); const float whole = std::floor(x); const auto& s = letters.shape(letter, size, int((x - whole) * 4));
            for (int v = 0; v < s.height; ++v) for (int u = 0; u < s.width; ++u) put(int(whole) + s.left + u, int(std::lround(y + size * 0.74f)) + s.top + v, c, s.cover[std::size_t(v * s.width + u)]);
            x += s.advance;
        }
        return x;
    }
};

// Which part of a plan is shown where: `scale` pixels for a tile, tile (left, top) in the corner of `room`.
struct View {
    Area room; double left = 0, top = 0, scale = 4;
    double x(double tile) const { return room.x + (tile - left) * scale; }
    double y(double tile) const { return room.y + (tile - top) * scale; }
};
using Seen = std::function<bool(int x, int y)>;                      // may this tile be shown?

View whole(const Plan&, const Seen&, Area room, double most_scale);  // everything that may be shown
View around(const Plan&, Area room, double scale, double x, double y);

struct Inks { Colour floor, line; int floor_cover = 255, line_cover = 255; float line_width = 2; };
void draw_floor(Layer&, const Plan&, const Seen&, const View&, const Inks&);
void draw_chest(Layer&, double x, double y, double unit, bool open);
void draw_way(Layer&, double x, double y, double unit);
void draw_star(Layer&, double x, double y, double unit);              // where the way leads
void draw_dot(Layer&, double x, double y, double unit);
void draw_you(Layer&, double x, double y, double unit);
void draw_note(Layer&, double x, double y, double unit, notes::Sign, bool chosen = false);      // a white plate whose tip is at the spot
void draw_cursor(Layer&, double x, double y, double unit);

} // namespace ed::atlas
