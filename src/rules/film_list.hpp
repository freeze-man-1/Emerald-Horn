// The films of the story, for watching them again: in the order in which they come, in
// our own words, and how a saved game shows that the player has seen one. What was seen
// is kept in a small text file, one film to a line.
#pragma once
#include "next_goal.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace ed::films {

struct Film {
    const char* key;                                                 // in the player's file, and the picture's name
    int program, then;                                               // which program of the disc it is, and the one that belongs to it; 0: none
    const char* title; int place;                                    // a number of the save list's names; -1: none
    int still;                                                       // after how many pictures a good one comes
    int seconds;                                                     // about how long it is
    // Notes of the story, flag_number(...): the one that is made just before it, and one of the goals' that comes later.
    int own = -1, later = -1; bool always = false;
    int last = 0;                                                    // its last picture stays for ever: over after this many
};
constexpr int story(int n) { return guide::flag_number(0, n); }
constexpr int second(int n) { return guide::flag_number(1, n); }
constexpr int third(int n) { return guide::flag_number(2, n); }

inline constexpr Film all[] = {
    {"makers", 0x27, 0, "The company signs", -1, 620, 15, -1, -1, true},
    {"opening", 0x23, 0x25, "The opening", -1, 3330, 213, -1, -1, true},
    {"sunset", 0x20, 0, "At sunset", 64, 1300, 160, -1, story(202)},
    {"departure", 0x2A, 0, "Off to Ishbern", 64, 1680, 147, -1, story(0)},
    {"dungeon", 0x28, 0, "In the dungeon", 5, 1920, 160, -1, story(11)},
    {"cave", 0x2E, 0, "Deep in the cave", 18, 960, 282, story(13), story(13)},
    {"clash", 0x49, 0, "Swords drawn", 34, 250, 27, third(26), story(19)},
    {"den", 0x31, 0, "In the den", 32, 1440, 247, story(21), story(22)},
    {"visitor", 0x34, 0, "An unwelcome host", 15, 720, 239, story(27), story(27)},
    {"trade", 0x4A, 0, "The trade", 23, 1200, 36, -1, story(36)},
    {"stranger", 0x37, 0, "The man with the hat", 24, 480, 328, story(36), story(36)},
    {"shore", 0x3A, 0, "On the shore", 44, 1200, 196, second(197), story(46)},
    {"guests", 0x41, 0, "Behind bars", 59, 1200, 207, third(169), second(42)},
    {"storm", 0x44, 0, "After the fight", 63, 480, 301},
    {"credits", 0x47, 0, "Farewell, and the credits", -1, 2400, 424, -1, -1, false, 27600},
};
inline constexpr int count = int(std::size(all));

inline int of_program(int program) { for (int i = 0; i < count; ++i) if (all[i].program == program) return i; return -1; }

// From the notes of the story alone. The last two leave none: nobody saves after them.
inline bool in_the_story(const Film& film, const std::vector<goal::Step>& steps, const std::function<bool(int flag)>& noted) {
    if (film.own >= 0 && noted(film.own)) return true;
    if (film.later < 0) return false;
    const auto step = std::find_if(steps.begin(), steps.end(), [&](const goal::Step& s) { return s.until[0] == film.later || s.until[1] == film.later; });
    const auto now = goal::step_now(steps, noted); return step != steps.end() && (!now || *now > std::size_t(step - steps.begin()));
}

// What the player has seen while playing: "films-seen.txt" beside the other notes.
class Seen {
public:
    static constexpr const char* file_name = "films-seen.txt";
    void load(const std::filesystem::path& path) { path_ = path; keys_.clear(); std::ifstream file(path); for (std::string line; std::getline(file, line);) { std::istringstream words(line); std::string w; if (words >> w && w[0] != '#') keys_.insert(w); } }
    bool has(const Film& film) const { return film.always || keys_.contains(film.key); }
    // Lines that nobody knows stay in the file: they may be from a newer version.
    bool add(const Film& film) {
        if (film.always || !keys_.insert(film.key).second || path_.empty()) return false;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); file << "# The films you have seen, for the film theater\n"; for (const auto& k : keys_) file << k << '\n'; good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem); return true;
    }
private:
    std::filesystem::path path_; std::set<std::string> keys_;
};

} // namespace ed::films
