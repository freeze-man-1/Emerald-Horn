#include "field_guide.hpp"
#include <algorithm>
#include <istream>
#include <ostream>
#include <set>
#include <sstream>
#include <tuple>

namespace ed::guide {
namespace {

// Bytes each command takes, itself included; 0: not known, the reader stops there.
constexpr std::uint8_t lengths[256] = {
    1,1,1,3,5,6,2,1,1,1,1,4,1,1,5,3,  2,1,2,1,2,1,1,2,2,2,1,1,1,1,2,1,  1,1,3,3,2,2,1,2,2,3,1,1,1,3,1,5,  3,3,4,3,3,2,2,1,1,1,2,3,3,3,4,1,
    3,5,1,3,3,2,1,1,1,1,3,1,3,5,1,2,  1,6,3,1,2,5,1,1,1,2,1,5,1,1,1,2,  2,1,1,1,1,2,2,3,1,1,1,2,1,1,2,3,  2,2,1,1,1,0,0,0,0,0,0,0,0,0,0,0,
    1,10,5,0,0,0,0,0,0,0,0,0,0,0,0,0,  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,  4,2,3,2,2,2,2,2,2,2,2,2,2,2,2,2,  1,3,2,2,2,1,0,1,1,1,3,3,0,0,0,0,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,3,  2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,  1,1,
};
constexpr int flag_sets[] = {0xECF4, 0xED14, 0xED34};
enum Memory : int { leader_x = 0x2068, leader_y = 0x206A, area_wanted = 0x263A, room_wanted = 0x263B, entrance_wanted = 0x263C, result = 0x2099, person_x = 0x3231, person_y = 0x3233, person_look = 0x3238,
    item_given = 0x3261, gold_given = 0x3471, enemy_type = 0x322F, enemy_exp = 0x3487, enemy_gold = 0x3489 };
enum Script : int { usual = 0x39, on_every_step = 0x27, set_up = 0x28, looked_at = 0x2A };
constexpr int enemy_group = 0x12, chest_look = 21, change_group = 6, entrance_group = 0x0F, which_hint_group = 7, no_room = 0x30, everywhere = 0x1000;

// What the reader knows about a value: a number, or "true if the leader is there".
struct Value {
    enum Kind { unknown, number, place, x, y } kind = unknown; int is = 0; std::vector<Area> where;
    static Value of(int n) { return {number, n & 0xFFFF, {}}; }
    bool known() const { return kind == number; }
};
std::vector<Area> overlap(const std::vector<Area>& a, const std::vector<Area>& b) {
    std::vector<Area> out;
    for (const auto& p : a) for (const auto& q : b) {
        const int x = std::max(p.x, q.x), y = std::max(p.y, q.y), right = std::min(p.x + p.width, q.x + q.width), bottom = std::min(p.y + p.height, q.y + q.height);
        if (x < right && y < bottom) out.push_back({x, y, right - x, bottom - y});
    }
    return out;
}
Value strip(bool across, int from, int to) {                         // from <= x < to, or the same for y
    from = std::clamp(from, 0, int(everywhere)); to = std::clamp(to, from, int(everywhere));
    return {Value::place, 0, {across ? Area{from, 0, to - from, everywhere} : Area{0, from, everywhere, to - from}}};
}
Value combine(int command, const Value& a, const Value& b) {
    if (a.known() && b.known()) switch (const int p = a.is, q = b.is; command) {
        case 0xE3: return Value::of(p * q);  case 0xE4: return q ? Value::of(p / q) : Value{};
        case 0xE5: return Value::of(p + q);  case 0xE6: return Value::of(p - q);
        case 0xE7: return Value::of(p && q); case 0xE8: return Value::of(p || q);
        case 0xE9: return Value::of(p & q);  case 0xEA: return Value::of(p | q);  case 0xEB: return Value::of(p ^ q);
        case 0xEC: return Value::of(p == q); case 0xED: return Value::of(p != q);
        case 0xEE: return Value::of(p >= q); case 0xEF: return Value::of(p > q);
        case 0xF0: return Value::of(p <= q); case 0xF1: return Value::of(p < q);
    }
    if (command == 0xE7) {                                           // and
        if ((a.known() && !a.is) || (b.known() && !b.is)) return Value::of(0);
        if (a.kind == Value::place && b.kind == Value::place) return {Value::place, 0, overlap(a.where, b.where)};
        return a.kind == Value::place ? a : b.kind == Value::place ? b : Value{};
    }
    if (command == 0xE8) {                                           // or
        if ((a.known() && a.is) || (b.known() && b.is)) return Value::of(1);
        if (a.kind == Value::place && b.kind == Value::place) { Value both = a; both.where.insert(both.where.end(), b.where.begin(), b.where.end()); return both; }
        return a.known() ? b : b.known() ? a : Value{};
    }
    if ((a.kind == Value::x || a.kind == Value::y) && b.known()) {
        const bool across = a.kind == Value::x; const int n = b.is;
        switch (command) {
        case 0xEC: return strip(across, n, n + 1);
        case 0xEE: return strip(across, n, everywhere); case 0xEF: return strip(across, n + 1, everywhere);
        case 0xF0: return strip(across, 0, n + 1);      case 0xF1: return strip(across, 0, n);
        }
    }
    return {};
}

} // namespace

struct ScriptReader::Found {
    std::vector<Exit> exits;
    std::map<int, int> written;                                      // the first number written to each address
    std::vector<std::pair<int, int>> flags_set, flags_asked;         // address, bit
    std::vector<Named> names; std::vector<Noted> notes;
    std::map<int, std::vector<Area>> set_off;                        // figures whose script runs, and where one has to step for it
    std::set<int> calls;                                             // figures whose scripts it runs, wherever that is
    std::vector<int> said;                                           // lines of text, in the order they come up
    bool gives_gold = false; std::optional<EnemyNumbers> enemy;
};

std::vector<int> ScriptReader::tables(int group) const {
    std::vector<int> out; const int start = word(s.groups + 2 * group); if (!start) return out;
    int first = 0x8000;
    for (int at = start; at < first && out.size() < 64; at += 2) {
        const int table = word(at); if (table <= 0 || table >= 0x8000 || std::find(out.begin(), out.end(), table) != out.end()) break;
        out.push_back(table); first = std::min(first, table);
    }
    return out;
}
int ScriptReader::entry(int table, int id) const {
    for (int i = 0; i < 85 && s.script(table); ++i, table += 3) if (s.script(table) == id) return word(table + 1);
    return 0;
}

// Every condition the reader can't answer is followed both ways. With `every_way`,
// story flags are among those: then it finds what could ever happen. With a `room`
// it goes into the scripts that are called, too; else only into those that decide
// which form of an area comes at this point of the story.
void ScriptReader::follow(int start, bool every_way, Found& found, int room) const {
    const auto deciding = tables(change_group), people = room ? tables(room) : std::vector<int>{};
    struct State { int at; std::vector<Value> stack; std::map<int, int> set; std::vector<Area> where; std::vector<int> back; };
    std::vector<State> todo{{start, {}, {}, {}, {}}}; std::set<std::tuple<int, std::vector<std::tuple<int, int, int, int>>, int, std::vector<int>>> been;
    for (int steps = 0; !todo.empty() && steps < 20000;) {
        State t = std::move(todo.back()); todo.pop_back();
        const auto pop = [&] { if (t.stack.empty()) return Value{}; auto v = std::move(t.stack.back()); t.stack.pop_back(); return v; };
        const auto now = [&](int address, bool wide) { const auto f = t.set.find(address); return f != t.set.end() ? f->second : s.memory(address) | (wide ? s.memory(address + 1) << 8 : 0); };
        for (;; ++steps) {
            if (steps >= 20000 || t.at <= 0 || t.at >= 0x8000) break;
            if (t.stack.empty()) {                                   // been here in the same situation?
                std::vector<std::tuple<int, int, int, int>> w; for (const auto& a : t.where) w.emplace_back(a.x, a.y, a.width, a.height);
                const auto to = [&](int at) { const auto f = t.set.find(at); return f == t.set.end() ? 256 : f->second & 0xFF; };
                if (!been.emplace(t.at, std::move(w), to(area_wanted) * 512 + to(room_wanted), t.back).second) break;
            }
            const int command = s.script(t.at), length = lengths[command]; if (!length) break;
            const auto byte = [&](int n) { return int(s.script(t.at + n)); }; const auto wide = [&](int n) { return word(t.at + n); };
            int next = t.at + length;
            if (command == 0xB0) { if (t.back.empty()) break; next = t.back.back(); t.back.pop_back(); }          // the end, or back to who called
            else if (command == 0xA0 || command == 0xA2) {           // another script, of a table or of somebody
                const int table = command == 0xA0 ? wide(2) : byte(2) < int(people.size()) ? people[std::size_t(byte(2))] : 0;
                if (command == 0xA2) found.calls.insert(byte(2));
                if (room && command == 0xA2) { auto& at = found.set_off[byte(2)]; for (const auto& p : t.where) if (std::find(at.begin(), at.end(), p) == at.end()) at.push_back(p); }
                const bool wanted = room ? table != 0 : command == 0xA0 && std::find(deciding.begin(), deciding.end(), table) != deciding.end();
                if (const int there = wanted && t.back.size() < 3 ? entry(table, byte(1)) : 0) { t.back.push_back(next); next = there; }
            }
            else if (command == 0xB1) next = wide(1);
            else if (command == 0xB2) next = t.at + std::int8_t(byte(1));
            else if (command == 0xB3 || command == 0xB4) {           // go on there if not, or if
                const auto v = pop(); const int there = t.at + std::int8_t(byte(1));
                if (v.known()) { if ((v.is != 0) == (command == 0xB4)) next = there; }
                else {
                    State other = t; other.at = there; State& yes = command == 0xB4 ? other : t;
                    if (v.kind == Value::place) yes.where = t.where.empty() ? v.where : overlap(t.where, v.where);
                    const bool possible = v.kind != Value::place || !yes.where.empty();
                    if (possible || command == 0xB3) todo.push_back(std::move(other));
                    if (!possible && command == 0xB3) break;
                }
            }
            else if (command >= 0xC0 && command <= 0xCF) t.stack.push_back(Value::of(command == 0xCF ? wide(1) : command == 0xCE ? byte(1) : command & 15));
            else if (command >= 0xD0 && command <= 0xDF) {
                const int address = s.variable(byte(1), command & 8), what = command & 7;
                if (what == 5) {
                    const auto v = pop(); if (v.known() && address) { t.set[address] = v.is; found.written.emplace(address, v.is); } else t.set.erase(address);
                    t.stack.push_back(v);
                }
                else if (what) { t.set.erase(address); t.stack.push_back({}); }
                else if (address == leader_x) t.stack.push_back({Value::x, 0, {}});
                else if (address == leader_y) t.stack.push_back({Value::y, 0, {}});
                else if (address && !every_way) t.stack.push_back(Value::of(now(address, command & 8)));
                else t.stack.push_back({});
            }
            else if (command == 0xE0) pop();
            else if (command == 0xE1) { const auto v = pop(); t.stack.push_back(v.known() ? Value::of(!v.is) : Value{}); }
            else if (command == 0xE2) { const auto v = pop(); t.stack.push_back(v.known() ? Value::of(-v.is) : Value{}); }
            else if (command >= 0xE3 && command <= 0xF1) { const auto b = pop(), a = pop(); t.stack.push_back(combine(command, a, b)); }
            else if (command >= 0xA4 && command <= 0xAF) {
                const int what = command >> 2 & 3, set = command & 3;
                if (set == 3) { if (what == 3) t.stack.push_back({}); }
                else {
                    const std::pair flag{flag_sets[set] + (byte(1) >> 3), 1 << (byte(1) & 7)};
                    if (what == 1) { found.flags_set.push_back(flag); found.notes.push_back({flag_number(set, byte(1)), t.where}); }
                    if (what == 3) { found.flags_asked.push_back(flag); t.stack.push_back(every_way ? Value{} : Value::of(s.memory(flag.first) & flag.second)); }
                }
            }
            else if (command == 0x03) t.stack.push_back({Value::place, 0, {{byte(1), byte(2), 1, 1}}});
            else if (command == 0x04) t.stack.push_back({Value::place, 0, {{wide(1), wide(3), 1, 1}}});
            else if (command == 0x05) t.stack.push_back({Value::place, 0, {{wide(3), wide(1), byte(5), 1}}});
            else if (command == 0x51) t.stack.push_back({Value::place, 0, {{wide(1), wide(3), 1, byte(5)}}});
            else if (command == 0x0E) t.stack.push_back({Value::place, 0, {{byte(1) * 8, byte(3) * 8, (byte(2) - byte(1) + 1) * 8, (byte(4) - byte(3) + 1) * 8}}});
            else if (command == 0xA1) found.said.push_back(byte(1));
            else if (command == 0x5F) found.names.push_back({byte(1), t.where});
            else if (command == 0x0F || command == 0x14 || command == 0x21) t.stack.push_back({});
            else if (command == 0x2C) found.gives_gold = true;
            else if (command == 0x29) { int sum = byte(1); for (int i = 0; i < byte(2) && sum < 10000000; ++i) sum *= 10; found.written.emplace(gold_given, sum); }      // a large sum: digits and zeros
            else if (command == 0x81) { EnemyNumbers e; e.intelligence = byte(1); e.agility = byte(2); e.points = byte(3); e.attack = wide(4); e.defense = wide(6); e.hp = wide(8); found.enemy = e; }
            else if (command == 0x02) {                              // to another place
                if (!t.where.empty() || room) found.exits.push_back({t.where, now(area_wanted, false) & 0xFF, now(room_wanted, false) & 0xFF, now(entrance_wanted, false) & 0xFF});
                break;
            }
            t.at = next;
        }
    }
}

std::vector<Exit> ScriptReader::exits(int room) const {
    const auto all = tables(room); if (all.empty()) return {};
    const int start = entry(all[0], on_every_step); if (!start) return {};
    Found found; follow(start, false, found);
    std::vector<Exit> out;                                           // those that lead to the same place and touch are one
    const auto touch = [](const Area& a, const Area& b) { return a.x <= b.x + b.width && b.x <= a.x + a.width && a.y <= b.y + b.height && b.y <= a.y + a.height; };
    for (const auto& e : found.exits) for (const auto& p : e.places) {
        Exit one{{p}, e.area, e.room, e.entrance};
        for (auto old = out.begin(); old != out.end();) {
            const bool same = old->area == one.area && old->room == one.room && (one.room || old->entrance == one.entrance) && std::any_of(old->places.begin(), old->places.end(), [&](const Area& q) { return touch(p, q); });
            if (!same) { ++old; continue; }
            for (const auto& q : old->places) if (std::find(one.places.begin(), one.places.end(), q) == one.places.end()) one.places.push_back(q);
            old = out.erase(old);
        }
        out.push_back(std::move(one));
    }
    std::sort(out.begin(), out.end(), [](const Exit& a, const Exit& b) { return std::pair(a.places[0].y, a.places[0].x) < std::pair(b.places[0].y, b.places[0].x); });
    return out;
}

std::vector<int> ScriptReader::rooms() const {
    std::vector<int> out; int count = no_room;                       // the list ends where the first group begins
    for (int g = 1; g < count; ++g) if (const int at = word(s.groups + 2 * g); at > s.groups) count = std::min(count, (at - s.groups) / 2);
    for (int g = first_room; g < count; ++g) if (!tables(g).empty()) out.push_back(g);
    return out;
}
std::vector<Exit> ScriptReader::ways(int room, bool every_way) const {
    const auto all = tables(room); if (all.empty()) return {};
    Found found; if (const int start = entry(all[0], on_every_step)) follow(start, every_way, found, room);
    for (std::size_t i = 0; i < all.size(); ++i) {                   // somebody opens, takes along, or a scene ends elsewhere
        const auto stands = place_of(all[i], i); Found does; for (int id = 1; id < 0x80; ++id) if (id != set_up && !(i == 0 && id == on_every_step)) if (const int start = entry(all[i], id)) follow(start, every_way, does, room);
        const bool there = does.exits.empty() || is_there(all[i], i);
        // Where the leader stands, as a person's script asks it, is only about lining up with them: one goes where they are,
        // or for a figure nobody sees where one steps to set it off.
        const auto step = found.set_off.find(int(i)); const bool stepped_on = i && stands.empty() && step != found.set_off.end() && !step->second.empty();
        for (auto& e : does.exits) {
            if (stepped_on) e.places = step->second; else if (e.places.empty() || (i && !stands.empty())) { e.places = stands; e.there = there; }
            found.exits.push_back(std::move(e));
        }
    }
    std::vector<Exit> out; for (auto& e : found.exits) if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(std::move(e));
    return out;
}
std::vector<Area> ScriptReader::place_of(int table, std::size_t number) const {
    Found figure; if (const int start = number ? entry(table, set_up) : 0) follow(start, true, figure); else return {};
    const auto x = figure.written.find(person_x), y = figure.written.find(person_y);
    if (x == figure.written.end() || y == figure.written.end() || !x->second || !y->second) return {};
    return {{x->second, y->second, 2, 2}};
}
bool ScriptReader::is_there(int table, std::size_t number) const {
    const int start = number ? entry(table, set_up) : 0; if (!start || place_of(table, number).empty()) return true;      // nobody to be seen: a scene
    Found figure; follow(start, false, figure); return figure.written.contains(person_x);
}
std::vector<Named> ScriptReader::names(int room) const {
    const auto all = tables(room); if (all.empty()) return {};
    Found found; for (int id = 1; id <= on_every_step; ++id) if (const int start = entry(all[0], id)) follow(start, id == on_every_step, found);
    return found.names;
}
Entrance ScriptReader::entrance(int number) const {
    const auto all = tables(entrance_group); const int start = all.empty() ? 0 : entry(all[0], number); if (!start) return {};
    Found found; follow(start, false, found); Entrance e; if (const auto r = found.written.find(room_wanted); r != found.written.end()) e.room = r->second & 0xFF;
    const auto own = found.written.find(entrance_wanted); e.number = own != found.written.end() ? own->second & 0xFF : number;
    if (!found.names.empty()) e.name = found.names[0].name;
    return e;
}
std::optional<std::pair<int, int>> ScriptReader::arrival(int room, int number) const {
    const auto all = tables(room); const int start = all.empty() || number < 1 || number >= 0x26 ? 0 : entry(all[0], number); if (!start) return std::nullopt;
    Found found; follow(start, true, found); const auto x = found.written.find(leader_x), y = found.written.find(leader_y);
    if (x == found.written.end() || y == found.written.end()) return std::nullopt;
    return std::pair(x->second, y->second);
}
std::pair<int, std::vector<int>> ScriptReader::hint() const {
    const auto first = [&](int group, Found& found) { const auto all = tables(group); const int start = all.empty() ? 0 : entry(all[0], usual); if (start) follow(start, false, found); };
    Found which; first(which_hint_group, which); const auto group = which.written.find(result); if (group == which.written.end() || group->second <= 0 || group->second >= no_room) return {};
    Found line; first(group->second, line);
    return {group->second, std::move(line.said)};
}
// Somebody's script notes it where that figure stands; what a step sets off, at that step.
std::vector<Noted> ScriptReader::notes(int room) const {
    std::vector<Noted> out; const auto all = tables(room); std::set<int> found_at_a_step;
    if (all.empty()) return out;
    Found steps; for (const int id : {0x26, int(on_every_step)}) if (const int start = entry(all[0], id)) follow(start, true, steps, room);
    for (const auto& n : steps.notes) if (!n.places.empty()) { out.push_back(n); found_at_a_step.insert(n.flag); }
    // A scene that begins when somebody is talked to, but is kept with a figure nobody sees: it is there where that somebody stands.
    // Somebody who isn't there now counts only if nobody else will do.
    std::map<int, std::vector<Area>> told_by; std::map<int, bool> somebody;
    for (std::size_t i = 1; i < all.size(); ++i) {
        const auto stands = place_of(all[i], i); const int talk = entry(all[i], looked_at); if (stands.empty() || !talk) continue;
        const bool present = is_there(all[i], i);
        Found says; follow(talk, true, says); std::vector<int> next(says.calls.begin(), says.calls.end()); std::set<int> been;
        while (!next.empty()) {
            const int n = next.back(); next.pop_back(); if (n <= 0 || n >= int(all.size()) || n == int(i) || !been.insert(n).second) continue;
            if (!place_of(all[std::size_t(n)], std::size_t(n)).empty()) continue;
            auto& at = told_by[n]; bool& seen = somebody[n]; if (present && !seen) at.clear();
            if (present || !seen) for (const auto& p : stands) if (std::find(at.begin(), at.end(), p) == at.end()) at.push_back(p);
            seen |= present; Found more; for (int id = 1; id < 0x80; ++id) if (id != set_up) if (const int start = entry(all[std::size_t(n)], id)) follow(start, true, more);
            next.insert(next.end(), more.calls.begin(), more.calls.end());
        }
    }
    for (std::size_t i = 0; i < all.size(); ++i) {
        // Nobody to be seen, but a scene set off by a step: a fight at a gate, say, which is noted once it is won.
        auto stands = place_of(all[i], i); if (stands.empty()) if (const auto step = steps.set_off.find(int(i)); step != steps.set_off.end()) stands = step->second;
        if (stands.empty()) if (const auto who = told_by.find(int(i)); who != told_by.end()) stands = who->second;
        Found does; for (int id = 1; id < 0x80; ++id) if (id != set_up && !(i == 0 && id == on_every_step)) if (const int start = entry(all[i], id)) follow(start, true, does);
        for (const auto& n : does.notes) if (!found_at_a_step.contains(n.flag)) out.push_back({n.flag, stands, is_there(all[i], i)});
    }
    return out;
}

// A chest is a figure that looks like one, and whose script gives something and
// makes a note of it in a story flag.
std::vector<Chest> ScriptReader::chests(int room) const {
    std::vector<Chest> out; const auto all = tables(room);
    for (std::size_t i = 1; i < all.size(); ++i) {
        const int setting = entry(all[i], set_up), looking = entry(all[i], looked_at); if (!setting || !looking) continue;
        Found figure, inside; follow(setting, true, figure);
        const auto get = [](const Found& f, int at) { const auto w = f.written.find(at); return w == f.written.end() ? -1 : w->second; };
        if (get(figure, person_look) != chest_look || get(figure, person_x) < 0 || get(figure, person_y) < 0) continue;
        follow(looking, true, inside);
        Chest c{get(figure, person_x), get(figure, person_y), std::nullopt, 0, false};
        if (const int n = get(inside, item_given); n > 0) c.item = n;
        if (inside.gives_gold) c.gold = std::max(get(inside, gold_given), 0);
        if (inside.flags_set.empty()) continue;
        std::vector<std::pair<int, int>> about;                      // a flag it sets and also asks for says whether it is open
        for (const auto& f : inside.flags_set) if (std::find(inside.flags_asked.begin(), inside.flags_asked.end(), f) != inside.flags_asked.end()) about.push_back(f);
        if (!c.item && !c.gold && about.empty()) continue;           // something else, a key say, or a trap, counts if the chest remembers that it was opened
        for (const auto& [at, bit] : about.empty() ? inside.flags_set : about) c.open |= (s.memory(at) & bit) != 0;
        out.push_back(c);
    }
    return out;
}

std::vector<EnemyNumbers> ScriptReader::enemies() const {
    std::vector<EnemyNumbers> out;
    for (const int table : tables(enemy_group)) {
        const int start = entry(table, usual); if (!start) continue;
        Found found; follow(start, true, found); if (!found.enemy) continue;
        const auto get = [&](int at) { const auto w = found.written.find(at); return w == found.written.end() ? 0 : w->second; };
        auto e = *found.enemy; e.type = get(enemy_type); e.exp = get(enemy_exp); e.gold = get(enemy_gold);
        if (e.type > 0 && e.type != 0x7F && std::none_of(out.begin(), out.end(), [&](const auto& o) { return o.type == e.type; })) out.push_back(e);
    }
    return out;
}

// ---------------------------------------------------------------- the notebook

bool Room::see(int x, int y) {
    if (x < 0 || y < 0 || x >= width || y >= height || look(x, y)) return false;
    seen[std::size_t(y * width + x)] = true; return true;
}

bool Notebook::see(int area, int room, int squares_wide, int squares_high, int left, int top, int right, int bottom) {
    const int width = squares_wide * cells_in_square, height = squares_high * cells_in_square; if (width < 1 || height < 1) return false;
    auto& r = rooms[{area, room}]; bool more = false;
    if (r.width != width || r.height != height) { r.width = width; r.height = height; r.seen.assign(std::size_t(width * height), false); more = true; }
    for (int y = std::max(top, 0) / cell; y * cell < bottom && y < height; ++y) for (int x = std::max(left, 0) / cell; x * cell < right && x < width; ++x) more |= r.see(x, y);
    return more;
}

// Two kinds of lines, with the name at the end:
//   room 0d 1f 24 16 <a hexadecimal digit for four cells> Castle Druguant
//   enemy 2c <met> <beaten> <int agi ap atk def hp exp gold> Dark Knight
// and for each place where that enemy was met, with area and room:
//   met 2c 0d 1f <times> Castle Druguant
void Notebook::write(std::ostream& out) const {
    out << "# The field guide's notes. Delete this file to begin again.\n";
    for (const auto& [at, r] : rooms) {
        out << "room " << std::hex << at.first << ' ' << at.second << std::dec << ' ' << r.width << ' ' << r.height << ' ';
        for (std::size_t i = 0; i < r.seen.size(); i += 4) { int d = 0; for (std::size_t k = 0; k < 4; ++k) d = d * 2 + (i + k < r.seen.size() && r.seen[i + k]); out << "0123456789abcdef"[d]; }
        out << ' ' << r.name << '\n';
    }
    for (const auto& [type, e] : enemies) {
        const auto& n = e.numbers;
        out << "enemy " << std::hex << type << std::dec; for (const int v : {e.met, e.beaten, n.intelligence, n.agility, n.points, n.attack, n.defense, n.hp, n.exp, n.gold}) out << ' ' << v;
        out << ' ' << e.name << '\n';
        for (const auto& [at, p] : e.places) out << "met " << std::hex << type << ' ' << at.first << ' ' << at.second << std::dec << ' ' << p.times << ' ' << p.name << '\n';
    }
}
void Notebook::read(std::istream& in) {
    rooms.clear(); enemies.clear();
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream text(line); std::string kind; text >> kind;
        const auto rest = [&] { std::string name; std::getline(text >> std::ws, name); return name.substr(0, 40); };
        if (kind == "room") {
            int area = 0, room = 0; Room r; std::string digits;
            if (!(text >> std::hex >> area >> room >> std::dec >> r.width >> r.height >> digits) || area < 0 || area > 255 || room < 0 || room > 255 || r.width < 1 || r.height < 1 || r.width > 508 || r.height > 508) continue;
            const auto size = std::size_t(r.width * r.height); if (digits.size() != (size + 3) / 4 || digits.find_first_not_of("0123456789abcdef") != digits.npos) continue;
            for (std::size_t i = 0; i < size; ++i) { const char c = digits[i / 4]; r.seen.push_back((c <= '9' ? c - '0' : c - 'a' + 10) >> (3 - i % 4) & 1); }
            r.name = rest(); rooms[{area, room}] = std::move(r);
        } else if (kind == "enemy") {
            Enemy e; auto& n = e.numbers;
            if (!(text >> std::hex >> n.type >> std::dec >> e.met >> e.beaten >> n.intelligence >> n.agility >> n.points >> n.attack >> n.defense >> n.hp >> n.exp >> n.gold) || n.type < 1 || n.type > 255) continue;
            e.name = rest(); e.places = std::move(enemies[n.type].places); enemies[n.type] = std::move(e);
        } else if (kind == "met") {
            int type = 0, area = 0, room = 0; Place p;
            if (!(text >> std::hex >> type >> area >> room >> std::dec >> p.times) || type < 1 || type > 255 || area < 0 || area > 255 || room < 0 || room > 255 || p.times < 1) continue;
            p.name = rest(); enemies[type].places[{area, room}] = std::move(p);
        }
    }
    std::erase_if(enemies, [](const auto& e) { return !e.second.met && e.second.name.empty(); });      // places of nobody
}

