// Languages that anybody can add: one file for each, in the format that translators'
// programs know (.po, from gettext). It says for every text of the English version
// what stands there instead.
//
// In such a file a text has names for its codes: "{name 1} joins the party.{wait}".
// What they mean is in languages/README.txt; the table is in translation.cpp. A text
// is found by how it reads there, so the same English line needs one translation.
//
// The game's fonts have the letters of English. Others are made here: letters with
// marks from the game's own, the rest from a table. In a text that is being told they
// are bytes from 0x80 on, in the order of `Pack::letters`. Without anything more those
// bytes would be the letter groups of the original, so a text that has its own letters
// begins with `own_letters`; it holds until the text ends.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ed::translation {

inline constexpr char own_letters[] = "\x17\x17";                    // the original has no use for the code 17
inline constexpr std::uint8_t own_letters_bit = 0x40;                // the same in the style of a text being told, see message.hpp

using Group = std::function<std::string(std::uint8_t)>;              // what a byte from 0x80 on stands for

// How many bytes belong to a code.
int bytes_after(std::uint8_t code);
// A text as translators see it, in UTF-8.
std::string readable(std::string_view text, const Group& group);
// Only the letters, for our own pages: no codes, a space for a new line.
std::string plain(std::string_view readable);

// A letter that the game's fonts don't have. `like`: one of the game's own that looks the same.
struct Shape { std::array<std::uint8_t, 12> rows{}; int width = 0; };    // rows as in LetterShape: one empty, then ten of the font, then one more
using GameLetter = std::function<Shape(char)>;                       // from the font that is being used
std::optional<Shape> shape_of(char32_t letter, const GameLetter&);
std::array<std::uint8_t, 10> ten_rows(const Shape&);                 // for places without room above and below
char stand_in(char32_t letter);                                      // for the smallest letters: without its mark; 0 if there is none
bool can_be_drawn(char32_t letter);

struct Problem { int line; std::string text; };                      // line of the file

class Pack {
public:
    std::string name;                                                // the file's, without .po
    std::vector<char32_t> letters;                                   // those that the game has not; at most 128
    std::vector<Problem> problems;
    std::vector<std::string> groups;                                 // the codes after the letters: pieces of text that long ones have in common
    int texts = 0, translated = 0;                                   // in the file

    void read(std::string_view file);
    // For the text that reads like this: the bytes to tell, or nothing.
    const std::string* find(std::string_view readable) const;
    // The same for our own pages, in UTF-8. Numbers may differ: "#" in the file stands for them.
    std::optional<std::string> words(const std::string& english) const;
    std::string utf8(std::string_view bytes) const;                  // back from `find`, letters only
    // One text by itself, with the letters that the game has. Nothing, and what is wrong with it, if that can't be.
    static std::optional<std::string> in_the_games_letters(std::string_view text, std::string& wrong);
private:
    struct Entry { std::string bytes, text; };
    std::unordered_map<std::uint64_t, Entry> entries_;
    std::unordered_map<char32_t, int> numbers_;
    void shorten(std::vector<std::pair<std::uint64_t, int>>&);
    std::optional<std::string> bytes_of(std::string_view text, std::string& wrong);
};

// "#" and sixteen digits: in files for sharing it stands for an English text, so that
// the file has none of the game's own words.
std::string code_of(std::string_view readable);
unsigned number_of(const std::string& name);                         // for the setting "language": 100 to 9999
inline constexpr unsigned last_number = 9999;

std::string to_utf8(char32_t);
char32_t next_letter(std::string_view text, std::size_t& at);        // UTF-8

// One entry of a .po file.
struct Entry { std::string context, id, text; std::vector<std::string> notes; int line = 0; bool unsure = false; };
std::vector<Entry> read_po(std::string_view file, std::vector<Problem>& problems);
std::string write_po(const Entry&);

inline const Pack* now = nullptr;                                    // the one the game is played in; none: English or Japanese

} // namespace ed::translation
