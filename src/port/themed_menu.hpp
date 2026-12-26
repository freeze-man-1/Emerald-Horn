// The in-game menu (F1) in the game's own style. The menu's lines and what they do
// are the host's; here they are sorted into pages and drawn.
#pragma once
#include <sstream>
#include "../window/pages.hpp"
#include "live_map.hpp"
#include "../rules/conversation.hpp"
#include "story_page.hpp"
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

    struct Spot { int tab = -1; std::optional<std::size_t> item; int step = 0; };
    struct Look {
        int tab = 0; bool settings = true;                           // settings: the pages with tabs; otherwise a page behind one, called `title`
        std::string title, keys, note; std::vector<window::Member> party; std::string place; std::optional<window::Side> side; bool scene_changed = false; std::optional<float> progress = {}; std::string progress_note = {};
        window::Reading* reading = nullptr;                          // instead of the lines: the page has the whole window, without the tabs
    };
    // The finished picture, as large as the window. Nothing: it is still the same as before.
    const pce::VideoFrame* draw(int width, int height, const pce::VideoFrame& scene, const std::vector<pce::DesktopMenuItem>& items, std::size_t selected, Look look) {
        window::Page page; if (!look.reading) page.tabs = window::tab_names; page.reading = look.reading; page.tab = look.tab; page.title = look.title; page.keys = std::move(look.keys); page.note = std::move(look.note); page.party = std::move(look.party); page.party_note = std::move(look.place); page.side = std::move(look.side); page.progress = look.progress; page.progress_note = look.progress_note;
        first_ = 0; bool begun = false; std::string all = std::to_string(width) + 'x' + std::to_string(height) + ' ' + std::to_string(look.tab) + page.title + page.keys + page.note + page.party_note;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& item = items[i]; if (look.settings && tab_of(item) != look.tab) continue;
            if (!begun) { first_ = i; begun = true; }
            if (i == selected) { page.selected = int(page.lines.size()); page.help = item.help; }
            page.lines.push_back(line(item, look.settings)); const auto& l = page.lines.back(); all += '\n' + l.heading + '|' + l.label + '|' + l.value + char('0' + l.changed) + char('0' + l.at % 64);
        }
        all += "\n#" + std::to_string(selected) + page.help; for (const auto& m : page.party) all += m.name + m.level + m.hp;
        if (page.side) { for (const auto& t : page.side->lines) all += '\n' + t; std::uint32_t sum = 0; for (const auto b : page.side->picture.rgba) sum = sum * 31 + b; all += std::to_string(sum); }
        if (page.reading) all += "\nreading " + std::to_string(page.reading->up) + ' ' + std::to_string(page.reading->rows.size()) + ' ' + std::to_string(page.reading->pieces.size());
        if (page.progress) all += std::to_string(*page.progress) + page.progress_note;
        if (all == drawn_ && !look.scene_changed) return nullptr;
        drawn_ = std::move(all);
        page.scene = scene.rgb.data(); page.scene_width = int(scene.width); page.scene_height = int(scene.height); if (scene.rgb.empty()) { page.scene = nullptr; page.pattern = &window_.art.marble; }
        window::Canvas canvas(width, height); window_.draw(canvas, page);
        picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(canvas.rgb); return &picture_;
    }
    // ---- before and after: small pictures that go over the game, one for each half of which the host shows
    enum class Half { both, before, after };
    struct Cover { window::Area at; pce::VideoFrame image; };
    struct Comparison { Half half = Half::both; bool at_the_top = false; std::string after, note, keys; window::Area picture; };       // after: what stands over the new look
    const std::vector<Cover>* draw_comparison(int width, int height, const pce::DesktopMenuItem& item, std::size_t number, const Comparison& now) {      // Nothing: as before
        window::Page page; page.lines.push_back(line(item, true)); page.help = item.help; page.note = now.note; page.keys = now.keys; first_ = number;
        const auto& l = page.lines[0]; const auto& p = now.picture; std::string all = "comparison"; for (const int n : {width, height, p.x, p.y, p.w, p.h, int(now.half), int(now.at_the_top), l.at, int(l.later), int(l.changed)}) all += ' ' + std::to_string(n);
        for (const std::string* t : {&l.label, &l.value, static_cast<const std::string*>(&page.help), static_cast<const std::string*>(&page.note), static_cast<const std::string*>(&page.keys), &now.after}) all += '\n' + *t;
        if (all == drawn_) return nullptr;
        drawn_ = std::move(all); covers_.clear();
        const auto put = [&](window::Area at, const auto& draw) { window::Canvas c(at.w, at.h); draw(c); covers_.push_back({at, {unsigned(at.w), unsigned(at.h), std::move(c.rgb)}}); };
        if (now.half == Half::both) { const int wide = std::max(1, height / 400); put({p.x + p.w / 2 - wide * 3 / 2, p.y, wide * 3, p.h}, [&](window::Canvas& c) { c.fill({0, 0, wide * 3, p.h}, {0, 0, 24}); c.fill({wide, 0, wide, p.h}, {255, 255, 255}); }); }
        strip_ = window_.strip(width, height, now.at_the_top); put(strip_, [&](window::Canvas& c) { window_.draw_strip(c, page, width, height); });
        const auto label = [&](const std::string& text, int middle) {
            auto at = window_.label(text, width, height); const int edge = at.h / 2; at.x = std::clamp(middle - at.w / 2, 0, std::max(0, width - at.w)); at.y = now.at_the_top ? height - at.h - edge : edge;
            put(at, [&](window::Canvas& c) { window_.draw_label(c, text, width, height); });
        };
        if (now.half != Half::after) label("Before", now.half == Half::both ? p.x + p.w / 4 : p.x + p.w / 2);
        if (now.half != Half::before) label(now.after, now.half == Half::both ? p.x + p.w * 3 / 4 : p.x + p.w / 2);
        return &covers_;
    }
    bool on_strip(int x, int y) const { return strip_.holds(x, y); }
    Spot at_strip(int x, int y) const { return at(x - strip_.x, y - strip_.y); }

    // ---- the conversation log
    static std::vector<window::Reading::Piece> pieces(const std::vector<talk::Line>& lines) {
        using Piece = window::Reading::Piece; std::vector<Piece> out;
        for (const auto& l : lines) {
            if (l.kind == talk::Line::place) out.push_back({Piece::place, {}, l.text});
            else if (l.kind == talk::Line::event) out.push_back({Piece::event, {}, window::say(l.text)});
            else if (!l.text.empty() || !l.speaker.empty()) out.push_back({l.kind == talk::Line::subtitle ? Piece::subtitle : l.speaker.empty() ? Piece::told : Piece::spoken, l.speaker, l.text});
            for (std::size_t i = 0; i < l.answers.size(); ++i) if (!l.answers[i].empty()) out.push_back({int(i) == l.chosen ? Piece::chosen : Piece::answer, {}, l.answers[i]});
        } return out;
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
    enum class AtlasDoes { nothing, turn, closer, note, all_notes, back };
    struct AtlasKey { std::string words; AtlasDoes does; };          // a line at the foot; the mouse can click it
    struct AtlasSpot { int part = -1; bool map = false; double x = 0, y = 0; AtlasDoes does = AtlasDoes::nothing; };
    // What is there in the atlas as last drawn; x and y: in the dots of its map.
    AtlasSpot atlas_at(int x, int y) const {
        AtlasSpot s; for (std::size_t i = 0; i < atlas_parts_.size(); ++i) if (atlas_parts_[i].holds(x, y)) s.part = int(i);
        for (const auto& [a, does] : atlas_keys_) if (a.holds(x, y)) s.does = does;
        if (atlas_map_.holds(x, y)) { s.map = true; s.x = x - atlas_map_.x + 0.5; s.y = y - atlas_map_.y + 0.5; } return s;
    }
    const pce::VideoFrame* draw_atlas(int width, int height, const LiveMap::Page& page, const std::vector<AtlasKey>& keys) {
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
        box(r.parts, navy); int y = r.parts.y + px(6); atlas_parts_.clear(); atlas_keys_.clear();
        for (const auto& part : page.parts) {
            const Area a{r.parts.x + px(4), y, r.parts.w - px(8), r.step - px(3)}; atlas_parts_.push_back(a); c.fill(a, part.chosen ? blue : deep); if (part.chosen) for (const Area& e : {Area{a.x, a.y, a.w, r.dot}, Area{a.x, a.y + a.h - r.dot, a.w, r.dot}, Area{a.x, a.y, r.dot, a.h}, Area{a.x + a.w - r.dot, a.y, r.dot, a.h}}) c.fill(e, gold);
            lay(part.picture, a.x + px(3), a.y + px(2)); const float room = float(a.w) - 6 * u - letters_.width(part.note, small); c.text(letters_, float(a.x) + 3 * u, float(a.y + a.h) - small - 1.5f * u, small, white, cut(window::say(part.name), small, room - 2 * u));
            c.text(letters_, float(a.x + a.w) - 3 * u - letters_.width(part.note, small), float(a.y + a.h) - small - 1.5f * u, small, gold, part.note); y += r.step;
        }
        const auto arrow = [&](int at, bool up) { for (int i = 0; i < px(4); ++i) { const int w = up ? i : px(4) - i; c.fill({r.parts.x + r.parts.w / 2 - w, at + i, 2 * w + 1, 1}, gold); } };
        if (page.more_above) arrow(r.parts.y + px(2) + r.dot, true);
        if (page.more_below) arrow(r.parts.y + r.parts.h - px(7), false);
        box(r.map, deep); lay(page.map, r.map.x + px(5), r.map.y + px(5)); atlas_map_ = {r.map.x + px(5), r.map.y + px(5), page.map.width, page.map.height};
        if (page.pointing || page.on_a_note) {                        // the words of the note, over the foot of the map
            const std::string words = page.on_a_note ? page.words.empty() ? notes::sign_names[std::size_t(page.sign)] : page.words : "Nothing noted here"; const float sign = page.on_a_note ? 17 * u : 0, room = float(r.map.w) - 20 * u - sign;
            auto lines = wrapped(window::say(words), size, room); if (lines.size() > 3) lines.resize(3);
            const int high = std::max(px(10 + 11 * float(lines.size())), page.on_a_note ? px(24) : 0); const Area a{r.map.x + px(4), r.map.y + r.map.h - high - px(4), r.map.w - px(8), high};
            c.fill(a, navy, 235); c.fill({a.x, a.y, a.w, r.dot}, page.on_a_note ? gold : Colour{109, 109, 72});
            if (page.on_a_note) { atlas::Layer l(px(16), px(20)); atlas::draw_note(l, l.width / 2.0, l.height - 1.5 * u, 1.05 * u, page.sign); lay(l, a.x + px(3), a.y + (a.h - l.height) / 2); }
            float at = float(a.y) + (float(a.h) - 11 * u * float(lines.size())) / 2 + u; for (const auto& t : lines) { c.text(letters_, float(a.x) + 5 * u + sign, at, size, page.on_a_note ? white : pale, cut(t, size, room)); at += 11 * u; }
        }
        box(r.list, navy); float at = float(r.list.y) + 7 * u; const float x = float(r.list.x) + 7 * u, wide = float(r.list.w) - 13 * u;
        const auto line = [&](void (*sign)(atlas::Layer&, double, double, double), const std::string& t) { atlas::Layer l(px(12), px(12)); sign(l, l.width / 2.0, l.height / 2.0, u); lay(l, int(x), int(at) - px(1)); c.text(letters_, x + 15 * u, at, size, white, cut(window::say(t), size, wide - 15 * u)); at += 14 * u; };
        if (page.here) line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_you(l, a, b, n); }, "You");
        if (page.chests) {                                            // closed and opened ones on one line
            line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_chest(l, a, b, n, false); }, std::to_string(page.chests - page.opened)); at -= 14 * u;
            atlas::Layer l(px(12), px(12)); atlas::draw_chest(l, l.width / 2.0, l.height / 2.0 - u, u, true); lay(l, int(x + wide / 2), int(at) - px(1)); c.text(letters_, x + wide / 2 + 15 * u, at, size, white, std::to_string(page.opened)); at += 14 * u;
        }
        if (page.notes) line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_note(l, a, b + 5.5 * n, 0.72 * n, notes::Sign::star); }, page.notes == 1 ? "1 note" : std::to_string(page.notes) + " notes");
        line([](atlas::Layer& l, double a, double b, double n) { atlas::draw_way(l, a, b, n); }, "Way out");
        // The next goal stands at the foot, on as many lines as it needs; what is above gets the rest.
        const auto goal = page.next.empty() ? std::vector<std::string>{} : wrapped(page.next, size, wide); const float foot = float(r.list.y + r.list.h) - 6 * u; float y1 = foot - (goal.empty() ? 0 : 13 * u * float(goal.size() + 1) + u);
        const auto rows = [&](float room) { return std::max(0, int((room - 21 * u) / (11.5f * u))); };       // below a heading
        const float room = y1 - 3 * u - at; const int ways = int(page.ways.size()), met = int(page.met.size()), met_first = std::min(met, std::max(2, met ? rows(room / 2) : 0));
        const auto list = [&](const char* title, const std::vector<std::string>& names, float space) {
            const int fits = rows(space), all = int(names.size()); if (!all || !fits) return;
            at += 3 * u; c.fill({int(x), int(at), int(wide), r.dot}, {109, 109, 72}); at += 5 * u; c.text(letters_, x, at, size, gold, cut(window::say(title), size, wide)); at += 13 * u;
            for (int i = 0; i < std::min(all, fits); ++i, at += 11.5f * u) c.text(letters_, x, at, small, pale, cut(i + 1 == fits && all > fits ? window::say(std::to_string(all - i) + " more") : names[std::size_t(i)], small, wide));
        };
        list("Leads to", page.ways, met && ways ? room - 21 * u - 11.5f * u * float(met_first) : room); list("Met here", page.met, y1 - 3 * u - at);
        if (!goal.empty()) { c.fill({int(x), int(y1) - px(4), int(wide), r.dot}, {109, 109, 72}); c.text(letters_, x, y1, size, gold, window::say("Next goal")); for (const auto& l : goal) { y1 += 13 * u; c.text(letters_, x, y1, size, white, cut(l, size, wide)); } }
        box(r.keys, navy); float whole = 0; for (const auto& k : keys) whole += letters_.width(window::say(k.words), size);       // smaller letters if they need it, then less between
        const float space = float(r.keys.w) - 16 * u, much = 9 * u * float(keys.size() - 1), less = std::clamp((space - much) / whole, 0.8f, 1.0f), gap = std::clamp((space - whole * less) / std::max(1.0f, float(keys.size() - 1)), 3 * u, 14 * u);
        float kx = float(r.keys.x) + 8 * u; for (const auto& k : keys) { const float from = kx; kx = c.text(letters_, kx, middle(r.keys, size * less), size * less, k.does == AtlasDoes::nothing ? pale : white, cut(window::say(k.words), size * less, float(r.keys.x + r.keys.w) - 6 * u - kx)); if (k.does != AtlasDoes::nothing) atlas_keys_.push_back({{int(from - 3 * u), r.keys.y, int(kx - from + 6 * u), r.keys.h}, k.does}); kx += gap; }
        drawn_.clear(); picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(c.rgb); return &picture_;
    }
    // ---- the story so far: one column to read, scrolled in units, and what is so now at its end
    struct StoryRoom { window::Area title, text, keys; int dot = 1; float unit = 1; };
    static StoryRoom story_room(int width, int height) {
        StoryRoom r; const float u = r.unit = std::max(1.0f, std::min(float(height) / 250, float(width) / 300)); r.dot = std::max(1, int(u)); const auto px = [&](float n) { return int(n * u); };
        const int wide = std::min(width - px(12), px(360)), left = (width - wide) / 2, top = px(6), gap = px(4);
        r.title = {left, top, wide, px(20)}; r.keys = {left, height - px(24), wide, px(18)}; r.text = {left, top + px(20) + gap, wide, r.keys.y - 2 * gap - top - px(20)}; return r;
    }
    enum class StoryDoes { nothing, up, down, back };
    // What a click there means; on the text itself: read on.
    StoryDoes story_at(int x, int y) const {
        const auto& r = story_room_; if (r.keys.holds(x, y)) return StoryDoes::back; if (!r.text.holds(x, y)) return StoryDoes::nothing;
        return y < r.text.y + r.text.h / 2 ? StoryDoes::up : StoryDoes::down;
    }
    const pce::VideoFrame* draw_story(int width, int height, StoryPage& story, const std::string& keys) {
        using window::Area; using window::Colour; constexpr Colour navy{0, 0, 45}, white{255, 255, 255}, gold{255, 218, 0}, pale{182, 190, 226}, line{109, 109, 72}, blue{0, 0, 109};
        const auto r = story_room_ = story_room(width, height); const float u = r.unit, size = 9.6f * u, step = 11.5f; const auto px = [&](float n) { return int(n * u); };
        const float room = float(r.text.w) - 26 * u;
        // Everything as rows, from the first chapter on; `y` in units.
        struct Row { float y; std::string text; Colour colour; float size; bool rule = false; }; std::vector<Row> rows; float y = 0; story.tops.clear();
        const auto say = [&](const std::string& text, Colour colour) { for (auto& l : wrapped(text, size, room)) { rows.push_back({y, std::move(l), colour, size}); y += step; } };
        const auto head = [&](const std::string& text, bool chosen) { if (y > 0) y += 9; const float top = y; rows.push_back({y, "", chosen ? gold : line, 0, true}); y += 5; for (auto& l : wrapped(text, 11 * u, room)) { rows.push_back({y, std::move(l), chosen ? gold : Colour{218, 218, 182}, 11 * u}); y += 13; } y += 2; return top; };
        for (std::size_t i = 0; i < story.chapters.size(); ++i) { story.tops.push_back(head(story.chapters[i].title, int(i) == story.chapter)); for (std::size_t n = 0; n < story.chapters[i].lines.size(); ++n) { if (n) y += 5; say(story.chapters[i].lines[n], white); } }
        if (story.chapters.empty()) say(window::say("The story has not begun yet."), white);
        if (!story.where.empty()) { head(window::say("Now"), false); for (const auto& l : now_lines(story)) say(l, pale); }
        story.whole = y; story.room = float(r.text.h) / u - 14; const float from = std::clamp(story.scroll, 0.0f, story.end()); story.scroll = from;
        std::string all = "story " + std::to_string(width) + 'x' + std::to_string(height) + ' ' + std::to_string(from) + ' ' + std::to_string(story.chapter) + keys; for (const auto& row : rows) all += '\n' + row.text;
        if (all == drawn_) return nullptr;
        drawn_ = std::move(all); window::Canvas c(width, height); marble(c, r.dot);
        const auto box = [&](Area a) { c.fill({a.x + 2 * r.dot, a.y + 2 * r.dot, a.w, a.h}, {0, 0, 0}, 110); window_.frame(c, a, r.dot, navy); };
        const auto middle = [&](Area a, float s) { return float(a.y) + (float(a.h) - s) / 2; };
        // The rows go onto a sheet of their own.
        box(r.text); const Area in = r.text.inside(4 * r.dot); window::Canvas sheet(in.w, in.h); sheet.fill({0, 0, in.w, in.h}, navy); const float left = 10 * u - 4 * float(r.dot), top = 7 * u - 4 * float(r.dot);
        for (const auto& row : rows) {
            const float at = top + (row.y - from) * u; if (at < 0 || at + (row.rule ? 19 : 12) * u > float(in.h)) continue;                   // whole lines only, and no heading's rule alone
            if (row.rule) sheet.fill({int(left), int(at), int(room), r.dot}, row.colour); else sheet.text(letters_, left, at, row.size, row.colour, row.text);
        }
        c.copy(sheet.rgb.data(), in.w, in.h, in);
        if (story.end() > 0) {                                       // how far: a bar at the right
            const Area bar{r.text.x + r.text.w - px(9), r.text.y + px(8), px(3), r.text.h - px(16)}; c.fill(bar, blue); const int tall = std::max(px(8), int(float(bar.h) * story.room / story.whole));
            c.fill({bar.x, bar.y + int(float(bar.h - tall) * from / story.end()), bar.w, tall}, gold);
        }
        box(r.title); c.text(letters_, float(r.title.x) + 8 * u, middle(r.title, 12 * u), 12 * u, white, window::say("The story so far"));
        if (story.chapters.size() > 1) { const auto count = window::say("Chapter " + std::to_string(story.chapter + 1) + " of " + std::to_string(story.chapters.size())); c.text(letters_, float(r.title.x + r.title.w) - 8 * u - letters_.width(count, size), middle(r.title, size), size, gold, count); }
        box(r.keys); const auto k = window::say(keys); const float s = std::min(size, size * (float(r.keys.w) - 14 * u) / letters_.width(k, size)); c.text(letters_, float(r.keys.x) + 8 * u, middle(r.keys, s), s, pale, k);
        picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(c.rgb); return &picture_;
    }
    // The small panel after loading: over the game's picture, which is at `game` in the window. As many of the latest lines as there is room for, four at most.
    const pce::VideoFrame* draw_story_panel(int width, int height, const pce::VideoFrame& scene, window::Area game, const StoryPage& story, const std::string& keys) {
        using window::Area; using window::Colour; constexpr Colour navy{0, 0, 72}, white{255, 255, 255}, gold{255, 218, 0}, pale{182, 190, 226}, line{109, 109, 72};
        std::string all = "panel " + std::to_string(width) + 'x' + std::to_string(height) + ' ' + std::to_string(game.x) + ' ' + std::to_string(game.w) + keys + story.where + story.with + story.next; for (const auto& l : story.latest()) all += '\n' + l;
        if (all == drawn_) return nullptr;
        drawn_ = std::move(all); window::Canvas c(width, height); if (!scene.rgb.empty()) c.copy(scene.rgb.data(), int(scene.width), int(scene.height), game); c.fill({0, 0, width, height}, {0, 0, 24}, 70);
        const float u = std::max(1.0f, std::min(float(height) / 250, float(width) / 300)), size = 9.6f * u, step = 11.5f * u; const int d = std::max(1, int(u)); const auto px = [&](float n) { return int(n * u); };
        const int wide = std::min(width - px(16), px(330)); const float room = float(wide) - 20 * u;
        std::vector<std::vector<std::string>> parts; for (const auto& l : story.latest()) parts.push_back(wrapped(l, size, room));
        std::vector<std::string> now; for (const auto& l : now_lines(story)) for (auto& w : wrapped(l, size, room)) now.push_back(std::move(w));
        const auto high = [&] { float h = 24 * u + 8 * u + float(now.size()) * step + 17 * u; for (const auto& p : parts) h += float(p.size()) * step + 4 * u; return h; };
        while (parts.size() > 1 && high() > float(height) * 0.86f) parts.erase(parts.begin());
        const int tall = int(high()); const Area a{(width - wide) / 2, (height - tall) / 2, wide, tall}; c.fill({a.x + 2 * d, a.y + 2 * d, a.w, a.h}, {0, 0, 0}, 110); window_.frame(c, a, d, navy);
        const float x = float(a.x) + 10 * u; float y = float(a.y) + 7 * u; c.text(letters_, x, y, 12 * u, gold, window::say("The story so far")); y += 17 * u;
        for (const auto& p : parts) { for (const auto& l : p) { c.text(letters_, x, y, size, white, l); y += step; } y += 4 * u; }
        c.fill({int(x), int(y), int(room), d}, line); y += 5 * u; for (const auto& l : now) { c.text(letters_, x, y, size, pale, l); y += step; }
        const auto k = window::say(keys); const float s = std::min(8.2f * u, 8.2f * u * room / letters_.width(k, 8.2f * u)); c.text(letters_, x + (room - letters_.width(k, s)) / 2, y + 4 * u, s, gold, k);
        picture_.width = unsigned(width); picture_.height = unsigned(height); picture_.rgb = std::move(c.rgb); return &picture_;
    }
    void forget() { drawn_.clear(); }
    // Room for a big picture, and how many lines of text go beside it.
    window::Area room(int width, int height) const { return window_.room_for_picture(width, height, big_page()); }
    int lines(int width, int height) const { return window_.lines_beside_picture(width, height, big_page()); }

    Spot at(int x, int y) const { const auto s = window_.at(x, y); return {s.tab, s.line < 0 ? std::nullopt : std::optional(first_ + std::size_t(s.line)), s.step}; }

    static window::Picture picture(const std::uint8_t* rgb, int width, int height) {
        window::Picture p{width, height, {}}; if (!rgb || width < 1 || height < 1) return {}; p.rgba.reserve(std::size_t(width) * std::size_t(height) * 4);
        for (std::size_t i = 0; i < std::size_t(width) * std::size_t(height); ++i) { for (int c = 0; c < 3; ++c) p.rgba.push_back(rgb[i * 3 + std::size_t(c)]); p.rgba.push_back(255); } return p;
    }
