#include "pointer.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

namespace ed::pointer {

std::uint8_t pad_for(int way) {
    constexpr std::uint8_t up = 0x10, right = 0x20, down = 0x40, left = 0x80;
    constexpr std::uint8_t pad[8] = {right, right | down, down, down | left, left, left | up, up, up | right};
    return way >= 0 && way < 8 ? pad[way] : std::uint8_t(0);
}

int way_to(int dx, int dy, int calm) {
    const int ax = std::abs(dx), ay = std::abs(dy); if (std::max(ax, ay) <= calm) return no_way;
    // Slanted between 22.5 and 67.5 degrees; the tangent of 22.5 is about 53 / 128.
    const bool across = ay * 128 < ax * 53, along = ax * 128 < ay * 53;
    if (across) return dx > 0 ? 0 : 4;
    if (along) return dy > 0 ? 2 : 6;
    return dx > 0 ? (dy > 0 ? 1 : 7) : (dy > 0 ? 3 : 5);
}

int entry_at(std::span<const Spot> entries, int right, Spot p) {
    int height = 16; for (const auto& a : entries) for (const auto& b : entries) if (b.y > a.y) height = std::min(height, b.y - a.y);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i]; if (p.y < e.y || p.y >= e.y + height || p.x < e.x - 4) continue;
        int end = right; for (const auto& other : entries) if (other.y == e.y && other.x > e.x) end = std::min(end, other.x - 4);
        if (p.x < end) return int(i);
    }
    return -1;
}

Step step_towards(const Box& me, Spot cell, std::span<const Box> friends, std::span<const Box> enemies, int top) {
    const auto moved = [&](Spot at, int way) { return Box{at.x + offsets[way].x, at.y + offsets[way].y, me.width, me.height}; };
    const auto allowed = [&](const Box& b) { return b.x >= 0 && b.y >= top && b.x + b.width <= field_width && b.y + b.height <= field_height; };
    const auto first_met = [&](const Box& b) -> const Box* { for (const auto& e : enemies) if (b.meets(e)) return &e; return nullptr; };
    const auto met_friend = [&](const Box& b) { return std::any_of(friends.begin(), friends.end(), [&](const Box& f) { return b.meets(f); }); };
    const Box* prey = nullptr; for (const auto& e : enemies) if (e.holds(cell.x, cell.y)) { prey = &e; break; }
    if (!prey && me.holds(cell.x, cell.y)) return {};
    // Whoever is in the way first counts, and friends come first.
    const auto hits = [&](Spot at) { for (const int way : {0, 2, 4, 6, 1, 3, 5, 7}) { const auto b = moved(at, way); if (allowed(b) && !met_friend(b) && first_met(b) == prey) return way; } return no_way; };
    if (prey) if (const int way = hits({me.x, me.y}); way != no_way) return {way, true};
    std::array<int, field_width * field_height> first; first.fill(-2); const auto index = [](Spot s) { return std::size_t(s.y * field_width + s.x); };
    if (!allowed({me.x, me.y, me.width, me.height})) return {};
    std::vector<Spot> todo{{me.x, me.y}}; first[index(todo[0])] = no_way; int best = no_way, best_distance = 1 << 20;
    for (std::size_t n = 0; n < todo.size(); ++n) {
        const auto at = todo[n]; const int way_here = first[index(at)];
        if (prey ? hits(at) != no_way : Box{at.x, at.y, me.width, me.height}.holds(cell.x, cell.y)) return {way_here, false};
        // As near as possible if there is no way at all.
        const int dx = std::max({at.x - cell.x, 0, cell.x - at.x - me.width + 1}), dy = std::max({at.y - cell.y, 0, cell.y - at.y - me.height + 1}), distance = dx * dx + dy * dy;
        if (distance < best_distance) { best_distance = distance; best = way_here; }
        for (const int way : {0, 2, 4, 6, 1, 3, 5, 7}) {
            const auto b = moved(at, way); if (!allowed(b) || met_friend(b) || first_met(b)) continue;
            auto& seen = first[index({b.x, b.y})]; if (seen != -2) continue;
            seen = way_here == no_way ? way : way_here; todo.push_back({b.x, b.y});
        }
    }
    return {best, false};
}

} // namespace ed::pointer
