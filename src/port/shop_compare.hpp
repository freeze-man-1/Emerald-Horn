// "Compare in shops", an extra: a window above the goods that says what the thing
// under the cursor would change for everybody, against what they wear now, and
// how many of it there are already.
//
// The numbers come from the rules themselves (../rules/party.hpp): a copy of the
// party puts the thing on. The game's memory only sees one more window, which is
// recognised by its place, so nothing has to be remembered in a saved state.
#pragma once
#include "menu_screen.hpp"
#include "party_routines.hpp"
#include "settings.hpp"
#include <algorithm>

namespace ed::shop_compare {
using menu::Screen;

inline constexpr int place[4] = {0, 1, 32, 11}, line_height = 3;     // left, top, width, height in tiles; lines in steps of 4 dots
enum Colour { white = 1, name = 2, better = 3, worse = 4, label = 5 };      // the game's own: red also means "can't"
inline int shown = -1;                                               // the thing in the window; -1: draw it again

inline bool is_ours(const Screen& s, int window) {
    for (int k = 0; k < 4; ++k) if (window < 0 || s.get(memory::in_code(0x6C, std::uint32_t(0x77C2 + 8 * k + window))) != place[k]) return false;
    return true;
}
// There may be no room for more letters. Then the shop looks as it always did.
template <class F> bool try_it(Screen& s, F f) { { Screen trial(s); f(trial); if (!trial.fine()) return false; } f(s); return true; }

inline void open(Screen& s) {
    shown = -1;
    if (extras().shop_compare != 1 || language::is_japanese() || is_ours(s, s.windows_open() - 1)) return;
    try_it(s, [](Screen& t) { t.open_window(place[0], place[1], place[2], place[3]); });
}
inline void close(Screen& s) { if (is_ours(s, s.windows_open() - 1)) s.close_window(); shown = -1; }

struct Owned { int bags = 0, stored = 0, worn = 0; };
inline Owned count(const Party& party, int number) {
    Owned o; const auto in = [&](const auto& list) { return int(std::count(list.begin(), list.end(), number)); };
    for (const auto& m : party.members) if (m.type) { o.bags += in(m.bag); o.worn += in(m.equipment); }
    o.stored = in(party.storage); return o;
}

// The game's letters have no plus sign. It is lent to the font while we write.
class PlusSign {
public:
    explicit PlusSign(Screen& s) : s(s) { for (std::size_t i = 0; i < ours.size(); ++i) { before[i] = s.get(at(i)); s.put(at(i), ours[i]); } }
    ~PlusSign() { for (std::size_t i = 0; i < ours.size(); ++i) s.put(at(i), before[i]); }
    PlusSign(const PlusSign&) = delete;
private:
    static constexpr std::array<std::uint8_t, 22> ours{0, 0, 0x20, 0x20, 0xF8, 0x20, 0x20, 0, 0, 0, 7,  0, 0, 0x40, 0x40, 0xE0, 0x40, 0x40, 0, 0, 0, 5};      // normal and narrow: ten rows of dots, and the width
    static std::uint32_t at(std::size_t i) {
        const auto row = std::uint32_t(('+' - ' ') * 10 + i % 11); const bool width = i % 11 == 10;
        return i < 11 ? memory::in_code(0x6B, width ? 0x7EB8 + '+' : 0x7AA8 + row) : width ? memory::in_code(0x69, 0x7483 + '+') : memory::in_code(0x6C, 0x699C + row);
    }
    std::array<std::uint8_t, 22> before{}; Screen& s;
};

inline void write(Screen& s, int number) {
    const PlusSign plus(s);
    const auto party = memory::read_party(s.game_before()); const auto tables = memory::read_tables(s.game_before());
    const auto& thing = tables.items[std::size_t(number < item_count ? number : 0)];
    const auto say = [&](int x, int line, int colour, const std::string& text) { s.colour(colour); s.pen(x, 1 + line * line_height); s.print(std::string_view(text)); };
    const auto have = count(party, number);
    say(1, 0, white, "You have:"); say(17, 0, label, "Bags"); say(25, 0, white, std::to_string(have.bags)); say(30, 0, label, "Storage"); say(41, 0, white, std::to_string(have.stored));
    if (!(thing.kind & 15)) return;
    say(46, 0, label, "Worn"); say(54, 0, white, std::to_string(have.worn));
    for (int at = 0, line = 1; at < party_slots; ++at) {
        const int slot = party.order[std::size_t(at)]; const auto& now = party.members[std::size_t(slot % party_slots)];
        if (!now.active()) continue;
        const bool can = thing.usable_by(now.type);
        s.pen(1, 1 + line * line_height); s.colour(can ? name : worse); s.print_people(now.type);
        if (!can) say(17, line++, worse, "Can't use it");
        else if (now.equipment[std::size_t(PartyRules::equipment_slot(thing))] == number) say(17, line++, white, "Wears it");
        else {
            Party then = party; PartyRules(then, tables).equip_new(slot, number); const auto& after = then.members[std::size_t(slot)];
            int x = 17;                                              // in narrow letters; what finds no room is in the details at the left too
            const auto change = [&](const char* label, int by, bool good) {
                const auto size = std::to_string(std::abs(by)); const int wide = 6 + (int(size.size()) * 5 + 8) / 4;
                if (!by || x + wide > 60) return;
                say(x, line, white, std::string("\x06") + label); say(x + 5, line, good ? better : worse, (by > 0 ? "\x06+" : "\x06-") + size); x += wide;
            };
            const auto stat = [&](const char* label, int before, int later) { const int by = std::int16_t(later - before); change(label, by, by > 0); };
            stat("STR", now.stats.attack, after.stats.attack); stat("DEF", now.stats.defense, after.stats.defense); stat("INT", now.stats.intelligence, after.stats.intelligence);
            stat("AGL", now.stats.agility, after.stats.agility); stat("PTS", now.stats.action_points, after.stats.action_points);
            if (thing.kind & item_kind::weapon) change("Cost", after.attack_cost - now.attack_cost, after.attack_cost < now.attack_cost);
            if (x == 17) say(x, line, white, "No change");
            ++line;
        }
    }
}

inline void show(Screen& s, int number) {
    const int window = s.windows_open() - 3;
    if (number == shown || !is_ours(s, window)) return;
    shown = number;
    const bool drawn = try_it(s, [&](Screen& t) {
        const std::uint32_t old = memory::in_code(0x6C, 0x623F), now = memory::in_code(0x6C, 0x6241); const int colours[2] = {t.get(old), t.get(now)};
        const int choices = 0xEC54 + t.look(Screen::menu_start), kept = t.look(choices), x = t.look(0x2073), y = t.look(0x2074), rest = language::is_japanese() ? 0 : t.get(memory::pen_rest);
        t.in_window(window, [&] { t.clear(); write(t, number); });
        t.set(choices, kept); t.pen(x, y); t.put(memory::pen_rest, rest); t.colour(colours[0]); t.colour(colours[1]);
    });
    if (!drawn) try_it(s, [&](Screen& t) { const int choices = 0xEC54 + t.look(Screen::menu_start), kept = t.look(choices); t.in_window(window, [&] { t.clear(); }); t.set(choices, kept); });
}

} // namespace ed::shop_compare
