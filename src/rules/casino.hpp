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

// The faces on the reels; there are eight.
struct Faces { std::uint8_t reel[3]; };
enum Face : std::uint8_t { face_atrushan, face_tamrin };
// `before` is what the first reel may not show if nothing is won.
inline Faces faces_for(std::uint8_t prize, Random& random, int before) {
    const auto face = [&] { return std::uint8_t(random.byte() & 7); };
    const auto common = [&] { std::uint8_t f; do f = face(); while (f < 2); return f; };
    const auto other_than = [&](int f) { std::uint8_t g; do g = face(); while (g == f); return g; };
    switch (prize) {
    case 0: return {{face_tamrin, face_tamrin, face_tamrin}};
    case 1: return {{face_atrushan, face_atrushan, face_atrushan}};
    case 2: { const auto f = common(); return {{f, f, f}}; }
    case 3: { const auto f = std::uint8_t(random.byte() & 1); const auto last = common(); return {{f, f, last}}; }
    case 4: { const auto f = common(); const auto last = other_than(f); return {{f, f, last}}; }
    }
    const auto a = other_than(before), b = other_than(a), c = other_than(b);
    return {{a, b, c}};
}
// How many faces go by before a reel stops at the wanted one.
constexpr int faces_to_go(int wanted, int shown) { return (wanted - shown) & 7; }

// The shooting gallery: five corks for 200 gold at eight figures of eight kinds.
namespace gallery {
inline constexpr int shots = 5, price = 200, kinds = 8, missed = 0xFF, nothing = 5;
inline constexpr std::array<std::uint16_t, 5> prizes{{30000, 10000, 3000, 500, 200}};
// Prize 0: the same kind five times, 1: four times, 2: three times, 3: five hits, 4: one miss.
inline int prize_for(const std::array<std::uint8_t, kinds>& times, int misses) {
    for (int same = 5; same >= 3; --same) for (const auto n : times) if (n == same) return 5 - same;
    return misses == 0 ? 3 : misses == 1 ? 4 : nothing;
}
// Everything moves in steps of 1/256 dot, on lanes 176 dots long.
inline constexpr int lane = 0xB0, target_speed = 0xA0, hit_distance = 6, leftmost = 24, rightmost = 151, fall = 16;
inline constexpr int needle_step = 0x90, power_step = 0x80;      // the higher, the slower: of 256 frames this many bring no new mark
constexpr bool hits(int cork_x, int cork_y, int x, int y) { const auto close = [](int a, int b) { return (a > b ? a - b : b - a) < hit_distance; }; return close(cork_x, x) && close(cork_y, y); }
} // namespace gallery

} // namespace ed
