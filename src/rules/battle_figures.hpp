// How a fight looks: the colours fighters take on, how they tremble, and the
// way magic and arrows fly.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ed::fight {

// The original divides one byte by another like this; by nothing gives 255.
struct Division { std::uint8_t quotient, rest; };
constexpr Division divide(std::uint8_t number, std::uint8_t by) {
    std::uint8_t rest = 0;
    for (int bit = 0; bit < 8; ++bit) {
        rest = std::uint8_t(rest << 1 | number >> 7); number = std::uint8_t(number << 1);
        if (rest >= by) { rest = std::uint8_t(rest - by); ++number; }
    }
    return {number, rest};
}

// Colours have three bits each of green, red and blue, in that order.
std::uint16_t brighter(std::uint16_t colour);
std::uint16_t darker(std::uint16_t colour);
int brightness(std::uint16_t colour);                                    // 0 to 9

// What the colours of a figure are made into.
enum class Look : std::uint8_t {
    normal, bright, dark, sparks, more_sparks,                           // sparks: changing all the time
    frozen, fading, white, weak                                          // one shade by how bright each colour was
};
inline constexpr int looks = 9;
constexpr std::optional<std::uint8_t> shade_row(Look look) {             // where its shades begin in the table; fading: wherever it has got to
    switch (look) { case Look::frozen: return 0; case Look::white: return 0x14; case Look::weak: return 0x28; default: return std::nullopt; }
}
struct LookTables { std::span<const std::uint8_t> sparks, shades; };     // two bytes per colour
std::uint16_t recolour(Look look, int number, std::uint16_t colour, std::uint8_t clock, std::uint8_t shade_row, const LookTables&);

// A figure swings back and forth; each `calm` halves how far.
int swing(std::span<const std::uint8_t> wave, std::uint8_t at, std::uint8_t calm);

// Something thrown. It moves two pixels at a time along the longer way, and
// where that leads sideways it also rises and falls again.
struct Flight {
    std::uint8_t &longer, &shorter, &turn, &moves_left;                  // in cells each way; turn: rest of the slope
    std::uint8_t &climb, &climb_rest, &climb_turn, &backwards;           // backwards: bit 0 up, bit 1 left
    struct Step { std::uint8_t along, slope, arc; };
    bool aim(int dx, int dy, std::uint8_t first_climb);                  // whether it goes further up or down than sideways
    std::uint8_t rise(std::uint8_t faster);
    static int directed(std::uint8_t pixels, bool back) { return std::int8_t(back ? -pixels : pixels); }
};

} // namespace ed::fight
