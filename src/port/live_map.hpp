// The maps that come up while walking, without a pause: a small one in the corner and a
// see-through one over the picture; and the pages of the atlas, with the places the party
// has been to. It only looks at the game's memory. How a plan is drawn is
// ../rules/area_atlas.hpp; what was seen is in the field guide's notes.
#pragma once
#include "../rules/area_atlas.hpp"
#include "field_guide.hpp"
#include "live_goal.hpp"
#include "settings.hpp"

extern "C" const unsigned char ed_font_begin[];

namespace ed {

class LiveMap {
public:
    static constexpr const char* file_name = "map-atlas.txt";
    enum Mode : unsigned { off, corner, see_through, both }; enum Chests : unsigned { no_chests, seen_chests, all_chests };
    // `x` to `h`: where in the window, in its pixels. The layer may have fewer.
    struct Shown { atlas::Layer layer; double x = 0, y = 0, w = 0, h = 0; };
    atlas::Book book; LiveGoal goal;
    std::function<std::string(FieldGuide::Ram, int number)> name_of_place;       // the save list's names

    ~LiveMap() { keep(); }
    void load(const std::filesystem::path& path) { path_ = path; std::ifstream file(path); book.read(file); }
    void keep() {
        if (!changed_ || path_.empty()) return;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); book.write(file); good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem);
        changed_ = false;
    }
    void reset() { now_ = {}; large_ = false; goal.reset(); }                      // another moment was loaded

    // The button went down: with the corner map it makes that large, or small again.
    void press(unsigned mode) { if (mode == corner) large_ = !large_; }

    // Once for every picture. True if what is shown is to be handed over again.
    bool watch(const pce::Bus& bus, const FieldGuide& guide, const ExtraSettings& set, bool held, int width, int height) {
        const FieldGuide::Ram ram(bus.bytes->data(), bus.bytes->size()); const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        const auto here = FieldGuide::here(ram); const bool walking = here.on_a_map && !(work(0x2083) & 1);
        if (walking) {
            const int patches = work(0x205D);
            if (!(here == now_)) { if (++steady_ > 8) { now_ = here; learn(ram, guide); patches_ = patches; since_ = 0; } }
            else { steady_ = 0; if (patches != patches_ || ++since_ > 120) { patches_ = patches; since_ = 0; learn(ram, guide); } }
        } else steady_ = 0;
        if (walking && here == now_ && set.goal_help > LiveGoal::own_hint && ++looked_ % 12 == 0) goal.look(ram, here.area, here.room);
        const bool ready = walking && here == now_ && !work(0x3121) && width >= 200 && height >= 200;       // no window of the game is open
        const Kind kind = !ready ? nothing : (set.live_map == see_through || set.live_map == both) && held ? laid_over : set.live_map == corner && large_ ? big : set.live_map == corner || set.live_map == both ? small : nothing;
        const int x = work(0x2068) | work(0x2069) << 8, y = work(0x206A) | work(0x206B) << 8;
        const std::array<int, 11> look{int(goal.changes), int(set.goal_help), x, y, int(kind), width, height, int(set.map_corner), int(set.map_size), int(set.map_look * 4 + set.map_chests), int(set.show_fps + set.play_timer)};
        const bool same = look == look_; look_ = look;
        if (kind == nothing) { const bool had = shown_; shown_ = false; return had; }
        if (same && ++age_ < 30) return false;                        // nobody moved
        age_ = 0; draw(bus, guide, set, kind, x, y, width, height); shown_ = true; return true;
    }
    const Shown* shown() const { return shown_ ? &picture_ : nullptr; }

    // ---- the atlas: a page for every room that was visited, sorted by area
    struct Page {
        std::string title; int chests = 0, opened = 0; std::vector<std::string> ways; std::string next; bool here = false;
        struct Part { std::string name, note; bool chosen = false, here = false; atlas::Layer picture; };
        std::vector<Part> parts; int more_above = 0, more_below = 0; atlas::Layer map; bool closer = false;
    };
    bool open_atlas(const FieldGuide::Ram ram) {
        keep(); closer_ = false; if (book.plans.empty()) return false;
        const auto here = FieldGuide::here(ram, false); at_ = {here.area, here.room};
        if (!book.plans.contains(at_)) { const auto next = book.plans.lower_bound({here.area, 0}); at_ = next != book.plans.end() ? next->first : book.plans.begin()->first; }
        here_ = {here.area, here.room}; if (!here.on_a_map) here_ = {-1, -1};
        leader_x_ = ram[memory::work(0x2068)] | ram[memory::work(0x2069)] << 8; leader_y_ = ram[memory::work(0x206A)] | ram[memory::work(0x206B)] << 8;
        return true;
    }
    void turn(FieldGuide::Key key) {                                 // up and down: a part of this place; left and right: another place
        using K = FieldGuide::Key; const auto& all = book.plans; auto i = all.find(at_); if (i == all.end()) return;
        if (key == K::zoom) { closer_ = !closer_; return; }
        if (key == K::down) { if (++i != all.end() && i->first.first == at_.first) at_ = i->first; }
        else if (key == K::up) { if (i != all.begin() && (--i)->first.first == at_.first) at_ = i->first; }
        else if (key == K::right) { i = all.lower_bound({at_.first + 1, 0}); at_ = (i == all.end() ? all.begin() : i)->first; }
        else { i = all.lower_bound({at_.first, 0}); if (i == all.begin()) i = all.end(); --i; at_ = all.lower_bound({i->first.first, 0})->first; }
    }
    Page page(FieldGuide::Ram ram, const FieldGuide& guide, const ExtraSettings& set, atlas::Area map, atlas::Area thumb, int most_parts) {
        Page p; const auto chosen = book.plans.find(at_); if (chosen == book.plans.end()) return p;
        const auto name_of = [&](std::pair<int, int> at) { const auto* room = guide.known(at.first, at.second); return room ? room->name : std::string(); };
        const auto& plan = chosen->second; const auto seen = sight(guide, set, at_); p.title = name_of(at_); if (p.title.empty()) p.title = "Map"; p.here = at_ == here_; p.closer = closer_;
        std::tie(p.opened, p.chests) = count(plan, seen, set);
        p.map = {map.w, map.h}; const double unit = std::max(1.0, map.h / 200.0); const atlas::Area room{0, 0, map.w, map.h};
        auto view = atlas::whole(plan, seen, room, map.h / 40.0);
        if (closer_) view = atlas::around(plan, room, std::max(view.scale * 2.5, 3.0 * unit), p.here ? leader_x_ + 1 : view.left + map.w / view.scale / 2, p.here ? leader_y_ + 1 : view.top + map.h / view.scale / 2);
        atlas::draw_floor(p.map, plan, seen, view, {{45, 58, 134}, {143, 163, 220}, 255, 255, float(1.4 * unit)}); marks(p.map, plan, seen, view, set, unit * 0.85);
        p.next = goal_words(ram, set);
        if (p.here) { trail(leader_x_, leader_y_, set); draw_trail(p.map, view, unit); }
        if (p.here) atlas::draw_you(p.map, view.x(leader_x_ + 1), view.y(leader_y_ + 1), unit * 1.1);
        for (const auto& w : plan.ways) if (seen(w.x, w.y)) { std::string to = w.area == at_.first && !w.room ? std::string() : name_of({w.area, w.room}); if (!to.empty() && to != p.title && std::find(p.ways.begin(), p.ways.end(), to) == p.ways.end()) p.ways.push_back(to); }
        std::vector<std::pair<int, int>> parts; for (const auto& [at, unused] : book.plans) if (at.first == at_.first) parts.push_back(at);
        const int all = int(parts.size()), where = int(std::find(parts.begin(), parts.end(), at_) - parts.begin()), first = std::clamp(where - most_parts / 2, 0, std::max(all - most_parts, 0));
        p.more_above = first; p.more_below = std::max(all - first - most_parts, 0);
        for (int i = first; i < std::min(first + most_parts, all); ++i) {
            const auto& q = book.plans.at(parts[std::size_t(i)]); const auto s = sight(guide, set, parts[std::size_t(i)]); Page::Part part; part.name = name_of(parts[std::size_t(i)]); part.chosen = i == where; part.here = parts[std::size_t(i)] == here_;
            if (part.name.empty() || part.name == p.title) part.name = "Part " + std::to_string(i + 1);       // the same name again says nothing
            const auto [open, chests] = count(q, s, set); if (chests) part.note = std::to_string(open) + "/" + std::to_string(chests);
            part.picture = {thumb.w, thumb.h}; const auto v = atlas::whole(q, s, {0, 0, thumb.w, thumb.h}, thumb.h / 12.0);
            atlas::draw_floor(part.picture, q, s, v, {{143, 163, 220}, {143, 163, 220}, 255, 255, 1}); if (part.here) atlas::draw_you(part.picture, v.x(leader_x_ + 1), v.y(leader_y_ + 1), std::max(0.6, thumb.h / 60.0));
            p.parts.push_back(std::move(part));
        }
        return p;
    }

