#include "between.hpp"
#include <algorithm>
#include <cstdlib>

namespace ed {
namespace {

struct Sprite { int x, y, wide, high, pattern, look; bool shown; };
Sprite sprite(std::span<const std::uint16_t> list, int i) {
    constexpr int heights[] = {16, 32, 64, 64}; const auto* s = &list[std::size_t(i) * 4]; const int look = s[3];
    Sprite one{s[1] & 1023, s[0] & 1023, look & 0x100 ? 32 : 16, heights[look >> 12 & 3], s[2] & 0x7FF, look, true};
    one.shown = one.y + one.high > 64 && one.y < 64 + 256 && one.x > 0;      // parked sprites are above, below or at 0
    return one;
}
bool touch(const Sprite& a, const Sprite& b) { return a.x <= b.x + b.wide && b.x <= a.x + a.wide && a.y <= b.y + b.high && b.y <= a.y + a.high; }

} // namespace

std::array<Step, sprites_in_list> sprite_steps(std::span<const std::uint16_t> before, std::span<const std::uint16_t> now, Step ground) {
    std::array<Step, sprites_in_list> steps; steps.fill(ground);
    if (before.size() < sprites_in_list * 4 || now.size() < sprites_in_list * 4) return steps;
    std::array<Sprite, sprites_in_list> old, fresh; std::array<bool, sprites_in_list> taken{}, exact{}, found{};
    for (int i = 0; i < sprites_in_list; ++i) { old[std::size_t(i)] = sprite(before, i); fresh[std::size_t(i)] = sprite(now, i); }
    // First those that look the same, then those that at least have the same colours and size.
    for (const bool same : {true, false}) for (std::size_t i = 0; i < fresh.size(); ++i) {
        const auto& s = fresh[i]; if (!s.shown || found[i]) continue;
        int best = 1 << 20; std::size_t which = 0;
        for (std::size_t j = 0; j < old.size(); ++j) {
            const auto& o = old[j]; if (!o.shown || taken[j]) continue;
            if (same ? o.pattern != s.pattern || o.look != s.look : (o.look ^ s.look) & 0x310F) continue;
            const int dx = std::abs(s.x - o.x), dy = std::abs(s.y - o.y); if (dx > longest_step || dy > longest_step) continue;
            if (const int cost = (dx + dy) * 64 + std::abs(int(i) - int(j)); cost < best) { best = cost; which = j; }
        }
        if (best == 1 << 20) continue;
        taken[which] = true; found[i] = true; exact[i] = same; steps[i] = {s.x - old[which].x, s.y - old[which].y};
    }
    // Neighbours in the list that touch and share their colours are one body.
    for (std::size_t first = 0; first < fresh.size();) {
        std::size_t last = first + 1;
        while (last < fresh.size() && fresh[last].shown && fresh[first].shown && (fresh[last].look & 15) == (fresh[first].look & 15) &&
               std::any_of(fresh.begin() + std::ptrdiff_t(first), fresh.begin() + std::ptrdiff_t(last), [&](const Sprite& s) { return touch(s, fresh[last]); })) ++last;
        int votes = 0; Step body = ground;
        for (std::size_t i = first; i < last; ++i) if (found[i]) {
            int n = 0; for (std::size_t j = first; j < last; ++j) n += found[j] && steps[j] == steps[i] ? exact[j] ? 3 : 1 : 0;
            if (n > votes || (n == votes && std::abs(steps[i].x) + std::abs(steps[i].y) < std::abs(body.x) + std::abs(body.y))) { votes = n; body = steps[i]; }
        }
        for (std::size_t i = first; i < last; ++i) if (!exact[i]) steps[i] = body;
        first = last;
    }
    return steps;
}

int scroll_step(int before, int now, int size) {
    const int step = (now - before) & (size - 1);
    return step >= size / 2 ? step - size : step;
}

} // namespace ed
