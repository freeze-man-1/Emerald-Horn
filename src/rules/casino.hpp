// The slot machine. What you win is drawn before the reels start; they only
// show it. With these odds a play for 100 pays back about 252 on average.
#pragma once
#include "random.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace ed {

struct SlotPrize { std::uint8_t from; std::uint16_t gold; };        // won when the roll, 0 to 255, is at least `from`
inline constexpr std::array<SlotPrize, 5> slot_prizes{{
    {255, 30000},                            // three Tamrins
    {252, 5000},                             // three Atrushans
    {242, 1000},                             // three of anyone else
    {227, 500},                              // Tamrin or Atrushan twice on the left
    {207, 100},                              // anyone else twice on the left
}};
inline constexpr int slot_price = 100;
inline constexpr std::uint32_t most_gold = 0xFFFFFF;

// Which prize, 0 to 4, or 5 for nothing.
inline std::uint8_t spin(Random& random) {
    const auto roll = random.byte();
    std::uint8_t prize = 0;
    while (prize < slot_prizes.size() && roll < slot_prizes[prize].from) ++prize;
    return prize;
}
inline std::uint32_t after_win(std::uint32_t gold, std::uint8_t prize) {
    return prize < slot_prizes.size() ? std::min(gold + slot_prizes[prize].gold, most_gold) : gold;
}

} // namespace ed
