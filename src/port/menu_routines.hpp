// The menus outside battle: what every screen shows, where, and what happens
// after a choice. The pieces they are built from are in menu_screen.hpp.
//
// Every screen is a task of the original's. It runs until it has to wait (for the
// next picture, or an answer), so each function here is one stretch between two
// waits, and its table entry at the end is the address where that stretch starts.
// Everything a screen remembers stays in the game's memory: saved states work.
#pragma once
#include "../rules/shared_bag.hpp"
#include "menu_screen.hpp"
#include "party_routines.hpp"
#include "settings.hpp"
#include "shop_compare.hpp"
#include "shop_note.hpp"
#include "explain.hpp"
#include <array>

namespace ed::menu {
using language::either;

// ---- what the screens say. Strings of the game, all in the menus' bank; `list`s hold one after the other.
namespace words {
constexpr Text in(int at, int in_japanese = 0) { return {0x6A, std::uint16_t(at), std::uint16_t(in_japanese)}; }
inline constexpr Text
    main_menu = in(0x6342, 0x62C4),                                          // window 10,2 19x5: Equip, Info, Party / Items, Status, System
    equipment = in(0x642C, 0x633E), items = in(0x647B, 0x6393), information = in(0x644D, 0x63E8), status = in(0x7D7C, 0x6461), party = in(0x7E02, 0x64ED), system = in(0x7E47, 0x6534),     // the windows' titles; they stay behind the others
    whose = in(0x6401, 0x634B), which_one = in(0x643D, 0x635B), which_thing = in(0x7D56, 0x643E), which_action = in(0x641A, 0x6384), what_kind = in(0x645D, 0x641A), what_to_do = in(0x63EF, 0x636B),       // questions, on line 7, 11 or 15
    kinds = in(0x6371, 0x63F5), kind_names = in(0x7D40, 0x642C),                     // Equipment, Items, Key Items
    use_swap_drop = in(0x638F, 0x63A0), on_whom = in(0x63DA, 0x63BC), to_whom = in(0x63C5, 0x63BC), drop_this = in(0x63AB, 0x63CC),
    party_choices = in(0x7E0F, 0x64FE), party_names = in(0x7E2B, 0x6517), system_choices = in(0x7E54, 0x6544), system_names = in(0x7E7F, 0x6569),
    text_speeds = in(0x7EA3, 0x6585), walk_speeds = in(0x7EB9, 0x659B), speech = in(0x7ECF),
    nothing_there = in(0x6490, 0x6E64), empty_name = in(0x7E3D, 0x652B), affordable = in(0x7F6D, 0x6638), too_dear = in(0x7F7D, 0x6647),
    half_line = in(0x62F8, 0x637A), line_start = in(0x7D98, 0x6480), blank = in(0x7D9B, 0x6483), nobody = in(0x7F60, 0x6625),
    name_by_place = in(0x6494, 0x6679), name_by_slot = in(0x6477, 0x667C),
    panel_window = in(0x7EDE, 0x65B3), panel = in(0x7EE6, 0x65BB), no_level = in(0x7F3B, 0x6604), level = in(0x7EFB, 0x65CB), high_level = in(0x7F00, 0x65D0), stat_lines = in(0x7D9E, 0x6488);
inline constexpr Text item_names{0x71, 0x65C8, 0x65BD}, action_names{0x71, 0x6BCF, 0x6D30}, odd_action_names{0x71, 0x6595, 0x6595}, people{0x71, 0x6AF6, 0x6C28},
    small_letters{0x69, 0x7BAE, 0x7E29}, detail_colour{0x69, 0x7BAB, 0x7E2D}, detail_lines{0x69, 0x7E40, 0x7AD6}, ranges{0x69, 0x7E86, 0x7B13}, users{0x69, 0x7E9F, 0x7B25}, minus{0x69, 0x7E9B, 0x7B22}, big_letters{0x69, 0x7E29, 0x7E2B}, old_colour{0x69, 0x7E2B, 0x7E30},
    room_in_bag{0x6A, 0x649A, 0x7B06}, status_names{0x6A, 0x7F04, 0x65D4}, short_status_names{0x6A, 0x7F3B, 0x6604};
}

// Memory of the menus. Those from $6000 up are variables inside the code.
enum Memory { buttons = 0x2634, held = 0x2228, order = 0x3226, member_type = 0xE80A, bags = 0xEA05, gold = 0xE7AE, equipped = 0xE9D1,
    chosen_place = 0x3223, place_here = 0x20AE, chosen_slot = 0x3225, item = 0x3241, list = 0xEBD4, list_length = 0x3250, options = 0x2088, last_answer = 0x6264 };
enum Button { confirm = 1, back = 2 };

inline int slot_at(const Screen& s, int place) { return s.look(order + place); }
inline bool active(const Screen& s, int slot) { const int type = s.look(member_type + slot); return type && type < 0x80; }
inline ItemInfo look_up(Screen& s, int number) {
    const auto info = memory::read_item(s.game_before(), number);
    memory::write_item_info(info, [&](std::uint32_t at, std::uint8_t value) { s.put(at, value); });
    return info;
}

// For others who use the menus' lists and panels: those keep their variables in their own bank.
template <class F> void in_menu_bank(Screen& s, F f) { const int bank = s.bank; s.bank = 0x6A; f(); s.bank = bank; }

// ---- pieces many screens use
inline void erase_line(Screen& s, int line) {
    s.pen_to_line(line); s.print(words::line_start);
    for (int i = s.window().width - 1; i > 0; --i) s.print(words::blank);
}
inline void write_line(Screen& s, int line, Text text, int who = 0) { erase_line(s, line); s.pen(1, line); s.print(text, who); }
inline void erase_question(Screen& s, int line) { s.pen(1, line); s.print(words::half_line); }
inline bool ask(Screen& s, int task_at, int wait_at) { s.start_task(task_at); return s.wait(wait_at); }
inline constexpr int choose_member = 0x7D08;                         // the cursor goes over the panels at the left
inline bool leave(Screen& s, int answer) { return s.close_window() && s.answers(answer); }

// Until the one we asked has answered.
template <bool (*then)(Screen&, int)> bool answered(Screen& s) { const int a = s.answer(); return a ? then(s, a) : s.wait(); }

// "Move your allies yourself": a small word on everybody's panel, between the name and the HP, says who
// waits for the player and who decides alone. Five dots high; five bits for each row, "M" uses them all.
inline void draw_tag(Screen& s, int place, bool somebody, bool alone) {
    struct Letter { char name; std::uint8_t rows[5]; };
    static constexpr Letter manual[] = {{'M', {17, 27, 21, 17, 17}}, {'A', {12, 18, 30, 18, 18}}, {'N', {18, 26, 22, 18, 18}}, {'U', {18, 18, 18, 18, 12}}, {'A', {12, 18, 30, 18, 18}}, {'L', {16, 16, 16, 16, 30}}},
        automatic[] = {{'A', {12, 18, 30, 18, 18}}, {'U', {18, 18, 18, 18, 12}}, {'T', {31, 4, 4, 4, 4}}, {'O', {12, 18, 18, 18, 12}}};
    static bool there = false; if (!memory::allies_are_yours && !there) return;
    there = memory::allies_are_yours;                                // switched off meanwhile: the words go
    const int right = s.window().left * 8 + 73, y = s.window().top * 8 + (place * 8 + 16) * 4 + 13;
    const auto put = [&](const Letter& l, int x, int width) { LetterShape shape; shape.width = width; shape.height = 5; for (std::size_t i = 0; i < 5; ++i) shape.rows[i] = std::uint8_t(l.rows[i] << 3); if (!letters::paint(s, shape, x, y, {LetterName::tag, std::uint16_t(l.name)})) s.give_up(); };
    s.colour(0x80 | (alone ? 5 : white));
    for (int x = right - 32; x < right; x += 8) put({' ', {}}, x, 8);
    if (there && somebody && !language::is_japanese()) {
        const auto word = alone ? std::span<const Letter>(automatic) : std::span<const Letter>(manual); const auto wide = [](const Letter& l) { return l.name == 'M' || l.name == 'T' ? 6 : 5; };
        int x = right; for (const auto& l : word) x -= wide(l);
        for (const auto& l : word) { put(l, x, wide(l)); x += wide(l); }
    }
    s.colour_back();
}

// ---- the panels with name, HP and level at the left
inline void draw_panel_itself(Screen& s, int place) {
    const int top = place * 8 + 16, slot = slot_at(s, place);
    s.set(0x71DB, place); s.set(0x73CA, top); s.set(0x7207, slot); s.pen(1, top);
    if (!active(s, slot)) { s.print(words::nobody); return; }
    s.number(0, std::uint32_t(s.look(0xE87F + slot) | s.look(0xE88C + slot) << 8), 3); s.number(1, std::uint32_t(s.look(0xEABB + slot) | s.look(0xEAC8 + slot) << 8), 3);
    s.print(words::panel, place);
    s.pen(either(14, 13), top);
    if (const int trouble = s.bit(0x2083, 0) ? s.look(0xE95C + slot) : 0) {      // in battle: poisoned, asleep ...
        int told = 0;                                                // two of them at most; who is defeated has nothing else
        for (int i = 0; i < 8 && told < 2; ++i) if (trouble & 0x80 >> i) {
            if (told++) { s.pen(either(17, 16), top); s.print(s.nth(words::short_status_names, i)); } else s.print(s.nth(words::status_names, i));
            if (!i) return;
        }
        return;
    }
    const int type = s.look(member_type + slot), level = s.look(0xE99D + slot);
    if (type != atrushan && type != tamrin) { s.print(words::no_level); return; }
    s.number(0, std::uint32_t(level), level >= 100 ? 3 : 2);
    s.print(level >= 100 ? words::high_level : words::level);
}
inline void draw_tag(Screen& s, int place) { const int slot = slot_at(s, place); draw_tag(s, place, active(s, slot), memory::on_auto(s.look(member_type + slot))); }
inline void draw_tags(Screen& s) { s.in_window(s.look(0x711A), [&] { for (int place = 0; place < party_slots; ++place) draw_tag(s, place); }); }
inline void draw_panel(Screen& s, int place) { draw_panel_itself(s, place); draw_tag(s, place); }
inline void draw_panels(Screen& s) { for (int place = 0; place < party_slots; ++place) draw_panel(s, place); s.set(0x70F9, party_slots); s.set(0x7143, party_slots); }

// The picture above them: its size, then its tiles, wait in picture memory, colours half a page further.
inline bool draw_panel_picture(Screen& s) {
    const int from = s.look(0x70FA) << 8; int colours = -1;
    for (int i = 0, free = 1; i < 16 && colours < 0; ++i) {          // a free one of the 16 colour sets
        const int start = s.look(0x2E65 + i);
        if (start >= 0x80 || start > free) { colours = free; for (int k = 15; k > i; --k) { s.set(0x2E65 + k, s.look(0x2E64 + k)); s.set(0x2E75 + k, s.look(0x2E74 + k)); } s.set(0x2E65 + i, free); s.set(0x2E75 + i, free + 1); }
        else free = s.look(0x2E75 + i);
    }
    if (colours < 0 || colours > 15) return s.give_up();
    s.set(0x7345, colours);
    for (int i = 0; i < 16; ++i) s.set16(0x3600 + colours * 32 + i * 2, s.word(from + 0x80 + i));
    s.set(0x221F, 2);
    const int size = s.word(from), width = size & 0xFF, height = size >> 8, first = s.look16(0x311F);
    if (width > 32 || !height || height > 32) return s.give_up();
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) s.set_place(x, 1 + y, std::uint16_t(((s.word(from + 1 + y * width + x) + first) & 0xFFF) | colours << 12));
    s.set(0x2071, 0); s.set(0x2072, 2 + 2 * height);
    return true;
}
inline bool show_panels(Screen& s) {
    if (!s.bit(0x2080, 5)) {
        s.bit(0x2080, 5, true); s.print(words::panel_window); s.set(0x711A, s.windows_open() - 1);
        for (int i = 0; i < 6; ++i) s.line_across(i * 4 + 8);
        if (!draw_panel_picture(s)) return false;
    }
    s.in_window(s.look(0x711A), [&] { draw_panels(s); });
    return s.fine();
}
inline bool empty_panels(Screen& s) {
    if (s.bit(0x2080, 5)) { s.in_window(s.look(0x711A), [&] { s.pen_to_line(16); for (int i = 0; i < party_slots; ++i) s.print(words::nobody); }); s.set(0x7143, 0); }
    return s.fine();
}
inline bool show_panel_of(Screen& s, int slot) {
    s.set(0x718B, slot); int place = 0; while (place < party_slots && slot_at(s, place) != slot) ++place;
    s.in_window(s.look(0x711A), [&] { draw_panel(s, place < party_slots ? place : 0); });
    return s.fine();
}
inline bool hide_panels(Screen& s) {
    if (!s.bit(0x2080, 5)) return s.fine();
    const int colours = s.look(0x7345); int i = 0; while (i < 16 && s.look(0x2E65 + i) != colours) ++i;
    if (i == 16) return s.give_up();
    for (; i < 15; ++i) { s.set(0x2E65 + i, s.look(0x2E66 + i)); s.set(0x2E75 + i, s.look(0x2E76 + i)); }
    s.set(0x2E74, 0xFF); s.set(0x2E84, 0xFF);
    if (s.bit(0x2082, 3)) s.bit(0x2084, 6, true);                    // the map is drawn anew anyway
    s.close_window(); s.bit(0x2080, 5, false); return s.fine();
}
inline bool panel_of(Screen& s) { return show_panel_of(s, s.called.x); }

