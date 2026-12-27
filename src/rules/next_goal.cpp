#include "next_goal.hpp"
#include <algorithm>
#include <deque>

namespace ed::goal {
namespace {
constexpr int story(int n) { return guide::flag_number(0, n); }
constexpr int note(int n) { return guide::flag_number(1, n); }       // of the second set
constexpr int scene(int n) { return guide::flag_number(2, n); }      // of the third: who is where

// In the order of the story: go there, until this has been noted. Side stories are left
// out. The conversations behind the Start button were a good check of it. A step whose
// scene waits for another one first needs that one before it, also in the same room. The
// makers' own jump through the story (area 15, group 14) sets every note in order: any that
// is made in a room no step leads to may be such a scene.
constexpr Step steps[] = {
    // The home of the dragons, and to Ishbern
    {64, {story(205)}}, {65, {story(202)}}, {65, {story(0)}},
    // Urvan, the hill and the cave, Eirvad
    {2, {note(223)}}, {2, {story(3)}}, {1, {story(1)}}, {1, {note(224)}}, {10, {story(204)}}, {10, {story(4)}}, {10, {story(5)}}, {6, {story(6), note(234)}}, {15, {story(7)}}, {7, {story(8)}},
    // The two forts
    {4, {story(9)}}, {5, {story(11)}}, {5, {story(164)}},
    // Kerdir and the two caves
    {17, {story(52)}}, {18, {story(12)}}, {18, {story(13)}}, {18, {story(14)}}, {17, {story(53)}}, {19, {story(16)}}, {17, {story(54)}}, {17, {story(17)}},
    // Past the fort, Hvovi and the forest
    {20, {story(212)}}, {20, {story(215)}}, {20, {story(214)}}, {28, {story(58)}}, {28, {scene(23)}}, {28, {story(18)}}, {34, {story(19)}}, {28, {story(211)}}, {28, {story(56)}},
    {29, {story(20)}}, {27, {story(59)}}, {32, {story(216)}}, {32, {story(217)}}, {32, {story(152)}}, {32, {story(21)}}, {32, {story(22)}}, {31, {story(68)}}, {33, {story(23)}},
    // The way back to Eirvad
    {20, {story(220)}}, {20, {story(153)}, {0x05, 0x04}}, {20, {story(24)}, {0x05, 0x04}}, {17, {scene(88)}}, {17, {story(25)}}, {17, {story(104)}}, {5, {story(26)}, {0x04, 0x19}}, {5, {story(155)}}, {15, {story(223)}}, {15, {story(27)}},
    // Avesta
    {31, {story(29)}}, {29, {story(31)}}, {30, {story(32)}}, {11, {story(105)}}, {13, {story(33)}},
    // Mithramihr, Helrode and the castle in the desert
    {23, {story(34)}}, {24, {story(36)}}, {25, {story(243)}}, {26, {story(37)}}, {26, {story(74)}}, {24, {story(38)}}, {24, {scene(65)}}, {37, {story(156)}}, {37, {story(40)}},
    // The bay, the islands and the Infernum
    {42, {story(41)}}, {66, {note(59)}}, {42, {note(16)}}, {49, {story(43)}}, {51, {note(54)}}, {54, {story(100)}}, {52, {note(220)}}, {54, {story(101)}},
    {53, {note(204)}}, {54, {note(50)}}, {57, {story(102)}}, {45, {story(110)}}, {44, {story(45)}},
    // The rest of the Emerald Graces, and the Horus
    {7, {story(46)}}, {7, {note(213)}}, {36, {story(47)}}, {35, {story(48)}}, {39, {note(46)}}, {39, {story(108)}}, {35, {story(109)}},
    {40, {story(49)}}, {59, {note(42)}}, {60, {note(41)}}, {62, {note(40)}}, {63, {-1, -1}},
};
} // namespace

std::vector<Step> all_steps() {
    std::vector<Step> out(std::begin(steps), std::end(steps));
    for (auto& s : out) if (s.until[0] >= 0 && !s.until[1]) s.until[1] = -1;          // what the list above leaves out
    return out;
}

std::optional<std::size_t> step_now(const std::vector<Step>& all, const std::function<bool(int)>& noted) {
    std::size_t next = 0;
    for (std::size_t i = 0; i < all.size(); ++i) for (const int f : all[i].until) if (f >= 0 && noted(f)) next = i + 1;
    if (next >= all.size()) return std::nullopt;
    return next;
}

bool World::is_area(const std::vector<std::uint8_t>& d) {
    if (d.size() < area_size || d[0] != 0x4C || d[3] != 0x4C || d[6] != 0x4C || d[2] >> 5 != 3 || d[5] >> 5 != 3) return false;
    const auto pointer = [&](std::size_t n) { return d[n * 3] * 0x2000 + (d[n * 3 + 1] | d[n * 3 + 2] << 8); };
    return pointer(3) > 15 && pointer(3) < pointer(4) && pointer(4) < 0x18000;
}

std::optional<guide::ScriptReader> World::reader(int area, int room, int entrance, const Memory& memory, const Variables& variables) const {
    const auto found = data_.find(area); if (found == data_.end()) return std::nullopt;
    const auto& d = found->second; const int start = d[9] << 13;
    return guide::ScriptReader({[&d, start](int at) { const auto place = std::size_t(start + at); return at < 0 || place >= d.size() ? std::uint8_t(0) : d[place]; },
        [memory, area, room, entrance](int at) { return at == 0x263A ? std::uint8_t(area) : at == 0x263B ? std::uint8_t(room) : at == 0x263C ? std::uint8_t(entrance) : memory(at); }, variables, d[10] | d[11] << 8});
}

// From room to room, the nearest first, until one makes the note that is waited for. If
// nobody does, or not on this way, the first room with the right name will do.
World::Route World::route(Place from, const Step& step, const Memory& memory, const Variables& variables, bool every_way) const {
    // Whoever isn't in this room now can neither open a door nor be the one to talk to. If nothing is left then, the story will bring them.
    const auto now = search(from, step, memory, variables, every_way, true); if (now.found && now.goal.exact) return now;
    const auto later = search(from, step, memory, variables, every_way, false); return later.found && (later.goal.exact || !now.found) ? later : now;
}
World::Route World::search(Place from, const Step& step, const Memory& memory, const Variables& variables, bool every_way, bool only_present) const {
    const auto rooms_after = [&](Place at) {
        std::vector<std::pair<guide::Exit, Place>> out; const auto here = reader(at.first, at.second, 0, memory, variables); if (!here) return out;
        for (const auto& e : here->ways(at.second, every_way)) {
            if (only_present && at == from && !e.there) continue;
            if (at.first == step.closed[0] && e.area == step.closed[1]) continue;
            Place to{e.area, e.room}; auto exit = e; if (!e.room) if (const auto other = reader(e.area, 0, e.entrance, memory, variables)) { const auto in = other->entrance(e.entrance); to.second = in.room; exit.entrance = in.number; }
            if (to.second && to != at) out.push_back({std::move(exit), to});
        }
        return out;
    };
    struct Visit { int doors = 0; Place before{}; }; std::map<Place, Visit> been{{from, {}}}; std::deque<Place> todo{from}; std::map<Place, std::vector<std::pair<guide::Exit, Place>>> after;
    std::optional<Goal> exact, named; int named_at = 0;
    while (!todo.empty() && !exact) {
        const auto at = todo.front(); todo.pop_front(); const auto here = reader(at.first, at.second, 0, memory, variables); if (!here) continue;
        const int doors = been[at].doors; if (named && doors > named_at + 6) break;                  // too far from the place that is meant
        Goal g{at, {}, true}; bool notes = false;
        for (const auto& n : here->notes(at.second)) if (n.flag == step.until[0] && (n.there || !only_present || at != from)) { notes = true; g.places.insert(g.places.end(), n.places.begin(), n.places.end()); }
        if (notes) {
            if (g.places.empty()) for (const auto& n : here->names(at.second)) if (n.name == step.place) g.places.insert(g.places.end(), n.places.begin(), n.places.end());
            exact = g; break;
        }
        if (!named) for (const auto& n : here->names(at.second)) if (n.name == step.place) { if (!named) { named = Goal{at, {}, false}; named_at = doors; } named->places.insert(named->places.end(), n.places.begin(), n.places.end()); }
        for (const auto& way : after[at] = rooms_after(at)) if (been.try_emplace(way.second, Visit{doors + 1, at}).second) todo.push_back(way.second);
    }
    Route r; if (!exact && !named) return r;
    r.found = true; r.goal = exact ? *exact : *named;
    const auto ways_of = [&](Place at) -> const auto& { auto ways = after.find(at); if (ways == after.end()) ways = after.emplace(at, rooms_after(at)).first; return ways->second; };
    // Where one comes in from there to `room`, a few doors on, without crossing the room where the party is.
    const auto arrivals = [&](Place start, Place room, int most) {
        std::map<Place, int> far{{start, 0}}; std::deque<Place> next{start}; std::vector<std::pair<int, std::pair<int, int>>> out; const auto there = reader(room.first, room.second, 0, memory, variables);
        while (!next.empty() && there) {
            const auto at = next.front(); next.pop_front(); const int doors = far[at] + 1;
            for (const auto& [exit, to] : ways_of(at)) {
                if (to == room) { if (const auto stands = there->arrival(room.second, exit.entrance)) if (std::none_of(out.begin(), out.end(), [&](const auto& o) { return o.second == *stands; })) out.push_back({doors, *stands}); }
                else if (to != from && doors < most && far.try_emplace(to, doors).second) next.push_back(to);
            }
        }
        return out;
    };
    for (const auto& [exit, to] : std::vector(ways_of(from))) for (const auto& [doors, stands] : arrivals(to, from, 4)) r.around.push_back({exit, doors, {stands}});
    if (r.goal.there == from) { r.here = true; return r; }
    // Every way out that comes nearer, so that the reader of the map can take the one at hand.
    std::map<Place, int> left; const auto doors_from = [&](Place start) {
        if (const auto known = left.find(start); known != left.end()) return known->second;
        std::map<Place, int> far{{start, 0}}; std::deque<Place> next{start}; int answer = -1;
        while (!next.empty() && answer < 0) {
            const auto at = next.front(); next.pop_front(); if (at == r.goal.there) { answer = far[at]; break; }
            auto ways = after.find(at); if (ways == after.end()) ways = after.emplace(at, rooms_after(at)).first;
            for (const auto& w : ways->second) if (w.second != from && far.try_emplace(w.second, far[at] + 1).second) next.push_back(w.second);
        }
        return left[start] = answer;
    };
    for (const auto& [exit, to] : after[from]) if (const int doors = doors_from(to); doors >= 0) {
        Way way{exit, doors, {}}; const auto there = reader(r.goal.there.first, r.goal.there.second, 0, memory, variables);
        if (to == r.goal.there) { if (const auto stands = there ? there->arrival(to.second, exit.entrance) : std::nullopt) way.arrives.push_back(*stands); }
        r.ways.push_back(std::move(way));
    }
    std::stable_sort(r.ways.begin(), r.ways.end(), [](const Way& a, const Way& b) { return a.doors < b.doors; });
    return r;
}

} // namespace ed::goal
