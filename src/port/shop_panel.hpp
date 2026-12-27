// "Shops and equipment", an extra like in later games of the kind: over the goods stand
// what a thing does, how many there are already and, for everybody in the party, what is
// worn now and how each number would change; in the Equip menu the same for one member.
//
// The menus only leave a note of what the cursor is on. The numbers come from the rules
// (../rules/party.hpp): a copy of the party puts the thing on. Nothing in the game's memory
// changes. The host's window shows the picture over the game's.
#pragma once
#include "../rules/area_atlas.hpp"
#include "../rules/describe.hpp"
#include "party_memory.hpp"
#include "settings.hpp"
#include "shop_note.hpp"
#include "story_memory.hpp"
#include "../window/menu_window.hpp"
#include <span>

extern "C" const unsigned char ed_font_begin[];

namespace ed {

class ShopPanel {
public:
    // Where the game's picture is in the window, in the window's pixels.
    struct Place { double x = 0, y = 0, w = 0, h = 0; bool operator==(const Place&) const = default; };
    struct Shown { atlas::Layer layer; Place at; };

    bool open() const { return shown_; }
    const Shown& picture() const { return picture_; }
    // Once for every picture. True if there is something new to show, or nothing any more.
    bool watch(std::span<const std::uint8_t> ram, const Tuning& tuning, const ExtraSettings& set, Place at) {
        auto& note = shop_note::note; const bool wanted = set.shop_compare == 2 && note.pictures > 0 && at.w > 100 && at.h > 100; if (note.pictures > 0) --note.pictures;
        if (!wanted) { const bool had = shown_; shown_ = false; return had; }
        if (at.w > at.h * 1.4) { const double narrow = at.h * 4 / 3; at.x += (at.w - narrow) / 2; at.w = narrow; }      // menus keep their shape in a wide window
        const auto party = memory::read_party(ram); std::vector<int> state{note.number, note.slot, note.worn, note.count, int(party.gold)};
        for (int i = 0; i < note.count; ++i) state.push_back(note.goods[std::size_t(i)]);
        for (const auto& m : party.members) { state.push_back(m.type); state.insert(state.end(), m.bag.begin(), m.bag.end()); state.insert(state.end(), m.equipment.begin(), m.equipment.end()); }
        if (shown_ && state == state_ && at == place_) return false;
        state_ = std::move(state); place_ = at; shown_ = true;
        auto tables = memory::read_tables(ram); apply_changes(tables, tuning.data); draw(ram, party, tables, note); return true;
    }

private:
    using Colour = window::Colour;
    static constexpr Colour navy{0, 0, 45}, white{255, 255, 255}, gold{255, 218, 0}, pale{182, 190, 226}, sky{109, 218, 255}, green{96, 236, 110}, red{255, 96, 80}, grey{120, 126, 160};
    struct Change { const char* name; int before, after; bool less_is_better = false; };

    static std::vector<Change> changes(const Member& a, const Member& b, bool weapon) {
        std::vector<Change> c{{"STR", a.stats.attack, b.stats.attack}, {"DEF", a.stats.defense, b.stats.defense}, {"INT", a.stats.intelligence, b.stats.intelligence}, {"AGL", a.stats.agility, b.stats.agility}, {"Points", a.stats.action_points, b.stats.action_points}};
        if (weapon) c.push_back({"Cost", a.attack_cost, b.attack_cost, true});
        return c;
    }
    // Better or worse: the number the thing is for, or if that stays, all the others.
    static int verdict(const std::vector<Change>& all, bool weapon) {
        const auto way = [](const Change& c) { const int by = std::int16_t(c.after - c.before) * (c.less_is_better ? -1 : 1); return (by > 0) - (by < 0); };
        if (const int main = way(all[weapon ? 0 : 1])) return main;
        int sum = 0; for (const auto& c : all) sum += way(c); return (sum > 0) - (sum < 0);
    }