private:
    enum Kind { nothing, small, big, laid_over };
    static atlas::Seen sight(const FieldGuide& guide, const ExtraSettings& set, std::pair<int, int> at) {
        if (set.guide_map) return [](int, int) { return true; };
        const auto* room = guide.known(at.first, at.second);
        return [room](int x, int y) { return room && room->look(x / guide::cell, y / guide::cell); };
    }
    static bool may_show(const atlas::Chest& c, const atlas::Seen& seen, const ExtraSettings& set) { return set.map_chests == all_chests || (set.map_chests == seen_chests && (seen(c.x, c.y) || seen(c.x + 1, c.y + 1))); }
    static std::pair<int, int> count(const atlas::Plan& plan, const atlas::Seen& seen, const ExtraSettings& set) { int open = 0, all = 0; for (const auto& c : plan.chests) if (may_show(c, seen, set)) { ++all; open += c.open; } return {open, all}; }
    static void marks(atlas::Layer& to, const atlas::Plan& plan, const atlas::Seen& seen, const atlas::View& v, const ExtraSettings& set, double unit) {
        const auto inside = [&](double x, double y) { return x > v.room.x + 4 * unit && y > v.room.y + 4 * unit && x < v.room.x + v.room.w - 4 * unit && y < v.room.y + v.room.h - 4 * unit; };
        for (const auto& w : plan.ways) if (seen(w.x, w.y) && inside(v.x(w.x + 0.5), v.y(w.y + 0.5))) atlas::draw_way(to, v.x(w.x + 0.5), v.y(w.y + 0.5), unit);
        for (const auto& c : plan.chests) if (may_show(c, seen, set) && inside(v.x(c.x + 1), v.y(c.y + 1))) atlas::draw_chest(to, v.x(c.x + 1), v.y(c.y + 1), unit, c.open);
    }

    // What the map in memory and the scripts say about the room now.
    void learn(FieldGuide::Ram ram, const FieldGuide& guide) {
        const auto map = map_in_memory([ram](std::uint32_t at) { return at < ram.size() ? ram[at] : std::uint8_t(0); }); const int wall = ram[memory::work(0x206E)];
        atlas::Plan plan; plan.width = now_.width * 16; plan.height = now_.height * 16; plan.floor.assign(std::size_t(plan.width * plan.height), false);
        for (int sy = 0; sy < now_.height; ++sy) for (int sx = 0; sx < now_.width; ++sx) {
            const auto square = unpack_square(map, sx, sy);
            for (int i = 0; i < 256; ++i) plan.floor[std::size_t((sy * 16 + i / 16) * plan.width + sx * 16 + i % 16)] = !(square[std::size_t(i)].look & wall);
        }
        const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        const int x = work(0x2068) | work(0x2069) << 8, y = work(0x206A) | work(0x206B) << 8; std::vector<std::pair<int, int>> from{{x, y}, {x + 1, y}, {x, y + 1}, {x + 1, y + 1}};
        const auto reader = FieldGuide::scripts(ram);
        for (const auto& c : reader.chests(now_.room)) { plan.chests.push_back({c.x, c.y, c.open}); for (int i = -1; i < 3; ++i) { from.push_back({c.x + i, c.y + 2}); from.push_back({c.x + i, c.y - 1}); from.push_back({c.x - 1, c.y + i}); from.push_back({c.x + 2, c.y + i}); } }
        for (const auto& e : reader.exits(now_.room)) {
            guide::Exit in = e; in.places.clear();
            for (auto p : e.places) { const int right = std::min(p.x + p.width, plan.width), bottom = std::min(p.y + p.height, plan.height); p.x = std::max(p.x, 0); p.y = std::max(p.y, 0); p.width = right - p.x; p.height = bottom - p.y; if (p.width > 0 && p.height > 0) in.places.push_back(p); }
            if (in.places.empty()) continue;
            const auto [mx, my] = FieldGuide::middle(in); plan.ways.push_back({int(mx / 8), int(my / 8), e.area, e.room});
            for (const auto& p : in.places) for (int v = p.y; v < p.y + p.height; ++v) for (int u = p.x; u < p.x + p.width; ++u) from.push_back({u, v});
        }
        auto& old = book.plans[{now_.area, now_.room}];
        if (old.width == plan.width && old.height == plan.height) for (int v = 0; v < plan.height; ++v) for (int u = 0; u < plan.width; ++u) if (old.walkable(u, v)) from.push_back({u, v});
        atlas::keep_reachable(plan, std::move(from)); floor_ = plan.floor; trail_from_ = {-1, -1, -1}; atlas::fill_specks(plan, 12); (void)guide;
        if (!(old == plan)) { old = std::move(plan); changed_ = true; age_ = 100; }
    }

        std::vector<std::string> wrapped(const std::string& text, float size, float room, std::size_t most) {
        std::vector<std::string> out(1); std::size_t at = 0;
        while (at < text.size()) {
            auto end = text.find(' ', at); if (end == std::string::npos) end = text.size(); const auto word = text.substr(at, end - at); at = end + 1; auto& last = out.back(); const auto longer = last.empty() ? word : last + " " + word;
            if (letters_.width(longer, size) <= room || last.empty()) { last = longer; continue; }
            if (out.size() == most) { last += "..."; break; }
            out.push_back(word);
        }
        for (auto& l : out) if (letters_.width(l, size) > room) { while (!l.empty() && letters_.width(l + "...", size) > room) { do l.pop_back(); while (!l.empty() && (static_cast<unsigned char>(l.back()) & 0xC0) == 0x80); } l += "..."; }
        return out;
    }
    // What the goal is, in words.
    std::string goal_words(FieldGuide::Ram ram, const ExtraSettings& set) const {
        if (set.goal_help == LiveGoal::own_hint) return LiveGoal::hint(ram);
        return set.goal_help != LiveGoal::off && goal.now.known && goal.now.place >= 0 && name_of_place ? name_of_place(ram, goal.now.place) : std::string();
    }
    // The way over the floor to the door that comes nearest to the goal, or to the one who
    // takes the story on. `trail_` runs from there back to the party, in tiles.
    void trail(int x, int y, const ExtraSettings& set) {
        const auto& n = goal.now; const std::array<int, 3> from{x, y, int(goal.changes) * 4 + int(set.goal_help)};
        if (from == trail_from_) return;
        trail_from_ = from; trail_.clear(); star_.reset();
        const auto found = book.plans.find({now_.area, now_.room});
        if (set.goal_help != LiveGoal::way || !n.known || n.area != now_.area || n.room != now_.room || !n.route.found || found == book.plans.end()) return;
        const int w = found->second.width, h = found->second.height; if (w < 1 || h < 1 || floor_.size() != std::size_t(w * h)) return;
        const auto cut = [&](guide::Area a) { const int right = std::min(a.x + a.width, w), bottom = std::min(a.y + a.height, h); a.x = std::max(a.x, 0); a.y = std::max(a.y, 0); a.width = right - a.x; a.height = bottom - a.y; return a; };
        constexpr int nothing = 1 << 20; std::vector<int> worth(std::size_t(w * h), nothing); int best = nothing; bool large = false;      // doors from there on
        const auto mark = [&](guide::Area a, int doors, int around) {
            a = cut(a); if (a.width < 1 || a.height < 1 || (a.width * a.height > 2500 && (a.width * a.height > w * h / 2 || (x >= a.x && y >= a.y && x < a.x + a.width && y < a.y + a.height)))) return;     // half a map is no place to point at, nor a part of it that we are in
            large = a.width * a.height > 2500;
            if (!star_ || doors < best) star_ = {a.x + a.width / 2.0, a.y + a.height / 2.0};
            best = std::min(best, doors);
            for (int v = std::max(a.y - around, 0); v < std::min(a.y + a.height + around, h); ++v) for (int u = std::max(a.x - around, 0); u < std::min(a.x + a.width + around, w); ++u) { auto& to = worth[std::size_t(v * w + u)]; to = std::min(to, doors); }
        };
        if (n.route.here) for (const auto& a : n.route.goal.places) mark(a, 0, 2);
        else for (const auto& way : n.route.ways) for (const auto& a : way.exit.places) mark(a, way.doors, 1);
        if (best == nothing) return;
        std::vector<int> before(std::size_t(w * h), -1), next; int here = -1, reached = nothing;
        for (const auto& [u, v] : {std::pair{x, y}, {x + 1, y}, {x, y + 1}, {x + 1, y + 1}}) if (u >= 0 && v >= 0 && u < w && v < h) if (const int at = v * w + u; floor_[std::size_t(at)] && before[std::size_t(at)] < 0) { before[std::size_t(at)] = at; next.push_back(at); }
        for (std::size_t i = 0; i < next.size() && reached > best; ++i) {
            const int at = next[i], u = at % w, v = at / w; if (worth[std::size_t(at)] < reached) { reached = worth[std::size_t(at)]; here = at; }
            const auto go = [&](int a, int b) { if (a < 0 || b < 0 || a >= w || b >= h) return; const int to = b * w + a; if (floor_[std::size_t(to)] && before[std::size_t(to)] < 0) { before[std::size_t(to)] = at; next.push_back(to); } };
            go(u - 1, v); go(u + 1, v); go(u, v - 1); go(u, v + 1);
        }
        if (here < 0) return;                                        // no way on foot from here: only the star
        if (!n.route.here || large) star_ = {here % w + 0.5, here / w + 0.5};
        for (int at = here; ; at = before[std::size_t(at)]) { trail_.push_back({at % w, at / w}); if (before[std::size_t(at)] == at) break; }
    }
    void draw_trail(atlas::Layer& to, const atlas::View& view, double unit) const {
        const auto inside = [&](double x, double y, double edge) { return x > view.room.x + edge && y > view.room.y + edge && x < view.room.x + view.room.w - edge && y < view.room.y + view.room.h - edge; };
        const std::size_t step = std::max<std::size_t>(1, std::size_t(std::ceil(6 * unit / view.scale)));
        for (std::size_t i = step; i + step / 2 < trail_.size(); i += step) { const double x = view.x(trail_[i].first + 0.5), y = view.y(trail_[i].second + 0.5); if (inside(x, y, 2 * unit)) atlas::draw_dot(to, x, y, unit); }
        if (star_) if (const double x = view.x(star_->first), y = view.y(star_->second); inside(x, y, 3 * unit)) atlas::draw_star(to, x, y, unit);
    }

    void draw(const pce::Bus& bus, const FieldGuide& guide, const ExtraSettings& set, Kind kind, int leader_x, int leader_y, int width, int height) {
        const double less = std::max(1.0, height / 720.0); const int w = int(width / less), h = int(height / less); const double u = h / 240.0;       // u: about a dot of the game
        const auto px = [&](double units) { return int(std::lround(units * u)); };
        const std::pair<int, int> at{now_.area, now_.room}; const auto& plan = book.plans[at]; const auto seen = sight(guide, set, at);
        const auto* room = guide.known(at.first, at.second); const std::string name = room ? room->name : ""; const auto [open, chests] = count(plan, seen, set);
        const std::string boxes = chests ? (kind == small ? std::string() : window::say("Chests") + " ") + std::to_string(open) + "/" + std::to_string(chests) : ""; const float letter = float(px(9.2));
        const std::string wanted = goal_words({bus.bytes->data(), bus.bytes->size()}, set); const int line = kind == small ? px(11) : px(15); const float words = kind == small ? letter * 0.82f : letter; const bool named = kind != small && set.goal_help != LiveGoal::own_hint;
        std::vector<std::string> goal_lines; if (!wanted.empty()) goal_lines = wrapped((named ? window::say("Next goal") + ": " : "") + wanted, words, float(kind == laid_over ? w : kind == big ? std::min(w - px(16), px(290)) : px(set.map_size == 0 ? 58 : set.map_size == 2 ? 96 : 76)) - float(px(kind == small ? 17 : 32)), kind == small ? 1 : 3);
        const int below = line * int(1 + goal_lines.size());
        auto& l = picture_.layer; atlas::Area all, map; const double x = leader_x + 1, y = leader_y + 1;
        if (kind == laid_over) { all = {0, 0, w, h}; map = {px(6), px(6), w - px(12), h - px(12) - below}; }
        else if (kind == big) { const int bw = std::min(w - px(16), px(290)), bh = h - px(40); all = {(w - bw) / 2, (h - bh) / 2, bw, bh}; }
        else {
            const int side = px(set.map_size == 0 ? 58 : set.map_size == 2 ? 96 : 76), edge = px(5), under = edge + ((set.show_fps != 0) + (set.play_timer != 0)) * px(14) * (set.map_corner == 0);
            all = {set.map_corner & 1 ? edge : w - side - edge, set.map_corner & 2 ? h - side - edge : under, side, side};
        }
        l = {all.w, all.h}; const int d = std::max(1, int(u));
        if (kind != laid_over) {
            l.fill({0, 0, all.w, all.h}, {0, 0, 45}, 225);
            const auto ring = [&](int by, atlas::Colour c) { const atlas::Area r{by * d, by * d, all.w - 2 * by * d, all.h - 2 * by * d}; l.fill({r.x, r.y, r.w, d}, c); l.fill({r.x, r.y + r.h - d, r.w, d}, c); l.fill({r.x, r.y, d, r.h}, c); l.fill({r.x + r.w - d, r.y, d, r.h}, c); };
            ring(0, {255, 255, 255}); ring(1, {218, 218, 182}); ring(2, {109, 109, 72});
            map = {3 * d, 3 * d, all.w - 6 * d, all.h - 6 * d - below};
        } else l.fill(all, {6, 10, 36}, 120);
        const auto view = kind == small ? atlas::around(plan, map, map.w / 46.0, x, y) : [&] {
            const auto v = atlas::whole(plan, seen, map, u * 5); return v.scale >= u * 0.9 ? v : atlas::around(plan, map, u * 0.9, x, y);       // a large place: the part around the party
        }();
        if (set.map_look && kind != laid_over) {                                          // the place itself, from its own tiles; over the picture only lines can be told from it
            std::vector<std::uint8_t> rgb(std::size_t(map.w) * std::size_t(map.h) * 3); const auto shown = [&](int tx, int ty) { return seen(tx, ty); };
            draw_area_map(bus, guide.colours(bus), {map.w, map.h, view.left * 8, view.top * 8, 8 / view.scale, shown}, rgb);
            for (int v = 0; v < map.h; ++v) for (int q = 0; q < map.w; ++q) {
                const int tx = int(std::floor(view.left + (q + 0.5) / view.scale)), ty = int(std::floor(view.top + (v + 0.5) / view.scale));
                if (tx < 0 || ty < 0 || tx >= plan.width || ty >= plan.height || !seen(tx, ty)) continue;
                const auto* c = &rgb[std::size_t((v * map.w + q) * 3)]; l.put(map.x + q, map.y + v, {c[0], c[1], c[2]}, 255);
            }
        } else atlas::draw_floor(l, plan, seen, view, kind == laid_over ? atlas::Inks{{36, 64, 156}, {159, 227, 255}, 130, 255, float(1.2 * u)} : atlas::Inks{{45, 58, 134}, {143, 163, 220}, 255, 255, float(1.1 * u)});
        const double unit = u * (kind == small ? 0.75 : 1.0); marks(l, plan, seen, view, set, unit);
        trail(leader_x, leader_y, set); draw_trail(l, view, unit); atlas::draw_you(l, view.x(x), view.y(y), unit);
        const atlas::Area strip{kind == laid_over ? 0 : 3 * d, all.h - line - (kind == laid_over ? 0 : 3 * d), all.w - (kind == laid_over ? 0 : 6 * d), line};
        l.fill(strip, {0, 0, 45}, kind == laid_over ? 225 : 255); l.fill({strip.x, strip.y, strip.w, d}, {109, 109, 72});
        const float size = kind == small ? letter * 0.82f : letter, line_of = float(strip.y) + (float(strip.h) + float(d) - size) / 2, margin = float(px(kind == small ? 3 : 8)), sign = chests && kind == small ? float(px(11)) : 0, right = float(strip.x + strip.w) - margin - letters_.width(boxes, size);
        const auto cut = [&](std::string t, float room) { while (!t.empty() && letters_.width(t, size) > room) { do t.pop_back(); while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80); } return t; };
        const std::string title = cut(name, right - sign - 2 * margin - float(strip.x));
        if (const int rows = int(goal_lines.size())) {               // the goal stands above that
            const atlas::Area more{strip.x, strip.y - rows * line, strip.w, rows * line}; l.fill(more, {0, 0, 45}, kind == laid_over ? 225 : 255); l.fill({more.x, more.y, more.w, d}, {109, 109, 72});
            const float star = 9 * float(u) * (kind == small ? 0.8f : 1.0f), first = line_of - float(rows * line);
            atlas::draw_star(l, float(more.x) + margin + star / 2, more.y + (line + d) / 2.0, u * (kind == small ? 0.5 : 0.6));
            for (int i = 0; i < rows; ++i) l.text(letters_, float(more.x) + margin + star + float(px(2)), first + float(i * line), size, {255, 236, 120}, goal_lines[std::size_t(i)]);
        }
        l.text(letters_, float(strip.x) + margin, line_of, size, {255, 255, 255}, title); l.text(letters_, right, line_of, size, {255, 218, 0}, boxes);
        if (sign > 0) atlas::draw_chest(l, right - sign / 2 - d, strip.y + (strip.h + d) / 2.0, u * 0.7, open == chests);
        picture_.x = all.x * less; picture_.y = all.y * less; picture_.w = all.w * less; picture_.h = all.h * less;
    }

    std::filesystem::path path_; bool changed_ = false, large_ = false, shown_ = false, closer_ = false;
    FieldGuide::Here now_{}; int steady_ = 0, since_ = 0, patches_ = -1, age_ = 0; std::array<int, 11> look_{}; Shown picture_; int looked_ = 0;
    std::vector<bool> floor_; std::array<int, 3> trail_from_{-1, -1, -1}; std::vector<std::pair<int, int>> trail_; std::optional<std::pair<double, double>> star_;
    std::pair<int, int> at_{}, here_{}; int leader_x_ = 0, leader_y_ = 0;
    window::Letters letters_{ed_font_begin};
};

} // namespace ed
