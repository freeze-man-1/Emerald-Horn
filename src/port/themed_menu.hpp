// The in-game menu (F1) in the game's own style. The menu's lines and what they do
// are the host's; here they are sorted into pages and drawn.
#pragma once
#include "../window/pages.hpp"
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
        if (item.kind == pce::DesktopMenuItem::Kind::setting) l = window::setting_line(window::standing(item.id, item.section), item.label, item.choices, int((item.value - item.min) / item.step));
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