    // ---- drawing, in units of which the picture has 320 x 240
    double u_ = 3, aside_ = 0; window::Letters letters_{ed_font_begin};
    int px(double n) const { return int(std::lround(n * u_)); }
    float wide(const std::string& t, double size) { return letters_.width(t, float(size * u_)) / float(u_); }
    void say(double x, double y, double size, Colour c, const std::string& t) { picture_.layer.text(letters_, float((x + aside_) * u_), float(y * u_), float(size * u_), c, t); }
    void say_right(double x, double y, double size, Colour c, const std::string& t) { say(x - wide(t, size), y, size, c, t); }
    std::string cut(std::string t, double size, double room) {
        if (wide(t, size) <= room) return t;
        while (!t.empty() && wide(t + "...", size) > room) { do t.pop_back(); while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80); } return t + "...";
    }
    void box(double x, double y, double w, double h) {
        auto& l = picture_.layer; const window::Area a{px(x + aside_), px(y), px(w), px(h)}; const int d = std::max(1, int(u_)); l.fill(a, navy);
        const auto ring = [&](int by, Colour c) { const window::Area r{a.x + by * d, a.y + by * d, a.w - 2 * by * d, a.h - 2 * by * d}; l.fill({r.x, r.y, r.w, d}, c); l.fill({r.x, r.y + r.h - d, r.w, d}, c); l.fill({r.x, r.y, d, r.h}, c); l.fill({r.x + r.w - d, r.y, d, r.h}, c); };
        ring(0, {255, 255, 255}); ring(1, {218, 218, 182}); ring(2, {109, 109, 72});
    }
    void line(double x, double y, double w) { picture_.layer.fill({px(x + aside_), px(y), px(w), std::max(1, int(u_))}, {109, 109, 72}); }
    void arrow(double x, double y, int way, double size = 3.4) {     // up: better, down: worse, a dash: as good
        const Colour c = way > 0 ? green : way < 0 ? red : grey; const int h = px(size), cx = px(x + aside_), top = px(y) - h / 2;
        if (!way) { picture_.layer.fill({cx - h / 2, px(y) - px(0.5), h, std::max(1, px(1))}, c); return; }
        for (int i = 0; i < h; ++i) { const int half = way > 0 ? i : h - 1 - i; picture_.layer.fill({cx - half, top + i, 2 * half + 1, 1}, c); }
    }
    void points_to(double x, double y, Colour c) { const int h = px(2.6); for (int i = 0; i < h; ++i) picture_.layer.fill({px(x) + i, px(y) - (h - i), 1, 2 * (h - i)}, c); }

    static std::string item(std::span<const std::uint8_t> ram, int number) { return number > 0 && number < item_count ? story::listed_name(ram, 0x65C8, number) : window::say("Nothing"); }
    static std::string person(std::span<const std::uint8_t> ram, int type) { return story::listed_name(ram, 0x6AF6, type < 0x10 ? type : 0); }
    static int in(const auto& list, int number) { return int(std::count(list.begin(), list.end(), number)); }

    void draw(std::span<const std::uint8_t> ram, const Party& party, const GameTables& tables, const shop_note::Note& note) {
        const double less = std::max(1.0, place_.h / 960.0); picture_.layer = {int(place_.w / less), int(place_.h / less)}; picture_.at = place_; u_ = picture_.layer.height / 240.0;
        const auto& thing = tables.items[std::size_t(note.number > 0 && note.number < item_count ? note.number : 0)];
        aside_ = note.mode == shop_note::member && extras().shared_bag ? -20 : 0;      // the list is wider with one bag for everybody
        if (note.mode == shop_note::member) equipment(ram, party, tables, thing, note); else goods(ram, party, tables, thing, note);
    }

