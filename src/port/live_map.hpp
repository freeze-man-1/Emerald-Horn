// The maps that come up while walking, without a pause: a small one in the corner and a
// see-through one over the picture; and the pages of the atlas, with the places the party
// has been to. It only looks at the game's memory. How a plan is drawn is
// ../rules/area_atlas.hpp; what was seen is in the field guide's notes.
#pragma once
#include "../rules/area_atlas.hpp"
#include "field_guide.hpp"
#include "live_goal.hpp"
#include "own_notes.hpp"
#include "settings.hpp"

extern "C" const unsigned char ed_font_begin[];

namespace ed {

class LiveMap {
public:
    static constexpr const char* file_name = "map-atlas.txt";
    enum Mode : unsigned { off, corner, see_through, both }; enum Chests : unsigned { no_chests, seen_chests, all_chests };
    // `x` to `h`: where in the window, in its pixels. The layer may have fewer.
    struct Shown { atlas::Layer layer; double x = 0, y = 0, w = 0, h = 0; };
    atlas::Book book; LiveGoal goal; OwnNotes own;
    std::function<std::string(FieldGuide::Ram, int number)> name_of_place;       // the save list's names

    ~LiveMap() { keep(); }
    void load(const std::filesystem::path& path) { path_ = path; std::ifstream file(path); book.read(file); }
    void keep() {
        if (!changed_ || path_.empty()) return;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); book.write(file); good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem);
        changed_ = false;
    }
    void reset() { now_ = {}; large_ = false; goal.reset(); marks_of_ = {-1, -1}; }                      // another moment was loaded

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
        const std::array<int, 12> look{own.book.changes * 2 + int(set.map_notes), int(goal.changes), int(set.goal_help), x, y, int(kind), width, height, int(set.map_corner), int(set.map_size), int(set.map_look * 4 + set.map_chests), int(set.show_fps + set.play_timer)};
        const bool same = look == look_; look_ = look;
        if (kind == nothing) { const bool had = shown_; shown_ = false; return had; }
        if (same && ++age_ < 30) return false;                        // nobody moved
        age_ = 0; draw(bus, guide, set, kind, x, y, width, height); shown_ = true; return true;
    }
    const Shown* shown() const { return shown_ ? &picture_ : nullptr; }

    // ---- the atlas: a page for every room that was visited, sorted by area
    struct Page {
        std::string title; int chests = 0, opened = 0; std::vector<std::string> ways; std::string next; bool here = false;
        std::vector<std::string> met; int notes = 0;                 // who was met here, and how many of your own notes stand here
        bool pointing = false, on_a_note = false; notes::Sign sign{}; std::string words;      // the chosen note
        struct Part { std::string name, note; bool chosen = false, here = false; atlas::Layer picture; };
        std::vector<Part> parts; int more_above = 0, more_below = 0; atlas::Layer map; bool closer = false;
    };
    bool open_atlas(const FieldGuide::Ram ram) {
        keep(); own.look_again(); closer_ = pointing_ = false; picked_ = -1; if (book.plans.empty()) return false;
        const auto here = FieldGuide::here(ram, false); at_ = {here.area, here.room};
        if (!book.plans.contains(at_)) { const auto next = book.plans.lower_bound({here.area, 0}); at_ = next != book.plans.end() ? next->first : book.plans.begin()->first; }
        here_ = {here.area, here.room}; if (!here.on_a_map) here_ = {-1, -1};
        leader_x_ = ram[memory::work(0x2068)] | ram[memory::work(0x2069)] << 8; leader_y_ = ram[memory::work(0x206A)] | ram[memory::work(0x206B)] << 8;
        return true;
    }
    void turn(FieldGuide::Key key) {                                 // up and down: a part of this place; left and right: another place
        using K = FieldGuide::Key; const auto& all = book.plans; auto i = all.find(at_); if (i == all.end()) return;
        if (key == K::zoom) { closer_ = !closer_; return; }
        if (pointing_) {                                             // about four dots of the map at a time, but whole tiles
            const int by = std::max(1, int(std::lround(4 * unit_ / view_.scale)));
            point_at_tile(cursor_x_ + (key == K::left ? -by : key == K::right ? by : 0), cursor_y_ + (key == K::up ? -by : key == K::down ? by : 0)); return;
        }
        picked_ = -1;
        if (key == K::down) { if (++i != all.end() && i->first.first == at_.first) at_ = i->first; }
        else if (key == K::up) { if (i != all.begin() && (--i)->first.first == at_.first) at_ = i->first; }
        else if (key == K::right) { i = all.lower_bound({at_.first + 1, 0}); at_ = (i == all.end() ? all.begin() : i)->first; }
        else { i = all.lower_bound({at_.first, 0}); if (i == all.begin()) i = all.end(); --i; at_ = all.lower_bound({i->first.first, 0})->first; }
    }
    // ---- your own notes in the atlas. `picked` is the one whose words are shown, or -1.
    bool has_map(int area, int room) const { return book.plans.contains({area, room}); }
    void go_to(int area, int room) { if (has_map(area, room)) { at_ = {area, room}; pointing_ = false; picked_ = -1; } }
    void go_to_part(int which) { int n = 0; for (const auto& [at, plan] : book.plans) if (at.first == at_.first && n++ == first_part_ + which) { go_to(at.first, at.second); return; } }
    void go_to_note(int number) { if (const auto* n = own.book.find(number)) { go_to(n->area, n->room); picked_ = number; } }
    bool pointing() const { return pointing_; }
    int picked() const { return picked_; }
    void stop_pointing() { pointing_ = false; picked_ = -1; }
    // The pointer begins at the note that is shown, or where the party is, or in the middle.
    void start_pointing() {
        const auto* n = own.book.find(picked_); pointing_ = true;
        if (n) point_at_tile(n->x, n->y); else if (at_ == here_) point_at_tile(leader_x_, leader_y_);
        else point_at_tile(int(view_.left + view_.room.w / view_.scale / 2) - 1, int(view_.top + view_.room.h / view_.scale / 2) - 1);
    }
    // The mouse is there, in dots of the drawn map.
    void point_at(double x, double y) {
        const double tx = view_.left + (x - view_.room.x) / view_.scale, ty = view_.top + (y - view_.room.y) / view_.scale;
        if (pointing_ && !closer_) point_at_tile(int(tx - 0.5), int(ty - 0.5));      // closer, the map would run away under it
        else if (!pointing_) { picked_ = own.book.nearest(at_.first, at_.second, tx, ty + 8 * unit_ / view_.scale, 7 * unit_ / view_.scale); if (picked_ < 0) picked_ = own.book.nearest(at_.first, at_.second, tx, ty, 3 * unit_ / view_.scale); }
    }
    void click_at(double x, double y) { if (pointing_ && closer_) point_at_tile(int(view_.left + (x - view_.room.x) / view_.scale - 0.5), int(view_.top + (y - view_.room.y) / view_.scale - 0.5)); else point_at(x, y); }
    void pick(int number) { picked_ = number; }
    // The note under the pointer, or a new one for that spot.
    notes::Note note_at_pointer(const FieldGuide& guide) const { if (const auto* n = own.book.find(picked_)) return *n; return fresh_note(guide, at_, cursor_x_, cursor_y_); }
    // The same for the place where the party stands. Nothing: not now.
    std::optional<std::pair<notes::Note, int>> note_here(FieldGuide::Ram ram, const FieldGuide& guide) {
        const auto here = FieldGuide::here(ram); const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        if (!here.on_a_map || work(0x2083) & 1 || !has_map(here.area, here.room)) return std::nullopt;
        own.look_again(); const int x = work(0x2068) | work(0x2069) << 8, y = work(0x206A) | work(0x206B) << 8, number = own.book.nearest(here.area, here.room, x + 1, y + 1, 1.5);
        return std::pair(number < 0 ? fresh_note(guide, {here.area, here.room}, x, y) : *own.book.find(number), number);
    }
    std::string name_of_room(const FieldGuide& guide, int area, int room) const { const auto* r = guide.known(area, room); return r && !r->name.empty() ? r->name : "Map"; }
    std::string place_of(const FieldGuide& guide, const notes::Note& n) const { const auto name = name_of_room(guide, n.area, n.room); return name == "Map" && !n.place.empty() ? n.place : name; }
    // A piece of the map around a note, for the page about it.
    atlas::Layer note_picture(const FieldGuide& guide, const ExtraSettings& set, const notes::Note& note, int number, int width, int height) const {
        atlas::Layer l(width, height); l.fill({0, 0, width, height}, {0, 0, 24}); const auto found = book.plans.find({note.area, note.room}); const double unit = std::max(1.0, height / 60.0);
        if (found == book.plans.end()) { atlas::draw_note(l, width / 2.0, height / 2.0 + 10 * unit, 1.3 * unit, note.sign); return l; }
        const auto seen = sight(guide, set, found->first); const auto v = atlas::around(found->second, {0, 0, width, height}, 2 * unit, note.x + 1, note.y - 3);
        atlas::draw_floor(l, found->second, seen, v, {{45, 58, 134}, {143, 163, 220}, 255, 255, float(1.2 * unit)}); marks(l, found->second, seen, v, set, unit * 0.7);
        for (const int i : own.book.in(note.area, note.room)) if (i != number) draw_note(l, v, *own.book.find(i), unit * 0.7, false);
        draw_note(l, v, note, unit, true); return l;
    }
    Page page(FieldGuide::Ram ram, const FieldGuide& guide, const ExtraSettings& set, atlas::Area map, atlas::Area thumb, int most_parts) {
        Page p; const auto chosen = book.plans.find(at_); if (chosen == book.plans.end()) return p;
        const auto name_of = [&](std::pair<int, int> at) { const auto* room = guide.known(at.first, at.second); return room ? room->name : std::string(); };
        const auto& plan = chosen->second; const auto seen = sight(guide, set, at_); p.title = name_of(at_); if (p.title.empty()) p.title = "Map"; p.here = at_ == here_; p.closer = closer_;
        std::tie(p.opened, p.chests) = count(plan, seen, set);
        p.map = {map.w, map.h}; const double unit = std::max(1.0, map.h / 200.0); const atlas::Area room{0, 0, map.w, map.h};
        auto view = atlas::whole(plan, seen, room, map.h / 40.0); unit_ = unit;
        const auto* picked = own.book.find(picked_); const bool follow = pointing_ || picked; const int fx = pointing_ ? cursor_x_ : picked ? picked->x : 0, fy = pointing_ ? cursor_y_ : picked ? picked->y : 0;
        if (closer_) view = atlas::around(plan, room, std::max(view.scale * 2.5, 3.0 * unit), follow ? fx + 1 : p.here ? leader_x_ + 1 : view.left + map.w / view.scale / 2, follow ? fy + 1 : p.here ? leader_y_ + 1 : view.top + map.h / view.scale / 2);
        else if (follow && (view.x(fx) < 0 || view.y(fy) < 0 || view.x(fx + 2) > map.w || view.y(fy + 2) > map.h)) view = atlas::around(plan, room, view.scale, fx + 1, fy + 1);      // beyond what was seen
        view_ = view;
        atlas::draw_floor(p.map, plan, seen, view, {{45, 58, 134}, {143, 163, 220}, 255, 255, float(1.4 * unit)}); marks(p.map, plan, seen, view, set, unit * 0.85);
        const auto mine = own.book.in(at_.first, at_.second); p.notes = int(mine.size()); for (const int i : mine) if (i != picked_) draw_note(p.map, view, *own.book.find(i), unit, false);
        p.met = guide.met_here(at_.first, at_.second); p.pointing = pointing_; if (picked) { p.on_a_note = true; p.sign = picked->sign; p.words = picked->words; }
        p.next = goal_words(ram, set);
        if (p.here) { trail(leader_x_, leader_y_, set); draw_trail(p.map, view, unit); }
        if (p.here) atlas::draw_you(p.map, view.x(leader_x_ + 1), view.y(leader_y_ + 1), unit * 1.1);
        if (picked) draw_note(p.map, view, *picked, unit, true);
        if (pointing_) atlas::draw_cursor(p.map, view.x(cursor_x_ + 1), view.y(cursor_y_ + 1), unit);
        for (const auto& w : plan.ways) if (seen(w.x, w.y)) { std::string to = w.area == at_.first && !w.room ? std::string() : name_of({w.area, w.room}); if (!to.empty() && to != p.title && std::find(p.ways.begin(), p.ways.end(), to) == p.ways.end()) p.ways.push_back(to); }
        std::vector<std::pair<int, int>> parts; for (const auto& [at, unused] : book.plans) if (at.first == at_.first) parts.push_back(at);
        const int all = int(parts.size()), where = int(std::find(parts.begin(), parts.end(), at_) - parts.begin()), first = std::clamp(where - most_parts / 2, 0, std::max(all - most_parts, 0));
        first_part_ = first; p.more_above = first; p.more_below = std::max(all - first - most_parts, 0);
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
    notes::Note fresh_note(const FieldGuide& guide, std::pair<int, int> at, int x, int y) const { notes::Note n; n.area = at.first; n.room = at.second; n.x = x; n.y = y; n.words = notes::phrases[0].words; n.place = name_of_room(guide, at.first, at.second); return n; }
    void point_at_tile(int x, int y) {
        const auto plan = book.plans.find(at_); if (plan == book.plans.end()) return;
        cursor_x_ = std::clamp(x, 0, std::max(plan->second.width - 2, 0)); cursor_y_ = std::clamp(y, 0, std::max(plan->second.height - 2, 0));
        picked_ = own.book.nearest(at_.first, at_.second, cursor_x_ + 1, cursor_y_ + 1, std::max(1.0, 3 * unit_ / view_.scale));
    }
    // Its tip is at the spot. At the edge of the map it is moved in.
    static void draw_note(atlas::Layer& to, const atlas::View& v, const notes::Note& n, double unit, bool chosen) {
        double x = v.x(n.x + 1), y = v.y(n.y + 1); const auto& r = v.room; if (x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return;
        const double all = unit * (chosen ? 1.3 : 1); x = std::clamp(x, r.x + 6 * all, std::max(r.x + 6 * all, r.x + r.w - 6 * all)); y = std::max(y, r.y + 15 * all);
        atlas::draw_note(to, x, y, unit, n.sign, chosen);
    }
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
        atlas::keep_reachable(plan, std::move(from)); if (floor_ != plan.floor || !(floor_of_ == now_)) { floor_ = plan.floor; floor_of_ = now_; ++floor_changes_; } trail_from_ = {-1, -1, -1}; atlas::fill_specks(plan, 12); (void)guide;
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
        // What to point at. Finding out takes long, and it only changes with the goal and the room, not with every step.
        if (const std::array<int, 2> about{from[2], floor_changes_}; about != marks_of_) {
            marks_of_ = about; marks_.clear(); loops_.clear(); aim_ = {}; loop_aim_ = {}; tile_aim_ = {}; const auto add = [&](guide::Area a, int doors, int around) { a = cut(a); if (a.width > 0 && a.height > 0) marks_.push_back({a, doors, around}); };
            if (n.route.here) for (const auto& a : n.route.goal.places) add(a, 0, 2);
            else {                                                   // not by a door behind which one stands in the wrong part of the goal's room
                const auto wrong = [&](const goal::World::Way& way) { return !way.arrives.empty() && std::none_of(way.arrives.begin(), way.arrives.end(), [&](const auto& s) { return leads_to_goal(n.route.goal, s) != 0; }); };
                std::vector<bool> no; for (const auto& way : n.route.ways) no.push_back(wrong(way)); const bool any = std::find(no.begin(), no.end(), false) != no.end();
                for (std::size_t i = 0; i < no.size(); ++i) if (!any || !no[i]) for (const auto& a : n.route.ways[i].exit.places) add(a, n.route.ways[i].doors, 1);
            }
        }
        // Half a map is no place to point at, nor a part of it that we are in.
        const auto aim_at = [&](Aim& aim, const std::vector<Mark>& marks) {
            std::vector<bool> used; for (const auto& [a, doors, around] : marks) used.push_back(!(a.width * a.height > 2500 && (a.width * a.height > w * h / 2 || (x >= a.x && y >= a.y && x < a.x + a.width && y < a.y + a.height))));
            if (aim.used == used && !aim.worth.empty()) return;
            aim = {}; aim.used = used; aim.worth.assign(std::size_t(w * h), nowhere); aim.door = aim.worth;
            for (std::size_t i = 0; i < marks.size(); ++i) if (used[i]) {
                const auto& [a, doors, around] = marks[i]; aim.large = a.width * a.height > 2500;
                if (!aim.star || doors < aim.best) aim.star = {a.x + a.width / 2.0, a.y + a.height / 2.0};
                aim.best = std::min(aim.best, doors);
                if (around == 1) for (int v = a.y; v < a.y + a.height; ++v) for (int u = a.x; u < a.x + a.width; ++u) { auto& to = aim.door[std::size_t(v * w + u)]; to = std::min(to, doors); }
                for (int v = std::max(a.y - around, 0); v < std::min(a.y + a.height + around, h); ++v) for (int u = std::max(a.x - around, 0); u < std::min(a.x + a.width + around, w); ++u) { auto& to = aim.worth[std::size_t(v * w + u)]; to = std::min(to, doors); }
            }
        };
        aim_at(aim_, marks_); star_ = aim_.star; if (aim_.best == nowhere) return;
        // Everybody walks as one body, two tiles wide and high as a rule: a gap of one tile is no way. `at` is its upper left tile.
        // Should there be no way for it (somebody or something stands there for now), the first free tiles have to do.
        const auto standing = [&](Standing& s, int bw, int bh) {
            if (s.floor == floor_changes_ && s.width == bw && s.height == bh) return;
            s = {floor_changes_, bw, bh, std::vector<int>(std::size_t(w * h), -1), 0}; std::vector<std::uint8_t> free(std::size_t(w * h));
            for (int v = 0; v + bh <= h; ++v) for (int u = 0; u + bw <= w; ++u) { bool all = true; for (int j = 0; j < bh && all; ++j) for (int i = 0; i < bw && all; ++i) all = floor_[std::size_t((v + j) * w + u + i)]; free[std::size_t(v * w + u)] = all; }
            std::vector<int> next;
            for (int first = 0; first < w * h; ++first) if (free[std::size_t(first)] && s.part[std::size_t(first)] < 0) {
                next.assign(1, first); s.part[std::size_t(first)] = s.parts;
                while (!next.empty()) {
                    const int at = next.back(), u = at % w; next.pop_back(); const auto go = [&](bool inside, int to) { if (inside && free[std::size_t(to)] && s.part[std::size_t(to)] < 0) { s.part[std::size_t(to)] = s.parts; next.push_back(to); } };
                    go(u > 0, at - 1); go(u + 1 < w, at + 1); go(at >= w, at - w); go(at + w < w * h, at + w);
                }
                ++s.parts;
            }
        };
        // How far the goal is, seen from every place, and the best in every part of the floor. Straight into a door, which looks at the leader's own place; else beside it will do.
        const auto values = [&](Aim& aim, const Standing& s) {
            if (aim.floor == s.floor && aim.width == s.width && aim.height == s.height) return;
            aim.floor = s.floor; aim.width = s.width; aim.height = s.height; aim.beside.assign(std::size_t(w * h), nowhere); aim.least_beside.assign(std::size_t(s.parts), nowhere); aim.least_door = aim.least_beside;
            for (int v = 0; v + s.height <= h; ++v) for (int u = 0; u + s.width <= w; ++u) {
                const auto at = std::size_t(v * w + u); int value = nowhere; for (int k = 0; k < s.height; ++k) for (int l = 0; l < s.width; ++l) value = std::min(value, aim.worth[at + std::size_t(k * w + l)]);
                aim.beside[at] = value; if (const int part = s.part[at]; part >= 0) { auto& a = aim.least_beside[std::size_t(part)]; a = std::min(a, value); auto& b = aim.least_door[std::size_t(part)]; b = std::min(b, aim.door[at]); }
            }
        };
        std::vector<int> next; int here = -1, reached = nowhere; const auto places = std::size_t(w * h);
        const auto search = [&](const Aim& aim, const Standing& s, std::initializer_list<std::pair<int, int>> starts, bool anyhow, bool through) {
            if (before_.size() != places) before_.assign(places, -1); else for (const int at : next) before_[std::size_t(at)] = -1;
            next.clear(); here = -1; reached = nowhere; const auto& value = through ? aim.door : aim.beside; const auto& least = through ? aim.least_door : aim.least_beside; int possible = nowhere;
            const auto each_way = [&](int at, const auto& go) { const int u = at % w; if (u > 0) go(at - 1); if (u + 1 < w) go(at + 1); if (at >= w) go(at - w); if (at + w < w * h) go(at + w); };
            for (const auto& [u, v] : starts) if (u >= 0 && v >= 0 && u + s.width <= w && v + s.height <= h) if (const int at = v * w + u; (anyhow || s.part[std::size_t(at)] >= 0) && before_[std::size_t(at)] < 0) {
                before_[std::size_t(at)] = at; next.push_back(at); possible = std::min(possible, value[std::size_t(at)]); const auto with = [&](int to) { if (const int part = s.part[std::size_t(to)]; part >= 0) possible = std::min(possible, least[std::size_t(part)]); };
                with(at); each_way(at, with);
            }
            if (possible == nowhere) return;                         // nothing of the kind can be reached: no need to look everywhere
            for (std::size_t i = 0; i < next.size() && reached > possible; ++i) {
                const int at = next[i]; if (value[std::size_t(at)] < reached) { reached = value[std::size_t(at)]; here = at; }
                each_way(at, [&](int to) { if (s.part[std::size_t(to)] >= 0 && before_[std::size_t(to)] < 0) { before_[std::size_t(to)] = at; next.push_back(to); } });
            }
        };
        standing(body_floor_, body_.first, body_.second); const Aim* aim = &aim_; bool round_about = false; const auto clean = [&] { for (const int at : next) before_[std::size_t(at)] = -1; };
        const auto walk = [&](Aim& to) { values(to, body_floor_); search(to, body_floor_, {{x, y}}, true, true); if (here < 0 || reached > to.best) search(to, body_floor_, {{x, y}}, true, false); };
        walk(aim_);
        if (here < 0 && !n.route.around.empty()) {                   // out by another door, and in again where the goal is
            std::vector<Mark> loops;
            for (const auto& way : n.route.around) {
                const auto [u, v] = way.arrives[0]; if (u < 0 || v < 0 || u + body_.first > w || v + body_.second > h) continue;
                if (const int part = body_floor_.part[std::size_t(v * w + u)]; part >= 0 && aim_.least_beside[std::size_t(part)] != nowhere) for (const auto& a : way.exit.places) if (const auto in = cut(a); in.width > 0 && in.height > 0) loops.push_back({in, way.doors, 1});
            }
            if (loops != loops_) { loops_ = std::move(loops); loop_aim_ = {}; }
            aim_at(loop_aim_, loops_); if (loop_aim_.best != nowhere) walk(loop_aim_);
            if (here >= 0) { round_about = true; aim = &loop_aim_; star_ = loop_aim_.star; }
        }
        double bw = body_.first, bh = body_.second;
        if (here < 0) { bw = bh = 1; standing(tile_floor_, 1, 1); aim_at(tile_aim_, marks_); values(tile_aim_, tile_floor_); search(tile_aim_, tile_floor_, {{x, y}, {x + 1, y}, {x, y + 1}, {x + 1, y + 1}}, false, false); }
        if (here < 0) { clean(); return; }                           // no way on foot from here: only the star
        middle_ = {bw / 2.0, bh / 2.0};
        if (!n.route.here || aim->large || round_about) star_ = {here % w + middle_.first, here / w + middle_.second};
        for (int at = here; ; at = before_[std::size_t(at)]) { trail_.push_back({at % w, at / w}); if (before_[std::size_t(at)] == at) break; }
        clean();
    }
    // Can the goal be reached on foot from where one comes in? 1 yes, 0 no, -1 nobody knows: the party hasn't been there.
    int leads_to_goal(const goal::World::Goal& g, std::pair<int, int> stands) const {
        const auto found = book.plans.find({g.there.first, g.there.second}); if (found == book.plans.end() || g.places.empty()) return -1;
        const auto& p = found->second; const int w = p.width, h = p.height; if (w < 2 || h < 2 || p.floor.size() != std::size_t(w * h)) return -1;
        const auto fits = [&](int u, int v) { return u >= 0 && v >= 0 && u + 1 < w && v + 1 < h && p.floor[std::size_t(v * w + u)] && p.floor[std::size_t(v * w + u + 1)] && p.floor[std::size_t((v + 1) * w + u)] && p.floor[std::size_t((v + 1) * w + u + 1)]; };
        if (!fits(stands.first, stands.second)) return -1;
        std::vector<bool> been(std::size_t(w * h)); std::vector<std::pair<int, int>> next{stands}; been[std::size_t(stands.second * w + stands.first)] = true;
        for (std::size_t i = 0; i < next.size(); ++i) {
            const auto [u, v] = next[i]; for (const auto& a : g.places) if (u + 2 >= a.x - 1 && v + 2 >= a.y - 1 && u <= a.x + a.width + 1 && v <= a.y + a.height + 1) return 1;
            for (const auto& [a, b] : {std::pair{u - 1, v}, {u + 1, v}, {u, v - 1}, {u, v + 1}}) if (fits(a, b) && !been[std::size_t(b * w + a)]) { been[std::size_t(b * w + a)] = true; next.push_back({a, b}); }
        }
        return 0;
    }
    void draw_trail(atlas::Layer& to, const atlas::View& view, double unit) const {
        const auto inside = [&](double x, double y, double edge) { return x > view.room.x + edge && y > view.room.y + edge && x < view.room.x + view.room.w - edge && y < view.room.y + view.room.h - edge; };
        const std::size_t step = std::max<std::size_t>(1, std::size_t(std::ceil(6 * unit / view.scale)));
        for (std::size_t i = step; i + step / 2 < trail_.size(); i += step) { const double x = view.x(trail_[i].first + middle_.first), y = view.y(trail_[i].second + middle_.second); if (inside(x, y, 2 * unit)) atlas::draw_dot(to, x, y, unit); }
        // Further away than this part of the map shows: at its edge, in that direction.
        if (star_ && view.room.w > 12 * unit && view.room.h > 12 * unit) atlas::draw_star(to, std::clamp(view.x(star_->first), view.room.x + 5 * unit, view.room.x + view.room.w - 5 * unit), std::clamp(view.y(star_->second), view.room.y + 5 * unit, view.room.y + view.room.h - 5 * unit), unit);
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
        if (set.map_notes) for (const int i : own.book.in(at.first, at.second)) draw_note(l, view, *own.book.find(i), unit * (kind == small ? 0.9 : 1), false);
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
    FieldGuide::Here now_{}, floor_of_{}; int steady_ = 0, since_ = 0, patches_ = -1, age_ = 0; std::array<int, 12> look_{}; Shown picture_; int looked_ = 0;
    static constexpr int nowhere = 1 << 20;
    // For the trail: what it may point at; how many doors the goal is away from every tile then; and which parts of the floor hang together.
    struct Mark { guide::Area area; int doors = 0, around = 0; bool operator==(const Mark&) const = default; };
    struct Aim {
        std::vector<bool> used; std::vector<int> worth, door; int best = nowhere; bool large = false; std::optional<std::pair<double, double>> star;
        int floor = -1, width = 0, height = 0; std::vector<int> beside, least_beside, least_door;                // for one who is so wide and high
    };
    struct Standing { int floor = -1, width = 0, height = 0; std::vector<int> part; int parts = 0; };            // -1: no room to stand
    std::array<int, 2> marks_of_{-1, -1}; std::vector<Mark> marks_, loops_; Aim aim_, loop_aim_, tile_aim_; Standing body_floor_, tile_floor_; std::vector<int> before_; int floor_changes_ = 0;
    std::vector<bool> floor_; std::array<int, 3> trail_from_{-1, -1, -1}; std::vector<std::pair<int, int>> trail_; std::pair<int, int> body_{2, 2}; std::pair<double, double> middle_{1, 1}; std::optional<std::pair<double, double>> star_;
    std::pair<int, int> at_{}, here_{}; int leader_x_ = 0, leader_y_ = 0;
    bool pointing_ = false; int cursor_x_ = 0, cursor_y_ = 0, picked_ = -1, first_part_ = 0; atlas::View view_{}; double unit_ = 1;      // of the atlas page as last drawn
    window::Letters letters_{ed_font_begin};
};

} // namespace ed