// Which member? Only those who are there.
inline bool ask_member(Screen& s, int first, int picture) {
    s.set(0x7D09, first); s.choose(first, picture); s.set(0x279E + s.cursor_task, 3);
    return s.wait(0x7D15);
}
inline bool which_member(Screen& s) { return ask_member(s, s.look(0x7D09), s.called.y); }
inline bool member_chosen(Screen& s, int a) {
    s.set(0x7D09, a);
    if (a < 0x80 && !active(s, slot_at(s, a - 1))) { ask_member(s, a, a); s.sound(6); return s.fine(); }
    return s.answers(a);
}

// ---- "One bag for everybody": ../rules/shared_bag.hpp on the game's memory
inline bool one_bag() { return extras().shared_bag != 0; }
inline constexpr int storehouse = 0xE7BD;
inline auto stock(Screen& s) {
    const auto at = [](int place) { return place < 40 ? bags + place : storehouse + place - 40; };
    return SharedBag([&s, at](int place) { return s.look(at(place)); }, [&s, at](int place, int item) { s.set(at(place), item); }, [&s](int slot) { return s.look(member_type + slot) != 0; });
}
template <class Wanted> std::vector<int> things(Screen& s, Wanted wanted) {
    const auto info = [&](int number) { return memory::read_item(s.game_before(), number); };
    return stock(s).kinds([&](int number) { return number < item_count && wanted(info(number)); }, [&](int number) { const int kind = info(number).kind & 0x1F; return kind & 0x10 ? 0 : kind; });
}
inline std::vector<int> all_things(Screen& s) { return things(s, [](const ItemInfo&) { return true; }); }
inline std::vector<int> wearable_things(Screen& s, int slot) { const int type = s.look(member_type + slot); return things(s, [type](const ItemInfo& i) { return i.kind & 15 && i.usable_by(type); }); }
inline std::vector<int> usable_things(Screen& s) { return things(s, [](const ItemInfo& i) { return i.kind & 0x10; }); }
// What was chosen from such a list comes into this bag: its place there, or -1.
inline int bring(Screen& s, const std::vector<int>& list, int chosen, int slot) { return chosen >= 1 && chosen <= int(list.size()) ? stock(s).bring(list[std::size_t(chosen - 1)], slot) : -1; }

