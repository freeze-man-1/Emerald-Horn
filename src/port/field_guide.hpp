// The field guide in the F1 menu: a map of the place you are in and the enemies
// you have met. It only looks at the game's memory. What it remembers is in
// field-guide.txt beside the player's settings; reading the scripts and keeping
// the notes is ../rules/field_guide.hpp, and the map's tiles are drawn by
// `draw_area_map` in renderer.cpp.
#pragma once
#include "../rules/field_guide.hpp"
#include "../rules/party.hpp"
#include "map_memory.hpp"
#include "renderer.hpp"
#include "story_memory.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace ed {

class FieldGuide {
public:
    static constexpr const char* file_name = "field-guide.txt";
    using Ram = std::span<const std::uint8_t>; using Palette = std::array<std::uint16_t, 512>;
    guide::Notebook notes;
    std::function<std::string(Ram)> place_name;                      // of where the party is
    const std::vector<DataChange>* data = nullptr;                   // a mod's numbers for enemies
    const TextChanges* wording = nullptr;

    ~FieldGuide() { keep(); }
    void load(const std::filesystem::path& path) { path_ = path; std::ifstream file(path); notes.read(file); }
    // Written to a second file first, so that a crash can't leave half of it.
    void keep() {
        if (!changed_ || path_.empty()) return;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); notes.write(file); good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem);
        changed_ = false; since_kept_ = 0;
    }
    // After loading a saved state: nobody has just arrived or fallen.
    void reset() { fighting_ = false; steady_ = 0; fighters_ = {}; }

    // Once for every picture of the game proper, not in films.
    void watch(Ram ram, const Palette& palette) {
        if (++since_kept_ > 1800) keep();
        const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        if (work(0x2083) & 1) { watch_fight(ram); steady_ = 0; return; }
        if (fighting_) { fighting_ = false; keep(); }
        const Here now = here(ram);
        // While an area changes the new room's number is already there and the map isn't.
        if (!now.on_a_map || !(now == last_)) { last_ = now; steady_ = 0; return; }
        if (++steady_ < 30) return;
        steady_ = 22;                                                // about eight times a second is enough
        if (!work(0x3121)) { colours_ = palette; coloured_ = now; }  // faces in dialogues borrow some of the map's colours
        const auto word = [&](int at) { return int(std::int16_t(work(at) | work(at + 1) << 8)); };
        const int x = word(0x2046), y = word(0x2048);
        if (!notes.see(now.area, now.room, now.width, now.height, x, y, x + 32, y + 28)) return;
        changed_ = true; auto& name = notes.rooms[{now.area, now.room}].name;
        if (const auto known = place_name ? place_name(ram) : std::string(); !known.empty()) name = known;
    }

    // ---- the map
    enum class Key { up, down, left, right, zoom };
    struct Page { std::string title, help; int width = 0, height = 0; std::vector<std::uint8_t> rgb; std::vector<std::string> lines; };

    // Why there is no map now, or "".
    std::string open_map(Ram ram, bool everything) {
        keep();
        everything_ = everything; marks_ = {}; here_ = here(ram, false); level_ = 0;
        const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        if (work(0x2083) & 1) return "Not during a fight";
        if (!here_.on_a_map) return "There is no map of this";
        leader_x_ = work(0x2068) | work(0x2069) << 8; leader_y_ = work(0x206A) | work(0x206B) << 8;
        // At first, everything that may be shown fills the picture.
        left_ = top_ = 0; right_ = here_.width * 128; bottom_ = here_.height * 128;
        if (const auto* room = known(here_.area, here_.room); room && !everything) {
            int x0 = room->width, y0 = room->height, x1 = 0, y1 = 0;
            for (int y = 0; y < room->height; ++y) for (int x = 0; x < room->width; ++x) if (room->look(x, y)) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1); }
            if (x0 < x1) { constexpr int dots = guide::cell * 8; left_ = x0 * dots; top_ = y0 * dots; right_ = x1 * dots; bottom_ = y1 * dots; }
        }
        show_all();
        const auto reader = scripts(ram); const int wide = here_.width * 16, high = here_.height * 16;
        for (const auto& e : reader.exits(here_.room)) {
            guide::Exit shown = e; shown.places.clear();
            for (auto p : e.places) {                                // whole sides of the map are given as endless strips
                const int right = std::min(p.x + p.width, wide), bottom = std::min(p.y + p.height, high); p.x = std::max(p.x, 0); p.y = std::max(p.y, 0); p.width = right - p.x; p.height = bottom - p.y;
                if (p.width > 0 && p.height > 0 && may_show(p)) shown.places.push_back(p);
            }
            if (!shown.places.empty()) marks_.exits.push_back({shown, where_to(shown)});
        }
        for (const auto& c : reader.chests(here_.room)) if (may_show({c.x, c.y, 2, 2})) marks_.chests.push_back({c, everything ? contents(ram, c) : std::string()});
        return {};
    }
    void press(Key key) {
        if (key == Key::zoom) {
            level_ = (level_ + 1) % int(levels().size());
            if (!level_) show_all(); else if (level_ == 1) { centre_x_ = leader_x_ * 8 + 8; centre_y_ = leader_y_ * 8 + 8; }
            return;
        }
        if (!level_) return;
        const double step = levels()[std::size_t(level_)] * wide_ / 4;
        centre_x_ += key == Key::left ? -step : key == Key::right ? step : 0; centre_y_ += key == Key::up ? -step : key == Key::down ? step : 0;
    }
    // `width` and `height` in dots of the window.
    Page draw_map(const pce::Bus& bus, int width, int height, int most_lines) {
        wide_ = std::max(width, 32); high_ = std::max(height, 32); level_ = std::min(level_, int(levels().size()) - 1);
        Page page; page.width = wide_; page.height = high_; page.rgb.assign(std::size_t(wide_ * high_ * 3), 0);
        const double scale = levels()[std::size_t(level_)], map_wide = here_.width * 128, map_high = here_.height * 128;
        const auto keep_inside = [&](double& centre, double map, double shown) { centre = map <= shown ? map / 2 : std::clamp(centre, shown / 2, map - shown / 2); };
        double cx = centre_x_, cy = centre_y_; if (level_) { keep_inside(cx, map_wide, wide_ * scale); keep_inside(cy, map_high, high_ * scale); } centre_x_ = cx; centre_y_ = cy;
        const double left = cx - wide_ * scale / 2, top = cy - high_ * scale / 2;
        const auto* room = known(here_.area, here_.room);
        draw_area_map(bus, coloured_.list == here_.list && coloured_.room == here_.room && coloured_.area == here_.area ? colours_ : bus.vce.palette, {wide_, high_, left, top, scale, [&](int x, int y) { return everything_ || (room && room->look(x / guide::cell, y / guide::cell)); }}, page.rgb);

        const int unit = std::max(1, high_ / 200);
        const auto box = [&](int x0, int y0, int x1, int y1, Dot c) { for (int y = std::max(y0, 0); y < std::min(y1, high_); ++y) for (int x = std::max(x0, 0); x < std::min(x1, wide_); ++x) std::copy_n(c.data(), 3, page.rgb.begin() + std::ptrdiff_t(y * wide_ + x) * 3); };
        const auto at_x = [&](double dot) { return int(std::lround((dot - left) / scale)); }; const auto at_y = [&](double dot) { return int(std::lround((dot - top) / scale)); };
        const auto label = [&](int x, int y, const std::string& text, Dot back) {       // digits on a plate, centred
            const int w = int(text.size()) * 4 * unit + unit, h = 7 * unit; x = std::clamp(x - w / 2, 0, std::max(wide_ - w, 0)); y = std::clamp(y - h / 2, 0, std::max(high_ - h, 0));
            box(x - unit, y - unit, x + w + unit, y + h + unit, black); box(x, y, x + w, y + h, back);
            for (std::size_t i = 0; i < text.size(); ++i) for (int k = 0; k < 15; ++k) if (small_digits[text[i] - '0'] >> (14 - k) & 1) { const int px = x + unit + (int(i) * 4 + k % 3) * unit, py = y + unit + k / 3 * unit; box(px, py, px + unit, py + unit, black); }
        };
        for (std::size_t i = 0; i < marks_.chests.size(); ++i) {
            const auto& c = marks_.chests[i].chest; const int x = at_x(c.x * 8 + 8), y = at_y(c.y * 8 + 8), w = 4 * unit, h = 3 * unit;
            box(x - w - unit, y - h - unit, x + w + unit, y + h + unit, black); box(x - w, y - h, x + w, y + h, c.open ? grey : gold);
            box(x - w, y - unit / 2, x + w, y - unit / 2 + unit, black); if (!c.open) box(x - unit, y - unit, x + unit, y + unit, white);
        }
        for (std::size_t i = 0; i < marks_.exits.size(); ++i) {
            const auto p = middle(marks_.exits[i].exit); const int px = at_x(p.first), py = at_y(p.second);
            if (px >= 0 && py >= 0 && px <= wide_ && py <= high_) label(px, py, std::to_string(i + 1), green);      // not those beyond the edge when closer
        }
        const int x = at_x(leader_x_ * 8 + 8), y = at_y(leader_y_ * 8 + 8), r = 3 * unit;
        for (int dy = -r - unit; dy <= r + unit; ++dy) for (int dx = -r - unit; dx <= r + unit; ++dx) if (const int d = dx * dx + dy * dy; d <= (r + unit) * (r + unit)) box(x + dx, y + dy, x + dx + 1, y + dy + 1, d > r * r ? white : red);

        page.title = room && !room->name.empty() ? room->name : "Map"; auto& l = page.lines;
        l.push_back("@r You");
        if (!marks_.exits.empty()) l.push_back("@g Ways out");
        int unknown = 0;                                             // a town has twenty; only the known ones get a line
        for (std::size_t i = 0; i < marks_.exits.size(); ++i) if (marks_.exits[i].to.empty()) ++unknown; else l.push_back((i < 9 ? " " : "") + std::to_string(i + 1) + " " + marks_.exits[i].to);
        if (unknown) l.push_back("  " + std::to_string(unknown) + " not tried yet");
        if (const auto open = std::count_if(marks_.chests.begin(), marks_.chests.end(), [](const auto& c) { return c.chest.open; }); !marks_.chests.empty()) {
            l.push_back(""); l.push_back("@y Chests: " + std::to_string(marks_.chests.size() - std::size_t(open))); if (open) l.push_back("@k Opened: " + std::to_string(open));
            for (const auto& c : marks_.chests) if (!c.chest.open && !c.holds.empty()) l.push_back("  " + c.holds);
        }
        if (int(l.size()) > most_lines) { l.resize(std::size_t(std::max(most_lines - 1, 0))); l.push_back("..."); }
        page.help = level_ ? "Arrows: move   Enter: " : "Enter: ";
        page.help += level_ + 1 < int(levels().size()) ? "closer" : "all of it";
        return page;
    }

    // ---- the enemies. Those of this area come first; the ones not met yet have no number.
    struct Line { std::string section, label; int type = 0; };
    std::vector<Line> enemy_list(Ram ram) const {
        std::vector<Line> out; std::vector<int> here_too; int unknown = 0;
        if (playing(ram)) for (const auto& e : scripts(ram).enemies()) { if (notes.enemies.contains(e.type)) here_too.push_back(e.type); else ++unknown; }
        for (const int type : here_too) out.push_back({"In this part of the world", notes.enemies.at(type).name, type});
        if (unknown) out.push_back({"In this part of the world", unknown == 1 ? "??? (1 not met yet)" : "??? (" + std::to_string(unknown) + " not met yet)", 0});
        for (const auto& [type, e] : notes.enemies) if (std::find(here_too.begin(), here_too.end(), type) == here_too.end()) out.push_back({"Elsewhere", e.name, type});
        return out;
    }
    std::vector<std::string> enemy_details(int type) const {
        const auto e = notes.enemies.find(type); if (e == notes.enemies.end()) return {"Not met yet"};
        return guide::enemy_lines(e->second);
    }
    // Where they were met, as the game calls the places when saving.
    std::vector<guide::MetAt> enemy_places(int type) const { const auto e = notes.enemies.find(type); return e == notes.enemies.end() ? std::vector<guide::MetAt>{} : guide::met_at(e->second); }
    int enemy_somewhere(int type) const { const auto e = notes.enemies.find(type); return e == notes.enemies.end() ? 0 : guide::met_somewhere(e->second); }
    // Who was met in a place: the room itself, and rooms of the same name in its area.
    std::vector<std::string> met_here(int area, int room) const {
        std::vector<std::pair<int, std::string>> found; const auto* this_one = known(area, room);
        for (const auto& [type, e] : notes.enemies) { int times = 0; for (const auto& [at, p] : e.places) if (at.first == area && (at.second == room || (this_one && !p.name.empty() && p.name == this_one->name))) times += p.times; if (times) found.push_back({times, e.name}); }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<std::string> out; for (auto& [times, name] : found) if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
        return out;
    }

    // The colours of the place, without what a face in a dialogue borrowed.
    const Palette& colours(const pce::Bus& bus) const { const Ram ram(bus.bytes->data(), bus.bytes->size()); return coloured_ == here(ram, false) ? colours_ : bus.vce.palette; }

