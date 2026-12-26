// The in-game menu (F1) in the game's own style. The menu's lines and what they do
// are the host's; here they are sorted into pages and drawn.
#pragma once
#include <sstream>
#include "../window/pages.hpp"
#include "live_map.hpp"
#include "pce/desktop_menu.hpp"
#include "pce/video.hpp"
#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

extern "C" const unsigned char ed_font_begin[];

namespace ed {

class ThemedMenu {
public:
    explicit ThemedMenu(const std::filesystem::path& data_track) : letters_(ed_font_begin), window_(letters_) { window_.art = window::read_art(data_track); }

    static int tab_of(const pce::DesktopMenuItem& item) { return window::standing(item.id, item.section).tab; }
    // Lines that belong together stand together.
    static void sort(std::vector<pce::DesktopMenuItem>& items) {
        std::stable_sort(items.begin(), items.end(), [](const auto& a, const auto& b) { const auto x = window::standing(a.id, a.section), y = window::standing(b.id, b.section); return std::pair(x.tab, x.order) < std::pair(y.tab, y.order); });
    }
    // Up and down stay on the page. The first or last line of it leads round.
    static std::size_t step(const std::vector<pce::DesktopMenuItem>& items, std::size_t from, int by) {
        const int tab = tab_of(items[from]); std::size_t at = from;
        do at = (at + items.size() + std::size_t(by < 0 ? items.size() - 1 : 1)) % items.size(); while (at != from && tab_of(items[at]) != tab);
        return at;
    }
    static std::optional<std::size_t> first_of(const std::vector<pce::DesktopMenuItem>& items, int tab) {
        for (std::size_t i = 0; i < items.size(); ++i) if (tab_of(items[i]) == tab) return i;
        return std::nullopt;
    }