// ---- lists of items
namespace item_list {
enum : int { rows = 0x6A26, wanted_kinds = 0x6A27, first = 0x6A28, worn = 0x6A29, last_first = 0x6A2A, owner = 0x6A2B, details_at = 0x6BA2, picture = 0x6BAF,
    top = 0x6D52, width = 0x6D56, left = 0x6D5A, place = 0x208D, selling = 0x6E44, bag_places = 0xEBDC, tops = 0xEBE4, prices = 0xEBEC };      // prices: low bytes, high bytes
inline bool of_actions(const Screen& s) { return s.bit(0x2084, 7); }
inline bool of_goods(const Screen& s) { return s.bit(0x2082, 7); }
inline bool shows_details(const Screen& s) { return !of_actions(s) && (of_goods(s) || !(s.look(owner) & 0xC0)); }
inline bool worn_first(const Screen& s) { return !of_actions(s) && !of_goods(s) && s.look(worn); }

inline void add_worn(Screen& s, int slot) { for (int i = 0; i < equipment_slots; ++i) s.set(list + i, s.look(equipped + 13 * i + slot)); s.set(worn, equipment_slots); }
// Puts a bag in the list: all eight places, or, for certain kinds, each sort of item once.
inline int add_bag(Screen& s, int slot, int length, int kinds) {
    s.set(0x6EDC, kinds); s.set(0x6F05, slot * bag_size + bag_size);
    for (int i = 0; i < bag_size; ++i) {
        const int number = s.look(bags + slot * bag_size + i); s.set(0x6EFA, number);
        if (kinds) {
            if (!(look_up(s, number).kind & kinds)) continue;
            bool there = false; for (int k = 0; k < length; ++k) there |= s.look(list + k) == number;
            if (there) continue;
        }
        s.set(list + length++, number);
        if (length >= 0x80) break;
    }
    s.set(list_length, length);
    return length;
}
inline void open_details(Screen& s, int left) {
    s.set(0x2084, s.look(0x2084));
    const int old = s.bank; s.bank = 0x69;
    s.open_window(left, 12, 11, 16); s.line_across(10);
    s.set(0x7BB0, s.look(Screen::menu_start)); s.set(0x7C4B, 0xFF); s.set(0x7BEE, s.start_helper(0x7BF2));
    s.bank = old;
}

// Lists of the common stock have an odd number of rows (the shop's five aside), so that nothing more has to be kept.
inline bool counted(const Screen& s) { return one_bag() && !of_actions(s) && (of_goods(s) ? s.look(selling) != 0 : s.look(rows) >= 9 && s.look(rows) & 1); }
inline constexpr int sell_rate_here = 0xEC50;                         // the end of the list: prices are worked out for each row
inline int price_at(Screen& s, int at) {
    if (counted(s)) return look_up(s, s.look(list + at)).price * s.look(sell_rate_here) >> 8;
    return s.look(tops + at) | s.look(prices + at) << 8;
}
inline void draw_count(Screen& s, int number) {
    const auto text = std::to_string(stock(s).count(number)); s.pen(s.look(width) * 2 - 1 - int(text.size()) * 2 + (text.size() > 1 ? 1 : 0), s.get(memory::pen_y)); s.print(std::string_view("\x06" + text + "\x07"));
}

// Grey: this member can't use it, or it isn't what is asked for.
inline Colour colour_of(Screen& s, int number) {
    if (s.look(owner) & 0x80) return white;
    const auto info = look_up(s, number); const int kinds = s.look(wanted_kinds);
    if (!kinds) return white;
    if (!(info.kind & kinds)) return grey;
    return !s.look(worn) || info.usable_by(s.look(member_type + (s.look(owner) & 0x3F))) ? white : grey;
}
inline void draw_row(Screen& s, int row) {
    const int at = s.look(first) + row, number = s.look(list + at);
    if (of_actions(s)) { s.print_name(number >= 0xFD ? words::odd_action_names : words::action_names, number >= 0xFD ? number - 0xFD : number); return; }
    if (of_goods(s)) {                                               // name and price, grey if it can't be bought or sold
        const std::uint32_t price = std::uint32_t(price_at(s, at)), money = std::uint32_t(s.look(gold) | s.look(gold + 1) << 8 | s.look(gold + 2) << 16);
        s.number(0, price, 5); for (int i = 0; i < 3; ++i) s.set(0x3471 + i, int(price >> 8 * i));
        s.fill_in(s.nth(words::item_names, number)); s.print((s.look(selling) ? price > 0 : money >= price) ? words::affordable : words::too_dear); return;
    }
    s.set(0x6E72, number); s.colour(colour_of(s, number));
    if (!number) { s.print(words::nothing_there); return; }
    s.print_name(words::item_names, number); s.colour(white);
    if (counted(s) && at >= s.look(worn)) draw_count(s, number);
}
inline void draw_rows(Screen& s, bool with_line = true) {
    if (with_line && worn_first(s)) s.line_across(9);
    s.pen(1, 1);
    for (int row = 0; row == 0 || (row < s.look(list_length) && row < s.look(rows)); ++row) {
        s.set(0x6DDD, row);
        if (row == 4 && worn_first(s)) s.pen_to_line(s.get(memory::pen_y) + 2);
        if (!letters::new_line_unless_empty(s)) { s.give_up(); return; }
        s.add_choice(); draw_row(s, row);
        if (!s.fine()) return;
    }
}
inline void open_list(Screen& s) {
    const int height = std::min(s.look(list_length), s.look(rows)) * 2 + 1;
    if (of_actions(s)) s.open_window(2, 6, 13, height);
    else if (of_goods(s)) s.open_window(11, 12, 21, height);
    else s.open_window(s.look(left), s.look(top), s.look(width), height + (s.look(worn) ? 1 : 0));
    draw_rows(s);
}

inline bool ask_row(Screen& s) {
    s.choose(s.look(s.look16(place)), of_actions(s) ? 6 : s.look(picture));
    s.set(0x27C4 + s.cursor_task, 1);                                // the cursor doesn't wrap around: at the edge the list moves
    return s.wait(0x6BE0);
}
inline bool begin(Screen& s) {
    const int length = s.look(list_length);
    if (!length) return s.answers(0x80);
    const int last = std::max(0, length - s.look(rows)), memory_at = s.look16(place) + 1;
    s.set(last_first, last); s.set(first, std::min(s.look(memory_at), last));
    if (of_goods(s)) shop_compare::open(s);
    if (shows_details(s)) open_details(s, s.look(details_at));
    open_list(s);
    return ask_row(s);
}
inline bool show_details(Screen& s) {                                // of the item under the cursor
    const int number = s.look(list + ((s.look(0x2752 + s.look(0x2091)) + s.look(first)) & 0xFF));
    if (shows_details(s)) s.set(0x69, 0x7C49, number);
    if (of_goods(s)) shop_compare::show(s, number);
    if (of_goods(s) || (shows_details(s) && s.look(worn))) {
        shop_note::Note n; n.mode = of_goods(s) ? shop_note::in_shop : shop_note::member; n.number = number; n.pictures = 3; n.slot = s.look(owner) & 0x3F;
        n.worn = n.mode == shop_note::member && ((s.look(0x2752 + s.look(0x2091)) + s.look(first)) & 0xFF) < s.look(worn);
        if (n.mode == shop_note::in_shop) for (; n.count < int(n.goods.size()) && n.count < s.look(rows) && s.look(first) + n.count < s.look(list_length); ++n.count) n.goods[std::size_t(n.count)] = s.look(list + s.look(first) + n.count);
        shop_note::note = n;
    }
    if (!of_actions(s) && !language::is_japanese()) explain::on(s.look(owner) & 0x80 && !of_goods(s) ? explain::story_item : explain::item, number);
    return s.wait();
}
inline bool scroll(Screen& s, int way) {                             // right and left: a page
    const int now = s.look(first), page = s.look(rows), last = s.look(last_first); s.set(0x2A24 + s.me(), 0);
    const int to = way == 0 ? std::min(now + page, last) : way == 1 ? std::min(now + 1, last) : way == 2 ? std::max(now - page, 0) : std::max(now - 1, 0);
    if (to == now) return show_details(s);
    s.set(first, to);
    if (way == 0 || way == 2) { s.clear(); draw_rows(s, false); }
    else {
        if (!(way == 1 ? letters::text_up(s) : letters::text_down(s))) return s.give_up();
        const int row = way == 1 ? page - 1 : 0; s.pen_at_choice(row); draw_row(s, row);
    }
    s.set(0x2778 + s.look(0x2091), 0); s.sound(5);
    return show_details(s);
}
inline bool can_choose(Screen& s, int at) {
    if (of_actions(s) || of_goods(s) || !s.look(wanted_kinds)) return true;
    const int number = s.look(list + at);
    if (!number) return false;
    if (s.look(owner) & 0x80) return true;
    const auto info = look_up(s, number);
    return (info.kind & s.look(wanted_kinds)) && (!s.look(worn) || info.usable_by(s.look(member_type + (s.look(owner) & 0x3F))));
}
inline bool step(Screen& s) {
    int a = s.answer(); if (!a) return show_details(s);
    s.set(s.look16(place), a);
    if (a & 0x80) a = 0xFF;
    else if (a & 0x40) return scroll(s, a & 3);
    else {
        a = (a + s.look(first)) & 0xFF; s.set(0x6C41, a);
        if (!can_choose(s, a - 1)) { ask_row(s); s.sound(6); return s.fine(); }
        if (!of_actions(s) && !of_goods(s)) { const int in_bag = a - s.look(worn); a = in_bag > 0 ? in_bag : a | 0x80; }      // bit 7: something worn
    }
    s.set(s.look16(place) + 1, s.look(first));
    s.close_window();
    if (shows_details(s)) { s.close_window(); s.remove_task(s.look(0x69, 0x7BEE)); }
    shop_compare::close(s);
    s.bit(0x2084, 7, false); s.bit(0x2082, 7, false);
    return s.answers(a);
}

inline bool start(Screen& s, int kinds) {
    s.set(width, 11); s.set(left, 32 - 11); s.set(wanted_kinds, kinds); s.set(details_at, 10); s.set(picture, 14); s.set16(place, 0x35A2);
    s.bit(0x2084, 7, false); s.bit(0x2082, 7, false); s.set(rows, s.look(worn) ? 12 : 8);
    s.start_task(0x6B71); return s.fine();
}
// The common stock, behind what is worn if that comes first.
inline bool of_stock(Screen& s, const std::vector<int>& all, int kinds) {
    int length = s.look(worn); for (const int number : all) if (length < 0x7C) s.set(list + length++, number);
    s.set(list_length, length); if (!start(s, kinds)) return false;
    s.set(rows, s.look(worn) ? 11 : 9); s.set(width, 13); s.set(left, 32 - 13); s.set(details_at, 8);
    return s.fine();
}
inline bool of_member(Screen& s, int at_place, int kinds) {          // what they wear, then the bag
    const int slot = slot_at(s, at_place); s.set(owner, slot); add_worn(s, slot); s.set(top, 2);
    if (one_bag()) return of_stock(s, wearable_things(s, slot), kinds);
    add_bag(s, slot, equipment_slots, 0); return start(s, kinds);
}
inline bool of_bag(Screen& s, int at_place, int top_line, int kinds) {
    const int slot = slot_at(s, at_place); s.set(top, top_line); s.set(0x6AAC, 0); s.set(worn, 0); s.set(owner, slot); add_bag(s, slot, 0, 0);
    return start(s, kinds);
}
// In a fight: only things that help there. The window stands where the last one stood.
inline bool bag_in_fight(Screen& s) {
    const int slot = slot_at(s, s.called.y); s.set(0x6AAC, 0x40); s.set(worn, 0); s.set(owner, slot | 0x40);
    if (one_bag()) return of_stock(s, usable_things(s), s.called.a);
    add_bag(s, slot, 0, 0);
    return start(s, s.called.a);
}
// Everything of these kinds that anybody has or wears, each sort once.
inline bool of_kinds(Screen& s, int kinds) {
    s.set(0x6A67, kinds); s.set(0x6F16, kinds); int length = 0;
    for (int kind = 1; kind < 0x100 && length < 0x80; kind <<= 1) {
        if (!(kinds & kind)) continue;
        s.set(0x6F35, kind);
        for (int p = 0; p < party_slots && length < 0x80; ++p) {
            const int slot = slot_at(s, p); if (!active(s, slot)) continue;
            for (int i = 0; i < equipment_slots; ++i) if (kind == 1 << i) if (const int number = s.look(equipped + 13 * i + slot)) {
                bool there = false; for (int k = 0; k < length; ++k) there |= s.look(list + k) == number;
                if (!there) s.set(list + length++, number);
            }
            if (length < 0x80) length = add_bag(s, slot, length, kind);
        }
    }
    if (one_bag()) {                                                 // the storehouse too
        for (const int number : things(s, [kinds](const ItemInfo& i) { return (i.kind & kinds) != 0; })) { bool there = false; for (int k = 0; k < length; ++k) there |= s.look(list + k) == number; if (!there && length < 0x7C) s.set(list + length++, number); }
        s.set(list_length, length);
    }
    if (!s.look(list_length)) return s.fine();
    s.set(worn, 0); s.set(owner, 0); s.set(top, 2); return start(s, kinds);
}
inline bool story_flag(const Screen& s, int number) { return s.look(0xECF4 + (number >> 3)) >> (number & 7) & 1; }
inline bool of_key_items(Screen& s) {
    int length = 0; s.set(owner, 0x80);
    for (int i = 0; i < 0x72; i += 3) if (story_flag(s, s.look16(0x6FBF + i))) s.set(list + length++, s.look(0x6FC1 + i));
    s.set(list_length, length); s.set(worn, 0); s.set(width, 12); s.set(top, 2); s.set(left, 20); s.set(details_at, 10); s.set(picture, 5); s.set16(place, 0x35A2);
    s.bit(0x2084, 7, false); s.bit(0x2082, 7, false); s.set(rows, 8); s.start_task(0x6B71);
    return s.fine();
}
} // namespace item_list