private:
    std::vector<std::string> wrapped(const std::string& text, float size, float room) {
        std::vector<std::string> lines(1); std::istringstream words(text);
        for (std::string w; words >> w;) { auto& last = lines.back(); if (!last.empty() && letters_.width(last + " " + w, size) > room) lines.push_back(w); else last += (last.empty() ? "" : " ") + w; } return lines;
    }
    static std::vector<std::string> now_lines(const StoryPage& story) {
        std::vector<std::string> out; const auto add = [&](const char* what, const std::string& is) { if (!is.empty()) out.push_back(window::say(what) + ": " + is); };
        add("Place", story.where); add("Party", story.with); add("Next goal", story.next); return out;
    }
    void marble(window::Canvas& c, int dot) {                        // the ground behind the windows
        const auto& m = window_.art.marble; if (m.empty()) { c.fade({0, 0, c.width, c.height}, {0, 36, 146}, {0, 0, 36}); return; }
        const int w = m.width * dot, h = m.height * dot; for (int y = c.height - h, down = 0; y > -h; y -= h, ++down) for (int x = 0, across = 0; x < c.width; x += w, ++across) c.picture(m, {x, y, w, h}, across & 1, down & 1);
    }
    StoryRoom story_room_;
    std::vector<window::Area> atlas_parts_; std::vector<std::pair<window::Area, AtlasDoes>> atlas_keys_; window::Area atlas_map_;
    window::Letters letters_; window::MenuWindow window_; pce::VideoFrame picture_; std::vector<Cover> covers_; window::Area strip_; std::string drawn_; std::size_t first_ = 0;
    static window::Page big_page() { window::Page p; p.tabs = window::tab_names; return p; }
    static window::Line line(const pce::DesktopMenuItem& item, bool settings) {
        window::Line l;
        if (item.kind == pce::DesktopMenuItem::Kind::setting) { l = window::setting_line(window::standing(item.id, item.section), item.label, item.choices, int((item.value - item.min) / item.step), item.original ? int((*item.original - item.min) / item.step) : -1); if (!settings) l.heading = item.section; }
        else {
            l.label = item.label; l.heading = settings ? window::standing(item.id, item.section).heading : item.section == " " ? "" : item.section;
            // "Up: W" and the numbers of the statistics stand at the right.
            if (item.id.starts_with("controls.") || item.id == "undo" || item.id == "recommended.one") { if (const auto colon = l.label.find(": "); colon != std::string::npos) { l.value = l.label.substr(colon + 2); l.label.resize(colon); } }
            else if (const auto tab = l.label.find('\t'); tab != std::string::npos) { l.value = l.label.substr(tab + 1); l.label.resize(tab); }
            else if (item.id == "statistic" && l.label.size() > 20) { l.value = l.label.substr(20); l.value.erase(0, l.value.find_first_not_of(' ')); l.label.resize(20); l.label.resize(l.label.find_last_not_of(' ') + 1); }
        }
        l.later = item.next_launch; l.changed = item.changed_since_open; return l;
    }
};

} // namespace ed