    struct Look {
        int tab = 0; bool settings = true;                           // settings: the pages with tabs; otherwise a page behind one, called `title`
        std::string title, keys; std::vector<window::Member> party; std::string place; std::optional<window::Side> side; bool scene_changed = false;
    };
    // The finished picture, as large as the window. Nothing: it is still the same as before.
    const pce::VideoFrame* draw(int width, int height, const pce::VideoFrame& scene, const std::vector<pce::DesktopMenuItem>& items, std::size_t selected, Look look) {
        window::Page page; page.tabs = window::tab_names; page.tab = look.tab; page.title = look.title; page.keys = std::move(look.keys); page.party = std::move(look.party); page.party_note = std::move(look.place); page.side = std::move(look.side);
        first_ = 0; bool begun = false; std::string all = std::to_string(width) + 'x' + std::to_string(height) + ' ' + std::to_string(look.tab) + page.title + page.keys + page.party_note;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& item = items[i]; if (look.settings && tab_of(item) != look.tab) continue;
            if (!begun) { first_ = i; begun = true; }
            if (i == selected) { page.selected = int(page.lines.size()); page.help = item.help; }
            page.lines.push_back(line(item, look.settings)); const auto& l = page.lines.back(); all += '\n' + l.heading + '|' + l.label + '|' + l.value + char('0' + l.changed) + char('0' + l.at % 64);
        }
        all += "\n#" + std::to_string(selected) + page.help; for (const auto& m : page.party) all += m.name + m.level + m.hp;
        if (page.side) { for (const auto& t : page.side->lines) all += '\n' + t; std::uint32_t sum = 0; for (const auto b : page.side->picture.rgba) sum = sum * 31 + b; all += std::to_string(sum); }
        if (all == drawn_ && !look.scene_changed) return nullptr;
        drawn_ = std::move(all);
        page.scene = scene.rgb.data(); page.scene_width = int(scene.width); page.scene_height = int(scene.height); if (scene.rgb.empty()) { page.scene = nullptr; page.pattern = &window_.art.marble; }
        window::Canvas canvas(width, height); window_.draw(canvas, page);
        picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(canvas.rgb); return &picture_;
    }
    // ---- the atlas: the parts of a place at the left, the map, and what is on it at the right
    struct AtlasRoom { window::Area title, parts, map, list, keys, thumb; int dot = 1, step = 1; float unit = 1; int most = 1; };
    static AtlasRoom atlas_room(int width, int height) {
        AtlasRoom r; const float u = r.unit = std::max(1.0f, std::min(float(height) / 240, float(width) / 300)); r.dot = std::max(1, int(u)); const auto px = [&](float n) { return int(n * u); };
        const int wide = std::min(width - px(12), px(440)), left = (width - wide) / 2, top = px(6), gap = px(4), bottom = height - px(6), side = px(66), list = px(76);
        r.title = {left, top, wide, px(20)}; r.keys = {left, bottom - px(18), wide, px(18)}; const int y = top + px(20) + gap, h = r.keys.y - gap - y;
        r.parts = {left, y, side, h}; r.list = {left + wide - list, y, list, h}; r.map = {left + side + gap, y, wide - side - list - 2 * gap, h};
        r.thumb = {0, 0, side - px(14), px(26)}; r.step = px(43); r.most = std::max(1, (h - px(14)) / r.step); return r;
    }
    const pce::VideoFrame* draw_atlas(int width, int height, const LiveMap::Page& page, const std::string& keys) {
        using window::Area; using window::Colour; constexpr Colour navy{0, 0, 45}, deep{0, 0, 24}, blue{0, 0, 109}, white{255, 255, 255}, gold{255, 218, 0}, pale{182, 190, 226};
        const auto r = atlas_room(width, height); const float u = r.unit, size = 9.6f * u, small = 8.2f * u; const auto px = [&](float n) { return int(n * u); }; window::Canvas c(width, height);
        if (!window_.art.marble.empty()) { const auto& m = window_.art.marble; const int w = m.width * r.dot, h = m.height * r.dot; for (int y = height - h, down = 0; y > -h; y -= h, ++down) for (int x = 0, across = 0; x < width; x += w, ++across) c.picture(m, {x, y, w, h}, across & 1, down & 1); }
        else c.fade({0, 0, width, height}, {0, 36, 146}, {0, 0, 36});
        const auto box = [&](Area a, Colour inside) { c.fill({a.x + 2 * r.dot, a.y + 2 * r.dot, a.w, a.h}, {0, 0, 0}, 110); window_.frame(c, a, r.dot, inside); };
        const auto lay = [&](const atlas::Layer& l, int x0, int y0) {
            for (int y = 0; y < l.height; ++y) for (int x = 0; x < l.width; ++x) { const auto* p = &l.rgba[std::size_t((y * l.width + x) * 4)]; if (p[3] && x0 + x < width && y0 + y < height) c.fill({x0 + x, y0 + y, 1, 1}, {p[0], p[1], p[2]}, p[3]); }
        };
        const auto cut = [&](std::string t, float s, float room) { while (!t.empty() && letters_.width(t, s) > room) { do t.pop_back(); while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80); } return t; };
        const auto middle = [&](Area a, float s) { return float(a.y) + (float(a.h) - s) / 2; };
        box(r.title, navy); c.text(letters_, float(r.title.x) + 8 * u, middle(r.title, 12 * u), 12 * u, white, window::say(page.title));
        const std::string count = window::say(page.chests ? "Chests opened: " + std::to_string(page.opened) + " of " + std::to_string(page.chests) : "No chests seen"); c.text(letters_, float(r.title.x + r.title.w) - 8 * u - letters_.width(count, size), middle(r.title, size), size, gold, count);
        box(r.parts, navy); int y = r.parts.y + px(6);
        for (const auto& part : page.parts) {
            const Area a{r.parts.x + px(4), y, r.parts.w - px(8), r.step - px(3)}; c.fill(a, part.chosen ? blue : deep); if (part.chosen) for (const Area& e : {Area{a.x, a.y, a.w, r.dot}, Area{a.x, a.y + a.h - r.dot, a.w, r.dot}, Area{a.x, a.y, r.dot, a.h}, Area{a.x + a.w - r.dot, a.y, r.dot, a.h}}) c.fill(e, gold);
            lay(part.picture, a.x + px(3), a.y + px(2)); const float room = float(a.w) - 6 * u - letters_.width(part.note, small); c.text(letters_, float(a.x) + 3 * u, float(a.y + a.h) - small - 1.5f * u, small, white, cut(window::say(part.name), small, room - 2 * u));
            c.text(letters_, float(a.x + a.w) - 3 * u - letters_.width(part.note, small), float(a.y + a.h) - small - 1.5f * u, small, gold, part.note); y += r.step;
        }
        const auto arrow = [&](int at, bool up) { for (int i = 0; i < px(4); ++i) { const int w = up ? i : px(4) - i; c.fill({r.parts.x + r.parts.w / 2 - w, at + i, 2 * w + 1, 1}, gold); } };
        if (page.more_above) arrow(r.parts.y + px(2) + r.dot, true);
        if (page.more_below) arrow(r.parts.y + r.parts.h - px(7), false);
        box(r.map, deep); lay(page.map, r.map.x + px(5), r.map.y + px(5));
        box(r.list, navy); float at = float(r.list.y) + 7 * u; const float x = float(r.list.x) + 7 * u, wide = float(r.list.w) - 13 * u;
        const auto line = [&](void (*sign)(atlas::Layer&, double, double, double), const std::string& t) { atlas::Layer l(px(12), px(12)); sign(l, l.width / 2.0, l.height / 2.0, u); lay(l, int(x), int(at) - px(1)); c.text(letters_, x + 15 * u, at, size, white, cut(window::say(t), size, wide - 15 * u)); at += 14 * u; };
        if (page.here) line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_you(l, a, b, n); }, "You");
        line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_chest(l, a, b, n, false); }, "Closed: " + std::to_string(page.chests - page.opened));
        line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_chest(l, a, b - n, n, true); }, "Opened: " + std::to_string(page.opened));
        line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_way(l, a, b, n); }, "Way out");
        if (!page.ways.empty()) { at += 3 * u; c.fill({int(x), int(at), int(wide), r.dot}, {109, 109, 72}); at += 5 * u; c.text(letters_, x, at, size, gold, window::say("Leads to")); at += 13 * u; for (const auto& w : page.ways) { if (at + size > float(r.list.y + r.list.h) - 5 * u) break; c.text(letters_, x, at, small, pale, cut(w, small, wide)); at += 11.5f * u; } }
        if (!page.next.empty()) {                                     // at the foot of the list, on as many lines as it needs
            std::vector<std::string> lines(1); std::istringstream words(page.next); for (std::string w; words >> w;) { auto& last = lines.back(); if (!last.empty() && letters_.width(last + " " + w, size) > wide) lines.push_back(w); else last += (last.empty() ? "" : " ") + w; }
            float y1 = float(r.list.y + r.list.h) - 7 * u - 13 * u * float(lines.size() + 1); const float first = float(r.list.y) + 6 * u, clear = std::max(first + std::floor((y1 - 5 * u - first) / (14 * u)) * 14 * u, first);       // no half lines above
            c.fill({int(x) - px(1), int(clear), int(wide) + px(2), r.list.y + r.list.h - int(clear) - px(3)}, navy); c.fill({int(x), int(y1) - px(4), int(wide), r.dot}, {109, 109, 72});
            c.text(letters_, x, y1, size, gold, window::say("Next goal")); for (const auto& l : lines) { y1 += 13 * u; c.text(letters_, x, y1, size, white, cut(l, size, wide)); }
        }
        box(r.keys, navy); c.text(letters_, float(r.keys.x) + 8 * u, middle(r.keys, size), size, white, cut(window::say(keys), size, float(r.keys.w) - 16 * u));
        drawn_.clear(); picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(c.rgb); return &picture_;
    }
    void forget() { drawn_.clear(); }
    // Room for a big picture, and how many lines of text go beside it.
    window::Area room(int width, int height) const { return window_.room_for_picture(width, height, big_page()); }
    int lines(int width, int height) const { return window_.lines_beside_picture(width, height, big_page()); }

    struct Spot { int tab = -1; std::optional<std::size_t> item; int step = 0; };
    Spot at(int x, int y) const { const auto s = window_.at(x, y); return {s.tab, s.line < 0 ? std::nullopt : std::optional(first_ + std::size_t(s.line)), s.step}; }

    static window::Picture picture(const std::uint8_t* rgb, int width, int height) {
        window::Picture p{width, height, {}}; if (!rgb || width < 1 || height < 1) return {}; p.rgba.reserve(std::size_t(width) * std::size_t(height) * 4);
        for (std::size_t i = 0; i < std::size_t(width) * std::size_t(height); ++i) { for (int c = 0; c < 3; ++c) p.rgba.push_back(rgb[i * 3 + std::size_t(c)]); p.rgba.push_back(255); } return p;
    }
