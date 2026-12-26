// Lines of text on the signs of the mini games: letters of any width, painted
// into a picture three pieces wide. A piece is 48 dots, that is 3 x 1 blocks of
// 16 x 16 dots.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

namespace ed::glue {

inline constexpr int sign_width = 144, sign_height = 16, letter_rows = 10, letters_top = 3;
inline constexpr int japanese_letter = 12, japanese_sign_width = 240;   // four letters fill a piece exactly
using SignRow = std::array<std::uint8_t, japanese_sign_width / 8 + 2>;     // the highest bit is the leftmost dot
struct Sign { std::array<SignRow, sign_height> rows{}; };

struct SignFont {
    std::function<int(std::uint8_t letter)> width;
    std::function<std::uint8_t(std::uint8_t letter, int row)> dots;
};
// False if the text is too long for the sign.
inline bool paint_sign(Sign& sign, std::string_view text, const SignFont& font) {
    int x = 0;
    for (const char c : text) {
        const auto letter = std::uint8_t(c);
        if (x >= sign_width || letter < 0x20) return false;
        for (int row = 0; row < letter_rows; ++row) {
            const int dots = font.dots(letter, row) << (8 - x % 8); auto& to = sign.rows[std::size_t(row + letters_top)];
            to[std::size_t(x / 8)] |= std::uint8_t(dots >> 8); to[std::size_t(x / 8 + 1)] |= std::uint8_t(dots);
        }
        x += font.width(letter);
    }
    return true;
}

// Letter number `place`: 16 rows, the highest of 16 bits is the leftmost dot. They stand side by side, 12 dots each.
inline void paint_japanese(Sign& sign, int place, const std::array<std::uint16_t, 16>& letter) {
    const int x = place * japanese_letter;
    for (std::size_t row = 0; row < letter.size(); ++row) {
        const std::uint32_t dots = std::uint32_t(letter[row]) << (8 - x % 8); auto& to = sign.rows[row];
        for (int i = 0; i < 3; ++i) if (const auto at = std::size_t(x / 8 + i); at < to.size()) to[at] |= std::uint8_t(dots >> (16 - 8 * i));
    }
}

} // namespace ed::glue
