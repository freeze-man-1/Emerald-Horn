// "Dragon attacks", an extra: on the SNES, Atrushan can take his own shape for a moment in a
// battle, with the help of a keepsake of each of the five dragons. The PC Engine game has the same
// keepsakes as key items, but no such command. What it does follows the SNES game:
// once in a battle, only in good health; one blow for every enemy, then the dragon's own attack.
// It costs a part of his greatest HP: a half with the silver one, and a tenth more with each stronger one. In 256ths
// that is exact in the SNES game: 7243 of 7445 leaves 3521 (silver), 7345 leaves 2896 (violet), 7198 leaves 1993
// (golden), 4681 of 4681 leaves 476 (red). Of the action points it takes 30, 40, 50 and 70 of 81 there, measured from the bar.
// The black one was never seen there: its costs are the step between, its looks and who resists are ours.
#pragma once
#include "battlefield.hpp"

namespace ed::dragon {

struct Keepsake { int story_flag, item, damage, cost, points; };
inline constexpr Keepsake keepsakes[] = {{0x1C2, 130, 100, 128, 95}, {0x1C3, 120, 500, 153, 126}, {0x1C4, 116, 1000, 179, 158}, {0x1C5, 106, 0, 204, 190}, {0x1CD, 101, 3000, 230, 221}};
inline constexpr int silver_reach = 6;                                // cells of 8 dots, all around him
// The black one swallows whoever isn't a boss. The game has no mark for bosses, but its list of enemies is in order: the
// ordinary ones, then those of the story and the big ones, with a few copies of ordinary ones that others call among them.
inline bool resists(int type) { return type >= 0x5B && type <= 0x8F && !(type >= 0x6F && type <= 0x71) && type != 0x76; }
enum { silver, violet, golden, black, red, kinds };

inline constexpr int first_order = 0x60;                              // among the orders of ../port/ally_orders.hpp
// In Combatant::slowed, where the original has no use for it, so that it is part of a saved state.
// new_battle() in ../port/dragon_show.hpp makes sure that he can do it again in the next battle.
inline constexpr std::uint8_t used = 0x80;
enum Setting : unsigned { off, as_found, all_of_them };               // all_of_them: also without the keepsakes, to try it

inline bool healthy(const Combatant& c) { return c.hp * 10 >= c.max_hp * 9; }
inline std::uint16_t hp_afterwards(const Combatant& c, int which) { return std::uint16_t(std::max(c.hp - c.max_hp * keepsakes[which].cost / 256, 1)); }

} // namespace ed::dragon
