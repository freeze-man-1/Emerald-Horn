// The language of the game that is running. The Japanese original and the English
// translation share nearly all code. The translation has its own way of writing
// letters, menus laid out for them, subtitles for what is spoken, and button I
// hurries fights along. C++ that follows those parts is only right in English; in
// Japanese the original code does that work. How that was found out: see
// docs/battle-map.md, "Two languages".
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

// The port's own pages are in English. In Japanese they take the names of items,
// places and magic from the English disc: here is the piece of it that has them,
// at the place in memory where it would be. Empty if there is no English disc.
inline std::vector<std::uint8_t> english_names;
inline std::span<const std::uint8_t> with_names(std::span<const std::uint8_t> ram) { return is_japanese() ? std::span<const std::uint8_t>(english_names) : ram; }

inline constexpr int start_again_code = 77, to_launcher_code = 78;                       // the game ends with it when the launcher shall start it again

// Where the two differ on the disc: this byte of the data track is part of the code
// that runs in every frame. The translation put a call there.
inline constexpr long telling_byte = 0x41102; inline constexpr unsigned char byte_in_japanese = 0xEE;

// Routines whose first bytes are the same in both languages, but not all the rest.
// A name ending in * stands for all that begin like it.
inline constexpr std::string_view only_english[] = {
    // letters and what is measured with them
    "small letter", "small at place", "new line",
    // the menus and lists: other words, other places
    "main menu*", "equip*", "items*", "info*", "party", "party: *", "system*", "status*", "numbers*", "item list*", "item details*", "whose*", "panel*",
    "text", "text at",
    "shop: goods", "shop: money", "shop: sell", "shop: belongings", "shop: whose", "shop: for whom", "store: contents", "store: shown", "store: bag*", "inn: sleep", "name for the message",
    "load list*", "save list*",
    "victory*", "who grows", "more levels", "level up: *", "party recovers", "next one recovers",
};
inline constexpr bool matches(std::string_view name, std::string_view pattern) {
    return pattern.ends_with('*') ? name.starts_with(pattern.substr(0, pattern.size() - 1)) : name == pattern;
}
inline constexpr bool in_both(std::string_view name) { return std::none_of(std::begin(only_english), std::end(only_english), [&](auto p) { return matches(name, p); }); }

} // namespace ed::language
