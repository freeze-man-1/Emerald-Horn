// The language of the game that is running. The Japanese original and the English
// translation share nearly all code. The translation has its own way of writing
// letters, menus laid out for them, subtitles for what is spoken, and button I
// hurries fights along. How the C++ tells them apart: see docs/battle-map.md,
// "Two languages".
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <vector>

namespace ed::language {

enum Language : unsigned { english = 0, japanese = 1 };
inline Language now = english;                                       // set once, when the disc is opened
inline bool is_japanese() { return now == japanese; }
// For the few places and sizes that differ.
template <class T> T either(T in_english, T in_japanese) { return is_japanese() ? in_japanese : in_english; }

// The port's own pages are in English. In Japanese they take the names of items,
// places and magic from the English disc: here is the piece of it that has them,
// at the place in memory where it would be. Empty if there is no English disc.
inline std::vector<std::uint8_t> english_names;
inline std::span<const std::uint8_t> with_names(std::span<const std::uint8_t> ram) { return is_japanese() ? std::span<const std::uint8_t>(english_names) : ram; }

inline constexpr int start_again_code = 77, to_launcher_code = 78;                       // the game ends with it when the launcher shall start it again

// Where the two differ on the disc: this byte of the data track is part of the code
// that runs in every frame. The translation put a call there.
inline constexpr long telling_byte = 0x41102; inline constexpr unsigned char byte_in_japanese = 0xEE;

// Routines for the Japanese version alone.
inline constexpr bool only_japanese(std::string_view name) { return name.starts_with("jp: "); }
inline constexpr bool matches(std::string_view name, std::string_view pattern) {
    return pattern.ends_with('*') ? name.starts_with(pattern.substr(0, pattern.size() - 1)) : name == pattern;
}

} // namespace ed::language
