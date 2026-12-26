// The player's own notes on the maps: a sign and a few words at a spot of a room.
// They are kept in a small text file that may be changed by hand; lines this part
// doesn't understand stay in it as they are. Drawing the signs: `draw_note` in area_atlas.hpp.
#pragma once
#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ed::notes {

enum class Sign { star, chest, door, person, question, danger, shop };
inline constexpr std::array<const char*, 7> sign_words{"star", "chest", "door", "person", "question", "danger", "shop"},       // in the file
    sign_names{"Star", "Chest", "Door", "Person", "Puzzle", "Danger", "Shop"};

// Words that need no keyboard, each with the sign that goes with it.
struct Phrase { const char* words; Sign sign; };
inline constexpr std::array<Phrase, 14> phrases{{{"Come back later", Sign::question}, {"Locked", Sign::door}, {"Need a key", Sign::door}, {"Chest I can't reach", Sign::chest}, {"Strong enemies", Sign::danger},
    {"Talk to them again", Sign::person}, {"Wants something", Sign::person}, {"Good things to buy", Sign::shop}, {"A place to rest", Sign::star}, {"I can save here", Sign::star}, {"Something is hidden here", Sign::question},
    {"Not explored yet", Sign::question}, {"This way on", Sign::door}, {"Dead end", Sign::danger}}};
std::optional<std::size_t> phrase_number(std::string_view words);

inline constexpr std::size_t most_letters = 40;
struct Note {
    int area = 0, room = 0, x = 0, y = 0;                            // in tiles, the upper left one of the 2 x 2 somebody stands on
    Sign sign = Sign::question; std::string words, place;            // place: its name, only for those who read the file
    std::string other_sign;                                          // a sign in the file that isn't one of ours
};

class Book {
public:
    int changes = 0;                                                 // goes up with every change
    void write(std::ostream&) const;
    void read(std::istream&);
    // Notes are known by a number, which holds until one is deleted or the file is read again.
    const Note* find(int number) const { return number >= 0 && std::size_t(number) < lines_.size() && lines_[std::size_t(number)].note ? &*lines_[std::size_t(number)].note : nullptr; }
    std::vector<int> all() const;                                    // sorted by place
    std::vector<int> in(int area, int room) const;
    int nearest(int area, int room, double x, double y, double within) const;      // or -1; the spot of a note is the middle of its tiles
    int put(Note, int instead_of = -1);                              // returns its number
    void remove(int number);
private:
    struct Line { std::optional<Note> note; std::string text; };
    std::vector<Line> lines_;
};

// Room for one more letter? And the last one away, whole (UTF-8).
void add_letters(std::string& to, std::string_view more, std::size_t most = most_letters);
void drop_letter(std::string&);

} // namespace ed::notes
