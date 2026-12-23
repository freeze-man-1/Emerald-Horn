// The cursor in menus.
#pragma once
#include <optional>
#include <span>

namespace ed {

struct MenuPlace { int x, y; };

// Moves in one direction, a tile at a time, until it finds another option. In
// most menus the far edge leads back to the other side. Nothing found: the
// cursor stays, and some menus take that as leaving to the side.
inline std::optional<int> next_option(std::span<const MenuPlace> options, int current, MenuPlace way, bool wraps) {
    constexpr int size = 64;
    const auto bound = [&](int at) { return at & (wraps ? size - 1 : 255); };
    auto at = options[std::size_t(current)];
    for (int step = 0; step < size - 1; ++step) {
        at = {bound(at.x + way.x), bound(at.y + way.y)};
        for (std::size_t i = 0; i < options.size(); ++i)
            if (options[i].x == at.x && options[i].y == at.y) return int(i);
    }
    return std::nullopt;
}

} // namespace ed
