// The field guide: what the player has seen so far, and what the event scripts of
// an area say about its exits, chests and enemies.
//
// Nothing here is a list about the game. Exits and chests are found by reading the
// scripts of the area that is loaded, along every way they could go, without
// running them; the rest is what the player has met, kept in a small text file.
#pragma once
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ed::guide {

// ---------------------------------------------------------------- reading scripts

// How the reader gets at an area's scripts and at the game's memory.
struct Source {
    std::function<std::uint8_t(int)> script;                         // by the offset in the area's scripts
    std::function<std::uint8_t(int)> memory;                         // as scripts see it
    std::function<int(int number, bool wide)> variable;              // a variable's address, or 0
    int groups = 0;                                                  // where the list of script groups begins
};

struct Area { int x = 0, y = 0, width = 1, height = 1; bool operator==(const Area&) const = default; };      // in tiles
struct Exit { std::vector<Area> places; int area = 0, room = 0; bool operator==(const Exit&) const = default; };
struct Chest { int x = 0, y = 0; std::optional<int> item; int gold = 0; bool open = false; };
struct EnemyNumbers { int type = 0, intelligence = 0, agility = 0, points = 0, attack = 0, defense = 0, hp = 0, exp = 0, gold = 0; };

class ScriptReader {
public:
    explicit ScriptReader(Source source) : s(std::move(source)) {}
    // Where a step leads somewhere else, in the story as it stands now.
    std::vector<Exit> exits(int room) const;
    std::vector<Chest> chests(int room) const;
    std::vector<EnemyNumbers> enemies() const;                       // everybody who may appear in this area

private:
    struct Found;
    Source s;
    int word(int at) const { return s.script(at) | s.script(at + 1) << 8; }
    std::vector<int> tables(int group) const;
    int entry(int table, int id) const;                              // where a script of a table begins, or 0
    void follow(int start, bool every_way, Found&) const;
};

// ---------------------------------------------------------------- what the player has seen

inline constexpr int cell = 4, cells_in_square = 16 / cell;          // places are remembered in pieces of 4 x 4 tiles

struct Room {
    std::string name; int width = 0, height = 0;                     // in cells
    std::vector<bool> seen;
    bool look(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && seen[std::size_t(y * width + x)]; }
    bool see(int x, int y);                                          // true if it is new
};
struct Enemy { std::string name; int met = 0, beaten = 0; EnemyNumbers numbers; };

class Notebook {
public:
    std::map<std::pair<int, int>, Room> rooms;                       // by area and room
    std::map<int, Enemy> enemies;                                    // by type
    // The part of a map the picture shows, in tiles. True if there was anything new.
    bool see(int area, int room, int squares_wide, int squares_high, int left, int top, int right, int bottom);
    void write(std::ostream&) const;
    void read(std::istream&);                                        // skips what it can't use
};

std::vector<std::string> enemy_lines(const Enemy&);                  // 16 letters each

} // namespace ed::guide
