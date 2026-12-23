#include "walking.hpp"
#include <algorithm>
#include <cstdlib>

namespace ed {

// ---------------------------------------------------------------- where a step leads

void StepFinder::meet(int who) {
    if (met.count) for (int i = 0; i <= met.count; ++i) if (met.who[i & 15] == who) return;
    met.who[met.count++ & 15] = std::uint8_t(who);
}

bool StepFinder::blocked(int x, int y) {
    if (ground.wall(x, y)) return true;
    const auto who = ground.person(x, y);
    if (!who) return false;
    meet(*who);
    return people_block;
}

// Whoever was met last is told that someone wants to get past.
bool StepFinder::bump() {
    if (!met.count) return false;
    bumped.push_back(met.who[(met.count - 1) & 15]);
    return true;
}

StepFinder::Side StepFinder::side(int way) {
    const auto [dx, dy] = ways[way];
    const int count = dx ? me.height : me.width;
    int x = me.x + (dx > 0 ? me.width : dx), y = me.y + (dy > 0 ? me.height : dy);
    tiles = 0;
    for (int i = 0; i < count; ++i) {
        tiles = tiles << 1 | unsigned(blocked(x, y));
        ++(dx ? y : x);
    }
    if (tiles) return Side::wall;
    return bump() ? Side::person : Side::free;
}

StepFinder::Side StepFinder::corner(int way) {
    const auto [dx, dy] = ways[way];
    if (blocked(me.x + (dx > 0 ? me.width : -1), me.y + (dy > 0 ? me.height : -1))) return Side::wall;
    return bump() ? Side::person : Side::free;
}

// One tile to the side, is there room to stand and to go on?
bool StepFinder::strip_free(int way, int sideways) {
    const auto [dx, dy] = ways[way];
    int x = me.x + (dx ? std::min(dx, 0) : sideways), y = me.y + (dy ? std::min(dy, 0) : sideways);
    met.count = 0;
    for (int i = 0; i <= (dx ? me.width : me.height); ++i) {
        if (blocked(x, y)) return false;
        ++(dx ? x : y);
    }
    return true;
}

std::optional<int> StepFinder::slip(int way) {
    people_block = true;
    const bool level = ways[way].x != 0;
    const int count = level ? me.height : me.width;
    const int back = level ? 6 : 4, on = level ? 2 : 0;              // up or left, down or right
    // Which end of the side is open? The one further on wins a tie.
    bool on_first = false;
    for (int i = 0; i <= (count - 1) / 2; ++i) {
        if (!(tiles >> i & 1)) { on_first = true; break; }
        if (!(tiles >> (count - 1 - i) & 1)) break;
    }
    for (const bool go_on : {on_first, !on_first})
        if (strip_free(way, go_on ? count : -1)) return go_on ? on : back;
    return std::nullopt;
}

std::optional<int> StepFinder::straight(int way) {
    const auto found = side(way);
    if (found == Side::free) return way;
    if (found == Side::person) { by_person = true; return std::nullopt; }
    return slip(way);
}

// A diagonal step needs the corner and both sides. With one side blocked it
// becomes a straight step.
std::optional<int> StepFinder::diagonal(int way) {
    const int before = way - 1, after = (way + 1) & 7;
    const auto at_corner = corner(way);
    if (at_corner == Side::person) { by_person = true; return std::nullopt; }
    std::array<bool, 2> closed{};
    for (int i = 0; i < 2; ++i) {
        const auto found = side(i ? after : before);
        if (found == Side::person) { by_person = true; return std::nullopt; }
        closed[i] = found == Side::wall;
    }
    if (closed[0] && closed[1]) return std::nullopt;
    if (closed[0]) return after;
    if (closed[1] || at_corner == Side::wall) return before;
    return way;
}

WalkResult StepFinder::find(int way, Turning& turning) {
    met.count = 0;
    if (way != turning.last_way) {                                   // turned left or right?
        turning.side = std::uint8_t((((way - turning.last_way) & 7) >> 2) ^ 1);
        turning.last_way = std::uint8_t(way);
    }
    auto go = way & 1 ? diagonal(way) : straight(way);
    if (!go && !by_person && !(way & 1)) {
        // Nothing helped: slide along the wall, first to the side last turned to.
        for (int attempt = 0; attempt < 2 && !go && !by_person; ++attempt) {
            if (attempt) turning.side ^= 1;
            constexpr int along[8] = {2, 6, 4, 0, 6, 2, 0, 4};
            const int other = along[(way & 6) | turning.side];
            const auto found = side(other);
            if (found == Side::free) go = other;
            else if (found == Side::person) by_person = true;
        }
    }
    return {go, bumped};
}

// ---------------------------------------------------------------- motion

int advance(Motion& m, bool diagonal, bool scene, std::uint8_t unit, const WalkTuning& tuning) {
    int speed = m.speed;
    if (diagonal) speed -= speed / 4;
    int pixels;
    if (scene) {
        const auto total = std::uint8_t(speed + m.rest);
        pixels = total >> 4; m.rest = total & 15;
    } else {
        const int total = tuning.walk_speed_percent == 100 ? std::uint8_t(speed + m.rest) : int(speed * tuning.walk_speed_percent / 100) + m.rest;
        pixels = unit ? std::min(total / unit, 8) : 8;
        m.rest = std::uint8_t(std::min(total - pixels * unit, 255));
    }
    pixels = std::min<int>(pixels, m.pixels_left);
    m.pixels_left = std::uint8_t(m.pixels_left - pixels);
    return pixels;
}

// ---------------------------------------------------------------- the party in line

void Trail::add(int at_x, int at_y) {
    head = (head + 1) & 15;
    x[head] = std::uint8_t(at_x); y[head] = std::uint8_t(at_y);
}

void Trail::line_up(int at_x, int at_y, int facing) {
    head = 15;
    x[15] = std::uint8_t(at_x); y[15] = std::uint8_t(at_y);
    // Meant to put everyone behind the leader. But the table has four ways where
    // the game counts eight, so it only works facing right: facing down they come
    // from the side, and facing left or up everyone stands in one place.
    constexpr Offset behind[8] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
    for (int i = 15; i > 0; --i) {
        x[i - 1] = std::uint8_t(x[i] + behind[facing & 7].x);
        y[i - 1] = std::uint8_t(y[i] + behind[facing & 7].y);
    }
}

FollowStep follow(const Trail& trail, int places_behind, int at_x, int at_y, std::uint8_t leader_speed) {
    const int slot = (trail.head - places_behind) & 15;
    const int dx = std::int8_t(trail.x[slot] - at_x), dy = std::int8_t(trail.y[slot] - at_y);
    FollowStep step;
    const auto distance = std::uint8_t(std::abs(dx) + std::abs(dy));
    if (distance >= 3) step.speed = std::uint8_t(std::min(leader_speed * 2, 0x80));      // catch up
    for (int way = 0; way < 8; ++way)
        if (ways[way].x == (dx > 0) - (dx < 0) && ways[way].y == (dy > 0) - (dy < 0)) step.way = way;
    return step;
}

// ---------------------------------------------------------------- random battles

bool encounter(std::uint8_t& steps, int kind, int level, int rank, Random& random, const WalkTuning& tuning) {
    // A battle comes after at least this many steps, plus a random part that is
    // rolled again on every step.
    constexpr struct { int least, more; } ground[4] = {{128, 127}, {128, 63}, {64, 127}, {64, 63}};
    const unsigned rate = tuning.encounter_percent;
    if (!rate) return false;
    steps += rate == 100 ? 1 : std::uint8_t(rate / 100 + (random.below(100) < rate % 100));
    const int needed = ground[kind & 3].least + (random.byte() & ground[kind & 3].more);
    if (steps <= needed) return false;
    // Far too strong for the area: nobody dares.
    if (tuning.skip_weak_encounters && level / 4 - rank >= 7) return false;
    steps = 0;
    return true;
}

// ---------------------------------------------------------------- the camera

int camera_start(int leader, int first, int last) {
    const int middle = leader - 15;
    return middle < first ? first : std::min(middle, last);
}

} // namespace ed