// ---- details of the item under the cursor, one line per picture so that the cursor stays quick
namespace details {
template <class F> void on_window(Screen& s, F f) {                  // the list lies above it
    s.in_window(s.windows_open() - 2, [&] { s.set(0x7BB1, s.look(Screen::menu_start)); s.set(Screen::menu_start, s.look(0x7BB0)); f(); });
    s.set(Screen::menu_start, s.look(0x7BB1));
}
inline int& line_of(int& v) { return v; }
inline bool next_line(Screen& s, int again, int last, int then) { const int at = 0x2778 + s.me(), line = s.look(at) + 1; s.set(at, line); return s.wait(line < last ? again : then); }
inline bool begin(Screen& s) {
    if (s.look(0x7C4B)) { s.set(0x2778 + s.me(), 0); return s.wait(0x7BFF); }
    on_window(s, [&] { s.clear(); s.line_across(10); });
    return s.wait(0x7C42);
}
template <bool (*work)(Screen&)> bool unless_changed(Screen& s) {
    if (s.look(0x7C49) == s.look(0x7C4B)) return work(s);
    s.set(0x7C4B, s.look(0x7C49)); return begin(s);
}
inline bool name(Screen& s) {
    on_window(s, [&] { erase_line(s, 1); s.pen(1, 1); s.print_name(words::item_names, s.look(0x7C4B)); s.colour(white); });
    return next_line(s, 0x7C08, 0, 0x7C08);
}
// Attack, defense, intelligence, agility, action points, cost of an attack, range.
inline bool number(Screen& s) {
    on_window(s, [&] {
        s.set(either(0x7BAC, 0x7E2E), 0x80 | 3); s.print(words::small_letters); s.print(words::detail_colour);
        const int n = s.look(0x2778 + s.me()) - 1; s.pen_to_line(n * 2 + 5);
        const auto info = look_up(s, s.look(0x7C4B));
        const auto amount = [&](ItemEffect e) { s.number(0, info.effect == e ? std::uint16_t(info.amount) : 0u, 5); };
        const auto size = [](int v) { return std::uint32_t(std::abs(v)); };
        switch (n) {
        case 0: amount(ItemEffect(1)); break;
        case 1: amount(ItemEffect(2)); break;
        case 2: s.number(0, std::uint8_t(info.intelligence), 3); break;
        case 3: s.number(0, size(info.agility), 3); break;
        case 4: s.number(0, size(info.action_points), 3); break;
        case 5: s.number(0, info.attack_cost, 3); break;
        case 6: s.pen(either(13, 15), n * 2 + 5); s.print(s.nth(words::ranges, !(info.kind & 1) ? 0 : info.range < 10 ? 1 : 2)); s.set(0xEDD5, 0x69); break;
        default: s.give_up(); return;
        }
        s.pen(1, s.get(memory::pen_y)); s.print(s.nth(words::detail_lines, n));
        const int value = n == 3 ? info.agility : n == 4 ? info.action_points : 0;
        if (value < 0) { s.set(0x2073, value >= -9 ? 17 : value >= -99 ? 15 : 13); s.print(words::minus); }
        s.print(words::big_letters); s.print(words::old_colour);
    });
    return next_line(s, 0x7C08, 8, 0x7C1B);
}
inline bool user(Screen& s) {
    on_window(s, [&] {
        const int place = s.look(0x2778 + s.me()) - 8, slot = slot_at(s, place), type = s.look(member_type + slot); s.set(0x7DED, place);
        ItemInfo info; info.kind = std::uint8_t(s.look(item)); info.users_high = std::uint8_t(s.look(item + 1)); info.users_low = std::uint8_t(s.look(item + 2));
        s.colour(info.kind & 0x10 || info.usable_by(type) ? 2 : grey); s.print(words::small_letters);
        s.pen(1, place * 2 + 21); s.print(s.nth(words::users, type < 0x10 ? type : 0));
        s.print(words::big_letters); s.print(words::old_colour);
    });
    return next_line(s, 0x7C1B, 13, 0x7C42);
}
inline bool rest(Screen& s) { return s.wait(); }
} // namespace details

// ---- the main menu
inline bool ask_main(Screen& s) { s.print(words::main_menu); s.choose(s.look(last_answer), 13); return s.wait(0x626D); }
inline bool open_main_menu(Screen& s) { s.bit(0x2080, 4, true); show_panels(s); ask_main(s); s.sound(2); return s.fine(); }
inline bool main_chosen(Screen& s, int a) { s.set(last_answer, a); s.close_window(); return s.go(a & 0x80 ? 0x627A : 0x6286); }
inline bool open_screen(Screen& s) { const int at = s.look16(0x62B1 + (s.look(last_answer) - 1) * 2); s.start_task(0x20, s.bank, at); s.set16(0x202A, at); return s.wait(0x62A4); }
inline bool screen_left(Screen& s, int a) { return a & 0x80 ? ask_main(s) : s.go(0x627A); }

// Walking around: a button opens a menu, a direction starts a step.
inline bool idle(Screen& s) {
    constexpr int pressed = 0x346F;
    const int now = s.look(buttons) | s.look(pressed); s.set(pressed, now);
    if (s.bit(0x2082, 4) || s.bit(0x2081, 0) || s.bit(0x2083, 0)) { s.set(pressed, 0); return s.wait(); }
    const int leader = s.look(0x2FEF); if (s.look(0x28F4 + leader) < 0x80) return s.wait();
    if (one_bag()) stock(s).settle();                                // nothing else is going on: there is always room for what comes next
    s.set(pressed, 0);
    if (now & back && !item_list::story_flag(s, 0x2AA)) return s.go(0x6256);     // the story can take the menu away
    if (now & 4) return s.go(0x60EB);
    if (now & 8) return s.go(0x60C3);
    if (s.look(0x20BA) & 1) return s.go(0x61D8);                     // something to look at or to talk to
    if (s.look(0x20BA) & 2) return s.go(0x6148);
    const int way = s.look(0x421B + ((now | s.look(held)) >> 4));
    if (way & 0x80) return s.wait(0x603B);
    const bool run = bool(s.look(held) & 1) != bool(extras().always_run);
    const int speed = run ? 0x40 : s.look(0x322D);
    s.set(0x28F4 + leader, way); s.set(0x3274, 0xFF); s.set(0x322E, speed); s.set(0x2940 + leader, speed);
    return s.wait(0x603B);
}

// ---- Equip
namespace equip {
inline bool ask_whose(Screen& s) { s.print(words::whose); return ask(s, choose_member, 0x73EC); }
inline bool open(Screen& s) { s.print(words::equipment); s.line_across(3); return ask_whose(s); }
inline bool ask_which(Screen& s) { s.print(words::which_one); item_list::of_member(s, s.look(place_here), 0x0F); return s.wait(0x7423); }
inline void remember_member(Screen& s, int a) { s.set(chosen_place, a - 1); s.set(place_here, a - 1); write_line(s, 7, words::name_by_place, a - 1); }
inline bool whose(Screen& s, int a) {
    if (a & 0x80) return leave(s, a);
    remember_member(s, a); s.set(0x35A2, 4); s.set(0x35A3, 0);
    return ask_which(s);
}
inline bool which(Screen& s, int a) {
    if (a == 0xFF) { erase_question(s, 11); return ask_whose(s); }
    if (one_bag()) {                                                 // the bag needs room for what is taken off, or the thing itself
        const int slot = slot_at(s, s.look(chosen_place));
        if (a & 0x80) stock(s).make_room(slot, 1); else if (const int at = bring(s, wearable_things(s, slot), a, slot); at >= 0) a = at + 1; else return s.give_up();
    }
    return a & 0x80 ? s.call(0x6953, (a & 0x7F) - 1, 0, 0, 0x7442) : s.call(0x68FD, a - 1, 0, 0, 0x7438);       // take it off, or put it on
}
inline bool again(Screen& s) { erase_question(s, 11); return ask_which(s); }
} // namespace equip

