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
// `there`: false if it belongs to a figure that isn't in the room now, but may be later in the story.
struct Exit { std::vector<Area> places; int area = 0, room = 0, entrance = 0; bool there = true; bool operator==(const Exit&) const = default; };
// What a room's scripts do somewhere: `places` is empty if it can be anywhere in the room.
struct Named { int name = 0; std::vector<Area> places; };            // the place's name, as a number of the save list
struct Noted { int flag = 0; std::vector<Area> places; bool there = true; };            // makes a note of something: see `flag_number`
struct Entrance { int room = 0, name = -1, number = 0; };             // `number`: which of the room's own entrances it is
inline constexpr int flag_number(int set, int number) { return set * 256 + number; }     // set 0: story flags
inline constexpr int first_room = 0x13;
struct Chest { int x = 0, y = 0; std::optional<int> item; int gold = 0; bool open = false; };
struct EnemyNumbers { int type = 0, intelligence = 0, agility = 0, points = 0, attack = 0, defense = 0, hp = 0, exp = 0, gold = 0; };

class ScriptReader {
public:
    explicit ScriptReader(Source source) : s(std::move(source)) {}
    // Where a step leads somewhere else, in the story as it stands now.
    std::vector<Exit> exits(int room) const;
    std::vector<Chest> chests(int room) const;
    // For the way from place to place. An entrance without a room leaves the choice to a script of the other area.
    std::vector<int> rooms() const;
    std::vector<Exit> ways(int room, bool every_way = false) const;  // like `exits`, not joined, and those that people or scenes open
    std::vector<Named> names(int room) const;
    std::vector<Noted> notes(int room) const;
    Entrance entrance(int number) const;
    std::optional<std::pair<int, int>> arrival(int room, int number) const;      // where the party stands after coming in there
    // What the party says about where to go, when the leader is asked for it while walking:
    // a group of texts and the numbers in it.
    std::pair<int, std::vector<int>> hint() const;
    std::vector<EnemyNumbers> enemies() const;                       // everybody who may appear in this area

private:
    struct Found;
    Source s;
    int word(int at) const { return s.script(at) | s.script(at + 1) << 8; }
    std::vector<int> tables(int group) const;
    std::vector<Area> place_of(int table, std::size_t number) const; // where somebody stands
    bool is_there(int table, std::size_t number) const;              // ... and whether, as things are now
    int entry(int table, int id) const;                              // where a script of a table begins, or 0
    void follow(int start, bool every_way, Found&, int room = 0) const;
};

// ---------------------------------------------------------------- what the player has seen

inline constexpr int cell = 4, cells_in_square = 16 / cell;          // places are remembered in pieces of 4 x 4 tiles

struct Room {
    std::string name; int width = 0, height = 0;                     // in cells
    std::vector<bool> seen;
    bool look(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && seen[std::size_t(y * width + x)]; }
    bool see(int x, int y);                                          // true if it is new
};
struct Place { int times = 0; std::string name; };
struct Enemy {
    std::string name; int met = 0, beaten = 0; EnemyNumbers numbers;
    std::map<std::pair<int, int>, Place> places;                     // where they were met, by area and room
};
// Rooms of an area that the game calls the same are one place here, with the room where they were met most.
struct MetAt { std::string name; int times = 0, area = 0, room = 0, most = 0; };
std::vector<MetAt> met_at(const Enemy&);                             // the most frequent first
int met_somewhere(const Enemy&);                                     // times without a place: before builds that noted it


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
