#include <optional>
// Checks that need no game data, so they can run anywhere. Everything else is
// compared with the original code; see the other tests.
#include "../src/rules/companions.hpp"
#include <set>
#include "../src/rules/letters.hpp"
#include "../src/port/language.hpp"
#include "../src/rules/disc_difference.hpp"
#include "../src/rules/describe.hpp"
#include "../src/rules/between.hpp"
#include "../src/rules/pointer.hpp"
#include <sstream>
#include "../src/rules/field_guide.hpp"
#include "../src/rules/film_list.hpp"
#include "../src/rules/area_atlas.hpp"
#include "../src/port/own_notes.hpp"
#include "../src/rules/next_goal.hpp"
#include "../src/rules/story_so_far.hpp"
#include "../src/port/quick_slots.hpp"
#include "../src/port/settings.hpp"
#include "../src/rules/backup_memory.hpp"
#include "../src/rules/casino.hpp"
#include "../src/rules/conversation.hpp"
#include "../src/rules/engine.hpp"
#include "../src/rules/look.hpp"
#include "../src/rules/map.hpp"
#include "../src/rules/menu.hpp"
#include "../src/rules/save_file.hpp"
#include "../src/rules/script.hpp"
#include "../src/rules/pixel_styles.hpp"
#include "../src/rules/playlist.hpp"
#include "../src/rules/song_notes.hpp"
#include "../src/rules/statistics.hpp"
#include "../src/rules/subtitles.hpp"
#include "../src/rules/text.hpp"
#include "../src/rules/translation.hpp"
#include "../src/rules/undo.hpp"
#include "../src/rules/walking.hpp"
#include <cstdio>
#include <set>
#include <string>
using namespace ed;

static int failures = 0;
#define CHECK(what) do { if (!(what)) { std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #what); ++failures; } } while (0)

struct Room : Ground {                                  // a room with a pillar, and someone standing about
    bool wall(int x, int y) const override { return x < 0 || y < 0 || x >= 12 || y >= 12 || (x == 5 && y >= 4 && y < 8); }
    std::optional<int> person(int x, int y) const override { return x == 9 && y == 9 ? std::optional(7) : std::nullopt; }
};

// "One bag for everybody": whatever is moved about, nothing is lost and nothing appears.
#include "../src/rules/shared_bag.hpp"
#include <random>
static bool shared_bag_keeps_everything() {
    std::mt19937 g{5};
    for (int round = 0; round < 4000; ++round) {
        std::array<int, 104> places{}; std::array<bool, 5> there{true, bool(g() % 2), bool(g() % 2), bool(g() % 4), false};
        const auto fill = [&](int first, int size, int most) { for (int i = 0; i < int(g() % unsigned(most + 1)) && i < size; ++i) places[std::size_t(first + i)] = int(1 + g() % 12); };
        for (int slot = 0; slot < 5; ++slot) if (there[std::size_t(slot)]) fill(slot * 8, 8, 8);
        fill(40, 64, round % 3 ? 64 : 200);
        ed::SharedBag bag([&](int i) { return places[std::size_t(i)]; }, [&](int i, int item) { places[std::size_t(i)] = item; }, [&](int slot) { return there[std::size_t(slot)]; });
        std::array<int, 13> before{}; for (int item = 1; item < 13; ++item) before[std::size_t(item)] = bag.count(item);
        for (int step = 0; step < 12; ++step) switch (g() % 3) {
            case 0: { const int item = int(1 + g() % 12), at = bag.bring(item, 0); if ((at >= 0) != (before[std::size_t(item)] > 0) || (at >= 0 && places[std::size_t(at)] != item)) return false; break; }
            case 1: { const bool room = bag.free() > 0; if (bag.make_room(0, 1) != room) return false; break; }
            default: bag.settle();
        }
        for (int item = 1; item < 13; ++item) if (bag.count(item) != before[std::size_t(item)]) return false;
        for (int i = 41; i < 104; ++i) if (places[std::size_t(i)] && !places[std::size_t(i - 1)]) return false;      // no gaps in the storehouse: the game stops at the first
    }
    return true;
}