// ---- Items
namespace items {
inline int use_colour() { return either(0x6395, 0x63A6); }
inline int drop_colour() { return either(0x63A3, 0x63B4); }
inline constexpr int position = 0x74DD, position_of_all = 0x74F2, allowed = 0x81, forbidden = 0x84;
inline bool ask_whose(Screen& s) { s.print(words::whose); return ask(s, choose_member, 0x747F); }
inline bool ask_which(Screen& s);
inline bool open(Screen& s) {
    s.print(words::items); s.line_across(3); if (!one_bag()) return ask_whose(s);
    s.set(chosen_place, 0); s.set(place_here, 0); s.set(0x35A2, 0); s.set(0x35A3, 0); return ask_which(s);       // nobody's in particular: the leader fetches it
}
inline bool ask_which(Screen& s) {
    s.print(words::which_one);
    if (one_bag()) { s.set(item_list::top, 2); s.set(0x6AAC, 0); s.set(item_list::worn, 0); s.set(item_list::owner, slot_at(s, 0)); item_list::of_stock(s, all_things(s), 0xFF); return s.wait(0x74B7); }
    item_list::of_bag(s, s.look(place_here), 2, 0xFF); return s.wait(0x74B7); }
inline bool whose(Screen& s, int a) {
    if (a & 0x80) return leave(s, a);
    equip::remember_member(s, a); s.set(0x35A2, 0); s.set(0x35A3, 0);
    return ask_which(s);
}
inline bool ask_action(Screen& s, int first) { s.choose(first, 13); return s.wait(0x752B); }
inline bool offer_actions(Screen& s) {
    erase_question(s, 11); s.pen(1, 11);
    const int at = slot_at(s, s.look(chosen_place)) * bag_size + s.look(position), number = s.look(bags + at); s.set(position_of_all, at);
    s.print_name(words::item_names, number); s.print(words::what_to_do);
    const auto info = look_up(s, number); const int amount = info.amount & 0xFF;
    const bool usable = info.effect == ItemEffect(3) && amount && (amount < 0x80 || amount >= 0xFE);
    s.set(use_colour(), usable ? allowed : forbidden); s.set(drop_colour(), info.price ? allowed : forbidden);
    s.print(words::use_swap_drop);
    if (one_bag() && !language::is_japanese() && !translation::now) { s.pen_at_choice(1); s.colour(0x80 | grey); s.print(std::string_view("Swap")); s.colour_back(); }      // with whom?
    return ask_action(s, s.bank);
}
inline bool which(Screen& s, int a) {
    if (a & 0x80) { if (one_bag()) return leave(s, a); erase_question(s, 11); return ask_whose(s); }
    if (one_bag()) { const int at = bring(s, all_things(s), a, slot_at(s, 0)); if (at < 0) return s.give_up(); a = at + 1; }
    s.set(position, a - 1); return offer_actions(s);
}
inline bool action(Screen& s, int a) {
    if ((a == 1 && s.look(use_colour()) != allowed) || (a == 2 && one_bag()) || (a == 3 && s.look(drop_colour()) != allowed)) { ask_action(s, a); s.sound(6); return s.fine(); }
    s.close_window();
    if (a & 0x80) { erase_question(s, 15); return ask_which(s); }
    return a <= 3 ? s.go(s.look16(0x7575 + (a - 1) * 2)) : s.give_up();
}
inline bool use(Screen& s) {
    const int at = slot_at(s, s.look(chosen_place)) * bag_size + s.look(position); s.set(0x75B5, at);
    if (!PartyRules::usable(look_up(s, s.look(bags + at)))) { s.next = 0x75B4; s.with = {0, at, s.called.y, 0}; return s.fine(); }      // for everybody, like the Tent: no need to ask for whom
    s.print(words::on_whom); return ask(s, choose_member, 0x75A5);
}
inline bool on_whom(Screen& s, int a) {
    s.close_window();
    if (a & 0x80) return leave(s, 0x80);
    s.next = 0x75AF; s.with.a = a; return s.fine();                  // the message and the effect
}
inline bool used(Screen& s, int a) {
    if (a == 1) s.close_window();
    if (one_bag()) { erase_question(s, 11); erase_question(s, 15); return ask_which(s); }             // often one isn't enough
    return leave(s, 0x80);
}
inline bool swap(Screen& s) { s.print(words::to_whom); return ask(s, choose_member, 0x75DA); }
inline bool to_whom(Screen& s, int a) {
    if (a & 0x80) { s.close_window(); return offer_actions(s); }
    s.set(0x761B, slot_at(s, a - 1) * bag_size);
    write_line(s, 1, words::name_by_place, a - 1); item_list::of_bag(s, a - 1, 5, 0);
    return s.wait(0x7611);
}
inline bool swap_with(Screen& s, int a) {
    if (a & 0x80) { s.close_window(); return offer_actions(s); }
    const int mine = bags + s.look(position_of_all), theirs = bags + a - 1 + s.look(0x761B), given = s.look(mine); s.set(0x762D, given);
    s.set(mine, s.look(theirs)); s.set(theirs, given);
    s.close_window(); return leave(s, 0x80);
}
inline bool drop(Screen& s) { s.print(words::drop_this); s.choose(s.bank, 13); return s.wait(0x7645); }
inline bool drop_it(Screen& s, int a) {
    s.close_window();
    if (a & 0x80) return offer_actions(s);
    if (a == 2) { erase_question(s, 15); return ask_which(s); }
    return s.go(0x765C);
}
} // namespace items

// ---- Info
namespace information {
inline constexpr int kind = 0x76AA;
inline bool ask_kind(Screen& s) { s.choose(s.look(kind), either(3, 2)); return s.wait(0x76B3); }
inline bool open(Screen& s) { s.print(words::information); s.line_across(3); s.set(kind, 0); erase_line(s, 7); s.print(words::what_kind); s.print(words::kinds); return ask_kind(s); }
inline bool kind_chosen(Screen& s, int a) {
    s.close_window();
    if (a & 0x80) return leave(s, 0xFF);
    s.set(kind, a); write_line(s, 7, s.nth(words::kind_names, a - 1)); s.set(0x35A2, 0); s.set(0x35A3, 0);
    s.print(words::which_thing);
    if (a > 3) return s.give_up();
    if (a == 3) item_list::of_key_items(s); else item_list::of_kinds(s, a == 1 ? 0x0F : 0x10);
    if (!s.look(list_length)) return s.go(0x7706);                   // "Not carrying anything."
    return s.wait(a == 3 ? 0x7720 : 0x76FE);
}
inline bool seen(Screen& s, int) { return leave(s, 0xFF); }
inline bool key_item(Screen& s, int a) { if (a & 0x80) return leave(s, 0xFF); s.next = 0x772A; s.with.a = a; return s.fine(); }
} // namespace information

// ---- Party: who walks where
namespace party_order {
enum : int { old_order = 0x7925, taken = 0x792A, cursor = 0x7983, done = 0x79A1 };
// "Control", an extra: who waits for the player in fights, and who decides alone.
inline constexpr int control = 3, asks_control = 0x40;               // the latter in `taken`, which has five bits otherwise
inline bool has_control() { return memory::allies_are_yours && !language::is_japanese(); }
inline bool ask_action(Screen& s) {
    s.print(words::which_action);
    if (!has_control()) s.print(words::party_choices);
    else {
        s.open_window(21, 2, 10, 7);
        for (int i = 0; i < 3; ++i) { s.pen(1, 1 + i * 4); s.add_choice(); if (i < 2) s.print(s.nth(words::party_names, i)); else s.print(std::string_view("Control")); }
    }
    s.choose(s.bank, either(4, 2)); return s.wait(0x794D); }
inline bool open(Screen& s) { s.print(words::party); s.line_across(3); return ask_action(s); }
inline bool is_taken(const Screen& s, int i) { return s.look(taken) >> i & 1; }
inline void take(Screen& s, int i) { s.set(taken, s.look(taken) | 1 << i); }
inline bool ask_next(Screen& s) {
    s.pen(1, 1);
    for (int i = 0; i < party_slots; ++i) {
        s.add_choice(); const int slot = s.look(old_order + i); s.colour(0x80 | (is_taken(s, i) ? grey : white));
        if (active(s, slot)) s.print_people(s.look(member_type + slot)); else s.print(words::empty_name);
        s.colour_back(); s.bit(0x2080, 1, true); if (!letters::new_line(s)) return s.give_up();
    }
    s.choose(s.look(cursor), either(3, 2)); return s.wait(0x798C);
}
inline bool action(Screen& s, int a) {
    s.close_window();
    if (a & 0x80) return leave(s, 0xFF);
    if (a == control) { erase_line(s, 7); s.pen(1, 7); s.print(std::string_view("Control")); s.set(taken, asks_control); return ask(s, choose_member, 0x7B44); }
    write_line(s, 7, s.nth(words::party_names, a - 1));
    if (a != 1) return s.go(0x7B3B);                                 // the formation in battle
    for (const int at : {taken, cursor, done}) s.set(at, 0);
    for (int i = 0; i < party_slots; ++i) s.set(old_order + i, slot_at(s, i));
    s.open_window(21, 2, either(9, 7), 11); empty_panels(s);
    return ask_next(s);
}
inline void change_control(Screen& s, int place) { const int slot = slot_at(s, place); memory::on_their_own ^= 1u << (s.look(member_type + slot) & 31); show_panel_of(s, slot); }
inline bool formation_done(Screen& s, int a) {
    if (s.look(taken) == asks_control) { if (a & 0x80) { s.set(taken, 0); erase_line(s, 7); return ask_action(s); } change_control(s, a - 1); return ask(s, choose_member, 0x7B44); }
    return a & 0x80 ? ask_action(s) : leave(s, 0xFF);
}
inline bool chosen(Screen& s, int a) {
    if (a > party_slots && a < 0x80) return s.give_up();
    if (a & 0x80) {
        for (int i = 0; i < party_slots; ++i) s.set(order + i, s.look(old_order + i));
        s.close_window(); empty_panels(s); show_panels(s); return ask_action(s);
    }
    s.set(cursor, a);
    if (is_taken(s, a - 1)) return ask_next(s);
    take(s, a - 1); const int slot = s.look(old_order + a - 1); s.set(order + s.look(done), slot); show_panel_of(s, slot);
    s.set(done, s.look(done) + 1);
    bool more = false; for (int i = 0; i < party_slots; ++i) more |= active(s, s.look(old_order + i)) && !is_taken(s, i);
    if (more && s.look(done) != 4) return ask_next(s);
    for (int i = 0; i < party_slots; ++i) if (!is_taken(s, i)) { s.set(order + s.look(done), s.look(old_order + i)); take(s, i); s.set(done, s.look(done) + 1); }
    show_panels(s); s.close_window(); return leave(s, 0xFF);
}
} // namespace party_order