private:
    friend class LiveMap; friend class LiveGoal; friend class StoryPage;
    using Dot = std::array<std::uint8_t, 3>;
    static constexpr Dot black{0, 0, 0}, white{255, 255, 255}, red{220, 38, 38}, green{74, 222, 128}, gold{250, 204, 21}, grey{120, 113, 108};
    struct Here {
        bool on_a_map = false; int area = 0, room = 0, width = 0, height = 0; std::uint32_t list = 0;
        bool operator==(const Here&) const = default;
    };
    struct Marks { struct Way { guide::Exit exit; std::string to; }; struct Box { guide::Chest chest; std::string holds; }; std::vector<Way> exits; std::vector<Box> chests; };

    static bool playing(Ram ram) { return (ram[memory::work(0x2635)] & ram[memory::work(0x2636)]) != 0xFF && ram[memory::work(0x203F)] && ram[memory::work(0x263A)] == ram[memory::work(0x2643)]; }
    static Here here(Ram ram, bool seen_now = true) {
        const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); };
        const auto map = map_in_memory([&](std::uint32_t at) { return at < ram.size() ? ram[at] : std::uint8_t(0); });
        Here h{false, work(0x263A), work(0x263B), map.width, map.height, map.list};
        h.on_a_map = playing(ram) && h.room && h.width > 0 && h.height > 0 && h.width < 128 && h.height < 128 && map.list < ram.size() && map.blocks < ram.size();
        if (seen_now) h.on_a_map = h.on_a_map && (work(0x20F3) & 0xC0) == 0xC0 && !work(0x20AD);      // shown, and no fade
        return h;
    }
    static guide::ScriptReader scripts(Ram ram) {
        const auto byte = [ram](std::uint32_t at) { return at < ram.size() ? ram[at] : std::uint8_t(0); };
        const auto header = std::uint32_t(ram[memory::work(0x203F)]) << 13, start = header + (std::uint32_t(byte(header + 9)) << 13);
        return guide::ScriptReader({[=](int at) { return at < 0 ? std::uint8_t(0) : byte(start + std::uint32_t(at)); },
            [=](int at) { return at >= 0x2000 && at < 0x4000 ? byte(memory::work(std::uint32_t(at))) : at >= 0xE000 && at < 0x10000 ? byte(memory::stats(std::uint32_t(at))) : std::uint8_t(0); },
            [=](int number, bool wide) {
                if (number >= (wide ? 0x31 : 0x73)) return 0;
                const int low = wide ? 0x6826 : 0x6740, high = wide ? 0x6857 : 0x67B3;
                return byte(memory::in_code(0x6E, std::uint32_t(low + number))) | byte(memory::in_code(0x6E, std::uint32_t(high + number))) << 8;
            }, byte(header + 10) | byte(header + 11) << 8});
    }
    const guide::Room* known(int area, int room) const { const auto r = notes.rooms.find({area, room}); return r == notes.rooms.end() ? nullptr : &r->second; }
    bool may_show(const guide::Area& p) const {
        if (everything_) return true;
        const auto* room = known(here_.area, here_.room); if (!room) return false;
        for (int y = p.y; y < p.y + p.height; ++y) for (int x = p.x; x < p.x + p.width; ++x) if (room->look(x / guide::cell, y / guide::cell)) return true;
        return false;
    }
    // The name of the place behind it, or "" for those who have not been there. Without a room, a script of the other area decides.
    std::string where_to(const guide::Exit& e) const {
        const auto* room = known(e.area, e.room);
        if (!e.room) for (const auto& [at, r] : notes.rooms) if (at.first == e.area && !room) room = &r;
        if (!room) return {};
        const auto* mine = known(here_.area, here_.room);
        if (e.area == here_.area && mine && mine->name == room->name) return "Been there";
        return room->name.empty() ? "Been there" : room->name;
    }
    // The middle of the exit's middle part, in dots.
    static std::pair<double, double> middle(const guide::Exit& e) {
        double x = 0, y = 0; for (const auto& p : e.places) { x += p.x + p.width / 2.0; y += p.y + p.height / 2.0; }
        x /= double(e.places.size()); y /= double(e.places.size());
        const auto& best = *std::min_element(e.places.begin(), e.places.end(), [&](const auto& a, const auto& b) { return std::hypot(a.x + a.width / 2.0 - x, a.y + a.height / 2.0 - y) < std::hypot(b.x + b.width / 2.0 - x, b.y + b.height / 2.0 - y); });
        return {(best.x + best.width / 2.0) * 8, (best.y + best.height / 2.0) * 8};
    }
    std::string contents(Ram ram, const guide::Chest& c) const {
        if (!c.item && !c.gold) return {};                            // a key, a letter or a trap
        if (!c.item) return std::to_string(c.gold) + " Pulse";
        return story::listed_name(ram, 0x65C8, story::gift_here(ram, *c.item));
    }
    static std::string tidy(std::string text) { std::erase_if(text, [](char c) { return c < ' ' || c > '~'; }); return text; }
    void show_all() { centre_x_ = (left_ + right_) / 2; centre_y_ = (top_ + bottom_) / 2; }
    // Dots of the map for one of the picture: all of it, then closer.
    std::vector<double> levels() const {
        std::vector<double> out{std::max({(right_ - left_) / wide_, (bottom_ - top_) / high_, 0.25})};
        for (const double l : {4.0, 2.0, 1.0, 0.5}) if (l < out.back() * 0.75) out.push_back(l);
        return out;
    }

    void watch_fight(Ram ram) {
        if (!fighting_) { fighting_ = true; fighters_ = {}; }
        for (int who = party_slots; who < combatant_count; ++who) {
            const auto of = [&](int column) { return int(ram[memory::stats(std::uint32_t(column + who))]); };
            auto& f = fighters_[std::size_t(who)]; const int type = of(0xE80A), hp = of(0xE87F) | of(0xE88C) << 8; const bool down = of(0xE95C) & 0x80;
            if (!type || type == 0x7F) { f = {}; continue; }
            if (f.type != type) {                                    // someone has arrived
                if (!hp || down || of(0xE9D1) == 0xFF) continue;
                f = {type, false}; meet(ram, who, type);
            }
            if (down && !f.down && !hp) { ++notes.enemies[type].beaten; changed_ = true; }
            f.down = down;
        }
    }
    void meet(Ram ram, int who, int type) {
        auto& e = notes.enemies[type]; ++e.met; changed_ = true;
        if (const int area = ram[memory::work(0x263A)], room = ram[memory::work(0x263B)]; room) {      // a fight leaves both as they were
            auto& place = e.places[{area, room}]; ++place.times; if (const auto now = place_name ? place_name(ram) : std::string(); !now.empty()) place.name = now;
        }
        const auto of = [&](int column) { return int(ram[memory::stats(std::uint32_t(column + who))]); }; const auto word = [&](int low, int high) { return of(low) | of(high) << 8; };
        if (language::is_japanese()) { if (e.name.empty()) e.name = "Enemy " + std::to_string(type); }      // until met in English
        else {
            const story::AreaText text(ram); auto name = text.plain(text.prepare(ram[memory::work(0x2640)], of(0xE9D1)));
            if (wording && !wording->empty()) if (const auto* other = wording->find(name)) name = text.plain(*other);
            if (name = tidy(name); !name.empty() && name.size() <= 24) e.name = name; else if (e.name.empty()) e.name = "Unnamed";
        }
        guide::EnemyNumbers n{type, of(0xE831), of(0xE899), of(0xE8B3), word(0xE84B, 0xE858), word(0xE865, 0xE872), word(0xEABB, 0xEAC8), -1, -1};      // as they stand there
        for (const auto& known : scripts(ram).enemies()) if (known.type == type) {
            n = known; if (!data) break;
            EnemyRecord r; r.type = std::uint8_t(type); r.intelligence = std::uint8_t(n.intelligence); r.agility = std::uint8_t(n.agility); r.action_points = std::uint8_t(n.points);
            r.attack = std::uint16_t(n.attack); r.defense = std::uint16_t(n.defense); r.hp = std::uint16_t(n.hp); r.exp = std::uint16_t(n.exp); r.gold = std::uint16_t(n.gold);
            apply_changes(r, *data); if (story::tuning) r = other_enemy(r, story::tuning->random);
            n = {type, r.intelligence, r.agility, r.action_points, r.attack, r.defense, r.hp, r.exp, r.gold};
        }
        e.numbers = n;
    }

    std::filesystem::path path_; bool changed_ = false; int since_kept_ = 0;
    Here last_, here_, coloured_; Palette colours_{}; int steady_ = 0;
    struct Fighter { int type = 0; bool down = false; }; std::array<Fighter, combatant_count> fighters_{}; bool fighting_ = false;
    bool everything_ = false; Marks marks_; int level_ = 0, leader_x_ = 0, leader_y_ = 0, wide_ = 320, high_ = 240; double centre_x_ = 0, centre_y_ = 0, left_ = 0, top_ = 0, right_ = 1, bottom_ = 1;
};

} // namespace ed
