#include "paths.hpp"
#include <algorithm>

namespace ed {

ReachMap::ReachMap(const Battlefield& field, int who, int limit) {
    std::fill(std::begin(cells_), std::end(cells_), blocked);
    for (int y = 0; y < field_height; ++y) for (int x = 0; x < field_width; ++x) cells_[cell(x, y)] = open;
    const auto fill = [&](const Combatant& c, int value) {
        const auto box = box_of(c);
        for (int y = 0; y < box.height; ++y) for (int x = 0; x < box.width; ++x)
            if (const int i = cell(c.x + x, box.y + y); i >= 0 && i < size) cells_[i] = value;
    };
    for (const auto& c : field.combatants) if (c.standing()) fill(c, blocked);
    const auto& mover = field.combatants[who];
    fill(mover, open);

    const auto fits = [&](int place) {
        for (int dy = 0; dy < mover.height; ++dy) for (int dx = 0; dx < mover.width; ++dx)
            if (const int i = place + dy * row + dx; i < 0 || i >= size || cells_[i] == blocked) return false;
        return true;
    };
    // Neighbours in the order the original tries them.
    constexpr int neighbours[] = {-row - 1, -row, -row + 1, -1, 1, row - 1, row, row + 1};
    const int first = cell(mover.x, box_of(mover).y);
    if (first < 0 || first >= size) return;
    std::vector<int> frontier{first};
    cells_[first] = 0;
    for (int steps = 1; steps <= limit && !frontier.empty(); ++steps) {
        std::vector<int> next;
        for (const int from : frontier) {
            visited_.push_back({from % row, from / row - 1});
            for (const int way : neighbours) {
                const int to = from + way;
                if (to < 0 || to >= size || cells_[to] != open) continue;
                if (!fits(to)) { cells_[to] = no_room; continue; }
                cells_[to] = steps;
                next.push_back(to);
            }
        }
        if (steps == 1) moved_ = !next.empty();
        frontier = std::move(next);
    }
}

int ReachMap::distance(int x, int y) const {
    const int i = cell(x, y);
    return i < 0 || i >= size ? -1 : std::max(cells_[i], -1);
}

std::optional<Path> ReachMap::path_to(int x, int y) const {
    int left = distance(x, y);
    if (left <= 0) return std::nullopt;
    constexpr Direction search[] = {Direction::right, Direction::down, Direction::left, Direction::up,
        Direction::down_right, Direction::down_left, Direction::up_left, Direction::up_right};
    Path path;
    while (left > 0) {
        --left;
        for (const auto direction : search) {
            const auto way = offsets[static_cast<int>(direction)];
            if (distance(x + way.x, y + way.y) != left) continue;
            x += way.x; y += way.y;
            path.push_back(Direction((static_cast<int>(direction) + 4) % 8));   // walked the other way round
            break;
        }
    }
    std::reverse(path.begin(), path.end());
    return path;
}

namespace {

// Bigger means further from the other side. Being next to someone counts 0 or 1.
int distance_from_opponents(const Battlefield& field, int who, Offset cell) {
    const auto& mover = field.combatants[who];
    const auto gap = [](int from, int size, int other, int other_size) {
        return from >= other ? std::max(0, from - other - other_size) : std::max(0, other - from - size);
    };
    int total = 0;
    const int first = is_party(who) ? party_slots : 0, last = is_party(who) ? combatant_count : party_slots;
    for (int i = first; i < last; ++i) {
        if (!field.combatants[i].standing()) continue;
        const auto other = box_of(field.combatants[i]);
        // The original uses the opponent's width for both directions.
        const int d = std::max(gap(cell.x, mover.width, other.x, other.width), gap(cell.y, mover.height, other.y, other.width));
        total += d < 2 ? d : d < 4 ? 2 : d < 8 ? 3 : d < 16 ? 4 : 5;
    }
    return std::min(total, 255);
}

// On a tie the party prefers lower rows and enemies higher ones.
bool better_row(int who, int y, const BestCell& best) { return is_party(who) ? y > best.y : y < best.y; }

std::optional<Path> path_by_distance(const Battlefield& field, int who, int limit, bool away, BestCell& best) {
    const ReachMap map(field, who, limit);
    int best_score = away ? 0 : 255;
    for (const auto cell : map.visited()) {
        const int score = distance_from_opponents(field, who, cell);
        const bool better = away ? score > best_score : score < best_score;
        if (!better && !(score == best_score && better_row(who, cell.y, best))) continue;
        best_score = score;
        best = {std::uint8_t(cell.x), std::uint8_t(cell.y)};
    }
    if (!map.can_move()) return std::nullopt;
    return map.path_to(best.x, best.y);
}

// Walks to the closest reachable cell around an area, looking one ring further
// out until something is in reach.
std::optional<Path> path_near(const ReachMap& map, int who, Box area, Random& random, BestCell& best) {
    int nearest = -1;
    while (nearest < 0) {
        // Nothing in reach anywhere. The original searches forever and freezes.
        if (area.x == 0 && area.y == 0 && area.width >= field_width && area.height >= field_height) return std::nullopt;
        const auto grow = [](int& start, int& size, int limit) {
            if (start > 0) { --start; size += 2; } else { start = 0; size += 1; }
            size = std::min(size, limit - start);
        };
        grow(area.x, area.width, field_width);
        grow(area.y, area.height, field_height);
        for (int y = area.y; y < area.y + area.height; ++y) for (int x = area.x; x < area.x + area.width; ++x) {
            const int distance = map.distance(x, y);
            if (distance <= 0 || distance >= 128 || (nearest >= 0 && distance > nearest)) continue;
            if (distance == nearest) {
                if (y == best.y ? random.byte() % 2 == 0 : !better_row(who, y, best)) continue;
            }
            nearest = distance;
            best = {std::uint8_t(x), std::uint8_t(y)};
        }
    }
    return map.path_to(best.x, best.y);
}

} // namespace

std::optional<Path> path_away_from_opponents(const Battlefield& field, int who, int limit, BestCell& best) {
    return path_by_distance(field, who, limit, true, best);
}

std::optional<Path> path_toward_opponents(const Battlefield& field, int who, int limit, BestCell& best) {
    return path_by_distance(field, who, limit, false, best);
}

std::optional<Path> path_to_target(const Battlefield& field, int who, int target, Random& random, BestCell& best) {
    const ReachMap map(field, who, 255);
    if (!map.can_move()) return std::nullopt;
    const auto& mover = field.combatants[who];
    Box area = box_of(field.combatants[target]);
    // Every top-left cell from which the mover would touch the target.
    const auto widen = [](int& start, int& size, int own_size) {
        const int extra = std::min(own_size - 1, start);
        start -= extra; size += extra;
    };
    widen(area.x, area.width, mover.width);
    widen(area.y, area.height, mover.height);
    return path_near(map, who, area, random, best);
}

std::optional<Path> path_below_target(const Battlefield& field, int who, int target, Random& random, BestCell& best) {
    const ReachMap map(field, who, 255);
    if (!map.can_move()) return std::nullopt;
    return path_near(map, who, {box_of(field.combatants[target]).x, field_height - 1, 1, 1}, random, best);
}

std::optional<Path> path_wandering(const Battlefield& field, int who, int limit, bool lower_rows, Random& random, BestCell& best) {
    const ReachMap map(field, who, limit);
    if (!map.can_move()) return std::nullopt;
    const int x = random.below(19), y = random.below(5) + (lower_rows ? 12 : 0);
    return path_near(map, who, {x, y, 1, 1}, random, best);
}

} // namespace ed
