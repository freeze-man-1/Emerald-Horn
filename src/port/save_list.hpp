// The list of saved games: saving, loading, and what the panels at the left show
// while the cursor goes over the files.
//
// The files are in the console's backup memory (../rules/backup_memory.hpp):
// EMEDORA.01 to .05 with a packed game each (../rules/save_file.hpp), and
// EMEDORA.0Z with the options. While the list is open the running game waits,
// packed, in a buffer, because the panels show the party that is in memory.
#pragma once
#include "../rules/backup_memory.hpp"
#include "menu_routines.hpp"
#include "save_routines.hpp"

namespace ed::saves {
using namespace menu;

inline constexpr int places = 5;                                     // in the list
enum SaveMemory { last_file = 0x2085, packed_game = 0xFE00, name_in_memory = 0x5332, load_place = 0x75AB, save_place = 0x763C, shown_in_panels = 0x77A9, for_saving = 0x775F,
    screen_busy = 0x2081, area_changes = 0x263D, statuses = 0xE95C, cursor_task = 0x2091 };
inline constexpr std::uint32_t backup_memory = 0xF7u << 13;

namespace words {
constexpr Text in(int at, int in_japanese) { return {0x6B, std::uint16_t(at), std::uint16_t(in_japanese)}; }
inline constexpr Text list = in(0x79E9, 0x78CD), entry = in(0x78D1, 0x78E1), empty = in(0x7776, 0x7776), place_names{0x71, 0x6BCF, 0x6D30}, odd_place_names{0x71, 0x6595, 0x6595},
    nothing_there = in(0x7887, 0x7893), is_damaged = in(0x78A3, 0x78AF), no_room = in(0x78BB, 0x7879), failed = in(0x79D6, 0x785D);
}

// ---- the files
inline BackupMemory backup(const Screen& s) { BackupMemory::Bytes b; for (int i = 0; i < BackupMemory::size; ++i) b[std::size_t(i)] = s.get(backup_memory + std::uint32_t(i)); return BackupMemory(b); }
inline void keep(Screen& s, const BackupMemory& m) { for (int i = 0; i < BackupMemory::size; ++i) if (const auto at = backup_memory + std::uint32_t(i); s.get(at) != m.bytes[std::size_t(i)]) s.put(at, m.bytes[std::size_t(i)]); }
// The name's last letter is '1' to '5', or 'Z' for the options.
inline std::string file_name(const Screen& s, char last) { std::string n; for (int i = 0; i < BackupMemory::name_size - 1; ++i) n += char(s.look(name_in_memory + i)); return n + last; }
inline std::string game_name(const Screen& s, int place) { return file_name(s, char('1' + place)); }

struct Found { enum State { game, nothing, damaged, no_memory } state; SaveGame saved{}; };
inline Found look_at(const Screen& s, const BackupMemory& m, int place) {
    if (!m.formatted()) return {Found::no_memory};
    const auto file = m.find(game_name(s, place)); if (!file) return {Found::nothing};
    if (!file->intact || file->length < save_size) return {Found::damaged};
    const auto game = unpack_save(m.contents(*file).first<save_size>());
    return game ? Found{Found::game, *game} : Found{Found::damaged};
}

// ---- the game in memory
using Rule = std::optional<Effects> (*)(routines::Ram, Registers, const Tuning&);
// Runs one of the rules that work on the whole memory.
inline const Tuning* tuning = nullptr;                               // the player's settings
inline int apply(Screen& s, Rule rule, Registers in = {}) {          // returns A
    std::vector<std::uint8_t> now(s.game_before().begin(), s.game_before().end()); for (const auto& [at, value] : s.changes()) now[at] = value;
    const auto effects = rule(now, in, tuning ? *tuning : Tuning{}); if (!effects) { s.give_up(); return 0; }
    for (const auto& w : effects->writes) s.put(w.address, w.value);
    return effects->a.value_or(0);
}
inline void put_aside(Screen& s) { apply(s, routines::pack_game, {packed_game >> 8, 0, 0}); }
inline void bring_back(Screen& s) { apply(s, routines::unpack_game, {packed_game >> 8, 0, 0}); }
inline void unpack_into_memory(Screen& s, const SaveGame& game) {
    memory::each_saved_place(game, [&](const auto& value, auto... at) { int shift = 0; ((s.put(at, int(value >> shift & 0xFF)), shift += 8), ...); });
}
// What isn't in the file follows from the rest: levels, values with equipment.
inline void rebuild_party(Screen& s) { apply(s, routines::reload); }
inline void rebuild_all(Screen& s) { rebuild_party(s); apply(s, routines::refresh_levels); }

// ---- the list
inline Text place_name(const Screen& s, int number) { return number >= 0xFD ? s.nth(words::odd_place_names, number - 0xFD) : s.nth(words::place_names, number < 0x52 ? number : 0); }
inline void draw_file(Screen& s, const Found& file, bool can_save_here) {
    if (file.state != Found::game) { s.colour(can_save_here ? 5 : grey); s.print(words::empty); return; }
    const auto time = play_time(file.saved.minutes);
    s.number(0, std::uint32_t(std::min(time.hours, 99)), 2); s.number(1, std::uint32_t(time.minutes), 2);
    s.fill_in(place_name(s, file.saved.place_name)); s.print(words::entry);
}
inline void draw_list(Screen& s, bool saving) {
    const auto m = backup(s); s.set(for_saving, saving);
    int new_ones = m.room() / (save_size + BackupMemory::header);    // an empty place is grey if there is no room for it
    s.print(words::list);
    for (int i = 0; i < places; ++i) {
        const auto file = look_at(s, m, i); s.pen_at_choice(i);
        draw_file(s, file, saving && file.state != Found::game && new_ones-- > 0);
    }
}
inline bool ask_place(Screen& s, int first, int then) { s.choose(first, 6); s.set(shown_in_panels, 0xFF); return s.wait(then); }

// The panels show the party of the file under the cursor.
inline void preview(Screen& s) {
    const int place = s.look(0x2752 + s.look(cursor_task)); if (place == s.look(shown_in_panels)) return;
    s.set(shown_in_panels, place);
    const auto file = look_at(s, backup(s), place);
    if (file.state == Found::game) { unpack_into_memory(s, file.saved); rebuild_all(s); }
    else for (int slot = 0; slot < party_slots; ++slot) s.set(member_type + slot, 0);
    in_menu_bank(s, [&] { empty_panels(s); show_panels(s); });
}
// A message that waits for a button; the text engine tells it, then `back` comes.
inline bool tell(Screen& s, Text text, int back) { s.set16(0x207C, text.here().at); return s.call(0x504C, 0, s.me(), 0, back); }

// ---- the end: 1 done, $FF went back
inline bool finish(Screen& s, int result) { s.bit(screen_busy, 6, false); s.set(0x26E0 + s.me(), 0x6A); return s.wait(result & 0x80 ? 0x7C09 : 0x7C05); }
template <int result> bool done(Screen& s) { return s.answers(result); }
inline bool leave_list(Screen& s, int result) {
    s.close_window(); bring_back(s); rebuild_all(s);
    in_menu_bank(s, [&] { show_panels(s); });
    return finish(s, result);
}

// ---- loading
inline bool open_to_load(Screen& s) { s.set(0x26E0 + s.me(), 0x6B); return s.wait(0x759C); }
inline bool load_list(Screen& s) {
    s.bit(screen_busy, 6, true); put_aside(s); draw_list(s, false);
    const int first = s.look(last_file) + 1; s.set(load_place, first); return ask_place(s, first, 0x75B7);
}
inline bool load_again(Screen& s) { return ask_place(s, s.look(load_place), 0x75B7); }
inline void start_loaded_game(Screen& s) {
    rebuild_party(s);
    for (int slot = 0; slot < party_slots; ++slot) s.set(statuses + slot, 0);
    in_menu_bank(s, [&] { system_menu::use_options(s); });
    put_aside(s);
    s.set(area_changes, 1); s.bit(0x2082, 4, true); s.start_task(0x20, 0x69, 0x668D, false);      // goes to the saved place
}
inline bool load(Screen& s) {
    preview(s); const int a = s.answer(); if (!a) return s.wait();
    s.set(load_place, a); if (a & 0x80) return leave_list(s, a);
    s.set(save_place, a);
    const auto file = look_at(s, backup(s), a - 1);
    switch (file.state) {
    case Found::nothing: return tell(s, words::nothing_there, 0x75AA);
    case Found::damaged: return tell(s, words::is_damaged, 0x75AA);
    case Found::no_memory: return tell(s, words::failed, 0x75AA);
    case Found::game: break;
    }
    unpack_into_memory(s, file.saved); s.close_window(); start_loaded_game(s); ++games_loaded; return finish(s, 1);
}

// ---- saving
inline unsigned games_saved = 0;                                    // since the program started, for the statistics
inline bool open_to_save(Screen& s) { s.set(0x26E0 + s.me(), 0x6B); return s.wait(0x762D); }
inline bool save_list(Screen& s) {
    s.bit(screen_busy, 6, true); put_aside(s); draw_list(s, true);
    const int first = s.look(last_file) + 1; s.set(save_place, first); return ask_place(s, first, 0x7648);
}
inline bool save_again(Screen& s) { return ask_place(s, s.look(save_place), 0x7648); }
inline bool save(Screen& s) {
    preview(s); const int a = s.answer(); if (!a) return s.wait();
    s.set(save_place, a); if (a & 0x80) return leave_list(s, a);
    auto m = backup(s); if (!m.formatted()) return tell(s, words::failed, 0x763B);
    std::array<std::uint8_t, save_size> game; for (int i = 0; i < save_size; ++i) game[std::size_t(i)] = std::uint8_t(s.look(packed_game + i));
    if (!m.write(game_name(s, a - 1), game)) return tell(s, words::no_room, 0x763B);
    ++games_saved;
    s.set(last_file, a - 1);
    std::array<std::uint8_t, 4> options; for (int i = 0; i < 4; ++i) options[std::size_t(i)] = std::uint8_t(s.look(last_file + i));
    m.write(file_name(s, 'Z'), options); keep(s, m);
    s.close_window(); draw_list(s, true);                            // a second to see it in the list
    return s.wait(0x7678, 60);
}
inline bool saved(Screen& s) { return leave_list(s, 1); }

// ---- after a lost fight: the game as it was when the fight began
inline bool back_to_before(Screen& s) {
    bring_back(s); rebuild_party(s); for (int slot = 0; slot < party_slots; ++slot) s.set(statuses + slot, 0);
    in_menu_bank(s, [&] { system_menu::use_options(s); }); put_aside(s); return s.fine();
}

inline constexpr LiveRoutine live_table[] = {
    {"load list: opens",    0x6A, 0x7BFD, {0x20,0x79,0x4B,0x93,0x03,0x9C,0x75,0x60}, on_screen<open_to_load>},
    {"load list",           0x6B, 0x759C, {0xE7,0x81,0x20,0x9A,0x72,0x20,0xAB,0x76}, on_screen<load_list>},
    {"load list: again",    0x6B, 0x75AA, {0xA9,0x01,0xA0,0x06,0x20,0xAA,0x4A,0x20}, on_screen<load_again>, false, 1},
    {"load list: chosen",   0x6B, 0x75B7, {0x20,0xA3,0x77,0xA6,0x2C,0xBD,0x24,0x2A}, on_screen<load>},
    {"save list: opens",    0x6A, 0x7BEC, {0x20,0x79,0x4B,0x93,0x03,0x2D,0x76,0x60}, on_screen<open_to_save>},
    {"save list",           0x6B, 0x762D, {0xE7,0x81,0x20,0x9A,0x72,0x20,0xA5,0x76}, on_screen<save_list>},
    {"save list: again",    0x6B, 0x763B, {0xA9,0x01,0xA0,0x06,0x20,0xAA,0x4A,0x20}, on_screen<save_again>, false, 1},
    {"save list: chosen",   0x6B, 0x7648, {0x20,0xA3,0x77,0xA6,0x2C,0xBD,0x24,0x2A}, on_screen<save>},
    {"save list: saved",    0x6B, 0x7678, {0xA9,0x01,0x4C,0xF5,0x75,0xC9,0x01,0xF0}, on_screen<saved>},
    {"file list: done",     0x6A, 0x7C05, {0xA9,0x01,0x80,0x02,0xA9,0xFF,0x4C,0x6E}, on_screen<done<1>>},
    {"file list: left",     0x6A, 0x7C09, {0xA9,0xFF,0x4C,0x6E,0x4B,0x20,0x0A,0x50}, on_screen<done<0xFF>>},
    {"back to before",      0x6B, 0x79CF, {0x20,0x1A,0x73,0x4C,0x56,0x79,0x60,0x18}, on_screen<back_to_before>},
};

} // namespace ed::saves
