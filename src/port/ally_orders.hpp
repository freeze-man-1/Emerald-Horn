// "Move your allies yourself", an extra. "Control" on the fight's menu: the cursor goes over
// the panels and says who waits for the player (Manual) and who decides alone (Auto).
// Before it stands another word, an ally's own spells and attacks, or Atrushan's dragons (another extra). A list opens, then the game's own questions follow (which enemy, which
// member), and ../rules/ai.cpp does what was chosen (memory::ordered).
//
// The menu's task waits at places the original has anyway: where it waits for something of
// a bag, for a member, and for the pointer over the enemies. A number that never occurs
// otherwise says that it is about an order, so saved states know it as well.
#pragma once
#include "connecting_routines.hpp"
#include "explain.hpp"
#include "../rules/dragon.hpp"
#include "menu_routines.hpp"
#include "settings.hpp"

namespace ed::links::orders {
using menu::Screen;

inline constexpr int word = 5, about = 0x6AB1, chosen = 0x6AFE, actor = 0x20AE, actor_kept = 0x6B1E, points = 0x35B1;       // about: the bag's owner otherwise, 1 to 5
enum About { usual = 1, list_is_open = 0x40, asks_member = 0x41, asks_enemy = 0x42, asks_nothing = 0x43, pointer_there = 0x44, asks_control = 0x45 };
inline constexpr menu::Text spell_names{0x71, 0x7090};               // among the messages
inline constexpr int first_spell = 0x6C;

// Which dragons Atrushan can call. They are orders, too, from dragon::first_order on.
template <class Look> std::vector<int> dragons(Look look) {
    std::vector<int> all; if (memory::dragon_attacks == dragon::off) return all;
    for (int i = 0; i < dragon::kinds; ++i) {
        const auto& k = dragon::keepsakes[i]; const bool owned = look(0xECF4 + (k.story_flag >> 3)) >> (k.story_flag & 7) & 1;
        if (k.cost && (owned || memory::dragon_attacks == dragon::all_of_them)) all.push_back(dragon::first_order + i);
    }
    return all;
}
template <class Look> std::vector<int> known(Look look, int slot) {
    if (!language::is_japanese() && slot >= 0 && slot < party_slots && look(0xE80A + slot) == atrushan) return dragons(look);
    if (!memory::allies_are_yours || language::is_japanese() || slot < 0 || slot >= party_slots) return {};
    Combatant c; c.type = std::uint8_t(look(0xE80A + slot)); c.weapon_range = std::uint8_t(look(0xEB09 + slot)); c.weapon = std::uint8_t(look(0xE9D1 + slot));
    for (int i = 0; i < 4; ++i) c.actions[std::size_t(i)] = std::uint8_t(look(0xE8C0 + 13 * i + slot));
    return c.type == atrushan || memory::on_auto(c.type) ? std::vector<int>{} : orders_for(c);
}
inline std::vector<int> known(const Screen& s) { return known([&](int at) { return s.look(at); }, s.look(actor)); }
inline std::vector<int> known(Core& m) { return known([&](int at) { return int(m.get(at)); }, m.get(actor)); }
template <class Look> int cost_of(Look look, int slot, int action) { return action == 1 ? look(0xEAFC + slot) : action_cost(action, memory::changes ? *memory::changes : std::vector<DataChange>{}); }

inline bool offered(Core& m) { return !known(m).empty(); }

// The words: below "Orders" and "Escape", where the menu has room.
inline bool has_control() { return memory::allies_are_yours && !language::is_japanese(); }
inline int control_word(Core& m) { return !has_control() ? 0 : offered(m) ? word + 1 : word; }
inline bool has_words(Core& m) { return (!has_control() && !offered(m)) || m.get(0xEC54 + m.get(Screen::menu_start)) >= word; }
inline bool add_words(Screen& s) {
    const auto all = known(s); const auto left = s.choice(1), right = s.choice(2), line = s.choice(3); const int colour = s.look(0x6C, 0x6241);
    menu::in_menu_bank(s, [&] { menu::draw_tags(s); });              // a saved state, or the option just switched on: the panels may say something else
    s.colour(menu::white);
    if (!all.empty()) { s.pen(left.x, line.y); s.add_choice(); s.print(std::string_view(all[0] >= dragon::first_order ? "Dragon" : std::any_of(all.begin(), all.end(), [](int a) { return a > 1; }) ? "Magic" : "Attack")); }
    if (has_control()) { s.pen(right.x, line.y); s.add_choice(); s.print(std::string_view("Control")); }
    s.colour(colour);
    return s.go(0x6A1B);
}
// Whose? The one whose turn it is waits at the side meanwhile, as when something is used.
inline bool control(Core& m) {
    const int slot = m.get(actor); int place = 0; while (place < 4 && m.get(0x3226 + place) != slot) ++place;
    m.put(actor_kept, slot); m.put(actor, 0x80); m.put(about, asks_control); m.cpu.a = std::uint8_t(place + 1); return other_bank(m, 0x6AB2, 0x6A);
}
inline bool control_changes(Screen& s) {
    const int place = s.look(chosen) - 1; if (place >= party_slots) return s.give_up();
    menu::in_menu_bank(s, [&] { menu::party_order::change_control(s, place); }); return s.go(0x6AB0);       // and whose now?
}
inline bool control_chosen(Core& m) {
    const int answer = m.cpu.a; if (!(answer & 0x80)) { m.put(chosen, answer); return menu::on_screen<control_changes>(m); }
    m.put(actor, m.get(actor_kept)); m.put(about, usual); return m.jump(0x6A15, 20);       // the menu's words may be others now
}

// Why there is no dragon now, or "".
template <class Look> std::string_view no_dragon(Look look, int slot) {
    if (look(0xE976 + slot) & dragon::used) return "Once in a battle";
    Combatant c; c.hp = std::uint16_t(look(0xE87F + slot) | look(0xE88C + slot) << 8); c.max_hp = std::uint16_t(look(0xEABB + slot) | look(0xEAC8 + slot) << 8);
    return dragon::healthy(c) ? "" : "Needs 90% of his HP";
}
inline bool open_dragons(Screen& s) {
    const auto all = known(s); const auto trouble = no_dragon([&](int at) { return s.look(at); }, s.look(actor));
    s.set(0x6A1C, word); s.set(about, list_is_open); s.open_window(17, 2, 15, int(all.size()) * 2 + (trouble.empty() ? 1 : 3));
    for (std::size_t i = 0; i < all.size(); ++i) { s.pen(1, 1 + int(i) * 4); s.add_choice(); s.colour(trouble.empty() ? menu::white : menu::grey); s.print_name(menu::words::item_names, dragon::keepsakes[all[i] - dragon::first_order].item); }
    if (!trouble.empty()) { s.colour(menu::grey); s.pen(1, 1 + int(all.size()) * 4); s.print(trouble); }
    s.colour(menu::white); s.choose(1, 2);
    return s.wait(0x6AE9);
}

inline bool open(Screen& s) {
    if (const auto all = known(s); !all.empty() && all[0] >= dragon::first_order) return open_dragons(s);
    const auto all = known(s); const int slot = s.look(actor); const bool sealed = s.look(0xE95C + slot) & status::sealed;
    s.set(0x6A1C, word); s.set(about, list_is_open);
    s.open_window(17, 2, 15, int(all.size()) * 2 + 1);
    for (std::size_t i = 0; i < all.size(); ++i) {
        const int action = all[i], cost = cost_of([&](int at) { return s.look(at); }, slot, action);
        s.pen(1, 1 + int(i) * 4); s.add_choice(); s.colour(cost > s.look(points) || (sealed && action > 1) ? menu::grey : menu::white);
        if (action == 1) s.print(std::string_view("Attack")); else s.print_name(spell_names, first_spell + action);
        const auto number = cost ? std::to_string(cost) + " AP" : std::string("all AP"); s.pen(int(27 - number.size() * 2), 1 + int(i) * 4); s.print(std::string_view(number));
    }
    s.colour(menu::white); s.choose(1, 2);
    return s.wait(0x6AE9);
}
inline bool close(Screen& s) { s.close_window(); s.set(about, usual); return s.go(0x6A1B); }
template <int number> bool refuse(Screen& s) { s.close_window(); s.set(about, usual); return s.call(0x6CD7, number, 0, 0, 0x6AA2); }     // a message, then the menu again
inline bool close_to_ask(Screen& s) { s.close_window(); return s.go(0x6AE9); }           // once more, now with the question

inline bool carry_out(Core& m, int target) {
    memory::ordered = m.get(chosen); memory::ordered_target = target; m.put(about, usual); return m.jump(0x6A3D, 20);
}
// The list has an answer, or not yet.
inline bool listed(Core& m) {
    m.cpu.x = std::uint8_t(now(m)); const int answer = m.get(at::task_answer + m.cpu.x), slot = m.get(actor); const auto all = known(m);
    if (!answer) {
        const int under = m.get(0x2752 + m.get(0x2091)); if (under < int(all.size())) { if (all[std::size_t(under)] < dragon::first_order) explain::on(explain::spell, all[std::size_t(under)]); }
        return rest(m, 0x6AE6);
    }
    if (answer & 0x80 || answer > int(all.size())) return menu::on_screen<close>(m);
    const int action = all[std::size_t(answer - 1)]; m.put(chosen, action);
    if (action >= dragon::first_order) {
        if (!no_dragon([&](int at) { return int(m.get(at)); }, slot).empty()) return menu::on_screen<refuse<0x5C>>(m);
        m.put(about, asks_nothing); return menu::on_screen<close_to_ask>(m);
    }
    if (m.get(0xE95C + slot) & status::sealed && action > 1) return menu::on_screen<refuse<0x5C>>(m);
    if (cost_of([&](int at) { return int(m.get(at)); }, slot, action) > m.get(points)) return menu::on_screen<refuse<7>>(m);
    m.put(about, aim_of(action) == Aim::member ? asks_member : aim_of(action) == Aim::enemy ? asks_enemy : asks_nothing);
    return menu::on_screen<close_to_ask>(m);
}
// The list is gone: whom?
inline bool ask(Core& m) {
    const int slot = m.get(actor);
    if (m.get(about) == asks_nothing) return carry_out(m, 0xFF);
    if (m.get(about) == asks_member) { m.put(actor_kept, slot); m.put(actor, 0x80); m.cpu.a = 1; return other_bank(m, 0x6AB2, 0x6A); }
    m.put(0x6A97, slot); m.put(actor, 0x80); m.put(0x3225, slot); int place = 0; while (place < 4 && m.get(0x3226 + place) != slot) ++place;
    m.cpu.a = std::uint8_t(slot); m.cpu.y = std::uint8_t(place + 1); return other_bank(m, 0x6A81, 0x70);
}
inline bool member(Core& m) {
    const int answer = m.cpu.a; m.put(actor, m.get(actor_kept));
    if (answer & 0x80) { m.put(about, usual); return m.jump(0x6A1B, 20); }
    const int slot = m.get(0x3225 + answer), action = m.get(chosen), state = m.get(0xE95C + slot);
    if (state & status::defeated || (action == 0x0C && slot == 1) || (action == 0x10 && state & status::invisible)) {      // the spell for strength never works on the second one
        m.put(about, usual); m.come_back_to(0x6AA2); m.cpu.a = 0x5C; return m.jump(0x6CD7, 20);
    }
    return carry_out(m, slot);
}
inline bool enemy(Core& m) {
    const int answer = m.cpu.a; m.put(actor, m.get(0x6A97));
    if (answer & 0x80) { m.put(about, usual); return m.jump(0x6A1B, 20); }
    return carry_out(m, 0xFF);
}
} // namespace ed::links::orders