    void goods(std::span<const std::uint8_t> ram, const Party& party, const GameTables& tables, const ItemInfo& thing, const shop_note::Note& note) {
        const auto owned = [&](int number) { int n = 0; for (const auto& m : party.members) if (m.type) n += in(m.bag, number); return n; };
        const auto worn = [&](int number) { int n = 0; for (const auto& m : party.members) if (m.type) n += in(m.equipment, number); return n; };
        for (int i = 0; i < note.count; ++i) if (const int number = note.goods[std::size_t(i)]) {      // beside every price
            const int have = owned(number) + worn(number) + in(party.storage, number); say_right(239, 104.2 + 16 * i, 7.6, have ? sky : grey, window::say("own") + " " + std::to_string(have));
        }
        box(1, 2, 318, 93); const bool wearable = thing.kind & 15;
        double x = 312; const auto have = [&](const char* what, int n) { say_right(x, 7.6, 8.4, n ? white : grey, std::to_string(n)); x -= wide(std::to_string(n), 8.4) + 3; const auto label = window::say(what); say_right(x, 7.6, 8.4, sky, label); x -= wide(label, 8.4) + 8; };
        if (wearable) have("Worn", worn(note.number)); have("Stored", in(party.storage, note.number)); have("Bags", owned(note.number));
        say(8, 6.6, 10.4, gold, cut(item(ram, note.number), 10.4, x - 10));
        std::string about; for (const auto& l : describe_item(thing, note.number, false)) if (!l.empty()) about += (about.empty() ? "" : " ") + language::say(l);
        say(8, 18.6, 8, pale, cut(about, 8, 304)); line(6, 29, 308);
        if (!wearable && extras().shared_bag) {                      // nobody's in particular
            int room = in(party.storage, 0); for (const auto& m : party.members) if (m.type) room += in(m.bag, 0);
            say(8, 36, 9, room ? pale : red, room ? window::say("Room for") + " " + std::to_string(room) : window::say("bag full")); return;
        }
        if (!wearable) {                                             // who has some
            double at = 8, y = 36; for (int place = 0; place < party_slots; ++place) {
                const auto& m = party.members[std::size_t(party.order[std::size_t(place)] % party_slots)]; if (!m.type) continue;
                const int n = in(m.bag, note.number), full = bag_size - in(m.bag, 0); if (at > 220) { at = 8; y += 25; }
                say(at, y, 9, gold, person(ram, m.type & 0x7F)); say(at, y + 11, 8, n ? white : grey, window::say("has " + std::to_string(n))); say(at + 34, y + 11, 8, full == bag_size ? red : grey, window::say(full == bag_size ? "bag full" : "bag " + std::to_string(full) + "/" + std::to_string(int(bag_size)))); at += 104;
            }
            return;
        }
        double y = 32; const bool weapon = thing.kind & item_kind::weapon; const auto slot_of_thing = std::size_t(PartyRules::equipment_slot(thing));
        for (int place = 0; place < party_slots; ++place) {
            const int slot = party.order[std::size_t(place)] % party_slots; const auto& now = party.members[std::size_t(slot)]; if (!now.active()) continue;
            const bool can = thing.usable_by(now.type), has = now.equipment[slot_of_thing] == note.number;
            say(16, y, 9, can ? gold : grey, person(ram, now.type));
            if (!can) say(66, y + 0.6, 8, grey, window::say("Can't use it"));
            else {
                say(66, y + 0.6, 8, pale, cut(item(ram, now.equipment[slot_of_thing]), 8, 74));
                if (has) say(146, y + 0.6, 8, white, window::say("Wears it"));
                else {
                    Party then = party; PartyRules(then, tables).try_on(slot, note.number); const auto all = changes(now, then.members[std::size_t(slot)], weapon);
                    arrow(10, y + 5, verdict(all, weapon)); double at = 146; bool any = false;
                    for (const auto& c : all) if (c.before != c.after) {
                        const std::string name = window::say(c.name), a = std::to_string(c.before), b = std::to_string(c.after); const double room = wide(name, 7.6) + wide(a, 8.4) + wide(b, 8.4) + 12;
                        if (at + room > 315) break;
                        const bool good = (c.after > c.before) != c.less_is_better; any = true;
                        say(at, y + 0.8, 7.6, sky, name); at += wide(name, 7.6) + 2.5; say(at, y + 0.4, 8.4, white, a); at += wide(a, 8.4) + 2; points_to(at, y + 5, good ? green : red); at += 4.5; say(at, y + 0.4, 8.4, good ? green : red, b); at += wide(b, 8.4) + 7;
                    }
                    if (!any) say(146, y + 0.6, 8, grey, window::say("No change"));
                }
            }
            y += 12;
        }
    }

    void equipment(std::span<const std::uint8_t> ram, const Party& party, const GameTables& tables, const ItemInfo& thing, const shop_note::Note& note) {
        const auto& now = party.members[std::size_t(note.slot % party_slots)]; Party then = party; const bool wearable = thing.kind & 15, can = wearable && thing.usable_by(now.type), weapon = thing.kind & item_kind::weapon;
        const int instead = wearable ? now.equipment[std::size_t(PartyRules::equipment_slot(thing))] : 0; const bool compare = can && !note.worn && instead != note.number; if (compare) PartyRules(then, tables).try_on(note.slot % party_slots, note.number);
        box(100.4, 97.4, 108, 126); say(106, 101.5, 9.4, gold, cut(item(ram, note.number), 9.4, 96));
        const std::string below = !note.number ? "" : note.worn || (can && instead == note.number) ? window::say("Worn now") : !wearable ? window::say("Not to wear") : !can ? window::say("Can't use it") : instead ? cut(window::say("Now:") + " " + item(ram, instead), 7.8, 96) : window::say("Nothing worn yet");
        say(106, 112.5, 7.8, !note.worn && wearable && !can ? red : pale, below); line(104, 123, 101); double y = 126.5;
        for (const auto& c : changes(now, then.members[std::size_t(note.slot % party_slots)], true)) {
            say(106, y + 0.8, 8, sky, window::say(c.name)); say_right(158, y, 9, white, std::to_string(c.before));
            if (compare) { const int by = std::int16_t(c.after - c.before) * (c.less_is_better ? -1 : 1), way = (by > 0) - (by < 0); if (way) arrow(168, y + 5.2, way); say_right(202, y, 9, way > 0 ? green : way < 0 ? red : white, std::to_string(c.after)); }
            y += 12.4;
        }
        if (note.number && (thing.kind & 15)) { const std::string reach = weapon ? window::say(thing.range > 1 ? "Reach " + std::to_string(int(thing.range)) : "Reach 1") : ""; line(104, 202, 101); say(106, 206, 8, pale, weapon ? reach : cut(window::say(thing.kind & item_kind::armor ? "Armor" : thing.kind & item_kind::shield ? "Shield" : "Helmet"), 8, 96)); }
    }

    bool shown_ = false; std::vector<int> state_; Place place_; Shown picture_;
};

} // namespace ed
