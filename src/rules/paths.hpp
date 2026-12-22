// Path finding on the battlefield.
#pragma once
#include "battlefield.hpp"
#include <optional>
#include <vector>

namespace ed {

using Path = std::vector<Direction>;         // first step first

// The best cell found so far. The original never clears it between searches,
// and a tie on the very first cell compares against the old row.
struct BestCell { std::uint8_t x = 0, y = 0; bool operator==(const BestCell&) const = default; };

// How far `who` can walk in every direction, eight ways, without squeezing
// through anyone.
class ReachMap {
public:
    ReachMap(const Battlefield&, int who, int limit);
    bool can_move() const { return moved_; }
    int distance(int x, int y) const;        // steps, or -1 if out of reach
    const std::vector<Offset>& visited() const { return visited_; }   // nearest first
    std::optional<Path> path_to(int x, int y) const;

private:
    static constexpr int blocked = -1, open = -2, no_room = -3;
    // One long row after another, 32 cells each, with a blocked border. Someone
    // just left of the field (x = 255) lands seven rows down, as in the original.
    static constexpr int row = 32, size = row * 40;
    int cells_[size];
    bool moved_ = false;
    std::vector<Offset> visited_;
    static int cell(int x, int y) { return (y + 1) * row + x; }
};

// All of these return nothing when there is nowhere to go.
std::optional<Path> path_away_from_opponents(const Battlefield&, int who, int limit, BestCell&);
std::optional<Path> path_toward_opponents(const Battlefield&, int who, int limit, BestCell&);
std::optional<Path> path_to_target(const Battlefield&, int who, int target, Random&, BestCell&);
std::optional<Path> path_below_target(const Battlefield&, int who, int target, Random&, BestCell&);
std::optional<Path> path_wandering(const Battlefield&, int who, int limit, bool lower_rows, Random&, BestCell&);

} // namespace ed