// ---- System
namespace system_menu {
inline bool to_main(Screen& s) { s.close_window(); return ask_main(s); }
inline int walk_speed(const Screen& s) { return s.look(options) >> 4 & 3; }
inline int text_speed(const Screen& s) { return s.look(options) >> 6 & 3; }
inline void use_text_speed(Screen& s) { const int y = text_speed(s); s.set(0x322B, s.look(0x7CC5 + y)); s.set(0x322C, s.look(0x7CC9 + y)); }
inline void use_options(Screen& s) {
    const int step = s.look(0x7CC1 + walk_speed(s)); s.set(0x322E, step);
    for (const int at : {0x6458, 0x645D, 0x6462, 0x6467, 0x646C, 0x6471, 0x6476, 0x647B, 0x6482}) s.set(0x6D, at, step);
    s.set(0x322D, 0x20); use_text_speed(s);
}
inline bool open(Screen& s) {
    s.print(words::system); s.line_across(3); s.set(0x7CEF, s.look(held) == 7 ? 0xFF : 0);
    s.print(words::which_action); s.print(words::system_choices); s.choose(0, either(3, 2)); return s.wait(0x7B9A);
}
inline bool chosen(Screen& s, int a) {
    s.close_window();
    if (a & 0x80) return to_main(s);
    write_line(s, 7, s.nth(words::system_names, a - 1));
    switch (a) {
    case 1: if (s.look(held) == 0x23 && s.look(0x7CEF) == 0xFF) s.bit(0x2086, 7, true); return ask(s, 0x7BEC, 0x7BB4);      // save, load
    case 2: return ask(s, 0x7BFD, 0x7BC7);
    case 3: s.print(words::text_speeds); s.choose(text_speed(s) + 1, 1); return s.wait(0x7C23);
    case 4: s.print(words::walk_speeds); s.choose(walk_speed(s) + 1, 1); return s.wait(0x7C5B);
    default: s.print(words::speech); s.choose(s.bit(options, 0) ? 1 : 2, 1); return s.wait(0x62DE);
    }
}
inline bool saved(Screen& s, int a) { return leave(s, a); }
inline bool text_speed_chosen(Screen& s, int a) {
    s.close_window(); if (a & 0x80) return to_main(s);
    s.set(0x7C3C, (a - 1) << 6); s.set(options, (s.look(options) & 0x3F) | (a - 1) << 6); use_text_speed(s); use_options(s); return to_main(s);
}
inline bool walk_speed_chosen(Screen& s, int a) {
    s.close_window(); if (a & 0x80) return to_main(s);
    s.set(0x7C78, ((a - 1) & 3) << 4); s.set(options, (s.look(options) & 0xCF) | ((a - 1) & 3) << 4); use_options(s); return to_main(s);
}
inline bool speech_chosen(Screen& s, int a) {
    s.close_window(); if (a & 0x80) return to_main(s);
    s.set(0x62F2, a & 1); s.set(options, (s.look(options) & 0xFE) | (a & 1)); return to_main(s);
}
} // namespace system_menu

// ---- the panels of the party, lit up under the cursor
inline void light_panel(Screen& s, int place, int colours) {
    for (int row = 0; row < 4; ++row) { const int y = s.look(0x6D, 0x78C2 + place) / 2 + row; for (int x = 0; x < 10; ++x) s.set_place(x, y, std::uint16_t((s.place(x, y) & 0xFFF) | colours << 12)); }
    s.set(0x2071, 0); s.set(0x2072, s.look(0x6D, 0x78C2 + place) + 8);
}
inline int lit(const Screen& s) { return s.look(0x6D, 0x782F); }
inline void make_lit_colours(Screen& s) {                            // like the normal ones, but on another paper
    const int set = s.look(0x6A, 0x7345) == 15 ? 2 : 15, at = s.look16(0x2220) + set * 32; s.set(0x6D, 0x782F, set);
    for (int i = 0; i < 32; ++i) s.set(at + i, s.look(0x3600 + i));
    s.set16(at + 2, 7); s.set(0x221F, 2);
}

template <bool On> bool panel_light(Screen& s) { if (s.called.y >= party_slots) return s.give_up(); light_panel(s, s.called.y, On ? lit(s) : 0); return s.fine(); }
inline bool panels_as_choices(Screen& s) { make_lit_colours(s); return s.fine(); }

// The panels as the choices of a menu, instead of places in a window.
inline void choose_among_panels(Screen& s) {
    make_lit_colours(s); s.new_choices();
    for (int i = 0; i < party_slots; ++i) { s.pen(0x34, s.look(0x6D, 0x78C2 + i)); s.add_choice(); }
}

// ---- Status
namespace status {
inline constexpr int shown = 0x678F, state = 0x7797;                 // 1 = numbers, 2 = what they carry
inline void name(Screen& s) { s.pen(1, 7); s.print(words::name_by_slot, s.look(chosen_place)); }
inline void new_name(Screen& s) { s.in_window(s.windows_open() - 2, [&] { erase_line(s, 7); name(s); }); }
inline void open_numbers(Screen& s) { s.open_window(18, 2, either(12, 14), 21); s.set(0x66A0, s.start_helper(0x66A4)); }
inline void close_numbers(Screen& s) { s.close_window(); s.remove_task(s.look(0x66A0)); }
inline bool show_numbers(Screen& s) {
    if (s.look(state) == 2) s.close_window();
    if (s.look(state) != 1) open_numbers(s);
    s.set(state, 1); new_name(s); return s.wait(0x77E8);
}
inline bool show_belongings(Screen& s) {
    const int slot = slot_at(s, s.look(place_here));
    if (s.look(state) == 2) { new_name(s); item_list::add_worn(s, slot); item_list::add_bag(s, slot, equipment_slots, 0); s.clear(); s.set(item_list::first, 0); item_list::draw_rows(s); }
    else {
        s.set(item_list::wanted_kinds, 0); s.set(item_list::owner, slot); s.set(item_list::top, 2); s.set(item_list::width, 11); s.set(item_list::left, 21);
        item_list::add_worn(s, slot); item_list::add_bag(s, slot, equipment_slots, 0);
        s.bit(0x2084, 7, false); s.bit(0x2082, 7, false); s.set(item_list::rows, 12); s.set(item_list::first, 0); item_list::open_list(s);
    }
    s.set(state, 2); return s.wait(0x7889);
}
inline void other_member(Screen& s, int way) {
    light_panel(s, s.look(place_here), 0); int place = s.look(place_here);
    do place = (place + way + party_slots) % party_slots; while (!active(s, slot_at(s, place)));
    s.set(place_here, place); s.set(chosen_place, slot_at(s, place)); light_panel(s, place, lit(s));
}
inline bool open(Screen& s) {
    s.print(words::status); s.line_across(3);
    int place = 0; while (place < party_slots && !active(s, slot_at(s, place))) ++place;
    if (place == party_slots) return s.give_up();
    s.set(place_here, place); s.set(chosen_place, slot_at(s, place)); name(s); s.set(state, 0);
    choose_among_panels(s); light_panel(s, place, lit(s)); s.set(0x2633, 0); s.bit(0x2080, 7, true);
    return show_numbers(s);
}
inline bool leave_status(Screen& s) {
    s.close_window();
    light_panel(s, s.look(place_here), 0); s.bit(0x2080, 7, false); s.close_window(); return s.answers(0x80);
}
inline bool numbers_shown(Screen& s) {                               // up and down: another member; to the side or the button: the other page
    if (!language::is_japanese()) explain::on(explain::magic, slot_at(s, s.look(place_here)));
    const int b = s.look(buttons); if (!b) return s.wait();
    const int way = b & confirm ? 0 : b & back ? -1 : s.look(0x420B + (b >> 4)); s.sound(5);
    if (way >= 0x80) return s.wait(0x77E8);
    if (way == -1) { close_numbers(s); light_panel(s, s.look(place_here), 0); s.bit(0x2080, 7, false); s.close_window(); return s.answers(0x80); }
    if (way == 1 || way == 3) { other_member(s, way == 1 ? 1 : -1); return show_numbers(s); }
    if (way == 2) other_member(s, -1);
    close_numbers(s); return show_belongings(s);
}
inline bool belongings_shown(Screen& s) {
    const int b = s.look(buttons); if (!b) return s.wait();
    s.sound(5);
    if (b & (confirm | back)) return leave_status(s);
    const int way = s.look(0x420B + (b >> 4));
    if (way >= 0x80) { s.set(state, 2); return s.wait(0x7889); }
    if (way == 0) other_member(s, 1); else if (way == 1) other_member(s, 1); else if (way == 3) other_member(s, -1);
    return way == 0 || way == 2 ? show_numbers(s) : show_belongings(s);
}

// The window with the numbers is filled line by line.
inline void line(Screen& s) { const int n = s.look(0x2778 + s.me()); s.pen(1, n * 4 + 1); s.print(s.nth(words::stat_lines, n)); }
inline bool next(Screen& s, int again, int last, int then) { const int at = 0x2778 + s.me(), n = s.look(at) + 1; s.set(at, n); return s.wait(n < last ? again : then); }
inline bool begin(Screen& s) {
    const int slot = s.look(chosen_place); s.set(shown, slot);
    if (!active(s, slot)) return s.wait(0x6769);
    s.set(0x2778 + s.me(), 0); s.set(0x67A2, 0); return s.wait(0x66BF);
}
template <bool (*work)(Screen&)> bool unless_changed(Screen& s) { return s.look(shown) == s.look(chosen_place) ? work(s) : begin(s); }
// A table in the game says where each line's numbers are.
inline void fill_in(Screen& s, int i) {
    int at = 0x67E7 + s.look(0x67A2); const int slot = s.look(chosen_place), bytes = s.look(at++);
    const auto next = [&] { const int from = s.look(at) << 8 | s.look(at + 1); at += 2; return s.look(from + slot); };
    if (!bytes) s.set(0xEDCC + at - 0x67E7, 0); else s.set(0xEDCC + i, bytes == 2 ? next() : 0);
    s.set(0xEDC3 + i, bytes ? next() : 0); s.set(0xEDBA + i, next());
    s.set(0xEDD5 + i, s.look(at++)); s.set(0x67A2, at - 0x67E7);
}
// HP, then attack and so on: with what they wear and, for a moment, without.
inline bool with_and_without(Screen& s) {
    const int slot = s.look(chosen_place); const auto offset = [&](int i) { return s.look(0x687B + i) + slot; };
    auto party = memory::read_party(s.game_before()); const auto tables = memory::read_tables(s.game_before());
    PartyRules rules(party, tables, {});
    std::array<int, 9> now; for (int i = 0; i < 9; ++i) { now[i] = s.look(0xE831 + offset(i)); s.set(0xEA6D + offset(i), now[i]); }
    for (int i = 0; i < equipment_slots; ++i) if (const int number = party.members[slot].equipment[i]) rules.remove_bonus(slot, look_up(s, number));
    s.set(0x69C6, 4);
    const auto& bare = party.members[slot].stats;
    const int without[] = {bare.intelligence, bare.intelligence >> 8, bare.attack, bare.attack >> 8, bare.defense, bare.defense >> 8, bare.agility, bare.agility >> 8, bare.action_points};
    for (int i = 0; i < 9; ++i) s.set(0xE831 + offset(i), without[i]);
    fill_in(s, 0); fill_in(s, 1); line(s);
    for (int i = 0; i < 9; ++i) s.set(0xE831 + offset(i), now[i]);
    const int type = s.look(member_type + slot);
    return next(s, 0x66BF, 6, type == atrushan || type == tamrin ? 0x671F : 0x66F9);
}
inline bool empty_line(Screen& s) { erase_line(s, s.look(0x2778 + s.me()) * 4 + 1); return next(s, 0x66F9, 9, 0x674D); }       // the others have no level
inline bool one_number(Screen& s) { fill_in(s, 0); line(s); return next(s, 0x671F, 8, 0x6739); }
inline bool next_level(Screen& s) {
    const int slot = s.look(chosen_place), level = s.look(0xE99D + slot); s.set(chosen_slot, slot);
    if (level < 1 || level > top_level) return s.give_up();
    auto party = memory::read_party(s.game_before()); const auto tables = memory::read_tables(s.game_before());
    const auto need = PartyRules(party, tables, {}).exp_for_next(slot, level);
    s.number(0, need, 7); s.set(0x2004, int(need)); s.set(0x2005, int(need >> 8)); s.set(0x2006, int(need >> 16)); s.set(0x2007, level);
    line(s); return next(s, 0x674D, 0, 0x674D);
}
inline bool money(Screen& s) { s.number(0, std::uint32_t(s.look(gold) | s.look(gold + 1) << 8 | s.look(gold + 2) << 16), 8); line(s); return s.wait(0x6769); }
inline bool rest(Screen& s) { return s.wait(); }
} // namespace status