private:
    window::Letters letters_; window::MenuWindow window_; pce::VideoFrame picture_; std::string drawn_; std::size_t first_ = 0;
    static window::Page big_page() { window::Page p; p.tabs = window::tab_names; return p; }
    static window::Line line(const pce::DesktopMenuItem& item, bool settings) {
        window::Line l;
        if (item.kind == pce::DesktopMenuItem::Kind::setting) l = window::setting_line(window::standing(item.id, item.section), item.label, item.choices, int((item.value - item.min) / item.step), item.original ? int((*item.original - item.min) / item.step) : -1);
        else {
            l.label = item.label; l.heading = settings ? window::standing(item.id, item.section).heading : item.section == " " ? "" : item.section;
            // "Up: W" and the numbers of the statistics stand at the right.
            if (item.id.starts_with("controls.")) { if (const auto colon = l.label.find(": "); colon != std::string::npos) { l.value = l.label.substr(colon + 2); l.label.resize(colon); } }
            else if (item.id == "statistic" && l.label.size() > 20) { l.value = l.label.substr(20); l.value.erase(0, l.value.find_first_not_of(' ')); l.label.resize(20); l.label.resize(l.label.find_last_not_of(' ') + 1); }
        }
        l.later = item.next_launch; l.changed = item.changed_since_open; return l;
    }
};

} // namespace ed
