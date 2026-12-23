// Walking about: where a step leads, how fast it goes, who follows whom, and
// when a random battle starts. Places are map tiles of 8 x 8 pixels.
#pragma once
#include "battlefield.hpp"
#include "random.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ed {

struct WalkTuning {
    unsigned walk_speed_percent = 100;       // everyone, outside story scenes
    unsigned encounter_percent = 100;        // 50 = half as many random battles, 0 = none
    unsigned skip_weak_encounters = 1;       // 0 = battles even where you are far too strong
};

// Eight ways, clockwise from the right. Even ones are straight, odd ones diagonal.
inline constexpr auto& ways = offsets;

// What a walker needs to know about the place.
class Ground {
public:
    virtual ~Ground() = default;
    virtual bool wall(int x, int y) const = 0;
    virtual std::optional<int> person(int x, int y) const = 0;       // someone else standing there
};

struct Walker { int x = 0, y = 0, width = 1, height = 1; };

// The turn someone last made, which decides the side they slip to along a wall.
struct Turning {
    std::uint8_t last_way = 0;
    std::uint8_t side = 0;                   // 0 = clockwise first, 1 = the other side first
};

struct WalkResult {
    std::optional<int> way;                  // the way to go, maybe not the one asked for
    std::vector<int> bumped;                 // people who are in the way and told so
};

// Everybody touched during a step. The list isn't wiped between steps, and the
// original looks at one entry too many, so an old one can hide a new meeting.
struct Meetings { std::array<std::uint8_t, 16> who{}; int count = 0; };

// Where does a step in this direction lead? Walking against a corner slips
// around it, and walking against a long wall slides along it.
class StepFinder {
public:
    StepFinder(const Ground& ground, Walker walker, Meetings& met) : ground(ground), me(walker), met(met) {}
    WalkResult find(int way, Turning& turning);

private:
    enum class Side { free, wall, person };
    bool blocked(int x, int y);              // also takes note of people
    void meet(int who);
    bool bump();
    Side side(int way);                      // the row or column of tiles next to me
    Side corner(int way);
    std::optional<int> slip(int way);        // around the corner of a wall
    bool strip_free(int way, int sideways);
    std::optional<int> straight(int way);
    std::optional<int> diagonal(int way);

    const Ground& ground;
    Walker me;
    Meetings& met;
    bool people_block = false, by_person = false;
    unsigned tiles = 0;                      // which ones of the last side were blocked, first one highest
    std::vector<int> bumped;
};

// ---------------------------------------------------------------- motion

// Steps are 8 pixels long. Each frame adds the speed; `unit` of it is a pixel.
struct Motion { std::uint8_t speed = 0x20, rest = 0, pixels_left = 8; };
int advance(Motion&, bool diagonal, bool scene, std::uint8_t unit, const WalkTuning& = {});

// ---------------------------------------------------------------- the party in line

// The last 16 places the leader stood on. Followers walk to one of them.
struct Trail {
    std::uint8_t head = 15;
    std::array<std::uint8_t, 16> x{}, y{};
    void add(int at_x, int at_y);
    void line_up(int at_x, int at_y, int facing);    // on arriving somewhere
};
struct FollowStep { std::optional<int> way; std::optional<std::uint8_t> speed; };
FollowStep follow(const Trail&, int places_behind, int x, int y, std::uint8_t leader_speed);

// ---------------------------------------------------------------- random battles

// Called for every step on dangerous ground. Four kinds of ground; `level` is
// the first member's, `rank` how dangerous the area is.
bool encounter(std::uint8_t& steps, int kind, int level, int rank, Random&, const WalkTuning& = {});

// ---------------------------------------------------------------- the camera

// On arriving, the leader is in the middle unless the map ends.
int camera_start(int leader, int first, int last);

} // namespace ed