// ---- the cursor of all menus
inline void show_cursor(Screen& s, int choice, bool on) {
    const int me = s.me(), kind = s.look(0x279E + me);
    if (kind == 1) { s.set(0x20F9, on ? '>' : ' '); s.pen_at_choice(choice); if (!letters::type_small_letter(s)) s.give_up(); return; }
    if (kind == 3) { light_panel(s, choice, on ? lit(s) : 0); return; }
    const int figure = s.look(0x298C + me);
    if (kind > 3 || figure >= 0x20) { s.give_up(); return; }
    if (on) {
        s.pen_at_choice(choice); const auto w = s.window();
        s.set(0x2D01 + figure, (w.left * 2 + s.get(memory::pen_x)) * 4); s.set(0x2D41 + figure, (w.top * 2 + s.get(memory::pen_y)) * 4); s.set(0x2D21 + figure, 0); s.set(0x2D61 + figure, 0);
    }
    s.bit(0x2CC1 + figure, 0, !on);
}
inline bool cursor_appears(Screen& s) {
    if (s.look(0x279E + s.me()) != 3) return s.give_up();            // the others need a figure
    s.set(0x2633, 0); choose_among_panels(s); s.bit(0x2080, 7, true);
    if (const int at = 0x2752 + s.me(); s.look(at) >= s.choices()) s.set(at, 0);
    return s.wait(0x767E);
}
// The way the original looks for the next choice, dot by dot, which also "finds"
// something in a list without choices: whatever an older list has left there.
inline bool cursor_in_odd_list(Screen& s, int way) {
    const int me = s.me(), kind = s.look(0x27C4 + me), edge = s.look(0x7734 + kind), start = s.look(Screen::menu_start), count = s.look(0xEC54 + start);
    if (kind > 1) return s.give_up();
    const auto from = s.choice(s.look(0x2752 + me)); int x = from.x, y = from.y;
    for (int step = 0; step < 63; ++step) {
        x = (x + s.look(0x41C7 + way)) & edge; y = (y + s.look(0x41D7 + way)) & edge;
        for (int i = 0; i < (count ? count : 256); ++i) {
            const int at = (start + 2 * i) & 0xFF; if (s.look(0xEC55 + at) != x || s.look(0xEC56 + at) != y) continue;
            s.pen(x, y); s.set(0x2752 + me, i); s.sound(5); return s.wait();
        }
    }
    s.pen(x, y); if (kind) s.set(0x2A24 + s.look(0x29FE + me), way | 0x40);
    return s.wait();
}
inline bool cursor(Screen& s) {
    const int me = s.me(), blinking = 0x2778 + me, chosen = 0x2752 + me, drawn = 0x272C + me;
    s.set(blinking, s.look(blinking) + 1);
    if (s.look(chosen) != s.look(drawn)) { show_cursor(s, s.look(drawn), false); s.set(blinking, 0); s.set(drawn, s.look(chosen)); }
    show_cursor(s, s.look(drawn), !(s.look(blinking) & 0x20));
    const int pressed = s.look(buttons);
    if (pressed & (confirm | back)) {
        const int sound = pressed & confirm ? 2 : 3, no = pressed & confirm ? 0 : 0x80;
        if (s.look(0x279E + me) != 3) return s.call(0x76A0, no, me, sound);      // puts the cursor away and answers
        s.set(0x76B8, (s.look(chosen) | no) + 1); s.bit(0x2080, 7, false); light_panel(s, s.look(drawn), 0);
        if (s.windows_open()) s.set(Screen::menu_start, s.pop());
        s.sound(sound); return s.wait(0x76B7);
    }
    const int way = s.look(0x420B + (pressed >> 4)); if (way & 0x80) return s.wait();
    const bool wraps = !s.look(0x27C4 + me); const int count = s.choices();
    if (s.look(0x27C4 + me) > 1 || !count || count > 60 || s.look(chosen) >= count) return cursor_in_odd_list(s, way);
    std::array<MenuPlace, 60> places; for (int i = 0; i < count; ++i) places[std::size_t(i)] = {s.choice(i).x, s.choice(i).y};
    const MenuPlace by{std::int8_t(s.look(0x41C7 + way)), std::int8_t(s.look(0x41D7 + way))}, from = places[std::size_t(s.look(chosen))];
    if (const auto to = next_option(std::span(places).first(std::size_t(count)), s.look(chosen), by, wraps)) { s.pen(places[*to].x, places[*to].y); s.set(chosen, *to); s.sound(5); return s.wait(); }
    const int edge = wraps ? 0x3F : 0xFF; s.pen((from.x + 63 * by.x) & edge, (from.y + 63 * by.y) & edge);
    if (!wraps) s.set(0x2A24 + s.look(0x29FE + me), way | 0x40);     // over the edge of a list, which moves
    return s.wait();
}

// The formation: while nobody moves
inline bool formation(Screen& s) {
    constexpr int pressed = 0x35BB; const int now = s.look(buttons) | s.look(pressed);
    const int figure = s.look(0xEB4A + s.look(place_here));
    if (s.look(0x2752 + figure) < 0x80) { s.set(pressed, now); return s.wait(); }
    s.set(pressed, 0);
    if (now & (confirm | back) || s.look(0x421B + ((now | s.look(held)) >> 4)) < 0x80) return s.give_up();
    return s.wait();
}

// ---- called from everywhere
inline bool open_window(Screen& s) { return s.open_window(); }
inline bool close_window(Screen& s) { return s.windows_open() ? s.close_window() : s.give_up(); }

// Text with places and colours; the string's address stands behind the call.
inline bool print_text(Screen& s, int at) { s.x_after = s.me(); return s.print(Text{std::uint8_t(s.bank), std::uint16_t(at)}, s.called.y); }
inline bool print_here(Screen& s) { return print_text(s, s.look16(s.called.from + 2)); }
inline bool print_given(Screen& s) { return print_text(s, s.look16(0x207C)); }
inline bool print_item(Screen& s) { return s.print_name(words::item_names, s.called.a); }
inline bool print_figure(Screen& s) { return s.print_name(words::people, s.called.a); }
inline bool print_action(Screen& s) { const int a = s.called.a; return a >= 0xFD ? s.print_name(words::odd_action_names, a - 0xFD) : s.print_name(words::action_names, a); }

