// How far everything has moved from one picture to the next, so that a picture in
// between can be drawn on screens that are faster than the game.
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace ed {

struct Step { int x = 0, y = 0; bool operator==(const Step&) const = default; };

inline constexpr int sprites_in_list = 64, longest_step = 12;        // more is a jump: somebody was put somewhere else

// The step of every sprite of `now` since `before`, both as the graphics chip has
// them (four numbers each). Somebody is made of several sprites: those whose
// drawing changed follow the others of the same body. Who has just appeared moves
// with the ground, whose step on the screen is `ground`.
std::array<Step, sprites_in_list> sprite_steps(std::span<const std::uint16_t> before, std::span<const std::uint16_t> now, Step ground);

// The shortest way from one scrolling position to another on a map of `size` dots
// that begins again at its end.
int scroll_step(int before, int now, int size);

} // namespace ed
