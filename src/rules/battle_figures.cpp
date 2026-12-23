#include "battle_figures.hpp"
#include <utility>

namespace ed::fight {

std::uint16_t brighter(std::uint16_t c) {
    int more = 0;
    for (const int one : {1, 8, 0x40}) if ((c & 7 * one) != 7 * one) more += one;
    return std::uint16_t(c + more);
}
std::uint16_t darker(std::uint16_t c) {
    int less = 0;
    for (const int one : {1, 8, 0x40}) if (c & 7 * one) less += one;
    return std::uint16_t(c - less);
}
int brightness(std::uint16_t c) {
    const int sum = 12 * (c >> 6 & 7) + 6 * (c >> 3 & 7) + 2 * (c & 7);
    return (sum ? sum - 1 : 0) / 14;
}

std::uint16_t recolour(Look look, int number, std::uint16_t colour, std::uint8_t clock, std::uint8_t row, const LookTables& tables) {
    const auto word = [](std::span<const std::uint8_t> table, std::uint8_t at) { return std::uint16_t(table[at] | table[at + 1u] << 8); };
    switch (look) {
    case Look::normal: return colour;
    case Look::bright: return colour ? brighter(brighter(colour)) : colour;
    case Look::dark: return darker(darker(colour));
    case Look::sparks: case Look::more_sparks: return word(tables.sparks, std::uint8_t((clock * 2 & 0x1F) ^ (number * 2 | (look == Look::sparks ? 0 : 0x20))));
    case Look::white: case Look::fading: case Look::frozen: case Look::weak: break;
    }
    return colour ? word(tables.shades, std::uint8_t(brightness(colour) * 2 + row)) : std::uint16_t(0);
}

int swing(std::span<const std::uint8_t> wave, std::uint8_t at, std::uint8_t calm) {
    const int out = std::int8_t(wave[at & 31]), halves = calm && calm < 8 ? calm : 8;
    return out < 0 ? -(-out >> halves) : out >> halves;
}

bool Flight::aim(int dx, int dy, std::uint8_t first_climb) {
    // Only bytes: a distance of more than 127 looks like the other direction.
    auto across = std::uint8_t(dx), down = std::uint8_t(dy); backwards = 0;
    if (across & 0x80) { across = std::uint8_t(-across); backwards |= 2; }
    if (down & 0x80) { down = std::uint8_t(-down); backwards |= 1; }
    const bool upright = down >= across;
    if (upright) std::swap(across, down);
    longer = across; shorter = down; moves_left = std::uint8_t(4 * across); turn = std::uint8_t(down >> 1);
    climb = first_climb; climb_rest = 0; climb_turn = 0;
    return upright;
}

std::uint8_t Flight::rise(std::uint8_t faster) {
    const auto gained = divide(std::uint8_t(faster + climb_rest), longer);
    climb_rest = gained.rest; climb = std::uint8_t(climb + gained.quotient);
    const auto now = std::uint8_t(climb + climb_turn); const bool down = now & 0x80;
    const auto pixels = divide(down ? std::uint8_t(-now) : now, longer);
    climb_turn = down ? std::uint8_t(-pixels.rest) : pixels.rest;
    return down ? std::uint8_t(-pixels.quotient) : pixels.quotient;
}

} // namespace ed::fight