inline constexpr std::array<Routine, 0> table{};
inline constexpr LiveRoutine live_table[] = {
    {"walking about",             0x6A, 0x603B, {0xAD,0x34,0x26,0x0D,0x6F,0x34,0x8D,0x6F}, on_screen<idle>},
    {"main menu",                 0x6A, 0x6256, {0xC7,0x80,0x20,0xFB,0x70,0xA9,0x02,0x20}, on_screen<open_main_menu>},
    {"main menu: chosen",         0x6A, 0x626D, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0x64,0x62}, on_screen<answered<main_chosen>>},
    {"main menu: opens",          0x6A, 0x6289, {0xAD,0x64,0x62,0x3A,0x0A,0xA8,0xB9,0xB1}, on_screen<open_screen>},
    {"main menu: back",           0x6A, 0x62A4, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x03,0x4C}, on_screen<answered<screen_left>>},
    {"equip",                     0x6A, 0x73D2, {0x20,0x0A,0x50,0x2C,0x2C,0x64,0xA9,0x03}, on_screen<equip::open>},
    {"equip: whose",              0x6A, 0x73EC, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x53,0x3A}, on_screen<answered<equip::whose>>},
    {"equip: which",              0x6A, 0x7423, {0xBD,0x24,0x2A,0xF0,0xF8,0xC9,0xFF,0xD0}, on_screen<answered<equip::which>>},
    {"equip: put on",             0x6A, 0x7438, {0x44,0x1A,0x80,0xD7,0x29,0x7F,0x3A,0x20}, on_screen<equip::again>},
    {"equip: taken off",          0x6A, 0x7442, {0x44,0x10,0x80,0xCD,0x20,0x90,0x49,0x4C}, on_screen<equip::again>},
    {"items",                     0x6A, 0x7465, {0x20,0x0A,0x50,0x2C,0x7B,0x64,0xA9,0x03}, on_screen<items::open>},
    {"items: whose",              0x6A, 0x747F, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x03,0x4C}, on_screen<answered<items::whose>>},
    {"items: which",              0x6A, 0x74B7, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x05,0x20}, on_screen<answered<items::which>>},
    {"items: action",             0x6A, 0x752B, {0xBD,0x24,0x2A,0xF0,0xF8,0xAC,0x95,0x63}, on_screen<answered<items::action>>},
    {"items: use",                0x6A, 0x757E, {0xA6,0xAE,0xBD,0x26,0x32,0x0A,0x0A,0x0A}, on_screen<items::use>},
    {"items: on whom",            0x6A, 0x75A5, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<items::on_whom>>},
    {"items: used",               0x6A, 0x75BF, {0xBD,0x24,0x2A,0xF0,0xF8,0xC9,0x01,0xD0}, on_screen<answered<items::used>>},
    {"items: swap",               0x6A, 0x75CE, {0x20,0x0A,0x50,0x2C,0xC5,0x63,0x20,0xFA}, on_screen<items::swap>},
    {"items: to whom",            0x6A, 0x75DA, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x06,0x20}, on_screen<answered<items::to_whom>>},
    {"items: swap with",          0x6A, 0x7611, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0xC9,0x3A}, on_screen<answered<items::swap_with>>},
    {"items: drop",               0x6A, 0x7637, {0x20,0x0A,0x50,0x2C,0xAB,0x63,0xA0,0x0D}, on_screen<items::drop>},
    {"items: drop it",            0x6A, 0x7645, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<items::drop_it>>},
    {"info",                      0x6A, 0x7685, {0x20,0x0A,0x50,0x2C,0x4D,0x64,0xA9,0x03}, on_screen<information::open>},
    {"info: kind",                0x6A, 0x76B3, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<information::kind_chosen>>},
    {"info: seen",                0x6A, 0x76FE, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0xDC,0x76}, on_screen<answered<information::seen>>},
    {"info: key item",            0x6A, 0x7720, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x03,0x4C}, on_screen<answered<information::key_item>>},
    {"party",                     0x6A, 0x792B, {0x20,0x0A,0x50,0x2C,0x02,0x7E,0xA9,0x03}, on_screen<party_order::open>},
    {"party: action",             0x6A, 0x794D, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<party_order::action>>},
    {"party: order",              0x6A, 0x798C, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x4F,0x8D}, on_screen<answered<party_order::chosen>>},
    {"system",                    0x6A, 0x7B74, {0x20,0x0A,0x50,0x2C,0x47,0x7E,0xA9,0x03}, on_screen<system_menu::open>},
    {"system: chosen",            0x6A, 0x7B9A, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::chosen>>},
    {"system: saved",             0x6A, 0x7BB4, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::saved>>},
    {"system: loaded",            0x6A, 0x7BC7, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::saved>>},
    {"system: text speed",        0x6A, 0x7C23, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::text_speed_chosen>>},
    {"system: walk speed",        0x6A, 0x7C5B, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::walk_speed_chosen>>},
    {"system: speech",            0x6A, 0x62DE, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x90,0x49}, on_screen<answered<system_menu::speech_chosen>>},
    {"status",                    0x6A, 0x7798, {0x20,0x0A,0x50,0x2C,0x7C,0x7D,0xA9,0x03}, on_screen<status::open>},
    {"status: numbers",           0x6A, 0x77E8, {0xAD,0x34,0x26,0xF0,0xF8,0x48,0xA9,0x05}, on_screen<status::numbers_shown>},
    {"status: belongings",        0x6A, 0x7889, {0xAD,0x34,0x26,0xF0,0xF8,0x48,0xA9,0x05}, on_screen<status::belongings_shown>},
    {"numbers",                   0x6A, 0x66A4, {0xAE,0x23,0x32,0x8E,0x8F,0x67,0xBD,0x0A}, on_screen<status::begin>},
    {"numbers: with and without", 0x6A, 0x66BF, {0x20,0x8E,0x67,0xD0,0xE0,0xAE,0x23,0x32}, on_screen<status::unless_changed<status::with_and_without>>},
    {"numbers: none",             0x6A, 0x66F9, {0x20,0x8E,0x67,0xF0,0x03,0x4C,0xA4,0x66}, on_screen<status::unless_changed<status::empty_line>>},
    {"numbers: one",              0x6A, 0x671F, {0x44,0x6D,0xF0,0x03,0x4C,0xA4,0x66,0x44}, on_screen<status::unless_changed<status::one_number>>},
    {"numbers: next level",       0x6A, 0x6739, {0x44,0x53,0xF0,0x03,0x4C,0xA4,0x66,0x20}, on_screen<status::unless_changed<status::next_level>>},
    {"numbers: money",            0x6A, 0x674D, {0xAD,0xAE,0xE7,0x8D,0xBA,0xED,0xAD,0xAF}, on_screen<status::money>},
    {"numbers: done",             0x6A, 0x6769, {0x20,0x8E,0x67,0xF0,0x03,0x4C,0xA4,0x66}, on_screen<status::unless_changed<status::rest>>},
    {"key items",                 0x6A, 0x6ADC, {0xA9,0x80,0x8D,0x2B,0x6A,0x20,0x97,0x6F}, on_screen<item_list::of_key_items>},
    {"bag in a fight",            0x6A, 0x6A7A, {0xA2,0x40,0x8E,0xAC,0x6A,0xA2,0x02,0x80}, on_screen<item_list::bag_in_fight>},
    {"colours of a lit panel",    0x6D, 0x7816, {0xA9,0x07,0xA2,0x00,0x4C,0x7A,0x78,0x44}, on_screen<panels_as_choices>},
    {"item list",                 0x6A, 0x6B71, {0xAD,0x50,0x32,0xD0,0x05,0xA9,0x80,0x4C}, on_screen<item_list::begin>},
    {"item list: cursor",         0x6A, 0x6BE0, {0xA6,0x2C,0xBD,0x24,0x2A,0xF0,0xD6,0x92}, on_screen<item_list::step>},
    {"whose",                     0x6A, 0x7D08, {0xA9,0x01,0x20,0xAA,0x4A,0xA9,0x03,0x9D}, on_screen<which_member>},
    {"whose: chosen",             0x6A, 0x7D15, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0x09,0x7D}, on_screen<answered<member_chosen>>},
    {"panels",                    0x6A, 0x70FB, {0xDF,0x80,0x15,0xD7,0x80,0x20,0x0A,0x50}, on_screen<show_panels>},
    {"panels emptied",            0x6A, 0x7147, {0x5F,0x80,0x29,0x20,0x69,0x48,0x2C,0x90}, on_screen<empty_panels>},
    {"panel of one",              0x6A, 0x7174, {0x8E,0x8B,0x71,0x20,0x69,0x48,0x2C,0x90}, on_screen<panel_of>},
    {"item details",              0x69, 0x7BF2, {0xAD,0x4B,0x7C,0xF0,0x36,0xA6,0x2C,0x9E}, on_screen<details::begin>},
    {"item details: name",        0x69, 0x7BFF, {0x44,0x47,0xD0,0xEF,0x44,0x78,0x20,0xC4}, on_screen<details::unless_changed<details::name>>},
    {"item details: number",      0x69, 0x7C08, {0x44,0x3E,0xD0,0xE6,0x20,0xA8,0x7C,0xA6}, on_screen<details::unless_changed<details::number>>},
    {"item details: user",        0x69, 0x7C1B, {0x44,0x2B,0xD0,0xD3,0x20,0xB6,0x7D,0xA6}, on_screen<details::unless_changed<details::user>>},
    {"item details: done",        0x69, 0x7C42, {0x44,0x04,0xD0,0xAC,0x80,0xF7,0xA9,0x00}, on_screen<details::unless_changed<details::rest>>, false, 7},
    {"menu cursor drawn",         0x6D, 0x767E, {0x20,0x36,0x77,0xAD,0x34,0x26,0x89,0x01}, on_screen<cursor>},
    {"menu cursor on the panels", 0x6D, 0x7662, {0x9C,0x33,0x26,0x62,0x20,0x5C,0x77,0xF7}, on_screen<cursor_appears>},
    {"panels closed",             0x6A, 0x71F1, {0x5F,0x80,0x0D,0x20,0x44,0x73,0x3F,0x82}, on_screen<hide_panels>},
    {"party: formation",          0x6A, 0x7B44, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x03,0x4C}, on_screen<answered<party_order::formation_done>>},
    {"formation",                 0x6F, 0x6D22, {0xAD,0x34,0x26,0x0D,0xBB,0x35,0x8D,0xBB}, on_screen<formation>},
    {"window",                    0x6C, 0x7939, {0x20,0x2A,0x79,0x20,0x9A,0x78,0x20,0x2B}, on_screen<open_window>},
    {"window closed",             0x6C, 0x7967, {0x9C,0x7D,0x79,0xCE,0x21,0x31,0x20,0xAD}, on_screen<close_window>},
    {"text",                      0x68, 0x500A, {0x62,0x5A,0x48,0xBA,0xBD,0x03,0x21,0x85}, on_screen<print_here>},
    {"text at",                   0x68, 0x504C, {0x62,0x8C,0x81,0x2B,0x8D,0x57,0x2B,0xBA}, on_screen<print_given>},
    {"item name",                 0x71, 0x7F1E, {0xA0,0x65,0xA2,0xC8,0x20,0x82,0x45,0x4C}, on_screen<print_item>},
    {"action name",               0x71, 0x7F07, {0xC9,0xFD,0x90,0x09,0x38,0xE9,0xFD,0xA0}, on_screen<print_action>},
    {"person",                    0x71, 0x7F28, {0xA0,0x6A,0xA2,0xF6,0x20,0x82,0x45,0x4C}, on_screen<print_figure>},
};

} // namespace ed::menu
