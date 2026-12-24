// What a mouse pointer means: which line of a menu it is on, which way to walk
// towards it, and how to get to a square of the battlefield.
#pragma once
#include "battlefield.hpp"
#include <cstdint>
#include <functional>
#include <span>

namespace ed::pointer {

struct Spot { int x, y; };                       // in dots of the game's picture

// The eight ways as everywhere else: clockwise from the right, even ones straight.
inline constexpr int no_way = -1;
std::uint8_t pad_for(int way);                   // the pad's buttons for it; 0 for no way

// From the middle of somebody to the pointer. `calm`: nearer than this is no way.
int way_to(int dx, int dy, int calm);

// The entry the pointer is on, or -1. An entry reaches to the next one in its line,
// or to `right`; lines are as high as the distance between them, at most 16 dots.
int entry_at(std::span<const Spot> entries, int right, Spot pointer);

// ---- battles, in cells
struct Box { int x, y, width, height; bool holds(int cx, int cy) const { return cx >= x && cx < x + width && cy >= y && cy < y + height; }
    bool meets(const Box& b) const { return x < b.x + b.width && b.x < x + width && y < b.y + b.height && b.y < y + height; } };
struct Step { int way = no_way; bool attack = false; };

// The first step of the shortest way to the cell, around everybody in it. If an enemy
// stands there, the last step runs into them. `top`: the first row that may be used.
Step step_towards(const Box& me, Spot cell, std::span<const Box> friends, std::span<const Box> enemies, int top);

} // namespace ed::pointer
