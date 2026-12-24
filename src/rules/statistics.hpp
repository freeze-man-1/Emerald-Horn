// What the player has done so far, found by watching the game from picture to
// picture. Nothing of this is in the game's own save.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ed {

struct Statistics {
    std::uint64_t pictures = 0;                      // of the game's 59.83 a second
    std::uint64_t won = 0, escaped = 0, lost = 0, defeated = 0, steps = 0, earned = 0, spent = 0, saves = 0;
    std::uint64_t seconds() const { return pictures * 1000 / 59826; }
    bool operator==(const Statistics&) const = default;

    bool load(const std::filesystem::path& path);    // a damaged line counts as nothing
    bool save(const std::filesystem::path& path) const;
    std::vector<std::pair<std::string, std::string>> lines() const;          // for the menu
};
std::string clock_text(std::uint64_t seconds);       // 1:02:03

// One look at the game.
struct Glance {
    bool playing = false, fighting = false;          // a game has begun; in a battle
    int minutes = 0, area = 0, x = 0, y = 0;         // the game's own clock; where the leader is
    int outcome = 0;                                 // of the battle: 0 goes on, 1 won, 2 lost, 3 escaped
    std::uint32_t gold = 0;
    std::array<bool, 8> enemies{}, down{};           // who is there, and who has been defeated
    unsigned saves = 0;                              // written since the program started
};

class Watcher {
public:
    Statistics so_far;
    void look(const Glance& now);
    void forget() { known_ = false; }                // another moment was loaded: don't compare with the last one
private:
    bool known_ = false; int going_back_ = 0; Glance before_;
};

} // namespace ed
