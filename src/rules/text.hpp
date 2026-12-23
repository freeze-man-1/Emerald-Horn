// The game's text: how it is packed on the disc and the codes inside it.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ed {

// LZSS with a 256-byte window that starts out as zeros. Eight flags per byte,
// highest first: 1 = a plain byte, 0 = copy from the window, a position and
// then a length of 2-17 in the next half byte.
class Unpacker {
public:
    using Source = std::function<std::uint8_t()>;
    explicit Unpacker(Source source) : source(std::move(source)) {}
    std::uint8_t next();
private:
    Source source;
    std::array<std::uint8_t, 256> window{};
    std::uint8_t here = 0xEF, from = 0, flags = 0, spare = 0;
    int flags_left = 0, copying = 0;
    bool have_spare = false;
};

// Inside a string, bytes from 0x20 are characters or, from 0x80, common letter
// groups. Lower ones are codes. `next` reads the packed string, `shared` finds a
// phrase that several strings use. The result is what the text box draws.
struct TextSource {
    std::function<std::uint8_t()> next;
    std::function<std::string(int number)> shared;
};
std::string prepare_text(const TextSource&);

// Replaces whole lines of text. Keys and values are written the way
// tools/list_text.py prints them, with codes as <12>.
class TextChanges {
public:
    bool add(std::string_view line);                             // "old => new"; false if it makes no sense
    bool empty() const { return changes.empty(); }
    const std::string* find(const std::string& plain) const;
private:
    std::unordered_map<std::string, std::string> changes;
};

// Spells out letter groups, given a function that looks one up.
std::string spell_out(std::string_view prepared, const std::function<std::string(std::uint8_t)>& group, int depth = 0);

} // namespace ed