int main() {
    CHECK(shared_bag_keeps_everything());
    {   // Trying something on shows the same numbers with a full bag as with an empty one, and the same as really putting it on.
        GameTables t; t.records[0] = {1, 10, 10, 10, 25, 10, 60}; const auto armor = [&](int n, int by) { auto& i = t.items[std::size_t(n)]; i.kind = item_kind::armor; i.effect = ItemEffect::defense; i.amount = std::int16_t(by); i.price = 10; };
        armor(20, 70); armor(21, 90); Party p; PartyRules rules(p, t); rules.join(1); rules.equip_new(0, 20); auto& m = p.members[0]; const int bare = m.stats.defense - 70;
        for (const int filling : {0, 9}) { m.bag.fill(std::uint8_t(filling)); m.bag[7] = 21; Party look = p, really = p; PartyRules(look, t).try_on(0, 21); PartyRules(really, t).equip_from_bag(0, 7);
            CHECK(look.members[0].stats == really.members[0].stats && look.members[0].stats.defense == bare + 90 && really.members[0].bag[7 * (filling != 0)] == 20); }
    }
    {   // Choosing companions: nothing carried gets lost, nobody comes twice, and the story can have its place back.
        GameTables t; for (int i = 0; i < record_count; ++i) { t.records[std::size_t(i)] = {std::uint8_t(i < 2 ? i + 1 : 3 + (i - 2) % 9), 10, 10, 10, std::uint16_t(25 + 20 * i), std::uint16_t(10 + 15 * i), std::uint16_t(60 + 25 * i)}; t.records[std::size_t(i)].equipment = {std::uint8_t(i + 1), 0, 0, 0}; }
        t.gains[0] = {2, 8, 6, 10, 3}; for (int i = 1; i < item_count; ++i) { t.items[std::size_t(i)].price = 10; t.items[std::size_t(i)].kind = 1; }
        Party p; PartyRules rules(p, t); rules.join(1); rules.join(2); for (const int r : {3, 4, 5}) rules.join(r); p.members[0].level = 5;
        const auto things = [&](const Party& q) { std::multiset<int> all; for (const auto& m : q.members) if (m.type) for (const auto i : m.bag) if (i) all.insert(i); for (const auto i : q.storage) if (i) all.insert(i); return all; };
        CHECK(companions::here(p) == 0b11111); auto list = companions::choices(p, t, companions::bit(7), false); CHECK(list == std::vector<int>{7});
        list = companions::choices(p, t, companions::bit(7), true); CHECK(list.size() == 6 && std::find(list.begin(), list.end(), 7) != list.end()); for (const int r : list) CHECK(t.records[std::size_t(r - 1)].type >= 6);
        p.members[3].bag = {50, 51}; p.members[3].equipment[1] = 60; p.members[3].hp /= 2; const auto before = things(p);
        CHECK(companions::change(p, t, {}, 3, 7).empty() && p.members[3].type == t.records[6].type && (companions::here(p) & companions::bit(4)) == 0);
        auto after = things(p); CHECK(after.count(50) && after.count(51) && after.count(60) && !after.count(4) && after.size() == before.size() + 1); CHECK(p.members[3].hp > 0 && p.members[3].hp < p.members[3].stats.max_hp);
        CHECK(!companions::change(p, t, {}, 0, 7).empty() && !companions::change(p, t, {}, 1, 0).empty());
        CHECK(!companions::make_room(p, t, {}, 0) && companions::make_room(p, t, {}, companions::bit(7)) && !p.members[3].type); rules.join(4); CHECK(p.members[3].type == t.records[3].type);
        for (auto& m : p.members) m.bag.fill(9); p.storage.fill(9); const auto full = p; CHECK(!companions::change(p, t, {}, 2, 8).empty() && p == full);
        p.storage = {}; CHECK(companions::change(p, t, {}, 2, 0).empty() && !p.members[2].type); CHECK(companions::change(p, t, {}, 4, 0).empty()); CHECK(companions::here(p) == 0b1011);
    }
    {   // Letters found by their dots: the large one wins over the small one inside it.
        LetterFinder finder; std::array<std::uint16_t, 12> big{}, small{}; big[2] = 0x7FE; for (int i = 3; i < 11; ++i) big[std::size_t(i)] = 0x402; big[11] = 0x7FE; small[5] = 0xFF0; small[6] = 0x810; CHECK(!finder.knows_any());
        finder.learn(0x88A0, big); finder.learn(0x82A0, small); std::vector<std::uint8_t> ink(100 * 40, 0); const auto put = [&](const auto& rows, int x, int y) { for (int i = 0; i < 12; ++i) for (int k = 0; k < 12; ++k) if (rows[std::size_t(i)] >> (11 - k) & 1) ink[std::size_t((y + i) * 100 + x + k)] = 3; };
        CHECK(finder.find(ink, 100, 40).empty()); put(big, 5, 3); put(small, 17, 3); put(big, 60, 28);
        const auto found = finder.find(ink, 100, 40); CHECK(found.size() == 3 && std::count_if(found.begin(), found.end(), [](const auto& f) { return f.code == 0x88A0; }) == 2);
        CHECK(std::any_of(found.begin(), found.end(), [](const auto& f) { return f.code == 0x82A0 && f.x == 17 && f.y == 3 && f.height == 12; }));
        std::fill(ink.begin(), ink.end(), 0); for (int k = 0; k < 3; ++k) put(small, 5 + 9 * k, 3);      // set tightly: the boxes overlap, the dots don't touch
        const auto tight = finder.find(ink, 100, 40); CHECK(tight.size() == 3); for (const auto& f : tight) CHECK(f.code == 0x82A0 && (f.x - f.cut - 5) % 9 == 0);
    }
    {   // Which letter is where, for outlines: earlier states of a tile are still known, a new letter replaces the one below it.
        TextNotes notes; Tile a{}, b{}, c{}; a[0] = 1; b[0] = 2; c[0] = 3; const auto letter = [](int code) { return LetterName{LetterName::normal, std::uint16_t(code), false}; };
        notes.start(5, -1); notes.add(5, {letter('H'), 7, false, 0, 0, 6, 12}); notes.finish(5, a);
        CHECK(notes.find(5, a) && notes.find(5, a)->pieces.size() == 1 && !notes.find(5, b) && !notes.find(6, a));
        notes.add(5, {letter('i'), 7, false, 6, 0, 3, 12}); notes.finish(5, b); CHECK(notes.find(5, b)->pieces.size() == 2 && notes.find(5, a)->pieces.size() == 1);
        notes.add(5, {letter('N'), 7, false, 0, 0, 6, 12}); notes.finish(5, c); CHECK(notes.find(5, c)->pieces.size() == 2 && notes.find(5, c)->pieces[1].letter.code == 'N');
        notes.start(6, 5); notes.add(6, {letter('x'), 1, true, 0, 12, 5, 12}); notes.finish(6, a); CHECK(notes.find(6, a)->mixed && notes.find(6, a)->pieces.size() == 3);
        notes.check(5, a); CHECK(!notes.find(5, c));
        CHECK(unicode_of(letter('A')) == U'A' && unicode_of(letter('^')) == 0x2026 && unicode_of(letter(' ')) == 0 && unicode_of({LetterName::small, '^', false}) == U'^');
        CHECK(unicode_of({LetterName::full, 0x82A0, false}) == 0x3042);
        CHECK(unicode_of({LetterName::full, 0x889F, false}) == 0x4E9C && unicode_of({LetterName::full, 0x8340, false}) == 0x30A1 && unicode_of({LetterName::full, 0x8180, false}) == 0x00F7 && unicode_of({LetterName::full, 0x817F, false}) == 0);
    }
    {   // Two languages: what differs between two discs, out and back in; damaged files are refused.
        std::string have(2048 * 5, 'a'), wanted = have; wanted[2048 * 3 + 7] = 'x'; wanted[2048 * 4] = 'y';
        std::istringstream a(have), b(wanted); const auto d = DiscDifference::between(a, b); CHECK(d && d->pieces.size() == 2 && d->pieces.count(3) && d->pieces.at(4)[0] == 'y');
        std::ostringstream out; d->write(out); std::istringstream in(out.str()); const auto back = DiscDifference::read(in); CHECK(back && back->pieces == d->pieces);
        std::istringstream cut(out.str().substr(0, out.str().size() - 1)), more(out.str() + "z"), other("EDDIFF2\n...."); CHECK(!DiscDifference::read(cut) && !DiscDifference::read(more) && !DiscDifference::read(other));
        std::istringstream c(have), shorter(wanted.substr(0, 2048 * 4)); CHECK(!DiscDifference::between(c, shorter));
        CHECK(language::matches("equip: whose", "equip*") && !language::matches("text goes on", "text") && language::only_japanese("jp: equip") && !language::only_japanese("equip"));
    }
    {   // Explanations: something for every item and spell, and every line fits below the menus.
        const auto wide = [&](const std::string& line) { for (const char c : line) CHECK(c >= ' ' && c <= '~'); return int(line.size()); };      // the game's narrow letters: about 4.6 dots each, 248 in all
        for (int kind : {0, 1, 2, 4, 8, 16}) for (int i = 1; i < item_count; ++i) {
            ItemInfo info; info.kind = std::uint8_t(kind); info.price = std::uint16_t(i & 1 ? 100 : 0); info.effect = kind == 1 ? ItemEffect::attack : ItemEffect::defense; info.amount = 2200; info.intelligence = -100; info.agility = -100; info.action_points = 100; info.attack_cost = 20; info.range = std::uint8_t(i % 23);
            const auto lines = describe_item(info, i, false); CHECK(!lines.empty() && lines.size() <= 2 && !lines[0].empty()); for (const auto& l : lines) { CHECK(wide(l) <= 54); }
        }
        CHECK(describe_item({}, 5, true).size() == 1 && describe_item({}, 0, false).empty() && describe_item({}, 200, false).empty());
        for (int a = 2; a <= 0x16; ++a) { const auto l = describe_action(a); CHECK(!l.empty()); CHECK(wide(l) <= 34); }
        CHECK(describe_action(1).empty() && describe_action(0x1F).empty() && action_cost(4) == 20);
        CHECK(describe_action(5, {{DataChange::action, DataChange::amount, 5, 333}}) == "333 damage to one enemy" && action_cost(5, {{DataChange::action, DataChange::cost, 5, 9}}) == 9);
    }
    {   // Pictures between two others: who has moved how far.
        std::array<std::uint16_t, 256> before{}, now{}; const auto put = [](auto& list, int i, int x, int y, int pattern, int look) { list[std::size_t(i * 4)] = std::uint16_t(y); list[std::size_t(i * 4 + 1)] = std::uint16_t(x); list[std::size_t(i * 4 + 2)] = std::uint16_t(pattern); list[std::size_t(i * 4 + 3)] = std::uint16_t(look); };
        put(before, 0, 100, 100, 8, 0x81); put(before, 1, 100, 116, 16, 0x81); put(before, 2, 200, 150, 32, 0x82); put(before, 3, 60, 200, 40, 0x83);
        put(now, 0, 200, 148, 32, 0x82);                             // sorted differently, two up
        put(now, 1, 103, 100, 8, 0x81); put(now, 2, 103, 116, 24, 0x81);       // two halves, the lower one drawn anew
        put(now, 3, 160, 200, 40, 0x83);                             // far away: put there, not walked
        const auto steps = sprite_steps(before, now, {-2, 1});
        CHECK((steps[0] == Step{0, -2})); CHECK((steps[1] == Step{3, 0})); CHECK((steps[2] == Step{3, 0})); CHECK((steps[3] == Step{-2, 1})); CHECK((steps[40] == Step{-2, 1}));
        CHECK(scroll_step(510, 2, 512) == 4 && scroll_step(2, 510, 512) == -4 && scroll_step(7, 7, 256) == 0);
        CHECK((sprite_steps({}, now, {1, 1})[0] == Step{1, 1}));
    }
    {   // The mouse: ways, lines of a menu, and how to get to somebody in a fight.
        using namespace pointer;
        CHECK(way_to(50, 3, 8) == 0 && way_to(-50, 3, 8) == 4 && way_to(2, 40, 8) == 2 && way_to(2, -40, 8) == 6 && way_to(30, 30, 8) == 1 && way_to(-30, -25, 8) == 5 && way_to(-20, 30, 8) == 3 && way_to(20, -30, 8) == 7 && way_to(6, -8, 8) == no_way);
        CHECK(pad_for(1) == 0x60 && pad_for(5) == 0x90 && pad_for(no_way) == 0);
        const Spot two_rows[] = {{100, 10}, {140, 10}, {180, 10}, {100, 22}, {140, 22}, {180, 22}};
        CHECK(entry_at(two_rows, 220, {101, 12}) == 0 && entry_at(two_rows, 220, {150, 33}) == 4 && entry_at(two_rows, 220, {219, 11}) == 2 && entry_at(two_rows, 220, {221, 11}) == -1 && entry_at(two_rows, 220, {150, 34}) == -1 && entry_at(two_rows, 220, {90, 12}) == -1);
        using pointer::Box; const Box me{5, 10, 2, 2}; const std::vector<Box> nobody, enemy{{9, 10, 2, 2}}, beside{{7, 10, 2, 2}}, wall{{3, 8, 6, 1}, {3, 8, 1, 6}, {8, 8, 1, 6}};
        CHECK(step_towards(me, {5, 11}, nobody, nobody, 0).way == no_way); CHECK(step_towards(me, {12, 10}, nobody, nobody, 0).way == 0);
        auto s = step_towards(me, {10, 11}, nobody, enemy, 0); CHECK(s.way == 0 && !s.attack); s = step_towards(me, {8, 11}, nobody, beside, 0); CHECK(s.way == 0 && s.attack);
        s = step_towards(me, {5, 2}, wall, nobody, 0); CHECK(s.way != no_way && s.way != 6);                        // down and around
        s = step_towards({0, 0, 2, 2}, {0, 0}, nobody, nobody, 0); CHECK(s.way == no_way); CHECK(step_towards({0, 11, 2, 2}, {0, 3}, nobody, nobody, 11).way == no_way);      // not above the line
        Box walker{0, 0, 2, 2}; int steps = 0; for (; steps < 60; ++steps) { const auto n = step_towards(walker, {15, 16}, wall, enemy, 0); if (n.way == no_way) break; walker.x += offsets[n.way].x; walker.y += offsets[n.way].y; for (const auto& w : wall) CHECK(!walker.meets(w)); }
        CHECK(walker.holds(15, 16) && steps < 30);
    }
    {   // The randomizer: the same seed gives the same game, nothing that matters to the story moves.
        GameTables t; for (int i = 1; i < item_count; ++i) { t.items[std::size_t(i)].price = std::uint16_t(i % 7 ? 50 * i : 0); t.items[std::size_t(i)].kind = i < 60 ? item_kind::weapon : 16; }
        int moved = 0;
        for (int i = 0; i < item_count; ++i) for (std::uint32_t k = 0; k < 40; ++k) {
            const auto chance = shuffled(7, 0x0D1B, k, std::uint32_t(i)); const int now = other_item(t, i, chance, true); CHECK(now == other_item(t, i, chance, true)); moved += now != i;
            const auto &a = t.items[std::size_t(i)], &b = t.items[std::size_t(now)];
            if (!a.price) CHECK(now == i); else { CHECK(b.price && (boost_from(i) != 0) == (boost_from(now) != 0)); if (!boost_from(i)) CHECK(b.price * 5 >= a.price * 2 - 5 && b.price <= std::max(a.price * 5 / 2, 120) && a.kind == b.kind); }
        }
        CHECK(moved > 2000);
        EnemyRecord e; e.type = 20; e.hp = 100; e.attack = 50; e.defense = 40; e.exp = 30; e.gold = 9;
        RandomizerTuning off, on; on.seed = 3; CHECK(other_enemy(e, off).hp == 100); const auto o = other_enemy(e, on);
        CHECK(o.hp >= 70 && o.hp <= 133 && o.attack >= 35 && o.attack <= 66 && o.exp >= 21 && o.exp <= 39 && other_enemy(e, on).hp == o.hp); on.enemies = 0; CHECK(other_enemy(e, on).hp == 100);
    }
    {   // Allies who grow: nothing in the original, their own pace once Atrushan has passed them.
        GameTables t; t.gains[0] = {2, 8, 6, 10, 3}; t.records[0] = {1, 2, 5, 12, 25, 10, 60}; t.records[2] = {3, 9, 18, 16, 65, 45, 115};
        Party p; p.members[0].type = 1; p.roster = {1, 0, 3, 0, 0}; auto& ally = p.members[2]; ally.type = 3; ally.hp = 50; ally.stats.max_hp = 115; ally.stats.attack = 65;
        PartyRules original(p, t); p.members[0].level = 40; CHECK(original.growth(t.records[2], 40) == Stats{}); original.allies_follow(1); CHECK(ally.stats.attack == 65 && ally.hp == 50);
        PartyTuning on; on.allies_grow = 1; PartyRules rules(p, t, on); const int equal = rules.equal_level(t.records[2]); CHECK(equal > 7 && equal < 13);
        CHECK(rules.growth(t.records[2], equal) == Stats{}); CHECK(rules.growth(t.records[2], equal + 10).attack > 20 && rules.growth(t.records[2], equal + 10).attack <= 45); CHECK(rules.growth(t.records[0], 90) == Stats{});
        for (int level = 1; level < 60; ++level) { p.members[0].level = std::uint8_t(level + 1); rules.allies_follow(level); }      // step by step or at once: the same
        CHECK(ally.stats.attack == 65 + rules.growth(t.records[2], 60).attack && ally.stats.max_hp == 115 + rules.growth(t.records[2], 60).max_hp && ally.hp == 50 + rules.growth(t.records[2], 60).max_hp);
        CHECK(rules.growth(t.records[2], 140).max_hp <= 999 - 115);
    }
    {   // Saves: what goes in comes out, and damage is noticed.
        SaveGame s; s.gold = 123456; s.exp = {50000, 777}; s.hp = {999, 40, 0, 1, 2047}; s.order = {4, 2, 0, 1, 3}; s.x = 300; s.minutes = 1234; s.flags[95] = 0x80; s.bags[4][7] = 100;
        auto bytes = pack_save(s); const auto back = unpack_save(bytes);
        CHECK(back && *back == s);
        for (int i = 0; i < save_size * 8 - 9; i += 37) { bytes[i / 8] ^= std::uint8_t(0x80 >> i % 8); CHECK(!unpack_save(bytes)); bytes[i / 8] ^= std::uint8_t(0x80 >> i % 8); }
        std::set<int> numbers; std::array<std::uint8_t, 5> order{0, 1, 2, 3, 4};
        do { const auto n = order_number(order); CHECK(n < 120 && order_from_number(n) == order); numbers.insert(n); } while (std::next_permutation(order.begin(), order.end()));
        CHECK(numbers.size() == 120);
    }
    {   // Walking: free, around a corner, blocked by a person.
        const Room room; Meetings met; Turning turning; const auto go = [&](int x, int y, int way) { return StepFinder(room, {x, y, 1, 1}, met).find(way, turning); };
        CHECK(go(1, 1, 0).way == 0); CHECK(go(1, 1, 1).way == 1);
        CHECK(go(4, 7, 0).way == 2);                    // the end of the pillar: slip past it
        CHECK(go(0, 5, 5).way == 6);                    // up and left along a wall: up
        const auto bump = go(8, 9, 0); CHECK(!bump.way && bump.bumped.size() == 1 && bump.bumped[0] == 7);
        Motion m{0x20, 0, 8}; int moved = 0; for (int frame = 0; frame < 4; ++frame) moved += advance(m, false, false, 0x10); CHECK(moved == 8 && !m.pixels_left);
        Random random{1, 2, 3}; std::uint8_t steps = 0; int walked = 0; while (!encounter(steps, 3, 1, 0, random) && walked < 1000) ++walked; CHECK(walked >= 64 && walked < 130);
        for (int i = 0; i < 5000; ++i) CHECK(!encounter(steps, 3, 1, 0, random, {100, 0, 1}));
        steps = 0; for (int i = 0; i < 400; ++i) CHECK(!encounter(steps, 3, 99, 0, random));       // far too strong
        CHECK(follow({15, {}, {}}, 0, 0, 0, 0x20).way == std::nullopt);
    }
    {   // Text: packed strings, codes, replacements.
        const std::uint8_t packed[] = {0xF0, 'H', 'e', 'y', '!', 0xEF, 0x20, 0x00}; int at = 0; Unpacker unpack([&] { return at < 8 ? packed[at++] : std::uint8_t(0); });
        std::string out; for (int i = 0; i < 8; ++i) out += char(unpack.next()); CHECK(out == "Hey!Hey!");
        TextChanges changes; CHECK(changes.add("Hi<12> => Bye<12>")); CHECK(changes.find("Hi<12>") && *changes.find("Hi<12>") == "Bye\x12"); CHECK(!changes.add("no arrow")); CHECK(!changes.find("Hi"));
    }
    {   // Menus wrap around.
        const MenuPlace places[] = {{2, 1}, {13, 1}, {2, 5}, {13, 5}};
        CHECK(next_option(places, 0, {1, 0}, true) == 1); CHECK(next_option(places, 1, {1, 0}, true) == 0); CHECK(next_option(places, 0, {0, 1}, true) == 2); CHECK(!next_option(places, 1, {1, 0}, false));
        std::array<std::uint8_t, bag_size> bag{9, 0, 3, 0, 9, 1, 0, 0}; sort_bag(bag); CHECK((bag == std::array<std::uint8_t, bag_size>{1, 3, 9, 9, 0, 0, 0, 0}));
    }
    {   // The slot machine: 1, 3, 10, 15 and 20 chances in 256.
        std::array<int, 6> count{};
        for (int roll = 0; roll < 256; ++roll) { const std::uint8_t value = std::uint8_t(roll); RandomTape tape{&value, 1}; Random random; random.tape = &tape; ++count[spin(random)]; }
        CHECK((count == std::array<int, 6>{1, 3, 10, 15, 20, 207})); CHECK(after_win(50, 5) == 50); CHECK(after_win(50, 4) == 150); CHECK(after_win(most_gold - 1, 0) == most_gold);
    }
    {   // The next goal: a scene that waits for another one comes after it.
        const auto all = goal::all_steps(); std::set<int> noted; const auto flag = [](int n) { return guide::flag_number(0, n); };
        const auto wants = [&] { const auto now = goal::step_now(all, [&](int f) { return noted.contains(f); }); return now ? all[*now].until[0] : -1; };
        {   // a scene that brings people to the next room comes before what they say there
            std::set<int> so_far; const auto next = [&] { const auto now = goal::step_now(all, [&](int f) { return so_far.contains(f); }); return now ? all[*now].until[0] : -1; }; const auto scene = [](int n) { return guide::flag_number(2, n); };
            for (const auto [before, between, after] : {std::array{58, 23, 18}, {24, 88, 25}, {38, 65, 156}}) { so_far = {flag(before)}; CHECK(next() == scene(between)); so_far.insert(scene(between)); CHECK(next() == flag(after)); }
        }
        for (const auto& [done, next] : {std::pair{52, 12}, {12, 13}, {13, 14}, {14, 53}, {17, 212}, {212, 215}, {19, 211}, {211, 56}, {37, 74}, {74, 38}, {204, 4}, {4, 5}}) { noted = {flag(done)}; CHECK(wants() == flag(next)); }
    }
    {   // Settings: the menu always offers the original's value, and every choice is allowed.
        Tuning tuning; ExtraSettings extra;
        for (const auto* name : {"instant_text", "always_run"}) {               // comforts: the player asks for them
            int found = 0; for (const auto& s : all_settings(tuning, extra)) if (std::string_view(s.name) == name) { ++found; CHECK(*s.value == 0 && s.choices.size() == 2); }
            CHECK(found == 1);
        }
        for (const auto& s : all_settings(tuning, extra)) if (std::string_view(s.name) == "shop_compare") CHECK(*s.value == 2 && s.choices.size() == 3);     // off, short, the panel
        for (const auto& s : all_settings(tuning, extra)) {
            CHECK(long(*s.value) >= s.low && long(*s.value) <= s.high); bool offered = s.choices.empty(); long before = -1;
            for (const auto& [label, value] : s.choices) { CHECK(!label.empty() && long(value) >= s.low && long(value) <= s.high && long(value) > before); before = value; offered |= value == *s.value; }
            CHECK(offered);
            // Every line of the menu says what the original's value is, or is known to have none; and the menu offers it.
            const auto original = original_value(s.name); const bool none = std::find(std::begin(without_original), std::end(without_original), std::string_view(s.name)) != std::end(without_original);
            if (!s.choices.empty()) CHECK(original.has_value() != none); if (original && !s.choices.empty()) CHECK(std::any_of(s.choices.begin(), s.choices.end(), [&](const auto& c) { return long(c.second) == *original; }));
        }
        // The rules start as the original's, apart from the player's own files.
        for (const auto& s : all_settings(tuning, extra)) { const auto* at = reinterpret_cast<const char*>(s.value); if (at >= reinterpret_cast<const char*>(&tuning) && at < reinterpret_cast<const char*>(&tuning + 1)) if (const auto original = original_value(s.name)) CHECK(long(*s.value) == *original); }
        const auto folder = std::filesystem::temp_directory_path() / "emerald-horn-test"; std::filesystem::remove_all(folder);
        for (auto name : {"b", "a", "c"}) std::filesystem::create_directories(folder / name);
        ModFolders mods; mods.load(folder); CHECK(mods.mods.size() == 3 && !mods.mods[0].on && mods.mods[0].name == "a");
        mods.set("c", true); mods.load(folder); CHECK(mods.mods[0].name == "c" && mods.mods[0].on && !mods.mods[1].on);
        MenuChoices choices; CHECK(!choices.load(folder / "menu-choices.txt")); CHECK(choices.set("exp_percent", 200)); MenuChoices again; CHECK(again.load(folder / "menu-choices.txt") && again.values["exp_percent"] == 200);
        std::ofstream(folder / "enabled.txt") << "../x\n"; ModFolders bad; bad.load(folder); CHECK(!bad.problem.empty());
        std::filesystem::remove_all(folder);
    }
    {   // The console's backup memory: new files, longer ones, no room, damage.
        BackupMemory::Bytes bytes{}; const std::uint8_t start[] = {'H', 'U', 'B', 'M', 0, 0x88, 0x10, 0x80}; std::copy(std::begin(start), std::end(start), bytes.begin());
        BackupMemory m(bytes); CHECK(m.formatted() && m.files().empty() && m.room() == 2048 - 16 - 18);
        const std::vector<std::uint8_t> small(10, 7), large(500, 9), huge(1600, 1);
        CHECK(m.write("FIRST FILE..", small) && m.write("SECOND FILE.", large) && m.files().size() == 2); CHECK(!m.write("THIRD FILE..", huge) && m.files().size() == 2);
        CHECK(m.write("FIRST FILE..", large)); for (const auto& f : m.files()) CHECK(f.intact && f.length == 500 && m.contents(f)[499] == 9);
        CHECK(!m.write("SECOND FILE.", huge)); const auto f = m.find("SECOND FILE."); CHECK(f && f->length == 500);
        m.bytes[std::size_t(f->at)] ^= 1; CHECK(!m.find("SECOND FILE.")->intact && m.find("FIRST FILE..")->intact); m.bytes[0] = 0; CHECK(!m.formatted() && !m.write("FIRST FILE..", small));
    }
    {   // Pixel styles: flat parts stay flat, sizes are right, staircases become finer, patterns become mixtures.
        const auto scaled = [](const DotImage& from, int n, PixelStyle style) { std::vector<Dot> to(std::size_t(from.width * n * from.height * n)); scale_dots(from.row(0), from.line(), from.width, from.height, n, style, to.data(), from.width * n); return to; };
        const Dot grey = dot_of(90, 90, 90), white = dot_of(255, 255, 255), black = dot_of(0, 0, 0); DotImage flat, box, stairs, board, noise;
        flat.resize(21, 13); for (int y = 0; y < 13; ++y) std::fill_n(flat.row(y), 21, grey); flat.extend();
        box.resize(24, 20); for (int y = 5; y < 15; ++y) std::fill_n(box.row(y) + 6, 12, white);          // nothing around it
        stairs.resize(24, 24); board.resize(16, 16); noise.resize(40, 33); unsigned seed = 1;
        for (int y = 0; y < 24; ++y) for (int x = 0; x < 24; ++x) stairs.row(y)[x] = x > y ? white : black;
        for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) board.row(y)[x] = (x + y) % 2 ? grey : black;
        for (int y = 0; y < 33; ++y) for (int x = 0; x < 40; ++x) { seed = seed * 1103515245 + 12345; const unsigned v = seed >> 16; noise.row(y)[x] = v % 5 ? dot_of(std::uint8_t(v % 4 * 80), std::uint8_t(v / 4 % 3 * 100), std::uint8_t(v % 7 * 30)) : 0; }
        stairs.extend(); board.extend();
        for (int style = 0; style < int(PixelStyle::count); ++style) for (int n = least_scale; n <= most_scale; ++n) {
            const auto how = PixelStyle(style); const bool soft_edges = how == PixelStyle::rounded || how == PixelStyle::painted;
            const auto even = scaled(flat, n, how); CHECK(std::all_of(even.begin(), even.end(), [&](Dot d) { return d == grey; }));
            const auto b = scaled(box, n, how); bool same = true, inside = true;
            for (int y = 0; y < 20 * n; ++y) for (int x = 0; x < 24 * n; ++x) { const Dot d = b[std::size_t(y * 24 * n + x)], was = box.row(y / n)[x / n]; same &= d == was; const int gx = x / n, gy = y / n; if (gx > 6 && gx < 17 && gy > 5 && gy < 14) inside &= d == white; if (gx < 5 || gx > 18 || gy < 4 || gy > 15) inside &= !d; }
            CHECK(inside && same != soft_edges);                     // a box keeps its corners, unless they are to be round
            const auto s = scaled(stairs, n, how); int differ = 0; for (int y = 0; y < 24 * n; ++y) for (int x = 0; x < 24 * n; ++x) differ += s[std::size_t(y * 24 * n + x)] != stairs.row(y / n)[x / n]; CHECK((differ > 0) == (how != PixelStyle::sharp));
            // No colour is multiplied by more than its alpha, whatever is thrown at it, and any part of a picture is scaled like the whole.
            const auto z = scaled(noise, n, how); CHECK(std::all_of(z.begin(), z.end(), [](Dot d) { const Dot a = (d >> 24) + 1; return (d & 255) <= a && (d >> 8 & 255) <= a && (d >> 16 & 255) <= a; }));
            LayerPainter painter; painter.choose(how, n); std::vector<std::uint8_t> one(std::size_t(40 * n * 33 * n * 3), 7), two = one;
            painter.draw(noise, 0, 0, 0, 0, {one.data(), 40 * n, 33 * n}); painter.draw(noise, -3, 5, 0, 0, {two.data(), 40 * n, 33 * n}); CHECK(one == two);
            const auto made = painter.counts.made; two.assign(two.size(), 7); painter.draw(noise, 0, 0, 0, 0, {two.data(), 40 * n, 33 * n}); CHECK(one == two && painter.counts.made == made);
            // Moved half out of the picture on every side: the rest stays where it belongs.
            for (const auto& [mx, my] : {std::pair{-17 * n - 1, -9 * n + 1}, {23 * n + 1, 20 * n - 1}, {-500, 0}, {0, 500}}) {
                std::vector<std::uint8_t> moved(one.size(), 7); painter.draw(noise, 0, 0, mx, my, {moved.data(), 40 * n, 33 * n}); bool right = true;
                for (int y = 0; y < 33 * n; ++y) for (int x = 0; x < 40 * n; ++x) { const int fx = x - mx, fy = y - my; const auto want = fx >= 0 && fy >= 0 && fx < 40 * n && fy < 33 * n ? one[std::size_t((fy * 40 * n + fx) * 3)] : 7; right &= moved[std::size_t((y * 40 * n + x) * 3)] == want; }
                CHECK(right);
            }
        }
        const auto mixed = scaled(board, 4, PixelStyle::painted); CHECK(std::count(mixed.begin(), mixed.end(), dot_of(45, 45, 45)) > 40 * 40);
        const auto cut = scaled(stairs, 4, PixelStyle::smooth_edges); const auto dot = [&](int x, int y) { return cut[std::size_t(y * 96 + x)]; };
        CHECK(dot(4 * 10 + 1, 4 * 10 + 2) == black && dot(4 * 10 + 3, 4 * 10) == white && dot(4 * 11, 4 * 10 + 3) == black);      // the corners at the step are cut
        const auto fine = scaled(stairs, 4, PixelStyle::clean_lines); CHECK(std::all_of(fine.begin(), fine.end(), [&](Dot d) { return d == black || d == white; }));
        DotImage hill; hill.resize(48, 16); for (int y = 0; y < 16; ++y) for (int x = 0; x < 48; ++x) hill.row(y)[x] = y >= 4 + x / 6 ? white : black;
        hill.extend(); const auto unevenness = [&](PixelStyle how) {      // how far the edge is from a straight line, in dots
            const auto h = scaled(hill, 4, how); double most = 0;
            for (int x = 48; x < 144; ++x) { double dark = 0; for (int y = 0; y < 64; ++y) dark += (255 - double(h[std::size_t(y * 192 + x)] & 255)) / 255 / 4; most = std::max(most, std::abs(dark - (4 - 0.5 + (x + 0.5) / 4 / 6))); } return most; };
        CHECK(unevenness(PixelStyle::long_slopes) < 0.05 && unevenness(PixelStyle::smooth_edges) > 0.3);
        // More squares than the store holds: old ones go, the result stays right.
        LayerPainter small_store; small_store.choose(PixelStyle::sharp, 2); DotImage many; many.resize(8 * 100, 8 * 150); for (int i = 0; i < 800 * 1200; ++i) many.row(i / 800)[i % 800] = solid | Dot(i);
        std::vector<std::uint8_t> all(std::size_t(1600 * 2400 * 3)); for (int k = 0; k < 2; ++k) small_store.draw(many, 0, 0, 0, 0, {all.data(), 1600, 2400}); bool right = true;
        for (int y = 0; y < 2400; ++y) for (int x = 0; x < 1600; ++x) { const int i = y / 2 * 800 + x / 2; const auto* d = &all[std::size_t((y * 1600 + x) * 3)]; right &= d[0] == (i & 255) && d[1] == (i >> 8 & 255) && d[2] == (i >> 16 & 255); } CHECK(right);
    }
    {   // "Smooth picture" of older builds becomes an internal resolution with smooth edges.
        const auto folder = std::filesystem::temp_directory_path() / "ed_old_smooth"; std::filesystem::create_directories(folder); Tuning tuning; ExtraSettings extra; const auto settings = all_settings(tuning, extra);
        CHECK(extra.internal_resolution == 1); extra.pixel_style = 0; std::ofstream(folder / "rules.txt") << "smooth_picture = 3 # as it was\n"; CHECK(read_rules_file(folder / "rules.txt", settings).empty() && extra.internal_resolution == 3 && extra.pixel_style == unsigned(PixelStyle::smooth_edges));
        std::ofstream(folder / "rules.txt") << "smooth_picture = 0\n"; CHECK(read_rules_file(folder / "rules.txt", settings).empty() && extra.internal_resolution == 1); std::ofstream(folder / "rules.txt") << "smooth_picture = 9\n"; CHECK(!read_rules_file(folder / "rules.txt", settings).empty());
        MenuChoices choices; std::ofstream(folder / "choices.txt") << "smooth_picture = 4\nmap_size = 2\n"; CHECK(choices.load(folder / "choices.txt") && choices.values.size() == 3 && choices.values["internal_resolution"] == 4 && choices.values["pixel_style"] == 2);
        std::ofstream(folder / "choices.txt") << "smooth_picture = 4\ninternal_resolution = 2\npixel_style = 1\n"; CHECK(choices.load(folder / "choices.txt") && choices.values.size() == 2 && choices.values["internal_resolution"] == 2 && choices.values["pixel_style"] == 1);
        std::filesystem::remove_all(folder);
    }
    {   // Quick saves: the names of the files, and the note beside each.
        CHECK(quick::state_file(1) == "quick.pcec" && quick::state_file(2) == "slot-02.pcec" && quick::note_file(12) == "slot-12.ppm");
        const auto path = std::filesystem::temp_directory_path() / "ed_note_test.ppm"; std::vector<std::uint8_t> dots(256 * 224 * 3, 80);
        for (int y = 0; y < 224; ++y) for (int x = 128; x < 256; ++x) dots[std::size_t((y * 256 + x) * 3)] = 200;
        quick::Note note{"Sea Cave", "23 Dec 18:45", 754, quick::shrink(dots, 256, 224)}; CHECK(quick::write_note(path, note));
        const auto back = quick::read_note(path); CHECK(back.place == note.place && back.when == note.when && back.minutes == 754 && back.picture.dots == note.picture.dots && back.picture.width == 128);
        CHECK(back.picture.dots[0] == 80 && back.picture.dots[127 * 3] == 200 && quick::shrink(dots, 100, 100).dots.empty());
        CHECK(quick::label(3, true, quick::Holds::usable, back) == " 3* Sea Cave" && quick::label(12, false, quick::Holds::nothing, {}) == "12  -");
        const auto lines = quick::lines(quick::Holds::usable, back); CHECK(lines.size() == 2 && lines[1] == "Played 12:34");
        std::filesystem::resize_file(path, 300); const auto cut = quick::read_note(path); CHECK(cut.place == note.place && !cut.picture.width);
        std::ofstream(path) << "nonsense"; CHECK(quick::read_note(path).place.empty()); std::filesystem::remove(path); CHECK(quick::read_note(path).place.empty());
        struct Shown { unsigned width = 256, height = 224; std::vector<std::uint8_t> rgb = std::vector<std::uint8_t>(256 * 224 * 3, 255); } shown;
        for (const int width : {256, 398, 536}) { std::vector<std::uint8_t> screen(std::size_t(width * 224 * 3), 40); quick::draw_strip(screen, width, 224, [&](int i) { return i <= 0 ? &shown : nullptr; }); CHECK(screen[0] == 40 && screen[std::size_t((200 * width + width / 2) * 3)] == 255 && screen[std::size_t((200 * width + width - 5) * 3)] == 10); }
    }
    {   // Colours: the original look changes nothing, greys stay grey, and helped colours are further apart.
        const Look& plain = built_in_look(original_colours); int same = 0;
        for (int i = 0; i < 4096; ++i) { const Colour3 c{std::uint8_t((i >> 8) * 17), std::uint8_t((i >> 4 & 15) * 17), std::uint8_t((i & 15) * 17)}; same += apply_look(plain, c) == c && help_colours(ColourHelp::off, c) == c; }
        CHECK(same == 4096);
        for (unsigned n = 1; n <= 3; ++n) for (int v = 0; v < 256; v += 15) { const auto grey = std::uint8_t(v); for (const auto c : help_colours(ColourHelp(n), {grey, grey, grey})) CHECK(std::abs(int(c) - v) <= 3); }
        const auto red = help_colours(ColourHelp::green_weak, {200, 60, 40}), green = help_colours(ColourHelp::green_weak, {110, 120, 40}); CHECK(std::abs(red[2] - green[2]) > 30);
        CHECK(apply_look(built_in_look(warm), {128, 128, 128})[2] < 120); CHECK(apply_look(built_in_look(vivid), {200, 100, 100})[0] > 200);
        std::istringstream good("# mine\n[Old film]\nsaturation = 0\ncurve = 10 128 240\n[Swapped]\r\nred = 0 0 100\nblue = 100 0 0  # the other way round\n"); std::vector<Look> looks; CHECK(read_looks(good, looks).empty() && looks.size() == 2);
        CHECK((apply_look(looks[1], {10, 20, 30}) == Colour3{30, 20, 10})); const auto film = apply_look(looks[0], {0, 0, 0}); CHECK(film[0] == 10 && film[0] == film[2]);
        for (auto bad : {"red = 1 2 3", "[x]\nred = 1 2", "[x]\ngamma = 0", "[x]\nblack = 1", "[]", "[x]\ncurve = 5 x"}) { std::istringstream in(bad); std::vector<Look> none; CHECK(!read_looks(in, none).empty()); }
        CHECK(look_number("Old film") == look_number("Old film") && look_number("Old film") >= 100 && look_number("Old film") <= last_look_number);
        std::vector<std::uint8_t> dots, painted; for (int i = 0; i < 5000 * 3; ++i) dots.push_back(std::uint8_t(i * 31 >> 3)); painted.resize(dots.size());
        Colours all; all.choose(built_in_look(soft), ColourHelp::red_weak); all.paint(dots.data(), painted.data(), 5000); bool right = true;
        for (std::size_t i = 0; i < dots.size(); i += 3) { const auto c = help_colours(ColourHelp::red_weak, apply_look(built_in_look(soft), {dots[i], dots[i + 1], dots[i + 2]})); right &= std::equal(c.begin(), c.end(), painted.begin() + std::ptrdiff_t(i)); }
        CHECK(right);
    }
    {   // Flashes: short ones stay faint, fades and darkness pass, a steady bright picture arrives.
        FlashLimiter f; CHECK(f.next(60) == 256); int most = 0;
        for (int i = 0; i < 60; ++i) { const int b = i / 3 % 2 ? 255 : 60; most = std::max(most, b * f.next(b) / 256); } CHECK(most < 85);
        FlashLimiter fade; bool whole = true; for (int i = 0; i <= 16; ++i) whole &= fade.next(i * 7) == 256; for (int i = 16; i >= 0; --i) whole &= fade.next(i * 7) == 256; CHECK(whole);
        FlashLimiter cut; cut.next(0); int n = 0; while (cut.next(200) < 256) ++n; CHECK(n > 20 && n < 30); CHECK(cut.next(10) == 256);
        const std::uint8_t red[] = {255, 0, 0}, white[] = {255, 255, 255}; CHECK(FlashLimiter::brightness(red, 1) == 127 && FlashLimiter::brightness(white, 1) == 255);
    }
    {   // Statistics.
        Watcher w; Glance g; w.look(g); g.playing = true; g.minutes = 12; g.gold = 500; g.x = 10; w.look(g); CHECK(w.so_far.earned == 0 && w.so_far.steps == 0);
        g.x = 11; w.look(g); w.look(g); g.x = 40; w.look(g); CHECK(w.so_far.steps == 1);                                  // the jump is a door
        g.fighting = true; g.enemies[0] = g.enemies[1] = true; w.look(g); g.down[0] = true; w.look(g); w.look(g); g.down[1] = true; w.look(g); g.outcome = 1; w.look(g); w.look(g);
        g.fighting = false; g.outcome = 0; g.gold = 620; w.look(g); CHECK(w.so_far.won == 1 && w.so_far.defeated == 2 && w.so_far.earned == 120);
        g.gold = 600; ++g.saves; g.minutes = 13; w.look(g); CHECK(w.so_far.spent == 20 && w.so_far.saves == 1);
        g.minutes = 300; g.gold = 90000; w.look(g); CHECK(w.so_far.earned == 120);                                          // another game was loaded
        w.forget(); g.gold = 1; w.look(g); CHECK(w.so_far.spent == 20);
        g.fighting = true; w.look(g); g.outcome = 2; w.look(g); g.fighting = false; g.outcome = 0; g.gold = 9; w.look(g); CHECK(w.so_far.lost == 1 && w.so_far.earned == 120);
        const auto path = std::filesystem::temp_directory_path() / "ed_stats_test.txt"; CHECK(w.so_far.save(path)); Statistics back; CHECK(back.load(path) && back == w.so_far); CHECK(back.lines().size() == 9);
        std::ofstream(path) << "steps = x\nbattles_won = 7\nnonsense\n"; CHECK(back.load(path) && back.won == 7 && back.steps == 0); std::filesystem::remove(path); CHECK(!back.load(path)); CHECK(clock_text(3723) == "1:02:03");
    }
    {   // The field guide: exits, chests and enemies out of event scripts, along every way they could go.
        std::vector<std::uint8_t> code(0x400); std::map<int, std::uint8_t> memory; int end = 0x100;
        const auto word = [&](int at, int v) { code[std::size_t(at)] = std::uint8_t(v); code[std::size_t(at + 1)] = std::uint8_t(v >> 8); };
        const auto script = [&](std::initializer_list<int> bytes) { const int at = end; for (const int b : bytes) code[std::size_t(end++)] = std::uint8_t(b); return at; };
        const auto table = [&](std::initializer_list<std::pair<int, int>> entries) { const int at = end; for (const auto& [id, to] : entries) { code[std::size_t(end)] = std::uint8_t(id); word(end + 1, to); end += 3; } ++end; return at; };
        // if (leader_at(5, 6) and flag 9) to area 4, room 20; if (on row 30 from 2, 4 wide or x > 99) to room 7
        const int step = script({0x03, 5, 6, 0xAC, 9, 0xE7, 0xB3, 10, 0xC4, 0xD5, 1, 0xCE, 20, 0xD5, 2, 0x02,  0x05, 30, 0, 2, 0, 4, 0xD8, 0, 0xCE, 99, 0xEF, 0xE8, 0xB3, 6, 0xC7, 0xD5, 2, 0x02, 0xB0});
        const int place = script({0xCF, 40, 1, 0xDD, 1, 0xE0, 0xCE, 50, 0xDD, 2, 0xE0, 0xCE, 21, 0xD5, 3, 0xE0, 0xB0}), look = script({0xAC, 17, 0xB3, 3, 0xB0, 0xCE, 69, 0xD5, 4, 0xE0, 0xA4, 17, 0xB0});
        const int foe = script({0xCE, 44, 0xD5, 5, 0xE0, 0x81, 88, 60, 29, 100, 0, 132, 3, 44, 1, 0x82, 31, 31, 31, 31, 0xCE, 112, 0xDD, 6, 0xE0, 0xC9, 0xDD, 7, 0xE0, 0xB0});
        const int room = table({{0x01, step}, {0x27, step}}), chest = table({{0x28, place}, {0x2A, look}}), enemy = table({{0x39, foe}});
        word(2 * 20, 0x80); word(0x80, room); word(0x82, chest); word(2 * 0x12, 0x90); word(0x90, enemy);
        const guide::ScriptReader reader({[&](int at) { return at >= 0 && at < 0x400 ? code[std::size_t(at)] : std::uint8_t(0); }, [&](int at) { return memory[at]; },
            [](int n, bool wide) { constexpr int bytes[] = {0, 0x263A, 0x263B, 0x3238, 0x3261, 0x322F}, words[] = {0x2068, 0x3231, 0x3233, 0, 0, 0, 0x3487, 0x3489}; return wide ? words[n] : bytes[n]; }, 0});
        memory[0x263A] = 3; memory[0x263B] = 20;
        auto ways = reader.exits(20); CHECK(ways.size() == 2);       // the flag isn't set: only the second, in two places
        for (const auto& w : ways) CHECK(w.area == 3 && w.room == 7);
        CHECK(ways.size() == 2 && ways[1].places == std::vector<guide::Area>({{2, 30, 4, 1}}) && ways[0].places[0].x == 100);
        memory[0xECF4 + 1] = 2; ways = reader.exits(20); CHECK(ways.size() == 3 && std::any_of(ways.begin(), ways.end(), [](const auto& w) { return w.area == 4 && w.room == 20 && w.places == std::vector<guide::Area>({{5, 6, 1, 1}}); }));
        auto boxes = reader.chests(20); CHECK(boxes.size() == 1 && boxes[0].x == 296 && boxes[0].y == 50 && boxes[0].item == 69 && !boxes[0].open);
        memory[0xECF4 + 2] = 2; CHECK(reader.chests(20)[0].open && reader.chests(21).empty() && reader.exits(21).empty());
        const auto foes = reader.enemies(); CHECK(foes.size() == 1 && foes[0].type == 44 && foes[0].hp == 300 && foes[0].defense == 900 && foes[0].exp == 112 && foes[0].gold == 9);

        guide::Notebook n; CHECK(n.see(3, 20, 2, 1, 5, -3, 37, 9) && !n.see(3, 20, 2, 1, 8, 0, 20, 4)); auto& r = n.rooms.at({3, 20}); r.name = "Town of Trees";
        CHECK(r.width == 8 && r.height == 4 && r.look(1, 0) && !r.look(0, 0) && r.look(7, 2) && !r.look(7, 3) && !r.look(8, 0) && !r.look(-1, 0));
        n.enemies[44] = {"Dark Knight", 3, 2, foes[0]}; std::stringstream file; n.write(file); file << "room 3 zz\nenemy\nroom 1 2 4 4 abc short\nroom 1 2 4 4 ff0f\r\nnonsense\n";
        guide::Notebook back; back.read(file); CHECK(back.rooms.size() == 2 && back.rooms.at({3, 20}).seen == r.seen && back.rooms.at({3, 20}).name == "Town of Trees" && back.rooms.at({1, 2}).name.empty() && !back.rooms.at({1, 2}).look(0, 2));
        CHECK(back.enemies.size() == 1 && back.enemies.at(44).name == "Dark Knight" && back.enemies.at(44).beaten == 2 && back.enemies.at(44).numbers.defense == 900);
        {   // where they were met: old files have nothing about it
            CHECK(back.enemies.at(44).places.empty() && guide::met_at(back.enemies.at(44)).empty() && guide::met_somewhere(back.enemies.at(44)) == 3);
            auto e = back.enemies.at(44); e.met = 9; e.places[{3, 20}] = {2, "Deep Cave"}; e.places[{3, 21}] = {3, "Deep Cave"}; e.places[{4, 20}] = {1, ""};
            guide::Notebook w, r; w.enemies[44] = e; std::stringstream all; w.write(all); all << "met 2c 3 14\nmet 0 1 1 1 x\nmet 99 1 1 4 Nowhere\nmet 2c 1ff 1 4 x\nlater 1 2\n"; r.read(all);
            CHECK(r.enemies.size() == 1 && r.enemies.at(44).places.size() == 3 && r.enemies.at(44).places.at({3, 21}).name == "Deep Cave");
            const auto at = guide::met_at(r.enemies.at(44)); CHECK(at.size() == 2 && at[0].name == "Deep Cave" && at[0].times == 5 && at[0].room == 21 && at[1].times == 1); CHECK(guide::met_somewhere(r.enemies.at(44)) == 3);
        }
        const auto lines = guide::enemy_lines(back.enemies.at(44)); CHECK(lines[0] == "HP           300"); for (const auto& l : lines) CHECK(l.size() <= 16);
    }
    {   // languages that somebody adds
        using namespace translation; const auto none = [](std::uint8_t c) { return c == 0x85 ? std::string("ea") : std::string("\x85r"); };
        const std::string line = std::string("\x15\x82") + "\x13\x01" + "\x14\x0D" + "{D'you h\x86?}^\x18\x89\x8D\x8D\x83 >_[1]\x12";
        CHECK(readable(line, none) == "{c2}{name 1}{/c}\n\u201cD\u2019you hear?\u201d\u2026{window 9 13 13 3} {>}\u2014<1>{wait}");
        Pack same; same.read("msgid \"x\"\nmsgstr \"" "{c2}{name 1}{/c}\\n\u201cD\u2019you hear?\u201d\u2026{window 9 13 13 3} {>}\u2014<1>{wait}\"\n");
        CHECK(same.problems.empty() && same.letters.empty() && same.find("x")); if (same.find("x")) CHECK(readable(*same.find("x"), none) == readable(line, none));       // and back

        const std::string file = "# note\nmsgid \"\"\nmsgstr \"Language: de\\n\"\n\nmsgctxt \"story\"\nmsgid \"\"\n\"Who\\n\"\n\"are you?\"\nmsgstr \"\"\n\"Wer bist\\n\"\n\"d\u00fc \\\"da\\\"?\"\r\n\n#, fuzzy\nmsgid \"a\"\nmsgstr \"b\"\n\n"
            "msgid \"c\"\nmsgstr \"\"\n\nmsgid \"d\"\nmsgstr \"{nonsense}\"\n\nmsgid \"e\"\nmsgstr \"\u6f22\"\n\nmsgctxt \"port\"\nmsgid \"Heals # HP, # times\"\nmsgstr \"\u6f22 # / #\"\n\nmsgid \"open\nmsgstr \"x\"\n";
        Pack p; p.read(file); CHECK(p.letters == std::vector<char32_t>{U'\u00fc'}); CHECK(p.texts == 6 && p.translated == 2); CHECK(p.problems.size() == 3);
        const auto* w = p.find("Who\nare you?"); CHECK(w && *w == std::string(own_letters) + "Wer bist\rd\x80 {da}?" && p.utf8(*w) == "Wer bistd\u00fc \u201cda\u201d?"); CHECK(!p.find("a") && !p.find("d") && !p.find("Heals # HP, # times"));
        CHECK(p.words("Heals 50 HP, 2 times") == "\u6f22 50 / 2" && !p.words("Heals HP"));
        // what is shared has only a number for the English
        Pack q; q.read("msgid \"" + code_of("Who\nare you?") + "\"\nmsgstr \"Wer?\"\n"); CHECK(q.find("Who\nare you?") && !q.find("Who"));
        const Entry e{"story", "a \"b\"\nc", "d\\", {"#. note"}, 0, false}; std::vector<Problem> wrong; const auto again = read_po(write_po(e), wrong); CHECK(again.size() == 1 && wrong.empty() && again[0].id == e.id && again[0].text == e.text && again[0].context == e.context);
        // long lines share letter groups
        std::string lang; for (int i = 0; i < 60; ++i) lang += "G\u00e4nse und "; Pack r; r.read("msgid \"l\"\nmsgstr \"" + lang.substr(0, 390) + "\"\n"); CHECK(r.problems.empty() && !r.groups.empty() && r.find("l") && r.find("l")->size() <= 250);
        if (const auto* l = r.find("l")) { std::string all; for (const char c : l->substr(2)) { const auto n = std::uint8_t(c); if (n < 0x80 || n - 0x80u < r.letters.size()) all += c; else all += r.groups[n - 0x80u - r.letters.size()]; } CHECK(r.utf8(own_letters + all) == lang.substr(0, 390)); }
        // every letter fits into its place
        const auto box = [](char c) { Shape s; s.width = 6; const bool tall = c < 'a' || c == 'i' || c == 'j' || c == 'd' || c == 'l' || c == 't' || c == 'h'; for (std::size_t i = tall ? 1 : 4; i < 10; ++i) s.rows[i] = 0xF8; return s; };
        for (char32_t c = 0xA1; c < 0x2200; ++c) if (const auto s = shape_of(c, box)) { CHECK(s->width >= 2 && s->width <= 9); int dots = 0; for (const auto row : s->rows) { dots |= row; CHECK(!(row & (0xFF >> std::min(s->width, 8)))); } CHECK(dots); }
        // subtitles: two lines, never too wide
        int less = 0; const auto six = [](int c) { return c == '\r' ? 0 : 6; }; const auto two = subtitle_lines(std::string(30, 'a') + " " + std::string(30, 'b'), six, less); CHECK(two == std::string(30, 'a') + "\r" + std::string(30, 'b') && !less);
        CHECK(subtitle_lines("a\rb", six, less) == "a\rb"); const auto cut = subtitle_lines(std::string(90, 'a'), six, less); CHECK(cut.size() == 41);
    }
    {   // The maps while walking: only floor that can be reached counts, trees are left out, and the book comes back from its file as it was.
        using namespace ed::atlas; Plan p; p.width = 40; p.height = 12; p.floor.assign(480, false); const auto set = [&](int x, int y, bool on) { p.floor[std::size_t(y * p.width + x)] = on; };
        for (int y = 1; y < 11; ++y) { for (int x = 1; x < 20; ++x) set(x, y, true); for (int x = 24; x < 39; ++x) set(x, y, true); }
        set(5, 5, false); set(5, 6, false); for (int y = 3; y < 8; ++y) for (int x = 10; x < 15; ++x) set(x, y, false);
        keep_reachable(p, {{2, 2}, {-3, 90}}); CHECK(p.walkable(19, 10) && !p.walkable(24, 5) && !p.walkable(-1, 0) && !p.walkable(40, 0));
        fill_specks(p, 6); CHECK(p.walkable(5, 5) && p.walkable(5, 6) && !p.walkable(12, 5) && !p.walkable(0, 0));
        p.chests = {{3, 4, true}, {7, 8, false}}; p.ways = {{1, 5, 13, 31}}; Book b, back; b.plans[{13, 30}] = p; b.plans[{2, 1}] = Plan{4, 4, std::vector<bool>(16, true), {}, {}};
        std::stringstream file; b.write(file); back.read(file); CHECK(back.plans == b.plans);
        std::stringstream odd("plan 1 2 9999999 9999999 f*99999999999\nchest 1\nplan\nway x\nplan 3 1 8 4 f*4,\n"); Book c; c.read(odd); for (const auto& [at, q] : c.plans) CHECK(q.floor.size() == std::size_t(q.width * q.height));
    }
    {   // Your own notes: the file can be changed by hand, and what isn't understood stays in it.
        using namespace ed::notes; std::stringstream file("\xEF\xBB\xBF# mine\r\nnote 0d 1f 34 20 chest | Old Fort | Behind | the wall\r\nnote 0d 1f 10 5 danger  no bars \nnote 0d 1f 99999 5 star far away\n\nnote zz\nnote 2 14 3 4 rocket | x |\nsomething new 1 2 3\nnote 2 14 1 2 shop\n");
        Book b; b.read(file); auto all = b.all(); CHECK(all.size() == 4); if (all.size() != 4) return 1;
        const auto* n = b.find(b.nearest(13, 31, 35, 21, 1)); CHECK(n && n->sign == Sign::chest && n->place == "Old Fort" && n->words == "Behind | the wall");
        CHECK(b.find(all[0])->sign == Sign::shop && b.find(all[0])->words.empty() && b.find(all[1])->other_sign == "rocket" && b.find(all[1])->sign == Sign::question && b.find(all[2])->words == "no bars");
        CHECK(b.nearest(13, 31, 35, 24, 1) < 0 && b.nearest(13, 30, 35, 21, 1) < 0 && b.in(13, 31).size() == 2 && !b.find(-1) && !b.find(0) && !b.find(999));
        const int before = b.changes, fresh = b.put({1, 2, 3, 4, Sign::star, " two\nlines ", "A|B", ""}); CHECK(b.changes > before && b.find(fresh)->words == "twolines" && b.find(fresh)->place == "A/B");
        auto other = *b.find(fresh); other.words = "later"; CHECK(b.put(other, fresh) == fresh && b.find(fresh)->words == "later"); b.remove(all[2]);
        std::stringstream out; b.write(out); const auto text = out.str(); for (const char* kept : {"# mine\n", "note 0d 1f 99999 5 star far away\n", "note zz\n", "something new 1 2 3\n", "rocket | x | \n", "note d 1f 34 20 chest | Old Fort | Behind | the wall\n"}) CHECK(text.find(kept) != text.npos);
        CHECK(text.find("no bars") == text.npos && text.find('\r') == text.npos); std::stringstream again(text), twice; Book c; c.read(again); c.write(twice); CHECK(twice.str() == text && c.all().size() == 4);
        Book none; std::stringstream empty; none.put({1, 2, 3, 4, Sign::door, "Locked", "", ""}); none.write(empty); CHECK(empty.str().starts_with("# ") && empty.str().ends_with("note 1 2 3 4 door |  | Locked\n"));
        std::string s = "a\u00fc"; add_letters(s, "b\n\u6f22c", 4); CHECK(s == "a\u00fcb\u6f22"); drop_letter(s); drop_letter(s); CHECK(s == "a\u00fc"); drop_letter(s); drop_letter(s); drop_letter(s); CHECK(s.empty());
        ed::NoteDraft d; d.open({1, 2, 3, 4, Sign::question, phrases[0].words, "", ""}, -1); d.choose_words(3); CHECK(d.note.words == phrases[3].words && d.note.sign == Sign::chest); d.choose_sign(0); d.choose_words(1); CHECK(d.note.sign == Sign::star);
        d.write("Mine"); CHECK(d.words().back() == "Mine" && d.chosen_words() == int(d.words().size()) - 1); d.next_words(1); CHECK(d.note.words == phrases[0].words && d.words().back() == "Mine"); d.next_words(-2); CHECK(d.note.words.empty() && d.lines().size() == 2);
        for (std::size_t i = 0; i < phrases.size(); ++i) { std::string whole; add_letters(whole, phrases[i].words); CHECK(whole == phrases[i].words && phrase_number(whole) == i); }
        ed::atlas::Layer l(40, 40); for (int i = 0; i < 7; ++i) ed::atlas::draw_note(l, i * 9 - 5, i * 8 - 3, 2, Sign(i), i & 1); ed::atlas::draw_cursor(l, 1, 39, 3);       // over the edges, too
    }
    {   // The next goal: the step after the last one done, though some were left out; and areas of nonsense lead nowhere, quietly.
        const auto all = ed::goal::all_steps(); std::set<int> noted; const auto now = [&] { return ed::goal::step_now(all, [&](int f) { return noted.contains(f); }); };
        CHECK(now() == std::optional<std::size_t>(0)); CHECK(all.back().until[0] < 0);
        std::set<int> once; for (const auto& s : all) for (const int f : s.until) if (f >= 0) CHECK(once.insert(f).second);
        noted.insert(all[10].until[0]); CHECK(now() == std::optional<std::size_t>(11)); noted.insert(all[3].until[0]); CHECK(now() == std::optional<std::size_t>(11));
        noted.insert(all[all.size() - 2].until[0]); CHECK(now() == std::optional<std::size_t>(all.size() - 1));
        ed::goal::World w; unsigned seed = 7; const auto random = [&] { seed = seed * 1103515245 + 12345; return std::uint8_t(seed >> 16); };
        for (int a = 3; a < 8; ++a) { std::vector<std::uint8_t> d(ed::goal::World::area_size); for (auto& b : d) b = random(); d[9] = 1; d[10] = 0; d[11] = 16; CHECK(!ed::goal::World::is_area(std::vector<std::uint8_t>(100))); w.add(a, d); }
        for (std::size_t i = 0; i < 8; ++i) (void)w.route({3 + int(i % 5), 0x13 + int(i)}, all[i], [&](int) { return random(); }, [&](int n, bool) { return 0x2000 + n * 16; });
    }
    {   // The jukebox: what follows a song, and the player's own names for them.
        using P = Playlist::Pool; const P pool{2, 3, 5, 9}; Playlist list(1); const auto after = [&](int now, AfterSong what) { return list.after(now, pool, what).value_or(-1); };
        CHECK(after(3, AfterSong::stop) == -1 && after(3, AfterSong::next) == 5 && after(4, AfterSong::next) == 5 && after(9, AfterSong::next) == -1 && after(9, AfterSong::repeat_all) == 2 && after(7, AfterSong::repeat_one) == 7);
        CHECK(list.skip(9, 1, pool, AfterSong::stop) == 2 && list.skip(2, -1, pool, AfterSong::next) == 9 && list.skip(5, -1, pool, AfterSong::next) == 3 && !list.skip(1, 1, {}, AfterSong::shuffle) && !list.after(1, {}, AfterSong::repeat_all));
        for (unsigned seed = 0; seed < 50; ++seed) { Playlist s(seed); int now = 5; s.started(now); for (int round = 0; round < 3; ++round) { std::multiset<int> heard; if (!round) heard.insert(now); while (heard.size() < pool.size()) { const int then = *s.after(now, pool, AfterSong::shuffle); CHECK(then != now); s.started(now = then); heard.insert(now); } CHECK(std::set<int>(heard.begin(), heard.end()).size() == pool.size()); } }
        Playlist s(3); s.started(2); s.started(9); s.started(3); int back = *s.skip(3, -1, pool, AfterSong::shuffle); CHECK(back == 9); s.started(back); back = *s.skip(9, -1, pool, AfterSong::shuffle); CHECK(back == 2); CHECK(Playlist(1).after(4, {4}, AfterSong::shuffle) == 4);
        const auto folder = std::filesystem::temp_directory_path() / "emerald-horn-songs"; std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
        SongNotes notes; notes.load(folder); CHECK(notes.of("track 05").name.empty() && notes.rename("track 05", " The sea\n= mine ") && notes.mark("chip 00ab", true) && notes.mark("track 07", true) && notes.mark("track 07", false));
        CHECK(notes.number("chip 00ab") == 1 && notes.number("chip 00cd") == 2 && notes.number("chip 00ab") == 1); notes.heard("track 05", "Here; there"); notes.heard("track 05", "Battles"); notes.heard("track 05", "Battles"); notes.heard("chip 00ab", "Battles");
        SongNotes again; again.load(folder); CHECK(again.of("track 05").name == "The sea = mine" && !again.of("track 05").favourite && again.of("chip 00ab").favourite && !again.of("track 07").favourite && again.number("chip 00cd") == 2);
        CHECK(again.places("track 05") == (std::vector<std::string>{"Here, there", "Battles"}) && again.places("chip 00ab").size() == 1 && again.places("x").empty());
        std::ofstream(folder / SongNotes::names_file) << "\xEF\xBB\xBF* Track 5 = By hand\r\n\n# no\n=\n*\ntrack 12\n"; again.load(folder); CHECK(again.of("track 05").name == "By hand" && again.of("track 05").favourite && again.of("track 12").name.empty());
        std::string wide; for (int i = 0; i < 40; ++i) wide += "\xC3\xA9"; CHECK(SongNotes::tidy(wide).size() == 60 && SongNotes::tidy("a" + wide).size() == 59); std::filesystem::remove_all(folder);
    }
    {   // The conversation log: sentences go on over the game's line ends, names and answers are found, and the file comes back as it was.
        using namespace ed::talk; const auto tell = [](LineMaker& m, std::string_view t) { for (const char c : t) if (c == '|') m.line_ends(); else if (c == '{') m.colour(2); else if (c == '}') m.colour(1); else if (c == '#') m.answer_begins(); else m.letter(c == '@' ? 0 : char32_t(c)); return m.finish(); };
        const auto line = [&](std::string_view t) { LineMaker m; return tell(m, t); };
        auto l = line("{Old Man}|@Are you|going  there?|No, {Tom}!"); CHECK(l.speaker == "Old Man" && l.text == "Are you going there? No, Tom!" && l.answers.empty());
        l = line("{Tom} and I|leave."); CHECK(l.speaker.empty() && l.text == "Tom and I leave."); l = line("{Remedy}|"); CHECK(l.speaker.empty() && l.text == "Remedy"); CHECK(line("@ |  |").empty());
        l = line("First Prize|30 coins|A hat."); CHECK(l.text == "First Prize\n30 coins\nA hat."); l = line("{A}|{B}|c"); CHECK(l.speaker == "A" && l.text == "B c");
        l = line("Well?|#@1:@Yes, I|#@2:@No@/|Think!"); CHECK(l.text == "Well? Think!" && l.answers == (std::vector<std::string>{"Yes, I", "No"}) && l.chosen == -1); CHECK(line("a|#|#@|").answers.empty());
        LineMaker j(false); j.letter(U'\u79c1'); j.letter(U'\u306e'); j.line_ends(); j.letter(U'\u540d'); CHECK(j.finish().text == "\u79c1\u306e\u540d");
        const Line hello{Line::said, "Tom", "Hello.\nYou", {}, -1}, ask{Line::said, "", "- Go?", {"Yes", "No\nno"}, -1}, half{Line::subtitle, "", "It was long", {}, -1}, rest{Line::subtitle, "", "ago.", {}, -1};
        Log log; CHECK(log.empty()); log.say(hello, "Town", false); log.say(hello, "Town", false); log.say({}, "Town", true); log.say({Line::said, "", "Town", {}, -1}, "Town", true); CHECK(log.moment() == 2); log.say(ask, "Town", false); const auto then = log.moment(); log.answer(2); log.answer(1);
        CHECK(log.lines().back().chosen == 1 && log.lines()[0].kind == Line::place && log.lines()[0].text == "Town"); log.say(half, "Cave", true); log.say(rest, "Cave", false); log.say(rest, "Cave", false); CHECK(log.lines().size() == 5 && log.lines().back().text == "It was long ago.");
        std::stringstream file; log.write(file); Log back; back.read(file); CHECK(back.lines() == log.lines()); std::stringstream twice; back.write(twice); CHECK(twice.str() == file.str());
        Log shop; const Line which{Line::said, "", "Which?", {}, -1}; shop.say(which, "", false); shop.say(ask, "", false); shop.say(which, "", false); shop.answer(1); CHECK(shop.lines().size() == 3 && shop.lines().back().chosen < 0); shop.say(which, "", true); CHECK(shop.lines().size() == 5);
        // back in time: gone is what came later, and the question is open again
        log.back_to(then); CHECK(log.moment() == then && log.lines().size() == 3); log.answer(1); CHECK(log.lines().back().chosen == 0);
        log.happened("Save loaded"); log.happened("New game"); CHECK(log.lines().size() == 4 && log.lines().back().text == "New game"); log.answer(2); log.say(hello, "Hut", false); CHECK(log.lines()[4].text == "Hut" && log.lines()[2].chosen == 0); log.back_to(0); CHECK(log.empty()); log.back_to(99); log.answer(3);
        for (int i = 0; i < 700; ++i) log.say({Line::said, "", std::to_string(i) + std::string(3000, 'x'), {}, -1}, "", false); CHECK(log.lines().size() == Log::most && log.moment() == 701 && log.lines().back().text.size() == Log::longest); log.back_to(1); CHECK(log.empty());
        std::stringstream odd("\xEF\xBB\xBF> no\n\tx\n[a\n[]\n==\r\n\n~ \xE3\n> a\n--\n[x] y\r\n> 1\n> 2\n\tz\n"); Log c; c.read(odd); CHECK(c.lines().back().answers == (std::vector<std::string>{"1", "2\nz"}) && c.lines().back().speaker == "x"); std::stringstream none; c.write(none);
    }
    {   // Undo: one line's values are one step, until the player moves; a whole set is one step; what ends where it began is none.
        Undo u; const auto one = [&](const char* what, long from, long to) { u.begin(what); u.note(what, from, to); u.end(); }; CHECK(!u.last() && !u.take());
        one("a", 0, 1); one("a", 1, 2); CHECK(u.last()->changes[0].before == 0 && u.last()->changes[0].after == 2); one("b", 5, 6); one("a", 2, 3); u.moved(); one("a", 3, 4);
        CHECK(u.take()->changes[0].before == 3 && u.take()->changes[0].before == 2 && u.take()->what == "b" && u.take()->changes[0].before == 0 && !u.take());
        one("a", 0, 1); one("a", 1, 0); CHECK(!u.last()); one("a", 0, 1); u.moved(); one("a", 1, 0); CHECK(u.last()->changes[0].before == 1);
        u.begin("Yes"); u.rename("all"); u.note("a", 0, 4); u.note("b", 1, 1); u.note("c", 1, 2); u.note("a", 4, 5); u.end(); CHECK(u.last()->what == "all" && u.last()->changes.size() == 2 && u.last()->changes[0].before == 0 && u.last()->changes[0].after == 5);
        u.begin("undo"); u.cancel(); u.note("a", 5, 0); u.end(); CHECK(u.take()->what == "all"); u.note("a", 1, 2); u.end(); CHECK(u.take()->changes[0].before == 1 && u.take()->changes[0].before == 0 && !u.last());
        for (int i = 0; i < 500; ++i) { u.moved(); one("a", i, i + 1); } int steps = 0; while (u.take()) ++steps; CHECK(steps == 200);
        // The recommended extras are values that the menu offers, once each, and none of them is about fights, rewards or chance.
        Tuning tuning; ExtraSettings extra; const auto all = all_settings(tuning, extra); std::set<std::string> once;
        for (const auto& r : recommended_extras) {
            const auto s = std::find_if(all.begin(), all.end(), [&](const auto& x) { return std::string_view(x.name) == r.name; }); CHECK(s != all.end() && once.insert(r.name).second); if (s == all.end()) continue;
            CHECK(std::any_of(s->choices.begin(), s->choices.end(), [&](const auto& c) { return c.second == r.value; })); const std::string_view section = s->section; CHECK(section == "Video" || section == "Game");
            CHECK(!still_to_do(r, long(r.value)) && still_to_do(r, long(r.value) - 1)); for (const char* no : {"encounter_percent", "walk_speed_percent", "guide_map", "debug_menu"}) CHECK(r.name != std::string_view(no));
        }
        CHECK(!still_to_do({"x", 3, true}, 4) && still_to_do({"x", 3}, 4));
        for (const auto& s : all) if (changes_the_look(s.name)) CHECK(std::string_view(s.section) == "Video"); CHECK(changes_the_look("shader") && !changes_the_look("less_flashing") && !changes_the_look("smooth_motion"));
    }
    {   // The story so far: every step of the main story has its words, and nothing is told that the game hasn't noted.
        using recap::Happening; const auto all = recap::everything(); const auto steps = goal::all_steps(); std::set<int> noted; const auto told = [&] { return recap::so_far([&](int f) { return noted.contains(f); }); };
        const auto has = [&](const std::string& words) { for (const auto& c : told()) for (const char* l : c.lines) if (words == l) return true; return false; }; const auto text_of = [&](int f) { for (const auto& h : all) if (h.kind != Happening::chapter && h.note == f) return std::string(h.text); return std::string(); };
        CHECK(told().empty() && all[0].kind == Happening::chapter); std::set<std::string> once; std::set<int> flags;
        for (std::size_t i = 0; i < all.size(); ++i) { const std::string t = all[i].text; CHECK(once.insert(t).second && t.size() > 8 && t.size() <= 240 && t.find_first_of("0123456789#") == t.npos); for (const char c : t) CHECK(c >= 32 && c < 127);
            if (all[i].kind != Happening::chapter) CHECK(t.back() == '.' && flags.insert(all[i].note).second); else CHECK(i + 1 < all.size() && all[i + 1].kind != Happening::chapter); }
        std::size_t lines = 0; std::string title; for (const auto& s : steps) {              // step by step through the whole story
            if (s.until[0] < 0 || s.until[0] >= guide::flag_number(2, 0) || std::set{216, 217, 152, 153}.contains(s.until[0])) continue;      // who only comes and goes, or is chased, is not told
            const auto words = text_of(s.until[0]); CHECK(!words.empty()); noted.insert(s.until[0]); const auto now = told(); CHECK(!now.empty()); if (s.until[0] != 68) CHECK(has(words));      // 68 comes only after 22, when everybody leaves the village
            std::size_t n = 0; for (const auto& c : now) { CHECK(!c.lines.empty()); n += c.lines.size(); } CHECK(n + 1 >= lines); lines = n; const auto last = recap::lately(now, 3); CHECK(last.size() == std::min<std::size_t>(n, 3) && last.back() == now.back().lines.back());
        }
        CHECK(told().size() == std::size_t(std::count_if(all.begin(), all.end(), [](const Happening& h) { return h.kind == Happening::chapter; })));
        // A letter that was handed over is gone from the notes; what was left out isn't told; a small step only as long as it is the last; side stories never open a later chapter.
        const auto story = [](int n) { return guide::flag_number(0, n); }; noted = {story(205), story(0), story(3), story(5)}; CHECK(has(text_of(story(1))) && !has(text_of(story(202))) && !has(text_of(story(4))) && !has(text_of(guide::flag_number(1, 223))));
        noted = {story(205), story(0), story(202)}; CHECK(!has(text_of(story(202)))); noted.erase(story(0)); CHECK(has(text_of(story(202)))); noted = {story(40), story(119)}; CHECK(has(text_of(story(119))) && told().back().title == std::string("The road to Castle Druguant") && !has(text_of(story(36))));
        noted = {story(119)}; CHECK(told().empty()); noted = {story(68)}; CHECK(!has(text_of(story(22))) && has(text_of(story(68))));
    }
    {   // The film theater: a save shows the films behind the player and none that is still to come, in the story's order; the file keeps what it knows.
        namespace f = ed::films; const auto steps = ed::goal::all_steps(); std::set<int> noted; const auto seen = [&](const f::Film& film) { return film.always || f::in_the_story(film, steps, [&](int n) { return noted.contains(n); }); };
        std::set<std::string> keys; std::set<int> programs; const auto count = [&] { int n = 0; for (const auto& film : f::all) n += seen(film); return n; };
        for (const auto& film : f::all) { CHECK(keys.insert(film.key).second && programs.insert(film.program).second && film.still > 0 && film.still < film.seconds * 60 && f::all[f::of_program(film.program)].key == film.key); if (film.later >= 0) CHECK(std::any_of(steps.begin(), steps.end(), [&](const auto& s) { return s.until[0] == film.later || s.until[1] == film.later; })); }
        CHECK(count() == 2 && f::of_program(1) < 0 && f::of_program(0x25) < 0);                             // a new game: only what comes before the title
        int before = 2; for (const auto& s : steps) { if (s.until[0] >= 0) noted.insert(s.until[0]); const int now = count(); CHECK(now >= before && now <= before + 2); before = now; for (int i = 0; i < now; ++i) CHECK(seen(f::all[i])); }
        CHECK(before == f::count - 2);                                                                       // the end shows only to those who have seen it
        noted = {f::third(26)}; CHECK(count() == 3 && seen(f::all[f::of_program(0x49)]));                    // seen a moment ago, before the next step
        const auto path = std::filesystem::temp_directory_path() / "emerald-horn-films.txt"; std::filesystem::remove(path);
        f::Seen a; a.load(path); CHECK(a.has(f::all[0]) && !a.has(f::all[2]) && a.add(f::all[2]) && !a.add(f::all[2]) && !a.add(f::all[0])); { std::ofstream(path, std::ios::app) << "a-later-one\r\n\n# mine\n"; }
        f::Seen b; b.load(path); CHECK(b.has(f::all[2]) && !b.has(f::all[3]) && b.add(f::all[3])); std::ifstream in(path); std::string all((std::istreambuf_iterator<char>(in)), {}); CHECK(all.starts_with("# ") && all.find("a-later-one") != all.npos && all.find(f::all[3].key) != all.npos); std::filesystem::remove(path);
    }
    std::puts(failures ? "some checks failed" : "all checks passed");
    return failures != 0;
}
