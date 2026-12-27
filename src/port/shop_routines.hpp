// Shops, inns and the storehouse.
//
// What the shopkeeper says, in which order, and what happens after each answer is
// written in the game's own script language (tools/list_scripts.py shows it, look
// for "new shop list"). This file has the commands those scripts use: the list
// with the prices, the list of what can be sold, the store's contents, and the
// little window that asks who will carry it.
//
// A command that asks something starts a task for it and lets the script wait.
// The task leaves the answer on the script's stack: what was chosen, or one of
// the numbers below.
#pragma once
#include "menu_routines.hpp"
#include "story_memory.hpp"

namespace ed::shop {
using namespace menu;

enum Answer { nothing = 0x80, worthless = 0x81, went_back = 0xFF };  // nothing: also "not enough money"
enum ShopMemory { wanted_member = 0x3280, position_in_bags = 0x3281, sell_rate = 0x3283, on_offer = 0x755E, chosen_thing = 0x327D, last_member = 0x766E, price_shown = 0x3471,
    waiting_for_us = 0x20A1, script_place = 0x2093, script_stack = 0x2100, script_stack_used = 0x2092, argument = 0x2099, place_in_order = 0x775F };

// ---- between a command and its script
inline bool next_command(Screen& s, int length = 1) { return s.go(length == 2 ? 0x645D : 0x6463); }
inline void leave_result(Screen& s, int value) { const int used = s.look(script_stack_used); s.set16(script_stack + used, value); s.set(script_stack_used, used + 2); }
template <int task> bool ask_beside(Screen& s) { s.start_helper(task); s.set(waiting_for_us, s.look(waiting_for_us) + 1); return next_command(s); }
inline bool finished(Screen& s, int value) {
    leave_result(s, value); s.set(waiting_for_us, s.look(waiting_for_us) - 1);
    return s.go(0x54E1);                                             // this task ends
}
inline constexpr int came_back = 0xFE;                              // see who_gives
inline bool answered_with(Screen& s, int value) { s.bit(0x2082, 7, false); return finished(s, value); }

inline bool at_once(Screen& s, int value) { leave_result(s, value); return next_command(s); }      // without having asked

// Where in the marching order the wanted member is, or -1.
inline int place_of(Screen& s, int member) {
    s.set(0x762B, member);
    for (int place = 0; place < party_slots; ++place) if (s.look(member_type + slot_at(s, place)) == member) return place;
    return -1;
}

// ---- the shop's list
inline bool new_list(Screen& s) { s.set(on_offer, 0); return next_command(s); }
inline bool sells(Screen& s) {
    const int n = s.look(on_offer); int item_number = s.get(s.in_data(s.look16(script_place) + 1));
    if (story::tuning && story::tuning->random.on(story::tuning->random.shops)) {      // the same shop always has the same things, none twice
        const auto tables = memory::read_tables(s.game_before()); const auto offered = [&](int item) { for (int i = 0; i < n; ++i) if (s.look(list + i) == item) return true; return false; };
        for (std::uint32_t i = 0; i < 16; ++i) {
            const int other = other_item(tables, item_number, shuffled(story::tuning->random.seed + i, s.look(0x263A), s.look(0x263B), std::uint32_t(item_number)), true);
            if (!offered(other)) { item_number = other; break; }
        }
    }
    const auto info = look_up(s, item_number);
    s.set(list + n, item_number); s.set(item_list::tops + n, info.price); s.set(item_list::prices + n, info.price >> 8);
    s.set(on_offer, n + 1); s.set(list_length, n + 1);
    return next_command(s, 2);
}
inline void open_goods(Screen& s, bool selling) {
    using namespace item_list;
    s.bit(0x2082, 7, true); s.set(item_list::selling, selling); s.set(details_at, 0); s.set(rows, 5); s.set16(place, 0x35A2);
    s.start_task(0x6B71);
}
inline bool show_goods(Screen& s) { in_menu_bank(s, [&] { open_goods(s, false); }); return s.wait(0x7599); }      // the answer: "thing chosen" in script_routines.hpp

// ---- selling. The rate is out of 256: 128 in most shops, 192 in one.
inline bool show_belongings(Screen& s) {
    const int place = place_of(s, s.look(wanted_member));
    if (place < 0) return answered_with(s, nothing);
    const int rate = s.look(sell_rate), slot = slot_at(s, place);
    if (one_bag()) {                                                 // everything there is, once each
        in_menu_bank(s, [&] {
            using namespace item_list; s.set(worn, 0); s.set(owner, slot); s.set(sell_rate_here, rate);
            int n = 0; for (const int number : all_things(s)) if (n < 0x7C) s.set(list + n++, number);
            s.set(list_length, n); open_goods(s, true);
        });
        return s.wait(0x75F2);
    }
    in_menu_bank(s, [&] {
        using namespace item_list;
        s.set(worn, 0); s.set(owner, slot); int n = 0; s.set(0x7077, slot * bag_size + bag_size);
        for (int at = slot * bag_size; at < (slot + 1) * bag_size; ++at) {
            s.set(bag_places + n, at); const int number = s.look(bags + at); if (!number) continue;
            const int price = look_up(s, number).price * rate >> 8;
            s.set(list + n, number); s.set(tops + n, price); s.set(prices + n, price >> 8); ++n;
        }
        s.set(list_length, n); open_goods(s, true);
    });
    return s.wait(0x75F2);
}
inline bool sold(Screen& s, int a) {
    if (a & 0x80) { if (one_bag()) s.set(position_in_bags, came_back); return answered_with(s, a == nothing ? nothing : went_back); }
    const int n = a - 1, price = one_bag() ? look_up(s, s.look(list + n)).price * s.look(sell_rate) >> 8 : s.look(item_list::tops + n) | s.look(item_list::prices + n) << 8;
    s.set16(price_shown, price); s.set(price_shown + 2, 0);
    if (!price) return answered_with(s, worthless);
    if (one_bag()) {
        const int slot = slot_at(s, 0), number = s.look(list + n), at = stock(s).bring(number, slot); if (at < 0) return s.give_up();
        s.set(position_in_bags, slot * bag_size + at); return answered_with(s, number);
    }
    s.set(position_in_bags, s.look(item_list::bag_places + n));
    return answered_with(s, s.look(list + n));
}

// ---- how much money there is
inline bool show_money(Screen& s) {
    s.open_window(s.look(0x2077), s.look(0x2078), 21, 3);
    s.number(0, std::uint32_t(s.look(gold) | s.look(gold + 1) << 8 | s.look(gold + 2) << 16), 7);
    s.print(Text{0x6E, 0x7A94, 0x7A94}); return next_command(s);
}

// ---- who? A window with everybody's name; for a new item also the room in the bags.
inline void write_member(Screen& s, int slot, int colour) { s.colour(colour); s.print_people(s.look(member_type + slot)); }
inline bool end_row(Screen& s) { s.bit(0x2080, 1, true); return letters::new_line(s) || s.give_up(); }
inline int room_in_bag(const Screen& s, int slot) { int free = 0; for (int i = 0; i < bag_size; ++i) free += !s.look(bags + slot * bag_size + i); return free; }
inline bool can_wear(Screen& s, int slot) { const auto info = look_up(s, s.look(chosen_thing)); return info.usable_by(s.look(member_type + slot)); }

// With one bag for everybody it doesn't matter who sells. After "back" on the list the shop asks once more: that is the end then.
inline bool who_gives(Screen& s) {
    if (one_bag()) {
        if (s.look(position_in_bags) == came_back) { s.set(position_in_bags, 0); return at_once(s, went_back); }
        if (stock(s).make_room(slot_at(s, 0), 1)) return at_once(s, s.look(member_type + slot_at(s, 0)));      // the storehouse asks, too, and again if there is no room
    }
    s.open_window(s.look(0x2077), s.look(0x2078), either(9, 7), 11);
    in_menu_bank(s, [&] {
        s.set(0x792A, 0); for (int i = 0; i < party_slots; ++i) s.set(0x7925 + i, slot_at(s, i));
        s.pen(1, 1);
        for (int i = 0; i < party_slots; ++i) {
            const int slot = slot_at(s, i); s.add_choice(); s.colour(0x81);
            if (active(s, slot)) s.print_people(s.look(member_type + slot)); else s.print(words::empty_name);
            s.colour_back(); if (!end_row(s)) return;
        }
    });
    return ask_beside<0x766B>(s);
}
// Grey: the bag is full. Another colour: could carry it, but not use it.
inline bool who_carries(Screen& s) {
    if (one_bag()) for (int slot = 0; slot < party_slots; ++slot) if (active(s, slot)) stock(s).make_room(slot, 1);
    if (one_bag() && !(memory::read_item(s.game_before(), s.look(chosen_thing)).kind & 15) && room_in_bag(s, slot_at(s, 0))) return at_once(s, s.look(member_type + slot_at(s, 0)));      // only what is worn is for somebody
    s.open_window(s.look(0x2077), s.look(0x2078), either(11, 9), 11);
    in_menu_bank(s, [&] {
        s.pen(1, 1);
        for (int i = 0; i < party_slots; ++i) {
            const int slot = slot_at(s, i); s.add_choice(); s.set(chosen_slot, slot);
            if (active(s, slot)) {
                const int room = room_in_bag(s, slot); int colour = 0x84;
                if (room) { const bool fits = can_wear(s, slot); colour = s.look(item) & 0x10 || fits ? 0x81 : 0x82; }
                write_member(s, slot, colour); s.set(0x2073, either(18, 15)); s.set(either(0x649A, 0x7B07), '0' + room); s.print(words::room_in_bag); s.colour_back();
            } else s.print(words::empty_name);
            if (!end_row(s)) return;
        }
    });
    s.set(last_member, s.look(argument));
    return ask_beside<0x766B>(s);
}
inline bool ask_who(Screen& s) { const int first = s.look(last_member); s.choose(first < party_slots ? first : 1, either(3, 2)); return s.wait(0x767B); }
inline bool who(Screen& s, int a) {
    if (a & 0x80) return finished(s, went_back);
    s.set(last_member, a); const int type = s.look(member_type + s.look(order + a - 1));
    if (type && type < 0x80) return finished(s, type);
    ask_who(s); s.sound(6); return s.fine();                         // nobody there
}

// ---- after buying: put it on right away?
inline bool can_equip(Screen& s) {
    const int place = place_of(s, s.look(wanted_member)); bool yes = false;
    if (place >= 0) { s.set(chosen_slot, slot_at(s, place)); yes = can_wear(s, slot_at(s, place)); }
    leave_result(s, yes); return next_command(s);
}
inline bool equip_it(Screen& s) {
    const int at = s.look(position_in_bags), slot = at >> 3; int place = 0;
    while (place < party_slots && slot_at(s, place) != slot) ++place;
    if (place == party_slots) return s.give_up();
    s.set(chosen_place, place); s.with.a = at & 7; s.with.x = place; return s.go(0x7382);      // "equip from bag" in party_routines.hpp, by the original's call
}
inline bool take_from_bag(Screen& s) {
    const int at = s.look(position_in_bags); leave_result(s, s.look(bags + at));
    int i = at; for (; (i & 7) != 7; ++i) s.set(bags + i, s.look(bags + i + 1));
    s.set(bags + i, 0); return next_command(s);
}
inline bool name_for_message(Screen& s) { s.fill_in(s.nth(words::item_names, s.look(argument))); return next_command(s); }

// ---- the storehouse
inline bool show_stored(Screen& s) {
    in_menu_bank(s, [&] {
        using namespace item_list;
        int n = 0; for (; n < storage_size; ++n) { const int number = s.look(0xE7BD + n); if (!number) break; s.set(list + n, number); }
        s.set(worn, 0); s.set(list_length, n); if (!n) return;
        s.set(top, 11); start(s, 0); s.set(left, 11); s.set(details_at, 0);
    });
    return s.wait(0x7712);
}
inline bool take_out(Screen& s, int a) {
    if (a == went_back) return finished(s, nothing);
    s.set(position_in_bags, a - 1); return finished(s, s.look(0xE7BD + ((a - 1) & 0xFF)));
}
inline bool show_bag(Screen& s) {
    const int place = place_of(s, s.look(wanted_member));
    if (place < 0) return finished(s, nothing);
    s.set(place_in_order, slot_at(s, place));
    in_menu_bank(s, [&] { using namespace item_list; s.set(worn, 0); s.set(owner, slot_at(s, place)); s.set(top, 11); add_bag(s, slot_at(s, place), 0, 0); start(s, 0xFF); s.set(left, 11); s.set(details_at, 0); });
    return s.wait(0x7753);
}
inline bool put_in(Screen& s, int a) {
    if (a & 0x80) { if (one_bag()) s.set(position_in_bags, came_back); return finished(s, went_back); }
    const int at = s.look(place_in_order) * bag_size + a - 1; s.set(position_in_bags, at);
    return finished(s, s.look(bags + at));
}

// ---- the shop's empty background, and a night at the inn
inline bool hide_map(Screen& s) { return s.call(0x49B1, s.called.a, s.called.x, s.called.y, 0x6463); }
inline bool show_map(Screen& s) { return s.call(0x4A2D, s.called.a, s.called.x, s.called.y, 0x6463); }
inline bool leave_unseen(Screen& s) { if (s.bit(0x2082, 3)) s.bit(0x2084, 6, true); return next_command(s); }
inline bool sleep(Screen& s) {
    for (int slot = 0; slot < party_slots; ++slot) if (active(s, slot)) { s.set(0xE87F + slot, s.look(0xEABB + slot)); s.set(0xE88C + slot, s.look(0xEAC8 + slot)); }
    return next_command(s);
}

inline constexpr LiveRoutine live_table[] = {
    {"shop: new list",       0x6E, 0x7557, {0x9C,0x5E,0x75,0x4C,0x63,0x64,0xA2,0x00}, on_screen<new_list>, false, -1, -1, 6},
    {"shop: sells",          0x6E, 0x755D, {0xA2,0x00,0xB1,0x93,0x9D,0xD4,0xEB,0x20}, on_screen<sells>, false, 1},
    {"shop: goods",          0x6E, 0x7583, {0x20,0x16,0x4B,0x2C,0x8E,0x75,0xE6,0xA1}, on_screen<ask_beside<0x758E>>},
    {"shop: goods shown",    0x6E, 0x758E, {0xF7,0x82,0x20,0x5D,0x48,0x2C,0x05,0x6B}, on_screen<show_goods>},
    {"shop: money",          0x6E, 0x752C, {0xA9,0x15,0x85,0x79,0xA9,0x03,0x85,0x7A}, on_screen<show_money>},
    {"shop: sell",           0x6E, 0x75D1, {0x20,0x16,0x4B,0x2C,0xDC,0x75,0xE6,0xA1}, on_screen<ask_beside<0x75DC>>},
    {"shop: belongings",     0x6E, 0x75DC, {0xF7,0x82,0xAD,0x80,0x32,0x20,0x20,0x76}, on_screen<show_belongings>},
    {"shop: sold",           0x6E, 0x75F2, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x0C,0xC9}, on_screen<menu::answered<sold>>},
    {"shop: whose",          0x6E, 0x7637, {0xA9,0x09,0x85,0x79,0xA9,0x0B,0x85,0x7A}, on_screen<who_gives>},
    {"shop: for whom",       0x6E, 0x764A, {0xA9,0x0B,0x85,0x79,0xA9,0x0B,0x85,0x7A}, on_screen<who_carries>},
    {"shop: ask who",        0x6E, 0x766B, {0xA0,0x03,0xA9,0x00,0xC9,0x05,0x90,0x02}, on_screen<ask_who>, false, 3},
    {"shop: who",            0x6E, 0x767B, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x04,0xA9}, on_screen<menu::answered<who>>},
    {"shop: hide map",       0x6E, 0x76A9, {0x20,0xB1,0x49,0x4C,0x63,0x64,0x3F,0x82}, on_screen<hide_map>},
    {"shop: show map",       0x6E, 0x76A3, {0x20,0x2D,0x4A,0x4C,0x63,0x64,0x20,0xB1}, on_screen<show_map>},
    {"shop: leave unseen",   0x6E, 0x76AF, {0x3F,0x82,0x02,0xE7,0x84,0x4C,0x63,0x64}, on_screen<leave_unseen>},
    {"shop: can equip",      0x6E, 0x76B7, {0xAD,0x80,0x32,0x20,0x20,0x76,0x90,0x03}, on_screen<can_equip>},
    {"shop: equip it",       0x6E, 0x7372, {0xAD,0x81,0x32,0x4A,0x4A,0x4A,0x44,0x11}, on_screen<equip_it>},
    {"take from bag",        0x6E, 0x6D18, {0xAC,0x81,0x32,0xB9,0x05,0xEA,0x48,0x44}, on_screen<take_from_bag>},
    {"name for the message", 0x6E, 0x6D73, {0xA5,0x99,0xA2,0x01,0x20,0x58,0x52,0x4C}, on_screen<name_for_message>},
    {"store: contents",      0x6E, 0x76FE, {0x20,0x16,0x4B,0x2C,0x09,0x77,0xE6,0xA1}, on_screen<ask_beside<0x7709>>},
    {"store: shown",         0x6E, 0x7709, {0x20,0x5D,0x48,0x2C,0x2C,0x6A,0x20,0xC4}, on_screen<show_stored>},
    {"store: taken out",     0x6E, 0x7712, {0xBD,0x24,0x2A,0xF0,0xF8,0xC9,0xFF,0xD0}, on_screen<menu::answered<take_out>>},
    {"store: bag",           0x6E, 0x772F, {0x20,0x16,0x4B,0x2C,0x3A,0x77,0xE6,0xA1}, on_screen<ask_beside<0x773A>>},
    {"store: bag shown",     0x6E, 0x773A, {0xAD,0x80,0x32,0x20,0x20,0x76,0xB0,0x34}, on_screen<show_bag>},
    {"store: put in",        0x6E, 0x7753, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x20,0x3A}, on_screen<menu::answered<put_in>>},
    {"inn: sleep",           0x6E, 0x7790, {0x20,0x69,0x48,0x2C,0xC4,0x7B,0x4C,0x63}, on_screen<sleep>},
};

} // namespace ed::shop