std::vector<MetAt> met_at(const Enemy& e) {
    std::vector<MetAt> out;
    for (const auto& [at, p] : e.places) {
        auto same = std::find_if(out.begin(), out.end(), [&](const MetAt& m) { return m.area == at.first && m.name == p.name; });
        if (same == out.end()) same = out.insert(out.end(), {p.name, 0, at.first, at.second, 0});
        same->times += p.times; if (p.times > same->most) { same->most = p.times; same->room = at.second; }
    }
    std::stable_sort(out.begin(), out.end(), [](const MetAt& a, const MetAt& b) { return a.times > b.times; }); return out;
}
int met_somewhere(const Enemy& e) { int all = e.met; for (const auto& [at, p] : e.places) all -= p.times; return std::max(all, 0); }

std::vector<std::string> enemy_lines(const Enemy& e) {
    const auto line = [](const char* what, int n) { const auto number = n < 0 ? std::string("?") : std::to_string(n); std::string text = what; text.resize(std::max<std::size_t>(16 - std::min<std::size_t>(number.size(), 15), text.size()), ' '); return text + number; };
    const auto& n = e.numbers;
    return {line("HP", n.hp), line("Attack", n.attack), line("Defense", n.defense), line("Intellig.", n.intelligence), line("Agility", n.agility), line("Action p.", n.points), "",
            line("EXP", n.exp), line("Gold", n.gold), "", line("Met", e.met), line("Beaten", e.beaten)};
}

} // namespace ed::guide
