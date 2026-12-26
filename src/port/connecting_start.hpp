// The start of the program, a new game, the list of saves, portraits and the
// subtitles of speech. connecting_routines.hpp explains how these pieces work.
#pragma once
#include "../rules/listener.hpp"
#include "connecting_map.hpp"
#include "save_routines.hpp"
#include <utility>

namespace ed::links {

inline void fill(Core& m, int from, int count, int value) { for (int i = 0; i < count; ++i) m.put(from + i, value); }
inline void fill_pairs(Core& m, int from, int to, int count) { for (int i = 0; i < count; ++i) m.put(to + i, m.get(from + (i & 1))); }     // TAI: the same two bytes again and again
inline void copy_bytes(Core& m, int from, int to, int count) { for (int i = 0; i < count; ++i) m.put(to + i, m.get(from + i)); }
inline void write_to_picture(Core& m, int address) { m.put(0x20F7, 0); m.video(0, 0); m.video_word(address); m.put(0x20F7, 2); m.video(0, 2); }

// ---------------------------------------------------------------- from the disc to the first program

// The console has read the first sectors to $3000. They say where the program is to be loaded.
// @f8:2b26 start: the disc's own words  !
inline bool boot_disc(Core& m) {
    constexpr int header = 0x3000;
    const int kind = m.get(header + 13) ? m.get(header + 13) : 0x60;
    if ((kind & 0x23) != 0x20 || !m.get(header + 3) || m.word(header + 4) < 0x3000) return false;              // other kinds of discs
    for (int i = 0; i < 0x4A; ++i) if (m.get(0x3020 + i) != m.get(0xDFB6 + i)) return false;
    m.word(0x20FA, 0x3020); m.word(0x20FC, 0xDFB6); m.put(0x2000, kind);
    m.cpu.mpr[0] = 0xFF; m.cpu.mpr[1] = 0xF8; const int memory = m.get(0xFFF5);
    for (int i = 0; i < 5; ++i) m.cpu.mpr[2 + i] = std::uint8_t(m.get(header + 8 + i) + memory);
    copy_bytes(m, header, 0x2001, 8); copy_bytes(m, 0x2001, 0x20FC, 3);
    m.put(0x20FF, 1); m.put(0x20F8, m.get(0x2004)); m.put(0x20F9, 0); m.word(0x20FA, m.word(0x2005));
    return call(m, 0x2CC7, 0xE009, 2500);
}
// @f8:2cca start: the first program is there  !
inline bool boot_program(Core& m) { if (m.cpu.a) return false; m.cpu.x = m.cpu.sp = 0xFF; return m.jump(m.word(0x2007), 14); }
// The first program: which console is this, and where is its memory?
// @80:4000 start: console  !
inline bool boot_console(Core& m) {
    if (m.get(0x2228) == 0x0C || m.get(0x1AFF) == 0x51) return false;                                          // a test of the makers; the Arcade Card
    m.put(0x2020, 0); m.put(0x261F, 0x7F); copy_bytes(m, 0x3000, 0x3C28, 0x60);
    m.come_back_to(0x400D); return call(m, 0x4024, 0xE05A, 500);
}
// @80:4027 start: which System Card  !
inline bool boot_card(Core& m) { if (m.cpu.x < 3) return false; m.pop(); m.pop(); m.come_back_to(0x4010); return call(m, 0x4092, 0xE0DE, 20); }
// @80:4095 start: Super System Card's memory  !
inline bool boot_memory(Core& m) {
    m.put(0x2021, m.cpu.a); m.pop(); m.pop(); m.bits(0x2020, 0x10, false);
    m.put(0x20FB, 0x80); m.put(0x20F8, 2); m.put(0x20FC, 0); m.come_back_to(0x4016); m.cpu.a = 0; return call(m, 0x403C, 0xE006, 80);
}
// The interrupts get a copy of the card's last page in the game's own memory.
// @80:403f start: interrupts  !
inline bool boot_interrupts(Core& m) {
    const int shown = m.cpu.mpr[7], last = m.get(0x2021) + 0x1F; m.cpu.mpr[7] = 0; m.cpu.mpr[7] = m.get(0xFFE5);
    const bool known = m.get(0xF200) == m.get(0x419C) || m.get(0xF400) == m.get(0x419C);                      // cards that have to be told
    m.cpu.mpr[7] = std::uint8_t(shown); if (known) return false;
    m.pop(); m.pop();
    m.put(0x2022, last); m.cpu.mpr[6] = std::uint8_t(last); m.cpu.mpr[7] = 0; copy_bytes(m, 0xFFE0, 0xDFE0, 0x20);
    static constexpr int kept[] = {0x3CAF, 0x3CC0, 0x3CD1, 0x3CE8, 0x3CF9}, ours[] = {0x3C8D, 0x3CB1, 0x3CC2, 0x3CD3, 0x3CEA};
    for (int i = 0; i < 5; ++i) { m.word(kept[i], m.word(0xFFF6 + 2 * i)); m.word(0xDFF6 + 2 * i, ours[i]); }
    m.cpu.mpr[7] = m.get(0xFFE5); m.word(0x2010, 0xF000); const int before = m.get(0xF000); m.put(0xF000, ~before);
    if (m.get(0xF000) == (before ^ 0xFF)) return m.jump(0x4150, 600);                                          // memory where a card should be
    m.cpu.mpr[7] = std::uint8_t(last); m.word(0x2214, 0x7F00); return m.done(1500, 0x7F);
}
// @80:4057 start: is there a disc?  !
inline bool boot_disc_there(Core& m) { return call(m, 0x4057, 0x3CFF); }
// @80:405d start: buttons held  !
inline bool boot_buttons(Core& m) {
    const int held = m.get(0x2228) & 0xF7; // I goes on with a save at once, II lets one choose; two more are the makers'.
    for (int y = 0; y < 12; y += 3) if (held == m.get(0x4083 + y)) { m.put(0x261F, m.get(0x4085 + y)); m.cpu.y = std::uint8_t(y); return m.done(60, m.get(0x4084 + y)); }
    m.cpu.y = 12; return m.done(200, 0x27);
}

// One program after the other: each ends with the number of the next.
// @f8:3b00 programs, one after another  !
// @f8:3b27 programs, one after another  !
inline bool programs(Core& m) { return call(m, 0x3B27, 0x4000); }
// @f8:3b2a programs: the first  !
inline bool first_program(Core& m) { return call(m, 0x3B2A, 0x4057); }
// @f8:3b2d programs: the next  !
inline bool next_program(Core& m) { return call(m, 0x3B2D, 0x3B55); }
// @f8:3b30 programs: and the next  !
inline bool program_ended(Core& m) { if (m.cpu.a & 0x80) return false; m.cpu.x = m.cpu.a; return next_program(m); }
// Where program `a` is on the disc: they are $40000 bytes apart, that is 128 sectors.
inline void find_program(Core& m) {
    const int number = m.cpu.a, sector = number * 128 + 2; m.put(0x2616, number); m.cpu.y = std::uint8_t(number);
    m.put(0x20FC, 0); m.put(0x20FD, sector >> 8); m.put(0x20FE, sector); m.cpu.a = m.get(0x3C28 + number); m.put(0x20F8, m.cpu.a);
}
// @f8:3b09 where a program is  !
// @f8:3c07 where a program is on the disc  !
inline bool where_program_is(Core& m) { find_program(m); return m.done(70); }
// Recordings are counted from sector $3002 on.
// @f8:3b12 where a recording is  !
// @f8:3bd1 where a recording is on the disc  !
inline bool where_recording_is(Core& m) { const int low = m.get(0x20FE) + 2, middle = m.get(0x20FD) + 0x30 + (low >> 8); m.put(0x20FE, low); m.put(0x20FD, middle); m.put(0x20FC, middle >> 8); return m.done(45, middle >> 8); }
// @f8:3b55 load a program  !
inline bool load_program(Core& m) {
    find_program(m); m.put(0x20FF, 2);
    const int bank = m.get(0x2021); m.push(bank); m.put(0x20FA, bank); m.cpu.a = std::uint8_t(bank); return call(m, 0x3B64, 0x3CFB, 120);
}
// @f8:3b6a program is there  !
inline bool program_is_there(Core& m) { const int bank = m.pop(); for (int i = 0; i < 5; ++i) m.cpu.mpr[2 + i] = std::uint8_t(bank + i); m.cpu.a = std::uint8_t(bank + 4); return m.jump(0x4000, 40); }
// While a program starts, the interrupt is the System Card's alone.
// @f8:3cb1 frame interrupt, for the card  !
inline bool frame_for_card(Core& m) { if (m.get(0x20F5) & 2) return false; kernel::enter_card(m); return m.jump(0xE889, 34); }
// @68:40ca next program, please
inline bool leave_for_program(Core& m) { m.push(m.cpu.a); m.bits(0x20F3, 4, false); m.put(0x20F5, 0); return other_bank(m, 0x40CF, 0x6C); }
// @68:40d5 next program: everything is quiet  ~2
inline bool leave_now(Core& m) { m.cpu.a = m.pop(); m.cpu.x = m.cpu.sp = m.get(0x40D7); return m.done(20); }

// The script asks for a film: below 80 by its number, from there on by what belongs together (the mini
// games). The gold goes along, since the mini games are played for it.
// @6e:73a3 command: film
inline bool film_command(Core& m) {
    m.cpu.y = m.pop(); const int wanted = m.get(m.word(0x2093) + m.cpu.y); int program, wish;
    if (wanted >= 0x80) { m.cpu.x = std::uint8_t(wanted << 1); program = m.get(0x742A + m.cpu.x); wish = m.get(0x742B + m.cpu.x); }
    else {
        m.put(0x73EA, wanted); program = wanted; wish = 0; m.cpu.x = 0x1C;
        for (int i = 0; i < 0x1C; i += 2) if (m.get(0x740E + i) == wanted) { m.cpu.x = std::uint8_t(i); wish = m.get(0x740F + i); if (!(m.get(0x2086) & 0x20)) program = 1; break; }      // films left out: straight on
    }
    m.cpu.y = std::uint8_t(wish); m.put(0x261F, wish); for (int i = 0; i < 3; ++i) m.put(0xFFD1 + i, m.get(0xE7AE + i));
    m.put(0xFFD0, 2); m.put(0xFFD8, 0); m.put(0xFFD9, 1); m.put(0xFFDA, 1); m.cpu.a = std::uint8_t(program); return m.jump(0x40CA, 200);
}

// ---------------------------------------------------------------- the game's own start (73:6015)

// @68:4000 the game begins
inline bool game_begins(Core& m) { m.cpu.x = m.cpu.sp; m.put(0x40D7, m.cpu.sp); m.cpu.mpr[3] = std::uint8_t(m.get(0x2021) + 11); return call(m, 0x408D, 0x6015, 30); }
// @68:4090 the game begins: disc interrupts
inline bool game_begins_disc(Core& m) { m.cpu.a = 2; m.put(0x20F5, 2); return card(m, 0x4094); }
// @68:409a the game begins: go
inline bool game_goes(Core& m) { m.cpu.p &= std::uint8_t(~pce::I); m.spend(2); return other_bank(m, 0x409B, 0x6A); }

inline void empty_memory(Core& m) { fill(m, 0x2025, 0xE6 - 0x25, 0); fill(m, 0x2632, 0x3600 - 0x2632, 0); fill(m, 0xE200, 0xFE00 - 0xE200, 0); m.spend(200000); }
inline void number_the_banks(Core& m) {                             // the calls into other banks get their numbers
    const int first = m.get(0x2021) + 1; for (int i = 0; i < 9; ++i) m.put(0x485A + 6 * i, first + i); m.put(0x2042, first + 9);
}
// @73:6015 start: memory
inline bool start_memory(Core& m) {
    empty_memory(m); m.word(0x2010, 0xFE00); m.put(0x3251, 0xFF); m.bits(0x20F3, 4, false);
    m.word(0x2214, 0x0E00); m.word(0x2220, 0x3600); m.word(0x2223, 0x3800); m.put(0x2222, 0x10); m.put(0x2225, 0x10); m.put(0x2227, 0);   // sprites and colours
    m.come_back_to(0x6028); m.cpu.a = 6; m.cpu.x = 0; m.cpu.y = 0xE0; return card(m, 0x60F4);
}
// @73:60fa start: second interrupt
inline bool start_interrupt(Core& m) { m.cpu.a = 1; m.cpu.x = 0xDA; m.cpu.y = 0x40; return card(m, 0x6100); }
// @73:6106 start: picture off
inline bool start_picture(Core& m) { m.pop(); m.pop(); m.come_back_to(0x602B); return card(m, 0x6107); }
// @73:610d start: picture's size
inline bool start_size(Core& m) { m.cpu.a = 0; m.cpu.x = 0x20; m.cpu.y = 0x1E; return card(m, 0x6113); }
// @73:6119 start: map's size
inline bool start_map_size(Core& m) { m.cpu.a = 1; return card(m, 0x611B); }
// @73:6121 start: sprites' size
inline bool start_sprite_size(Core& m) { m.cpu.a = 0; return card(m, 0x6123); }
// Every list gets its empty state.
// @73:6129 start: lists
inline bool start_lists(Core& m) {
    m.pop(); m.pop(); m.put(0x203F, m.get(0x2021) + 11); m.put(0x203C, 0); number_the_banks(m);
    m.put(0x2E64, 0); m.put(0x5717, 0x10); fill_pairs(m, 0x5708, 0x2DA1, 0xC0);                                 // tiles
    m.word(0x30B5, 0); fill(m, 0x2FF5, 0x40, 0); m.word(0x30D7, 0); fill(m, 0x30B7, 0x10, 0);                   // pages of small pieces
    fill_pairs(m, 0x5BD2, 0x2BED, 0x1B4); m.put(0x2C9F, 0); m.put(0x2C7D, 0x21); m.put(0x2CA0, 0xFF); m.put(0x2C7E, 0xFF); m.put(0x2BE8, 0);   // figures
    fill_pairs(m, 0x5444, 0x266C, 0x26); m.put(0x266A, 0x27); m.put(0x266B, 0xFF); m.put(0x2693, 0xFF);         // tasks
    fill(m, 0x2E65, 0x20, 0xFF); fill(m, 0x2E85, 0x20, 0xFF); fill(m, 0x2BD8, 0x10, 0xFF);                      // colours, sets of pictures
    m.put(0x208C, 0); m.put(0x20AD, 0); m.word(0x3285, 0); m.put(0x3121, 0); m.word(0x2F5B, 0); fill(m, 0x2FEF, 5, 0xFF);
    m.word(0x220C, 0); m.put(0x2025, 0); m.word(0x2210, 0); m.put(0x2026, 0); m.put(0x2633, 0); m.spend(22000);
    return card(m, 0x6063);
}
// @73:6069 start: first tiles
inline bool start_tiles(Core& m) { m.come_back_to(0x606C); m.word(0x2010, 0x631B); m.word(0x2012, 0x0B00); return call(m, 0x6304, 0x468E, 40); }
// @73:6307 start: second tiles
inline bool start_tiles_2(Core& m) { m.word(0x2010, 0x6358); m.word(0x2012, 0x0C00); return call(m, 0x6317, 0x468E, 40); }
// @73:631a start: empty picture
inline bool start_empty_picture(Core& m) {
    m.pop(); m.pop(); write_to_picture(m, 0x7FF0); for (int i = 0; i < 16; ++i) m.video_word(0);
    write_to_picture(m, 0); for (int i = 0; i < 0x800; ++i) m.video_word(0x07FF);
    m.bits(0x20F3, 0xC0, true); fill(m, 0x2080, 5, 0); m.put(0x2086, 0x2B); m.put(0x2087, 0); if (m.get(0x2020) & 0x80) m.bits(0x2086, 0x80, true);
    m.put(0x2637, 0); m.put(0x2638, 0); m.put(0x2045, 0); m.put(0x2088, 1); m.put(0x2642, 0xFF); m.put(0x2643, 0xFF); fill(m, 0xEDFD, 3, 0xFF);
    return other_bank(m, 0x6097, 0x6B);
}
// @73:609d start: save aside
inline bool start_aside(Core& m) { fill(m, 0xED54, 0x30, 0xFF); m.spend(700); return other_bank(m, 0x60A0, 0x6B); }
// @73:60a6 start: windows
inline bool start_windows(Core& m) { return other_bank(m, 0x60A6, 0x6C); }
// @73:60ac start: ready
inline bool start_ready(Core& m) { m.bits(0x20F3, 0xC0, false); return m.done(21); }

// @6b:6000 no figure is masked
inline bool no_masks(Core& m) { fill(m, 0x3800, 4, 0); fill(m, 0xE3F8, 0x60, 0xFF); fill(m, 0xE338, 0x20, 0xFF); fill(m, 0xE758, 0x30, 0xFF); return m.done(2300, 0xFF); }

// @6a:6000 player's task begins
inline bool player_begins(Core& m) { return call(m, 0x6000, 0x4B33); }
// @6a:6007 player's task: its number
inline bool player_number(Core& m) { m.put(0x3470, m.cpu.x); return m.done(12); }
// @6a:600b first a new game's state
inline bool first_state(Core& m) { return call(m, 0x600B, 0x4851); }
// @6a:6011 then new game or save
inline bool new_or_save(Core& m) { return call(m, 0x6011, 0x4851); }
// @6a:6017 new game or save: wait
inline bool new_or_save_wait(Core& m) { return rest(m, 0x6017); }
// @6a:601a new game or save: chosen
inline bool new_or_save_chosen(Core& m) {
    const int chosen = m.get(0x2A24 + m.cpu.x); if (!chosen) return rest(m, 0x6017);
    m.put(0x263D, chosen - 1); m.cpu.a = 0x0F; m.cpu.x = 1; return other_bank(m, 0x6027, 0x6E);
}
// @6a:602d into the first area
inline bool into_first_area(Core& m) { return other_bank(m, 0x602D, 0x69); }

// ---------------------------------------------------------------- a new game (73:61c8)

// @73:61c8 new game
inline bool new_game(Core& m) {
    m.word(0x2635, 0); fill(m, 0xECF4, 0x60, 0); fill(m, 0xE7FD, 26, 0); fill(m, 0xE7AE, 3, 0);                 // time, what has happened, people met, gold
    for (int i = 0; i < 5; ++i) m.put(0x3226 + i, i);
    fill(m, 0xE7BD, 0x40, 0); for (int i = 0; i < 5; ++i) { m.put(0xE8F4 + i, m.get(0x6255 + i)); m.put(0xE901 + i, m.get(0x625A + i) - 11); }
    m.put(0x35B7, 0); m.spend(3000); return other_bank(m, 0x61E0, 0x6A);
}
// @73:61e6 new game: the rest
inline bool new_game_rest(Core& m) {
    m.put(0x3287, 0xFF); m.word(0x2635, 0); m.put(0xE7BC, 0); for (int i = 0; i < 3; ++i) { m.put(0x35A2 + 2 * i, 1); m.put(0x35A3 + 2 * i, 0); }
    m.put(0x323C, 0); m.put(0x323B, 0); return m.done(70, 1);
}
// What the player has chosen of speed and windows ($88) is spread to where it is used.
inline int choice(Core& m, int by) { return m.get(0x2088) >> by & 3; }
// @6a:7c9b use the settings
inline bool use_settings(Core& m) { m.cpu.y = std::uint8_t(choice(m, 4)); m.cpu.a = m.get(0x7CC1 + m.cpu.y); m.put(0x322E, m.cpu.a); m.spend(50); return other_bank(m, 0x7CA5, 0x6D); }
// @6a:7cab use the settings: messages
inline bool use_settings_messages(Core& m) { m.put(0x322D, 0x20); const int i = choice(m, 6); m.put(0x322B, m.get(0x7CC5 + i)); m.put(0x322C, m.get(0x7CC9 + i)); m.cpu.x = 0; m.cpu.y = std::uint8_t(i); return m.done(90, m.get(0x7CC9 + i)); }
// @6d:64a5 speed of walking
inline bool walking_speed(Core& m) { for (const int at : {0x6458, 0x645D, 0x6462, 0x6467, 0x646C, 0x6471, 0x6476, 0x647B, 0x6482}) m.put(at, m.cpu.a); return m.done(52); }

// What the title says ($261f): 0 a new game, 20-23 the makers' starts, from 24 on go on with
// a save, 80 choose one; ff is said if there is no memory for saves.
enum : int { wish = 0x261F, no_saves_warning = 0x1F };
// @73:64b9 how to begin
inline bool how_to_begin(Core& m) { return call(m, 0x64B9, 0x4B16); }
// @73:64bf how to begin: ask
inline bool how_to_begin_ask(Core& m) { return m.jump(0x4B61, 4); }
// @73:64c2 how to begin: is there memory for saves?
inline bool memory_for_saves(Core& m) { m.cpu.a = 0; return other_bank(m, 0x64C3, 0x6B); }
inline bool begin_new_area(Core& m) {                               // where a new game or the makers' starts begin
    if (!m.get(wish) && talk::listener) talk::listener->happened("New game", true);
    if (!m.get(wish)) return call(m, 0x67A6, 0x4851, 10); return other_bank(m, 0x67AD, 0x6B);
}
inline bool begin_new(Core& m) { m.come_back_to(0x652F); return begin_new_area(m); }
inline bool count_the_saves(Core& m) { m.put(wish, 0); return other_bank(m, 0x64EE, 0x6B); }
inline bool saves_window(Core& m) { return call(m, 0x657F, 0x6722, 13); }
// The launcher's "New game": the next start doesn't go on with a save. The saves stay.
inline bool new_game_wanted = false;
// @73:64c9 how to begin: as the title said
inline bool as_the_title_said(Core& m) {
    if (m.cpu.a == 0xFF) { m.put(wish, 1); m.cpu.a = no_saves_warning; return m.jump(0x40CA, 15); }
    if (std::exchange(new_game_wanted, false)) return count_the_saves(m);
    const int said = m.get(wish); m.spend(30);
    if (said & 0x80) return saves_window(m);
    if (said >= 0x24) return other_bank(m, 0x655D, 0x6B);
    if (said >= 0x20) { m.push(said); m.come_back_to(0x6512); return begin_new_area(m); }
    return said ? begin_new(m) : count_the_saves(m);
}
// @73:64f4 new game: are there saves?
inline bool are_there_saves(Core& m) { if (m.get(0x348F)) return begin_new(m); return other_bank(m, 0x64F9, 0x6B); }
// @73:64ff new game: room for a save?
inline bool room_for_a_save(Core& m) { if (m.get(0x348E)) return begin_new(m); m.put(wish, 2); m.cpu.a = no_saves_warning; return m.jump(0x40CA, 20); }
inline bool begin_at(Core& m, int place) { m.put(0x323C, place); m.cpu.x = std::uint8_t(place * 2); m.put(0x263A, m.get(0x677B + m.cpu.x)); m.put(0x263C, m.get(0x677C + m.cpu.x)); m.put(0x263B, 0); m.cpu.a = 6; m.cpu.x = 0x39; m.spend(50); return other_bank(m, 0x654A, 0x6E); }
// @73:6512 makers' start: gold
inline bool makers_start(Core& m) { copy_bytes(m, 0xFFD1, 0xE7AE, 3); return begin_at(m, (m.pop() & 3) + 15); }
// @73:652f new game: where
inline bool new_game_where(Core& m) { return begin_at(m, m.get(wish)); }
// @73:6550 new game: wait for the scene
inline bool new_game_wait(Core& m) { return rest(m, 0x6550); }
inline bool answer(Core& m, int value) { m.cpu.a = std::uint8_t(value); return m.jump(0x4B6E, 6); }
// @73:6553 new game: scene is over
inline bool new_game_scene_over(Core& m) { if (!m.get(0x2A24 + m.cpu.x)) return rest(m, 0x6550); return answer(m, 1); }
// @73:6563 go on: which save
inline bool go_on_which(Core& m) { if (m.cpu.p & pce::C) return count_the_saves(m); m.cpu.a = m.get(0x2085); return other_bank(m, 0x6567, 0x6B); }
// @73:656d go on: is it good?
inline bool go_on_good(Core& m) { if (m.cpu.a) return saves_window(m); return other_bank(m, 0x6571, 0x6B); }
// @73:6577 go on: from there
inline bool go_on_there(Core& m) { ++saves::games_loaded; return answer(m, 2); }
// @73:67ac first state is set
// @73:67b3 back to before is set
// @73:6747 saves: window is there
// @73:6773 saves: portrait is there
// @73:6693 saves: a line is there
// @73:669a saves: an empty line is there
// @73:675d saves: window is gone
// @73:677a saves: portrait is gone
inline bool start_nothing(Core& m) { return m.done(7); }

// ---------------------------------------------------------------- choosing one of the saves (73:657c)

enum : int { save_line = 0x661D, save_chosen = 0x65A7 };
// @73:6722 saves: window
inline bool saves_open(Core& m) { window_place(m, 0, 0, 0x28, 0x20); return other_bank(m, 0x6732, 0x6C); }
// @73:6738 saves: people hidden
inline bool saves_hide(Core& m) { return other_bank(m, 0x6738, 0x6D); }
// @73:673e saves: window, drawn
inline bool saves_drawn(Core& m) { m.put(0x3121, m.get(0x3121) + 1); return other_bank(m, 0x6741, 0x6C); }
// @73:6582 saves: portrait
inline bool saves_portrait(Core& m) { return call(m, 0x6582, 0x675E); }
// @73:675e saves: load portrait
inline bool saves_load_portrait(Core& m) { m.put(0xEDEB, 7); m.put(0xEDED, 1); m.put(0xEDEF, 0); return other_bank(m, 0x676D, 0x69); }
// @73:6585 saves: lines
inline bool saves_lines(Core& m) { m.bits(0x2084, 0x20, true); return call(m, 0x6587, 0x6610); }
// @73:6610 saves: heading
inline bool saves_heading(Core& m) { return text(m, 0x6610); }
inline bool one_save_line(Core& m, int line) { m.put(save_line, line); return short_call(m, 0x661A, 0x6624, 15); }
// @73:6613 saves: first line
inline bool saves_first_line(Core& m) { return one_save_line(m, 0); }
// @73:661c saves: next line  ~1
inline bool saves_next_line(Core& m) { const int line = m.get(save_line) + 1; return line < 5 ? one_save_line(m, line) : m.done(16, line); }
// @73:6624 saves: line's place
inline bool save_line_place(Core& m) { m.cpu.a = m.get(save_line); return call(m, 0x6627, 0x5227); }
// @73:662a saves: read it
inline bool save_line_read(Core& m) { m.cpu.a = m.get(save_line); return other_bank(m, 0x662D, 0x6B); }
// @73:6633 saves: is it there?
inline bool save_line_there(Core& m) { if (m.cpu.a) return text(m, 0x6697); m.put(0x20AC, 0); return call(m, 0x6639, 0x526B); }
// @73:663c saves: name of the place
inline bool save_line_name(Core& m) { m.cpu.y = 0; return other_bank(m, 0x663D, 0x70); }
// @73:6643 saves: copy the name
inline bool save_line_copy(Core& m) { m.cpu.y = 3; return call(m, 0x6645, 0x51B4); }
// @73:6648 saves: end of the name
inline bool save_line_end(Core& m) { return call(m, 0x6648, 0x51F3); }
// @73:664b saves: fill up the name
inline bool save_line_fill(Core& m) { return call(m, 0x664B, 0x528A); }
// @73:664e saves: level
inline bool save_line_level(Core& m) { m.cpu.a = m.get(0x348D); m.cpu.x = 8; return call(m, 0x6653, 0x525A); }
// @73:6656 saves: hours
inline bool save_line_hours(Core& m) { m.word(0x20F8, m.word(0x2635)); m.word(0x20FA, 60); return card(m, 0x6668); }
// @73:666e saves: hours and minutes
inline bool save_line_time(Core& m) {
    m.put(0xEDBA, m.get(0x20FC)); m.put(0xEDC3, m.get(0x20FD)); m.put(0xEDCC, 0); m.put(0xEDD5, 4); m.put(0xEDBB, m.get(0x20FE)); m.put(0xEDC4, 0); m.put(0xEDCD, 0); m.put(0xEDD6, 2);
    return text(m, 0x6690);
}
// @73:658a saves: curtain
inline bool saves_curtain(Core& m) { m.bits(0x2084, 0x20, false); return call(m, 0x658C, 0x6853); }
// @73:6853 saves: picture comes
inline bool saves_comes(Core& m) { return other_bank(m, 0x6853, 0x69); }
// @73:6859 saves: for ever
// @73:686e saves: for ever, too
inline bool saves_for_ever(Core& m) { m.put(0x272C + m.cpu.x, 0xFF); m.put(0x2778 + m.cpu.x, 0xFF); return m.done(20, 0xFF); }
// @73:658f saves: wait for the picture
inline bool saves_wait(Core& m) { return rest(m, 0x658F); }
// @73:6592 saves: which was the last?
inline bool saves_last(Core& m) { if (m.get(0x20AD)) return rest(m, 0x658F); return other_bank(m, 0x6596, 0x6B); }
inline bool saves_pointer(Core& m) { m.cpu.a = m.get(save_chosen); m.cpu.y = 1; return call(m, 0x65AA, 0x4AAA); }
// @73:659c saves: pointer
inline bool saves_choose(Core& m) { m.put(save_chosen, (m.cpu.p & pce::C ? 5 : m.get(0x2085)) + 1); return saves_pointer(m); }
// @73:65ad saves: wait for the choice
inline bool saves_choice_wait(Core& m) { return rest(m, 0x65AD); }
// @73:65b0 saves: chosen
inline bool saves_chosen(Core& m) {
    const int chosen = m.get(0x2A24 + m.cpu.x); if (!chosen) return rest(m, 0x65AD);
    m.put(save_chosen, chosen); m.cpu.a = std::uint8_t(chosen); m.spend(30);
    if (chosen & 0x80) return m.get(0x2086) & 0x80 ? m.jump(0x6870, 4) : saves_pointer(m);                    // the makers' menu
    if (chosen == 6) return call(m, 0x65C4, 0x6862);
    m.cpu.a = std::uint8_t(chosen - 1); return other_bank(m, 0x65E4, 0x6B);
}
// @73:65ea saves: load it
inline bool saves_load(Core& m) { if (m.cpu.a) return saves_pointer(m); return other_bank(m, 0x65EE, 0x6B); }
// @73:65f4 saves: loaded
inline bool saves_loaded(Core& m) { return call(m, 0x65F4, 0x6862); }
// @73:6862 saves: picture goes
inline bool saves_goes(Core& m) { return other_bank(m, 0x6862, 0x6C); }
// @73:6868 saves: colours go
inline bool saves_colours_go(Core& m) { return other_bank(m, 0x6868, 0x69); }
// @73:65c7 saves: new game, wait
// @73:65f7 saves: loaded, wait
inline bool saves_going(Core& m) { return rest(m, m.cpu.pc); }
template <int From> bool saves_gone(Core& m) { if (m.get(0x20AD)) return rest(m, From - 3); return call(m, From + 4, 0x6748); }
// @73:65ca saves: new game, window away
inline bool saves_gone_new(Core& m) { return saves_gone<0x65CA>(m); }
// @73:65fa saves: loaded, window away
inline bool saves_gone_loaded(Core& m) { return saves_gone<0x65FA>(m); }
// @73:6748 saves: window away
inline bool saves_away(Core& m) { return other_bank(m, 0x6748, 0x6C); }
// @73:674e saves: people again
inline bool saves_show_people(Core& m) { m.put(0x3121, m.get(0x3121) - 1); return other_bank(m, 0x6751, 0x6D); }
// @73:6757 saves: window's memory
inline bool saves_give_back(Core& m) { return other_bank(m, 0x6757, 0x6C); }
// @73:65d1 saves: new game, portrait away
inline bool saves_portrait_away_new(Core& m) { return call(m, 0x65D1, 0x6774); }
// @73:6601 saves: loaded, portrait away
inline bool saves_portrait_away(Core& m) { return call(m, 0x6601, 0x6774); }
// @73:6774 saves: portrait away
inline bool saves_portrait_goes(Core& m) { return other_bank(m, 0x6774, 0x69); }
// @73:65d4 saves: new game
inline bool saves_new_game(Core& m) { m.bits(0x20F3, 0xC0, false); m.put(wish, 0); return begin_new(m); }
// @73:6604 saves: go on from there
inline bool saves_go_on(Core& m) { ++saves::games_loaded; m.bits(0x20F3, 0xC0, false); return answer(m, 2); }

// @69:6bec picture comes from black
inline bool from_black(Core& m) { return call(m, 0x6BEC, 0x6BFA); }
// @69:6bef picture comes from black: which way
inline bool from_black_way(Core& m) { m.put(0x27C4 + m.cpu.x, 0); m.put(0x27EA + m.cpu.x, 1); m.bits(0x2083, 0x80, true); return m.done(25, 1); }
// @69:6bdc picture goes black
inline bool to_black(Core& m) { return call(m, 0x6BDC, 0x6BFA); }
// @69:6bdf picture goes black: which way
inline bool to_black_way(Core& m) { m.put(0x27C4 + m.cpu.x, 7); m.put(0x27EA + m.cpu.x, 0xFF); m.bits(0x2083, 0x80, false); return m.done(28, 0xFF); }
// @69:6bfa fade of everything
inline bool whole_fade(Core& m) { return short_call(m, 0x6BFA, 0x6C75); }
// @69:6bfc fade of everything: its task
inline bool whole_fade_task(Core& m) { return call(m, 0x6BFC, 0x4B33); }
// @69:6c03 fade of everything: begins
inline bool whole_fade_begins(Core& m) { const int x = m.cpu.x; for (const int at : {0x272C, 0x2752, 0x2778, 0x279E}) m.put(at + x, 0xFF); m.put(0x2810 + x, 1); m.put(0x2836 + x, 0); m.put(0x20AD, m.get(0x20AD) + 1); return m.done(50, 1); }
inline void lay_aside(Core& m, int value) { const int at = m.get(0x208C); m.put(0x208C, at + 1); m.put(0xEB94 + at, value); m.spend(30); }
// @6c:6606 a new window's text
inline bool new_window_text(Core& m) {
    for (const int at : {0x311B, 0x2073, 0x2074}) lay_aside(m, m.get(at));
    m.bits(0x2080, 2, false); m.put(0x623F, m.get(0x6241)); m.put(0x6241, 1); m.put(0x6210, 0); m.put(0x621D, 3); m.put(0x622A, 3);       // white
    m.put(0x311B, 1); m.put(0x311C, 1); m.put(0x2074, 1); m.put(0x2073, 1); m.cpu.x = 3; return m.done(180, 1);
}
// @6c:7990 remember the window's place
inline bool keep_window_place(Core& m) { const int window = m.get(0x3121); m.cpu.y = std::uint8_t(window); for (int i = 0; i < 5; ++i) m.put(0x77C2 + 8 * i + window, m.get(0x2077 + i)); return m.done(55, m.get(0x207B)); }
inline bool window_place_of(Core& m) { const int window = m.cpu.y; for (int i = 0; i < 5; ++i) m.put(0x2077 + i, m.get(0x77C2 + 8 * i + window)); return m.done(50, m.get(0x207B)); }
// @6c:79ad the window's place again
inline bool window_place_again(Core& m) { m.cpu.y = std::uint8_t(m.get(0x3121)); return window_place_of(m); }
// @6c:79b0 the place of a certain window again
inline bool certain_window_again(Core& m) { return window_place_of(m); }
// @71:64b9 name of a kind of armour
inline bool armour_kind(Core& m) { if (m.cpu.a >= 0x17) m.cpu.a = 0; m.cpu.y = 0x78; m.cpu.x = language::either(0xAC, 0x42); return call(m, 0x6520, 0x4582); }
inline void change_of_music(Core& m) {                                  // the song now, and the one before it
    m.put(0x3277, m.get(0x3275)); m.put(0x3278, m.get(0x3276)); m.put(0x3275, m.cpu.a); m.put(0x3276, m.cpu.x); m.cpu.y = std::uint8_t(m.get(0x3278));
}
// @6e:6b19 command: the music from before
inline bool music_before(Core& m) { m.cpu.a = m.get(0x3277); m.cpu.x = m.get(0x3278); return call(m, 0x6B1F, 0x6B36, 20); }
// @6e:6b36 other music
inline bool take_other_music(Core& m) { change_of_music(m); m.spend(60); if (!(m.get(0x2088) & 8)) return m.jump(0x6B4C, 6); std::swap(m.cpu.a, m.cpu.x); return m.jump(0x6B4C, 9); }
// Another script beside this one, step by step: directions::run_beside does it at once, but
// not for a script that itself runs beside another.
// @6e:65c0 beside: whose script
inline bool beside_whose(Core& m) {
    m.push(m.get(0x20A8)); m.push(m.get(0x20A4)); m.put(0x20A8, operand(m, 1)); m.cpu.y = 2; m.cpu.a = std::uint8_t(operand(m, 2)); m.put(0x20A4, m.cpu.a); m.spend(50); return call(m, 0x65D1, 0x79D8);
}
inline bool beside_over(Core& m, int task) { m.cpu.x = std::uint8_t(task); m.put(0x2099, task); m.put(0x20A4, m.pop()); m.put(0x20A8, m.pop()); return next_command(m, 3); }
// @6e:65d4 beside: its task
inline bool beside_task(Core& m) { if (!(m.cpu.p & pce::C)) return beside_over(m, 0xFF); m.push(m.cpu.x); m.push(m.cpu.a); return call(m, 0x65D8, 0x4B33, 20); }
// @6e:65df beside: it begins
inline bool beside_begins(Core& m) {
    const int task = m.cpu.x; const auto own = [&](int at, int value) { m.put(at + task, value); };
    own(0x2A4A, 1); own(0x2A70, m.pop()); own(0x2A96, m.pop()); own(0x2ABC, m.cpu.mpr[4]); own(0x2AE2, 1); own(0x2B08, 0); own(0x2B2E, m.get(0x20A4)); own(0x29FE, m.get(0x2097));
    m.spend(110); m.cpu.x = std::uint8_t(m.get(0x2097)); m.put(0x2A24 + m.cpu.x, 0); return beside_over(m, m.cpu.x);
}
// @6e:777e command: a certain person, in the party?
inline bool certain_person_here(Core& m) { m.cpu.a = m.get(0x3280); return call(m, 0x7781, 0x7620); }
// @6e:7784 command: a certain person's things to the store
inline bool certain_person_stores(Core& m) { if (m.cpu.p & pce::C) return next_command(m, 1); m.cpu.a = m.cpu.y; return other_bank(m, 0x7787, 0x6B); }
// @6e:778d command over, things are stored
inline bool things_are_stored(Core& m) { return next_command(m, 1); }
// The cursors of menus are kept in one list; each menu has its own part of it.
// @6d:75ee menu: room for its cursors
inline bool menu_room(Core& m) {
    int at = 0; if (m.get(0x3121)) { at = m.get(0x3251); lay_aside(m, at); at = (m.get(0xEC54 + at) * 2 + 1 + at) & 0xFF; }
    m.put(0x3251, at); m.cpu.y = std::uint8_t(at); m.put(0xEC54 + at, 0); return m.done(50, 0);
}
// @6d:760e menu: its cursors are gone
inline bool menu_room_back(Core& m) { if (!m.get(0x3121)) return m.done(14, 0); const int height = m.get(0x208C) - 1, value = m.get(0xEB94 + height); m.put(0x208C, height); m.put(0x3251, value); return m.done(50, value); }
// @68:51b4 write small number: this many digits
inline bool small_number(Core& m) { m.put(0x2000, m.cpu.a); m.put(0x2001, 0); m.put(0x2002, 0); return m.jump(0x51BA, 14); }
// Texts to be put into another one are written one after the other from $e200.
enum : int { inner_low = 0x527A, inner_high = 0x5281 };
// @68:526b next inner text
inline bool next_inner_text(Core& m) {
    const int number = m.get(0x20AC); if (!number) { m.put(inner_low, 0); m.put(inner_high, 0xE2); }
    const int low = m.get(inner_low), high = m.get(inner_high); m.put(0x207E, low); m.put(0xEDDE + number, low); m.put(0x207F, high); m.put(0xEDE4 + number, high);
    m.put(0x20AC, number + 1); m.cpu.y = std::uint8_t(number); return m.done(50, high);
}
// @68:528a inner text is complete
inline bool inner_text_complete(Core& m) { const int next = m.word(0x207E) + 1; m.put(inner_low, next); m.put(inner_high, next >> 8); return m.done(28, next >> 8 & 0xFF); }

// A portrait on the map: its rows are stored as differences, like the scenery's.
enum : int { face_low = 0x530C, face_high = 0x5321, face_tile = 0x5317, face_colours = 0x5327, face_columns = 0x3478, face_rows = 0x3479, face_x = 0x3476, face_y = 0x3477 };
inline bool face_row(Core& m) {
    int value = m.get(face_low) | m.get(face_high) << 8; const int first = m.get(face_tile) | m.get(face_colours) << 8, columns = m.get(face_columns) & 0x7F;
    const auto byte = [&] { here(m, kernel::unpack_byte<0x5553, 0xE000>); return int(m.cpu.a); };
    for (int i = 0; i < std::max(columns, 1); ++i) { value += byte(); value = (value + (byte() << 8)) & 0xFFFF; m.word(0x2EA6 + 2 * i, value + first); m.spend(70); }
    m.put(face_low, value); m.put(face_high, value >> 8); m.cpu.x = m.get(face_x); m.cpu.y = m.get(face_y); return call(m, 0x52F4, 0x59AF, 30);
}
// @68:52c0 show the portrait
inline bool show_face(Core& m) {
    for (const int place : {0x5520, 0x555C, 0x556A, 0x5574}) if (m.get(place) != 0xB2) return false;
    const int at = m.word(0x2010); m.put(face_columns, m.get(at)); m.put(0x532E, m.get(at) << 1); m.put(face_rows, m.get(at + 1));
    m.cpu.x = std::uint8_t(at + 2); m.cpu.a = std::uint8_t((at + 2) >> 8); here(m, kernel::begin_unpacking);
    m.put(face_low, 0); m.put(face_high, 0); m.put(face_tile, m.get(0x2000)); m.put(face_colours, m.get(0x2001)); m.spend(80); return face_row(m);
}
// @68:52f7 show the portrait: a row
inline bool show_face_row(Core& m) { m.cpu.a = m.get(face_columns); return call(m, 0x52FA, 0x59F7); }
// @68:52fd show the portrait: next row
inline bool show_face_next(Core& m) { m.put(face_y, m.get(face_y) + 1); const int left = (m.get(face_rows) - 1) & 0xFF; m.put(face_rows, left); return left ? face_row(m) : m.done(20); }

// ---------------------------------------------------------------- saves in the backup memory (6b)

inline void read_whole_save(Core& m) { m.word(0x20FC, 0x0800); }
// @6b:777e load a save
inline bool load_save(Core& m) { return call(m, 0x777E, 0x7842); }
// @6b:7781 load a save: read it
inline bool load_save_read(Core& m) { read_whole_save(m); m.cpu.a = 8; return card(m, 0x7789); }
// @6b:778f load a save: is it good?
inline bool load_save_good(Core& m) { if (m.cpu.a) return m.done(12); return call(m, 0x7793, 0x7320, 14); }
// @6b:7320 unpack a loaded save
inline bool unpack_loaded(Core& m) { m.cpu.a = 0x34; m.cpu.x = 0x90; return m.jump(0x7324, 4); }
// @6b:7796 load a save: sum is right?
inline bool load_save_right(Core& m) { return m.done(11, m.cpu.p & pce::C ? 0 : 2); }
// @6b:7956 use the loaded save
inline bool use_save(Core& m) { if (talk::listener) talk::listener->happened("Save loaded"); return other_bank(m, 0x7956, 0x70); }
// @6b:795c use the loaded save: settings
inline bool use_save_settings(Core& m) { fill(m, 0xE95C, 5, 0); m.spend(60); return other_bank(m, 0x795E, 0x6A); }
// @6b:7964 use the loaded save: music
inline bool use_save_music(Core& m) { return call(m, 0x7964, 0x729A); }
// @6b:7967 save is in use
inline bool save_in_use(Core& m) { return m.done(7); }
// How many saves still fit: no more than five together, and no more than there is memory for.
// @6b:7971 room for saves
inline bool saves_room(Core& m) { return card(m, 0x7971); }
// @6b:7977 room for saves: divide
inline bool saves_room_divide(Core& m) { m.word(0x20F8, m.word(0x20FC) + 0x10); m.word(0x20FA, 0x122); return card(m, 0x798B); }
// @6b:7991 room for saves: how many are there?
inline bool saves_room_count(Core& m) { m.push(m.get(0x20FC)); return short_call(m, 0x7994, 0x79AB, 14); }
// @6b:7996 room for saves: the smaller number
inline bool saves_room_smaller(Core& m) { const int left = (5 - m.get(0x348F)) & 0xFF; m.put(0x79A1, left); const int fit = std::min(int(m.pop()), left); m.put(0x348E, fit); return m.done(35, fit); }
inline bool look_for_save(Core& m, int number) { m.push(number); m.cpu.a = std::uint8_t(number); return call(m, 0x79B0, 0x7842); }
// @6b:79ab count the saves
inline bool count_saves(Core& m) { m.put(0x348F, 0); return look_for_save(m, 0); }
// @6b:79b3 count the saves: read
inline bool count_saves_read(Core& m) { read_whole_save(m); m.cpu.a = 8; return card(m, 0x79BB); }
// @6b:79c1 count the saves: next
inline bool count_saves_next(Core& m) { if (!m.cpu.a) m.put(0x348F, m.get(0x348F) + 1); const int next = m.pop() + 1; return next < 5 ? look_for_save(m, next) : m.done(20, next); }

// Writing to the backup memory. A file that isn't there yet may only be written if there is
// enough memory left. This runs like a routine of the System Card, in its place.
inline bool compare_file(Core& m, int number) { m.push(number); m.put(0x20F8, number); m.word(0x20FA, 0x78EB); m.cpu.a = 0x78; return call(m, 0x7932, 0xE057, 30); }
inline bool write_the_file(Core& m) { copy_bytes(m, 0x2617, 0x20F8, 8); return call(m, 0x791E, 0xE051, 65); }
// @6b:78f9 write a save  !
inline bool write_save(Core& m) { copy_bytes(m, 0x20F8, 0x2617, 8); m.come_back_to(0x7902); return compare_file(m, 1); }
// @6b:7935 write a save: is it this file?  !
inline bool write_save_which(Core& m) {
    if (m.cpu.a) { m.pop(); m.flag(pce::C, false); return m.done(25); }                                         // no more files
    copy_bytes(m, 0x2617, 0x20F8, 8); const int name = m.word(0x20F8); m.spend(200);
    for (int i = 0; i < 12; ++i) if (m.get(name + i) != m.get(0x78EB + i)) return compare_file(m, m.pop() + 1);
    m.pop(); m.flag(pce::C, true); return m.done(20);
}
// @6b:7902 write a save: new or old  !
inline bool write_save_new(Core& m) { return m.cpu.p & pce::C ? write_the_file(m) : call(m, 0x7904, 0xE04B); }
// @6b:7907 write a save: enough memory?  !
inline bool write_save_room(Core& m) { if (m.cpu.a) return m.done(12); return m.word(0x20FC) < m.word(0x261B) ? m.done(35, 1) : write_the_file(m); }
// @6b:7921 write a save: written  !
inline bool write_save_done(Core& m) { return m.done(7); }

// ---------------------------------------------------------------- portraits (69:75bf)

// Three at most: whose set ($edeb), which colours ($eded), which face ($edef).
enum : int { portrait_now = 0xEDEA, portrait_set = 0xEDEB, portrait_colours = 0xEDED };
// @69:75bf portrait: load
// @69:75c8 portrait for the saves
inline bool portrait_load(Core& m) { return call(m, m.cpu.pc, 0x76D3); }
// @69:76d3 portrait: who
inline bool portrait_who(Core& m) {
    m.cpu.x = 0; m.put(portrait_now, 0); m.put(0xEDFD, 0x7F); m.put(0xEDFA, 1); m.put(0xEE03, 0); m.put(0xEDF1, m.get(portrait_set)); m.put(0xEDF7, m.get(portrait_colours));
    m.cpu.a = m.get(portrait_set); return call(m, 0x76F3, 0x47FE, 60);
}
// @69:76f6 portrait: its tiles
inline bool portrait_tiles(Core& m) { return call(m, 0x76F6, 0x466A); }
// @69:76f9 portrait: first tile
inline bool portrait_first_tile(Core& m) { m.cpu.x = m.get(portrait_now); m.put(0xEE00 + m.cpu.x, m.cpu.a); return other_bank(m, 0x76FF, 0x69); }
// @69:7705 portrait: colours
inline bool portrait_take_colours(Core& m) { m.word(0x311F, m.word(0x2000)); m.cpu.a = m.get(portrait_colours); return call(m, 0x7712, 0x47FE, 40); }
// @69:7715 portrait: load colours
inline bool portrait_load_colours(Core& m) { m.cpu.a = 0; return call(m, 0x7716, 0x592E); }
// @69:7719 portrait: background black
inline bool portrait_black(Core& m) { m.word(0x3600, 0); return m.done(21); }
// @69:75cb portrait for the saves: face
inline bool saves_face(Core& m) { m.cpu.a = m.get(0xEDEF); return call(m, 0x75CE, 0x47FE); }
// @69:75d1 portrait for the saves: shown
inline bool saves_face_shown(Core& m) { m.word(0x2000, m.word(0x311F)); m.put(0x3476, 1); m.put(0x3477, 1); return call(m, 0x75E5, 0x52C0, 40); }
// @69:75e8 portrait for the saves is there
inline bool saves_face_there(Core& m) { return m.done(7); }

// The frame around the portrait: a map whose every entry is stored as the difference to the one before.
enum : int { frame_page = 0x761C, frame_columns = 0x7642, frame_rows = 0x7640, frame_colours = 0x767A, frame_low = 0x7651, frame_high = 0x765A };
// @69:75c2 portrait's scenery
inline bool scenery_begins(Core& m) { m.come_back_to(0x75C4); m.put(frame_low, 0); m.put(frame_high, 0); m.cpu.a = 2; return call(m, 0x75F1, 0x47FE, 20); }
// @69:75f4 portrait's scenery: its size
inline bool scenery_size(Core& m) { const int at = m.word(0x2010), columns = m.get(at), rows = m.get(at + 1); m.put(frame_columns, columns); m.put(frame_rows, rows); m.cpu.a = std::uint8_t(rows); m.cpu.x = 1; m.cpu.y = std::uint8_t(columns); return call(m, 0x7602, 0x45BB, 40); }
// @69:7605 portrait's scenery: tiles
inline bool scenery_tiles(Core& m) { m.cpu.a = std::uint8_t(m.get(0x2000) + 1); return call(m, 0x7608, 0x570A, 10); }
// @69:760b portrait's scenery: where
inline bool scenery_where(Core& m) { m.put(frame_page, m.cpu.a); return other_bank(m, 0x760E, 0x6A); }
// @69:7614 portrait's scenery: unpack
inline bool scenery_unpack(Core& m) {
    write_to_picture(m, m.get(frame_page) << 8); m.video(1, m.get(frame_columns)); m.video(2, m.get(frame_rows));
    const int from = m.word(0x2010) + 2; m.cpu.x = std::uint8_t(from); m.cpu.a = std::uint8_t(from >> 8); return call(m, 0x763C, 0x553C, 100);
}
// @69:763f portrait's scenery: shown  ~1,3
inline bool scenery_shown(Core& m) {
    for (const int place : {0x5520, 0x555C, 0x556A, 0x5574}) if (m.get(place) != 0xB2) return false;           // straight from the disc
    const auto byte = [&] { here(m, kernel::unpack_byte<0x5553, 0xE000>); return int(m.cpu.a); };
    int value = m.get(frame_low) | m.get(frame_high) << 8, rows = m.get(frame_rows); const int columns = m.get(frame_columns);
    do {
        int left = columns;
        do { const int low = byte(); m.put(0x764E, low); value += low; value += byte() << 8; value &= 0xFFFF; m.video_word(value); m.spend(50); } while ((--left & 0xFF));
    } while ((--rows & 0xFF));
    m.put(frame_low, value); m.put(frame_high, value >> 8); m.put(frame_rows, 0); m.cpu.y = 0; m.cpu.x = std::uint8_t(value >> 8); return m.done(20, 0);
}
// @69:75c4 portrait's scenery: colours
inline bool scenery_colours(Core& m) { m.cpu.a = 1; m.come_back_to(0x75C7); return call(m, 0x766C, 0x57F0); }
// @69:766f portrait's scenery: its colours
inline bool scenery_find_colours(Core& m) { if (m.cpu.p & pce::C) return false; m.put(frame_colours, m.cpu.a); m.cpu.a = 4; return call(m, 0x7676, 0x47FE); }
// @69:7679 portrait's scenery: load colours  ~1
inline bool scenery_load_colours(Core& m) { m.cpu.a = m.get(frame_colours); return call(m, 0x767B, 0x592E); }
// The colours go with the map, so that whoever shows it has them.
// @69:767e portrait's scenery: keep the colours
inline bool scenery_keep_colours(Core& m) {
    const int set = m.get(frame_colours), from = (0x3600 + (set << 5)) & 0xFFFF; write_to_picture(m, m.get(frame_page) << 8 | 0x80); m.word(0x2010, from);
    for (int i = 0; i < 32; ++i) m.video(1 + (i & 1), m.get(from + i));
    m.cpu.a = std::uint8_t(set); m.cpu.y = 32; m.spend(700); return call(m, 0x76C4, 0x58BA);
}
// @69:75c7 portrait is complete
// @69:76c7 portrait's scenery is complete
inline bool portrait_complete(Core& m) { return m.done(7); }

// Tiles into a free place of picture memory. The first two bytes say how many words.
// @68:466a load tiles
inline bool load_tiles(Core& m) {
    const int at = m.word(0x2010), low = m.get(at), pages = (m.get(at + 1) & 0x7F) + (low ? 1 : 0); m.cpu.x = std::uint8_t(low); m.put(0x2F26, pages); m.cpu.y = std::uint8_t(pages); m.result(pages);
    return pages & 0x80 ? m.done(50) : call(m, 0x467E, 0x570A, 50);
}
// @68:4681 load tiles: unpack
inline bool load_tiles_unpack(Core& m) { m.put(0x2F27, m.cpu.a); m.put(0x2013, m.cpu.a); m.put(0x2012, 0); return short_call(m, 0x4688, 0x468E, 16); }
// @68:468a load tiles: done
inline bool load_tiles_done(Core& m) { return m.done(12, m.get(0x2F27)); }
// From wherever they are; the usual case is directions::unpack_tiles.
// @68:468e unpack tiles from here
inline bool unpack_tiles_here(Core& m) {
    for (const int place : {0x5520, 0x555C, 0x556A, 0x5574}) if (m.get(place) != 0xB2) return false;           // straight from the disc
    const int pages = m.get(m.word(0x2010) + 1); show_packed_tiles(m, m.word(0x2012), false);
    m.put(0x2005, pages & 0x7F); m.word(0x46EE, pages & 0x80 ? 0x5627 : 0x5552); return m.done(100, m.get(0x2F27));
}
// @68:592e load colours
inline bool load_colours(Core& m) { m.put(0x2F28, m.cpu.a); return call(m, 0x5931, 0x5940); }
// @68:5934 load colours: show them
inline bool load_colours_show(Core& m) { if (m.get(0x20F3) & 0x80) m.put(0x221F, 2); return m.done(22, m.get(0x2F28)); }

// ---------------------------------------------------------------- subtitles of speech (71:7957), made for the English version

// They are told while speech plays from the voice chip's memory. A script says when which
// line comes. Letters are drawn into a strip of three bytes a row, that is sent to the
// picture memory a piece per frame; sprites then show it. Two lists of sprites take turns.
namespace spoken {
enum : int { on = 0x5EBC, visible = 0x5EBD, part = 0x5EBE, clock = 0x5EBF, started = 0x5EC3, hold = 0x5EC5,
    lists = 0x9A00, shown_list = 0x9C07, shown_size = 0x9C09, script = 0x9C0A, top = 0x9C10, colour = 0x9C11, letter = 0x9C12, strip = 0x9C30, blank = 0x9C50,
    pen = 0x9CD2, column = 0x9CD3, sprites = 0x9CD4, send = 0x9CD5, new_sprite = 0x9CD6, row = 0x9CD7, total = 0x9CD8, wrapped = 0x9CD9, tile = 0x9CDB, list = 0x9CDD, words = 0x9CE5,
    line_waits = 0x7A72 };
inline constexpr int rows = 10;

struct Player {
    Core& m;
    int get(int at) { return m.get(at); }
    void put(int at, int value) { m.put(at, value); }
    void more(int at) { put(at, get(at) + 1); }
    void go(int bytes) { m.word(script, m.word(script) + (bytes & 0xFF)); }

    // What one letter looks like: 6b:7a12, with an outline, and how wide it is.
    int draw(int letter_code) {
        const auto in = [](int at) { return memory::in_code(0x6B, std::uint32_t(at)); };
        m.put(0x5E55, letter_code); m.put(0x2080, 8);
        const int kind = m.ram(in(0x7E48 + letter_code)); const bool left = kind & 0x80; const int shifts = 1 + (left ? 1 : 0) - (kind & 1), keep = kind & 2 ? 0xFF : 0;
        m.ram(in(0x7A7E)) = left ? 0 : 3; m.ram(in(0x7A72)) = std::uint8_t(2 - shifts); m.ram(in(0x7A78)) = std::uint8_t(keep);
        const int from = 0x7AA8 + ((letter_code - 0x20) & 0xFF) * rows; m.ram(in(0x7A5E)) = std::uint8_t(from); m.ram(in(0x7A5F)) = std::uint8_t(from >> 8);
        for (int i = 0; i < 24; ++i) put(0x30D9 + i, 0);
        for (int y = 0; y < rows; ++y) {
            const int dots = m.ram(in(from + y)); int corner = ((~dots << 1 & 0xFF & dots) >> 2) & dots; for (int k = 0; k < shifts; ++k) corner = corner << 1 & 0xFF;
            const int wide = dots | (left ? dots << 1 & 0xFF : dots >> 1); put(0x30DB + 2 * y, wide & ((~corner & 0xFF) | keep));
        }
        const int width = m.ram(in(0x7EB8 + letter_code)) + (left ? 0 : 1); put(0x5E6B, width); return width & 0xFF;
    }
    void add_letter(int code) {
        fill_pairs(m, blank, letter, 3 * rows); const int width = draw(code); put(0x7B8F, width);
        const int at = get(pen), in_piece = at & 15, first = (in_piece >= 5) + (in_piece >= 13);
        for (int y = 0; y < rows; ++y) put(letter + first + 3 * y, get(0x30DB + 2 * y));
        for (int y = 0; y < rows; ++y) {
            const int place = letter + 3 * y; int dots = get(place) << 16 | get(place + 1) << 8 | get(place + 2);
            const int by = at & 7; dots = by < 5 ? dots >> by : dots << (8 - by); for (int i = 0; i < 3; ++i) put(place + i, dots >> (16 - 8 * i));
            for (const int half : {0, 1}) { const int to = strip + 2 + 2 * y + half; put(to, get(to) | get(place + 1 - half)); }
        }
        put(0x7B96, at & 0xF0); put(pen, at + width); if ((get(pen) & 0xF0) != (at & 0xF0)) more(send); m.spend(4200);
    }
    void clear_line() { fill_pairs(m, blank, letter, 0xC5); m.spend(1200); }
    // The strip as four pictures of 16 by 16 dots in two planes: the letters, their shadow and both.
    void send_strip() {
        const int to = ((m.word(tile) + get(column)) << 6) & 0xFFFF; put(0x7BF9, to); put(0x7BFB, to >> 8);
        m.video(0, 0); m.video_word(to); m.video(0, 2);
        const auto send_block = [&](int from) { for (int i = 0; i < 32; ++i) m.video(1 + (i & 1), get(from + i)); };
        constexpr int first = 0x9C92, both = 0x9C52, over = 0x9CB2, over_both = 0x9C72;
        copy_bytes(m, strip, first, 32); copy_bytes(m, first, both, 32);
        for (int x = 2; x != 0x16; x += 2) {
            const int high = get(first + 1 + x), low = get(first + x), shifted = (high << 8 | low) >> 1, last = low & 1 ? 0x80 : 0;
            put(first + 1 + x, shifted >> 8 | get(over + 1 + x)); put(both + 1 + x, get(first + 1 + x) | get(both + 1 + x) | get(over_both + 1 + x));
            put(first + x, shifted); put(both + x, get(both + x) | (shifted & 0xFF)); put(over + 1 + x, last); put(over_both + 1 + x, last);
        }
        send_block(first);
        for (int x = 2; x != 0x16; x += 2) {
            const int high = get(first + 1 + x), low = get(first + x);
            put(both + 1 + x, get(both + 1 + x) | high >> 1); put(both + x, get(both + x) | low >> 1 | (high & 1) << 7); put(over_both + 1 + x, get(over_both + 1 + x) >> 1 | (low & 1) << 7);
        }
        for (const int from : {int(blank), blank + 2, blank + 4}) send_block(from);
        for (int y = 0; y < rows; ++y) { put(strip + 2 + 2 * y, 0); put(strip + 3 + 2 * y, get(letter + 2 + 3 * y)); }
        if (const int done = get(column)) put(new_sprite, done);
        put(column, get(column) + 1); put(send, 0); m.spend(6500);
    }
    void add_sprite() {
        const int at = m.word(list) + (get(sprites) << 3 & 0xFF); m.word(at, (get(row) << 4 & 0xFF) + 0x40); m.word(at + 2, (get(sprites) << 5 & 0xFF) + 0x1F);
        m.word(at + 4, m.word(tile) << 1); put(at + 6, 0x80 | get(colour)); put(at + 7, get(column) - 1);
        m.word(tile, m.word(tile) + 2); put(column, 0); more(sprites); more(total); put(new_sprite, 0); m.spend(400);
    }
    void centre_line() {
        if (const int width = get(pen)) {
            const int by = (-width & 0xFF) >> 1; put(0x7D62, by); int at = m.word(list) + 2, left = get(sprites);
            do { m.word(at, m.word(at) + by); at += 8; } while (--left & 0xFF);
        }
        m.word(list, m.word(list) + (get(sprites) << 3 & 0xFF)); clear_line(); more(row); m.spend(500);
    }
    void show_list() {
        talk::next_subtitle.show(false);
        const int which = get(lists), at = m.word(lists + 1 + 2 * which); m.word(shown_list, at); put(shown_size, get(total) << 3); put(lists, (which + 1) & 1);
        const int upper = (get(top) - (get(wrapped) << 3)) & 0xFF, lower = (get(top) - (get(wrapped + 1) << 3) - 0xA8) & 0xFF; put(0x7DD0, upper); put(0x7DD1, lower);
        int left = get(total), k = at;
        do { const bool below = get(k) >= 0x60; if (below) put(k, get(k) - 0x20); m.word(k, m.word(k) + (below ? lower : upper)); k += 8; } while (--left & 0xFF);
        m.spend(1500);
    }
    void end_line() {
        if (!get(line_waits) && get(pen)) { const int k = wrapped + (get(row) >> 1); put(k, get(k) + 1); if (!(get(pen) & 15)) more(pen); more(new_sprite); more(send); more(line_waits); return; }
        put(line_waits, 0); centre_line(); go(1);
    }
    void new_text() { clear_line(); fill_pairs(m, blank, row, 4); m.word(list, m.word(lists + 1 + 2 * get(lists))); }
    std::string whole_text(int at) {                                 // both of its lines
        std::string out; for (int guard = 0; guard < 200; ++guard) { const int c = get(at++); if (c == 2) out += '\r'; else if (c < 0x20) break; else out += char(c); } return out;
    }
    void command() {
        const int at = m.word(script), code = get(at); m.spend(60);
        if (code >= 0x20) { if (!get(pen) && !get(row) && !get(sprites) && !get(column) && talk::listener) talk::next_subtitle.text = whole_text(at); add_letter(code); return go(1); }
        switch (code) {
        case 0x00: put(on, 0); return;                                                                          // that was all
        case 0x01: if (m.word(at + 1) >= m.word(clock)) return; return go(3);                                    // wait until then
        case 0x02: case 0x07: return end_line();
        case 0x03: put(visible, 0); return go(1);
        case 0x04: put(visible, 1); return go(1);
        case 0x05: show_list(); put(visible, 1); return go(1);
        case 0x06: put(visible, 0); return go(1);
        case 0x08: put(colour, get(at + 1)); return go(2);
        case 0x09: case 0x0A: case 0x0B: new_text(); m.word(tile, m.word(at + 1)); return go(3);
        case 0x0C: if (get(at + 1) > get(part)) return; m.word(clock, m.word(clock) - m.word(started)); return go(2);   // when the next recording begins
        case 0x17: show_list(); put(visible, 0); return go(1);
        default: return go(2 * code);
        }
    }
    void frame() {
        if (!get(on)) return;
        for (const int count : {int(clock), clock + 2}) { more(count); if (!get(count)) more(count + 1); }          // of this line and of all
        if (get(visible)) if (const int set = get(colour); !(set & 0x80)) { m.word(0x0402, 0x100 | (set << 4 & 0xFF) | 1); for (int i = 0; i < 15; ++i) m.word(0x0404, m.word(0x7931 + 2 * i)); }
        put(0x79E0, 0); bool busy = false;
        if (get(send)) { if (get(hold)) return; send_strip(); put(0x79E0, 1); busy = true; }
        if (get(new_sprite)) add_sprite(); else if (!busy) command();
        m.spend(120);
    }
};
} // namespace spoken

// @68:5ea4 speech's subtitles, every frame  !
inline bool speech_frame(Core& m) {
    const auto third = m.cpu.mpr[3], fourth = m.cpu.mpr[4]; m.cpu.mpr[3] = 0x71; m.cpu.mpr[4] = 0x6D;
    m.put(0x2249, m.get(0x2249) + 1); spoken::Player{m}.frame();
    m.cpu.mpr[4] = fourth; m.cpu.mpr[3] = third; m.cpu.a = third; return m.done(110);
}
// @68:4105 frame interrupt: subtitles are drawn  !
inline bool speech_frame_over(Core& m) { return m.jump(0x4136, 4); }
// A recording has been read: is there a text for it?
// @6c:6450 speech: find its text
inline bool speech_find(Core& m) {
    int at = 0; const auto entry = [&](int i) { return m.get(0x64EA + at + i); };
    while ((entry(0) & entry(1)) != 0xFF && (entry(0) != m.get(0x20FE) || entry(1) != m.get(0x20FD))) { at += 7; m.spend(35); if (at > 0xF0) return false; }
    m.cpu.x = std::uint8_t(at); if ((entry(0) & entry(1)) == 0xFF) return m.done(20, 0xFF);
    m.come_back_to(0x646B); for (int i = 4; i < 7; ++i) m.push(m.cpu.mpr[std::size_t(i)]);
    m.cpu.mpr[4] = 0x6D; m.cpu.mpr[5] = std::uint8_t(entry(2)); m.cpu.mpr[6] = std::uint8_t(entry(2) + 1); m.spend(80); return other_bank(m, 0x648A, 0x71);
}
// @71:794f speech: clock to zero
inline bool speech_clock(Core& m) { fill_pairs(m, spoken::blank, spoken::part, 8); return m.done(80); }
// @6c:6490 speech: copy its text
inline bool speech_copy(Core& m) {
    const int entry = 0x64EA + m.cpu.x, from = m.word(entry + 3), count = m.word(entry + 5) + 1; m.word(spoken::script, spoken::words);
    for (int i = 0; i < count; ++i) m.put(spoken::words + i, m.get(from + i));
    m.put(0x64BA, from); m.put(0x64BB, (from >> 8) + (count >> 8)); m.put(0x64BD, 0xE5); m.put(0x64BE, 0x9C + (count >> 8)); m.put(0x64C9, 0); m.put(0x64CB, 0);
    m.put(spoken::on, 0xFF); for (int i = 6; i > 3; --i) m.cpu.mpr[std::size_t(i)] = m.pop(); m.pop(); m.pop(); m.spend(unsigned(count) * 55); return m.done(40, m.cpu.mpr[4]);
}
inline bool speech_sprite(Core& m) { copy_bytes(m, m.word(0x7B03), 0x2217, 8); m.spend(33); return card(m, 0x7B09); }
// @69:7ad6 speech's sprites
inline bool speech_sprites(Core& m) {
    m.put(0x20F7, 2); m.video(0, 2); m.push(m.cpu.mpr[4]); m.cpu.mpr[4] = 0x6D; m.put(spoken::hold, 0xFF); m.spend(50);
    const int count = m.get(spoken::shown_size); m.cpu.x = std::uint8_t(count >> 3); m.word(0x7B03, m.word(spoken::shown_list));
    if (!m.get(spoken::visible) || !count) { m.cpu.mpr[4] = m.pop(); m.cpu.a = m.cpu.mpr[4]; return m.done(20); }
    return speech_sprite(m);
}
// @69:7b0f speech's sprites: next one
inline bool speech_next_sprite(Core& m) { m.word(0x7B03, m.word(0x7B03) + 8); if (--m.cpu.x) return speech_sprite(m); m.cpu.mpr[4] = m.pop(); m.cpu.a = m.cpu.mpr[4]; return m.done(50); }

// A recording plays for as many frames as its sectors last: fifteen for four of them.
// @6e:71e6 speech: how many frames
inline bool speech_frames(Core& m) { m.put(0x20F9, m.pop()); m.put(0x20F8, m.pop()); m.word(0x20FA, 0x0F3C); return card(m, 0x71F4); }
// @6e:71fa speech: count them
inline bool speech_count_task(Core& m) { m.come_back_to(0x7200); m.push(m.get(0x20FE)); m.push(m.get(0x20FD)); return call(m, 0x7213, 0x4B16, 30); }
// @6e:7219 speech: counting begins
inline bool speech_count_begins(Core& m) { speech_cut = false; const int x = m.cpu.x; m.put(0x2778 + x, m.get(at::frames)); m.put(0x272C + x, m.pop()); m.put(0x2752 + x, m.pop()); m.put(0x72DB, 0xFF); return m.done(45, 0xFF); }
// @6e:7200 speech: goes on by itself
inline bool speech_command_over(Core& m) { return m.jump(0x644D, 4); }
// @6e:72d0 wait for voice, from its start
inline bool wait_for_voice_begins(Core& m) { m.put(0x72DF, 0); m.cpu.a = 0; return call(m, 0x72D4, 0x66DC); }

// ---------------------------------------------------------------- where one could travel to (69:7950)

// Which of seven marks of the story is set first says which places are offered; the one where one is isn't.
// @69:7950 places to travel to
inline bool places_to_go(Core& m) {
    int mark = 0; for (; mark < 7; ++mark) { m.cpu.x = m.get(0x79A6 + 2 * mark); m.cpu.a = m.get(0x79A5 + 2 * mark); here(m, kernel::flag_place_in_row); if (m.cpu.a & m.get(0xECF4 + m.cpu.x)) break; }
    const int kind = mark < 7 ? 7 - mark : 0, offered = m.get(0x7977 + kind); m.cpu.x = std::uint8_t(kind); m.flag(pce::C, !offered); m.spend(500);
    if (!offered) return m.done(20, 0);
    m.put(0x2000, 0); m.cpu.y = 0; for (int i = 0; i < 6; ++i) if (const int place = m.get(0x797F + i); offered >> i & 1 && place != m.get(0x209A)) m.put(0xEBD4 + m.cpu.y++, place);
    m.put(0x3250, m.cpu.y); m.cpu.x = 6; m.flag(pce::C, false); return m.done(150);
}

inline bool list_task(Core& m) { m.put(0x208D, m.cpu.x); m.put(0x208E, m.cpu.y); return call(m, 0x6B68, 0x4B16, 12); }
// @6a:6b64 list: its task
inline bool list_begins(Core& m) { return list_task(m); }
// @6a:6b16 list of eight lines
inline bool list_of_eight(Core& m) { m.put(0x6A26, 8); m.put(0x6BA2, 10); return list_task(m); }
// @69:7913 where to: the list
inline bool where_to_list(Core& m) { m.cpu.x = 0xA6; m.cpu.y = 0x35; m.bits(0x2084, 0x80, true); return other_bank(m, 0x7919, 0x6A); }
// @69:791f where to: list is there
inline bool where_to_shown(Core& m) { return m.done(7); }
// @6e:7863 where to
inline bool where_to(Core& m) { return other_bank(m, 0x7863, 0x69); }
// @6e:7869 where to: wait
inline bool where_to_wait(Core& m) { return rest(m, 0x7869); }
// @6e:786c where to: chosen
inline bool where_to_chosen(Core& m) {
    int chosen = m.get(0x2A24 + m.cpu.x); if (!chosen) return rest(m, 0x7869);
    if (chosen & 0x80) chosen = 0; else m.put(0x3283, m.get(0xEBD3 + chosen));
    m.cpu.a = std::uint8_t(chosen); return call(m, 0x787E, 0x6471, 30);
}
// @6e:7881 where to: script goes on
inline bool where_to_over(Core& m) { m.put(0x20A1, m.get(0x20A1) - 1); return m.jump(0x54E1, 11); }

// table made by tools/make_entries.py
inline constexpr LiveRoutine start_live_table[] = {
    {"programs: the next", 0xF8, 0x3B2D, {0x20,0x55,0x3B,0xAA,0x10,0xFA,0x29,0x03}, kernel::live<next_program>, true},
    {"programs: and the next", 0xF8, 0x3B30, {0xAA,0x10,0xFA,0x29,0x03,0x48,0x62,0x53}, kernel::live<program_ended>, true},
    {"where a program is", 0xF8, 0x3B09, {0x4C,0x07,0x3C,0x4C,0xE4,0x3B,0x4C,0xF1}, kernel::live<where_program_is>, true},
    {"where a program is on the disc", 0xF8, 0x3C07, {0x8D,0x16,0x26,0xA8,0x85,0xFD,0x64,0xFE}, kernel::live<where_program_is>, true},
    {"where a recording is", 0xF8, 0x3B12, {0x4C,0xD1,0x3B,0x4C,0x63,0x3D,0x4C,0x81}, kernel::live<where_recording_is>, true},
    {"where a recording is on the disc", 0xF8, 0x3BD1, {0xA9,0x02,0x18,0x65,0xFE,0x85,0xFE,0xA9}, kernel::live<where_recording_is>, true},
    {"load a program", 0xF8, 0x3B55, {0x20,0x07,0x3C,0xA9,0x02,0x85,0xFF,0xA9}, kernel::live<load_program>, true},
    {"program is there", 0xF8, 0x3B6A, {0x68,0x53,0x04,0x1A,0x53,0x08,0x1A,0x53}, kernel::live<program_is_there>, true},
    {"frame interrupt, for the card", 0xF8, 0x3CB1, {0x48,0x43,0x80,0x48,0x62,0x53,0x80,0xA9}, kernel::live<frame_for_card>, true},
    {"next program, please", 0x68, 0x40CA, {0x48,0x27,0xF3,0x64,0xF5,0x20,0x69,0x48}, kernel::live<leave_for_program>},
    {"next program: everything is quiet", 0x68, 0x40D5, {0x68,0xA2,0x00,0x9A,0x60,0x48,0xDA,0x5A}, kernel::live<leave_now>, false, 2},
    {"command: film", 0x6E, 0x73A3, {0x7A,0xB1,0x93,0xC9,0x80,0xB0,0x04,0x44}, kernel::live<film_command>},
    {"the game begins", 0x68, 0x4000, {0x4C,0x82,0x40,0x4C,0x57,0x48,0x4C,0x5D}, kernel::live<game_begins>},
    {"the game begins: disc interrupts", 0x68, 0x4090, {0xA9,0x02,0x85,0xF5,0x20,0x1E,0x3B,0x2C}, kernel::live<game_begins_disc>},
    {"the game begins: go", 0x68, 0x409A, {0x58,0x20,0x5D,0x48,0x2C,0x00,0x60,0x20}, kernel::live<game_goes>},
    {"start: memory", 0x73, 0x6015, {0x20,0xB1,0x60,0x20,0x76,0x61,0xA9,0xFF}, kernel::live<start_memory>},
    {"start: second interrupt", 0x73, 0x60FA, {0xA9,0x01,0xA2,0xDA,0xA0,0x40,0x20,0x1E}, kernel::live<start_interrupt>},
    {"start: picture off", 0x73, 0x6106, {0x60,0x20,0x1E,0x3B,0x2C,0x99,0xE0,0xA9}, kernel::live<start_picture>},
    {"start: picture's size", 0x73, 0x610D, {0xA9,0x00,0xA2,0x20,0xA0,0x1E,0x20,0x1E}, kernel::live<start_size>},
    {"start: map's size", 0x73, 0x6119, {0xA9,0x01,0x20,0x1E,0x3B,0x2C,0x69,0xE0}, kernel::live<start_map_size>},
    {"start: sprites' size", 0x73, 0x6121, {0xA9,0x00,0x20,0x1E,0x3B,0x2C,0x6C,0xE0}, kernel::live<start_sprite_size>},
    {"start: lists", 0x73, 0x6129, {0x60,0x9C,0x0C,0x22,0x9C,0x0D,0x22,0x64}, kernel::live<start_lists>},
    {"start: first tiles", 0x73, 0x6069, {0x20,0xF4,0x62,0x20,0x43,0x61,0xF7,0xF3}, kernel::live<start_tiles>},
    {"start: second tiles", 0x73, 0x6307, {0xA9,0x58,0x85,0x10,0xA9,0x63,0x85,0x11}, kernel::live<start_tiles_2>},
    {"start: empty picture", 0x73, 0x631A, {0x60,0x00,0x01,0x3C,0xEE,0xFD,0xFF,0xFF}, kernel::live<start_empty_picture>},
    {"start: save aside", 0x73, 0x609D, {0x20,0xBD,0x61,0x20,0x63,0x48,0x2C,0x01}, kernel::live<start_aside>},
    {"start: windows", 0x73, 0x60A6, {0x20,0x69,0x48,0x2C,0xF8,0x79,0x77,0xF3}, kernel::live<start_windows>},
    {"start: ready", 0x73, 0x60AC, {0x77,0xF3,0x67,0xF3,0x60,0x9C,0x02,0x04}, kernel::live<start_ready>},
    {"no figure is masked", 0x6B, 0x6000, {0x20,0x1E,0x60,0xA9,0xFF,0xA2,0x5F,0x9D}, kernel::live<no_masks>},
    {"player's task begins", 0x6A, 0x6000, {0x20,0x33,0x4B,0x93,0x20,0x0B,0x60,0x8E}, kernel::live<player_begins>},
    {"player's task: its number", 0x6A, 0x6007, {0x8E,0x70,0x34,0x60,0x20,0x51,0x48,0x2C}, kernel::live<player_number>},
    {"first a new game's state", 0x6A, 0x600B, {0x20,0x51,0x48,0x2C,0xC8,0x61,0x20,0x51}, kernel::live<first_state>},
    {"then new game or save", 0x6A, 0x6011, {0x20,0x51,0x48,0x2C,0xB9,0x64,0x20,0xC4}, kernel::live<new_or_save>},
    {"new game or save: wait", 0x6A, 0x6017, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<new_or_save_wait>},
    {"new game or save: chosen", 0x6A, 0x601A, {0xBD,0x24,0x2A,0xF0,0xF8,0x3A,0x8D,0x3D}, kernel::live<new_or_save_chosen>},
    {"into the first area", 0x6A, 0x602D, {0x20,0x57,0x48,0x2C,0x83,0x66,0x47,0x80}, kernel::live<into_first_area>},
    {"new game", 0x73, 0x61C8, {0x20,0xAE,0x64,0x20,0x24,0x62,0x20,0x33}, kernel::live<new_game>},
    {"new game: the rest", 0x73, 0x61E6, {0xA9,0xFF,0x8D,0x87,0x32,0x9C,0x35,0x26}, kernel::live<new_game_rest>},
    {"use the settings", 0x6A, 0x7C9B, {0xA2,0x04,0x44,0x2E,0xB9,0xC1,0x7C,0x8D}, kernel::live<use_settings>},
    {"use the settings: messages", 0x6A, 0x7CAB, {0xA9,0x20,0x8D,0x2D,0x32,0xA2,0x06,0x44}, kernel::live<use_settings_messages>},
    {"speed of walking", 0x6D, 0x64A5, {0x8D,0x58,0x64,0x8D,0x5D,0x64,0x8D,0x62}, kernel::live<walking_speed>},
    {"how to begin", 0x73, 0x64B9, {0x20,0x16,0x4B,0x2C,0xC2,0x64,0x4C,0x61}, kernel::live<how_to_begin>},
    {"how to begin: ask", 0x73, 0x64BF, {0x4C,0x61,0x4B,0x62,0x20,0x63,0x48,0x2C}, kernel::live<how_to_begin_ask>},
    {"how to begin: is there memory for saves?", 0x73, 0x64C2, {0x62,0x20,0x63,0x48,0x2C,0x7E,0x77,0xC9}, kernel::live<memory_for_saves>},
    {"how to begin: as the title said", 0x73, 0x64C9, {0xC9,0xFF,0xD0,0x0A,0xA9,0x01,0x8D,0x1F}, kernel::live<as_the_title_said>},
    {"new game: are there saves?", 0x73, 0x64F4, {0xAD,0x8F,0x34,0xD0,0x33,0x20,0x63,0x48}, kernel::live<are_there_saves>},
    {"new game: room for a save?", 0x73, 0x64FF, {0xAD,0x8E,0x34,0xD0,0x28,0xA9,0x02,0x8D}, kernel::live<room_for_a_save>},
    {"makers' start: gold", 0x73, 0x6512, {0xAD,0xD1,0xFF,0x8D,0xAE,0xE7,0xAD,0xD2}, kernel::live<makers_start>},
    {"new game: where", 0x73, 0x652F, {0xAD,0x1F,0x26,0x8D,0x3C,0x32,0x0A,0xAA}, kernel::live<new_game_where>},
    {"new game: wait for the scene", 0x73, 0x6550, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<new_game_wait>},
    {"new game: scene is over", 0x73, 0x6553, {0xBD,0x24,0x2A,0xF0,0xF8,0xA9,0x01,0x4C}, kernel::live<new_game_scene_over>},
    {"go on: which save", 0x73, 0x6563, {0xB0,0x86,0xA5,0x85,0x20,0x63,0x48,0x2C}, kernel::live<go_on_which>},
    {"go on: is it good?", 0x73, 0x656D, {0xC9,0x00,0xD0,0x0B,0x20,0x63,0x48,0x2C}, kernel::live<go_on_good>},
    {"go on: from there", 0x73, 0x6577, {0xA9,0x02,0x4C,0x6E,0x4B,0x20,0x34,0x42}, kernel::live<go_on_there>},
    {"first state is set", 0x73, 0x67AC, {0x60,0x20,0x63,0x48,0x2C,0xCF,0x79,0x60}, kernel::live<start_nothing>},
    {"back to before is set", 0x73, 0x67B3, {0x60,0x20,0x63,0x48,0x2C,0x71,0x79,0xA9}, kernel::live<start_nothing>},
    {"saves: window is there", 0x73, 0x6747, {0x60,0x20,0x69,0x48,0x2C,0xAD,0x79,0xCE}, kernel::live<start_nothing>},
    {"saves: portrait is there", 0x73, 0x6773, {0x60,0x20,0x57,0x48,0x2C,0xCB,0x76,0x60}, kernel::live<start_nothing>},
    {"saves: a line is there", 0x73, 0x6693, {0x2C,0xE1,0x67,0x60,0x20,0x0A,0x50,0x2C}, kernel::live<start_nothing>},
    {"saves: an empty line is there", 0x73, 0x669A, {0x2C,0x14,0x67,0x60,0x02,0x8A,0x03,0x86}, kernel::live<start_nothing>},
    {"saves: window is gone", 0x73, 0x675D, {0x60,0xA9,0x07,0x8D,0xEB,0xED,0xA9,0x01}, kernel::live<start_nothing>},
    {"saves: portrait is gone", 0x73, 0x677A, {0x60,0x16,0x02,0x16,0x21,0x03,0x02,0x0A}, kernel::live<start_nothing>},
    {"saves: window", 0x73, 0x6722, {0xA9,0x00,0x85,0x77,0xA9,0x00,0x85,0x78}, kernel::live<saves_open>},
    {"saves: people hidden", 0x73, 0x6738, {0x20,0x6F,0x48,0x2C,0xEE,0x75,0xEE,0x21}, kernel::live<saves_hide>},
    {"saves: window, drawn", 0x73, 0x673E, {0xEE,0x21,0x31,0x20,0x69,0x48,0x2C,0x90}, kernel::live<saves_drawn>},
    {"saves: portrait", 0x73, 0x6582, {0x20,0x5E,0x67,0xD7,0x84,0x20,0x10,0x66}, kernel::live<saves_portrait>},
    {"saves: load portrait", 0x73, 0x675E, {0xA9,0x07,0x8D,0xEB,0xED,0xA9,0x01,0x8D}, kernel::live<saves_load_portrait>},
    {"saves: lines", 0x73, 0x6585, {0xD7,0x84,0x20,0x10,0x66,0x57,0x84,0x20}, kernel::live<saves_lines>},
    {"saves: heading", 0x73, 0x6610, {0x20,0x0A,0x50,0x2C,0x9E,0x66,0x62,0x8D}, kernel::live<saves_heading>},
    {"saves: first line", 0x73, 0x6613, {0x2C,0x9E,0x66,0x62,0x8D,0x1D,0x66,0x44}, kernel::live<saves_first_line>},
    {"saves: next line", 0x73, 0x661C, {0xA9,0x00,0x1A,0xC9,0x05,0x90,0xF4,0x60}, kernel::live<saves_next_line>, false, 1},
    {"saves: line's place", 0x73, 0x6624, {0xAD,0x1D,0x66,0x20,0x27,0x52,0xAD,0x1D}, kernel::live<save_line_place>},
    {"saves: read it", 0x73, 0x662A, {0xAD,0x1D,0x66,0x20,0x63,0x48,0x2C,0x7E}, kernel::live<save_line_read>},
    {"saves: is it there?", 0x73, 0x6633, {0xC9,0x00,0xD0,0x60,0x64,0xAC,0x20,0x6B}, kernel::live<save_line_there>},
    {"saves: name of the place", 0x73, 0x663C, {0xC2,0x20,0x81,0x48,0x2C,0x30,0x60,0xA0}, kernel::live<save_line_name>},
    {"saves: copy the name", 0x73, 0x6643, {0xA0,0x03,0x20,0xB4,0x51,0x20,0xF3,0x51}, kernel::live<save_line_copy>},
    {"saves: end of the name", 0x73, 0x6648, {0x20,0xF3,0x51,0x20,0x8A,0x52,0xAD,0x8D}, kernel::live<save_line_end>},
    {"saves: fill up the name", 0x73, 0x664B, {0x20,0x8A,0x52,0xAD,0x8D,0x34,0xA2,0x08}, kernel::live<save_line_fill>},
    {"saves: level", 0x73, 0x664E, {0xAD,0x8D,0x34,0xA2,0x08,0x20,0x5A,0x52}, kernel::live<save_line_level>},
    {"saves: hours", 0x73, 0x6656, {0xAD,0x35,0x26,0x85,0xF8,0xAD,0x36,0x26}, kernel::live<save_line_hours>},
    {"saves: hours and minutes", 0x73, 0x666E, {0xA5,0xFC,0x8D,0xBA,0xED,0xA5,0xFD,0x8D}, kernel::live<save_line_time>},
    {"saves: curtain", 0x73, 0x658A, {0x57,0x84,0x20,0x53,0x68,0x20,0xC4,0x54}, kernel::live<saves_curtain>},
    {"saves: picture comes", 0x73, 0x6853, {0x20,0x57,0x48,0x2C,0xEC,0x6B,0xA9,0xFF}, kernel::live<saves_comes>},
    {"saves: for ever", 0x73, 0x6859, {0xA9,0xFF,0x9D,0x2C,0x27,0x9D,0x78,0x27}, kernel::live<saves_for_ever>},
    {"saves: for ever, too", 0x73, 0x686E, {0x80,0xE9,0x20,0x0A,0x50,0x2C,0x26,0x68}, kernel::live<saves_for_ever>},
    {"saves: wait for the picture", 0x73, 0x658F, {0x20,0xC4,0x54,0xA5,0xAD,0xD0,0xF9,0x20}, kernel::live<saves_wait>},
    {"saves: which was the last?", 0x73, 0x6592, {0xA5,0xAD,0xD0,0xF9,0x20,0x63,0x48,0x2C}, kernel::live<saves_last>},
    {"saves: pointer", 0x73, 0x659C, {0xA9,0x05,0xB0,0x02,0xA5,0x85,0x1A,0x8D}, kernel::live<saves_choose>},
    {"saves: wait for the choice", 0x73, 0x65AD, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<saves_choice_wait>},
    {"saves: chosen", 0x73, 0x65B0, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0xA7,0x65}, kernel::live<saves_chosen>},
    {"saves: load it", 0x73, 0x65EA, {0xC9,0x00,0xD0,0x1F,0x20,0x63,0x48,0x2C}, kernel::live<saves_load>},
    {"saves: loaded", 0x73, 0x65F4, {0x20,0x62,0x68,0x20,0xC4,0x54,0xA5,0xAD}, kernel::live<saves_loaded>},
    {"saves: picture goes", 0x73, 0x6862, {0x20,0x69,0x48,0x2C,0xAF,0x7A,0x20,0x57}, kernel::live<saves_goes>},
    {"saves: colours go", 0x73, 0x6868, {0x20,0x57,0x48,0x2C,0xDC,0x6B,0x80,0xE9}, kernel::live<saves_colours_go>},
    {"saves: new game, wait", 0x73, 0x65C7, {0x20,0xC4,0x54,0xA5,0xAD,0xD0,0xF9,0x20}, kernel::live<saves_going>},
    {"saves: loaded, wait", 0x73, 0x65F7, {0x20,0xC4,0x54,0xA5,0xAD,0xD0,0xF9,0x20}, kernel::live<saves_going>},
    {"saves: new game, window away", 0x73, 0x65CA, {0xA5,0xAD,0xD0,0xF9,0x20,0x48,0x67,0x20}, kernel::live<saves_gone_new>},
    {"saves: loaded, window away", 0x73, 0x65FA, {0xA5,0xAD,0xD0,0xF9,0x20,0x48,0x67,0x20}, kernel::live<saves_gone_loaded>},
    {"saves: window away", 0x73, 0x6748, {0x20,0x69,0x48,0x2C,0xAD,0x79,0xCE,0x21}, kernel::live<saves_away>},
    {"saves: people again", 0x73, 0x674E, {0xCE,0x21,0x31,0x20,0x6F,0x48,0x2C,0x0E}, kernel::live<saves_show_people>},
    {"saves: window's memory", 0x73, 0x6757, {0x20,0x69,0x48,0x2C,0x2E,0x66,0x60,0xA9}, kernel::live<saves_give_back>},
    {"saves: new game, portrait away", 0x73, 0x65D1, {0x20,0x74,0x67,0x77,0xF3,0x67,0xF3,0x9C}, kernel::live<saves_portrait_away_new>},
    {"saves: loaded, portrait away", 0x73, 0x6601, {0x20,0x74,0x67,0x77,0xF3,0x67,0xF3,0xA9}, kernel::live<saves_portrait_away>},
    {"saves: portrait away", 0x73, 0x6774, {0x20,0x57,0x48,0x2C,0xCB,0x76,0x60,0x16}, kernel::live<saves_portrait_goes>},
    {"saves: new game", 0x73, 0x65D4, {0x77,0xF3,0x67,0xF3,0x9C,0x1F,0x26,0x4C}, kernel::live<saves_new_game>},
    {"saves: go on from there", 0x73, 0x6604, {0x77,0xF3,0x67,0xF3,0xA9,0x02,0x4C,0x6E}, kernel::live<saves_go_on>},
    {"picture comes from black", 0x69, 0x6BEC, {0x20,0xFA,0x6B,0x9E,0xC4,0x27,0xA9,0x01}, kernel::live<from_black>},
    {"picture comes from black: which way", 0x69, 0x6BEF, {0x9E,0xC4,0x27,0xA9,0x01,0x9D,0xEA,0x27}, kernel::live<from_black_way>},
    {"picture goes black", 0x69, 0x6BDC, {0x20,0xFA,0x6B,0xA9,0x07,0x9D,0xC4,0x27}, kernel::live<to_black>},
    {"picture goes black: which way", 0x69, 0x6BDF, {0xA9,0x07,0x9D,0xC4,0x27,0xA9,0xFF,0x9D}, kernel::live<to_black_way>},
    {"fade of everything", 0x69, 0x6BFA, {0x44,0x79,0x20,0x33,0x4B,0x93,0xE0,0x95}, kernel::live<whole_fade>},
    {"fade of everything: its task", 0x69, 0x6BFC, {0x20,0x33,0x4B,0x93,0xE0,0x95,0x6C,0xA9}, kernel::live<whole_fade_task>},
    {"fade of everything: begins", 0x69, 0x6C03, {0xA9,0xFF,0x9D,0x2C,0x27,0x9D,0x52,0x27}, kernel::live<whole_fade_begins>},
    {"a new window's text", 0x6C, 0x6606, {0xAD,0x1B,0x31,0x20,0x6D,0x45,0xA5,0x73}, kernel::live<new_window_text>},
    {"remember the window's place", 0x6C, 0x7990, {0xAC,0x21,0x31,0xA5,0x77,0x99,0xC2,0x77}, kernel::live<keep_window_place>},
    {"the window's place again", 0x6C, 0x79AD, {0xAC,0x21,0x31,0xB9,0xC2,0x77,0x85,0x77}, kernel::live<window_place_again>},
    {"the place of a certain window again", 0x6C, 0x79B0, {0xB9,0xC2,0x77,0x85,0x77,0xB9,0xCA,0x77}, kernel::live<certain_window_again>},
    {"name of a kind of armour", 0x71, 0x64B9, {0xC9,0x17,0x90,0x01,0x62,0xA0,0x78,0xA2}, kernel::live<armour_kind>},
    {"command: the music from before", 0x6E, 0x6B19, {0xAD,0x77,0x32,0xAE,0x78,0x32,0x20,0x36}, kernel::live<music_before>},
    {"other music", 0x6E, 0x6B36, {0xAC,0x75,0x32,0x8C,0x77,0x32,0xAC,0x76}, kernel::live<take_other_music>},
    {"beside: whose script", 0x6E, 0x65C0, {0xA5,0xA8,0x48,0xA5,0xA4,0x48,0xA0,0x01}, kernel::live<beside_whose>},
    {"beside: its task", 0x6E, 0x65D4, {0x90,0x3C,0xDA,0x48,0x20,0x33,0x4B,0x93}, kernel::live<beside_task>},
    {"beside: it begins", 0x6E, 0x65DF, {0xA9,0x01,0x9D,0x4A,0x2A,0x68,0x9D,0x70}, kernel::live<beside_begins>},
    {"command: a certain person, in the party?", 0x6E, 0x777E, {0xAD,0x80,0x32,0x20,0x20,0x76,0xB0,0x07}, kernel::live<certain_person_here>},
    {"command: a certain person's things to the store", 0x6E, 0x7784, {0xB0,0x07,0x98,0x20,0x63,0x48,0x2C,0x81}, kernel::live<certain_person_stores>},
    {"command over, things are stored", 0x6E, 0x778D, {0x4C,0x63,0x64,0x20,0x69,0x48,0x2C,0xC4}, kernel::live<things_are_stored>},
    {"menu: room for its cursors", 0x6D, 0x75EE, {0xAD,0x21,0x31,0xD0,0x05,0x9C,0x51,0x32}, kernel::live<menu_room>},
    {"menu: its cursors are gone", 0x6D, 0x760E, {0xAD,0x21,0x31,0xF0,0x06,0x20,0x77,0x45}, kernel::live<menu_room_back>},
    {"write small number: this many digits", 0x68, 0x51B4, {0x85,0x00,0x64,0x01,0x64,0x02,0x62,0x91}, kernel::live<small_number>},
    {"next inner text", 0x68, 0x526B, {0xA4,0xAC,0xD0,0x0A,0xA9,0x00,0x8D,0x7A}, kernel::live<next_inner_text>},
    {"inner text is complete", 0x68, 0x528A, {0xA9,0x01,0x18,0x65,0x7E,0x8D,0x7A,0x52}, kernel::live<inner_text_complete>},
    {"show the portrait", 0x68, 0x52C0, {0xB2,0x10,0x8D,0x78,0x34,0x0A,0x8D,0x2E}, kernel::live<show_face>},
    {"show the portrait: a row", 0x68, 0x52F7, {0xAD,0x78,0x34,0x20,0xF7,0x59,0xEE,0x77}, kernel::live<show_face_row>},
    {"show the portrait: next row", 0x68, 0x52FD, {0xEE,0x77,0x34,0xCE,0x79,0x34,0xD0,0xE7}, kernel::live<show_face_next>},
    {"load a save", 0x6B, 0x777E, {0x20,0x42,0x78,0xA9,0x00,0x85,0xFC,0xA9}, kernel::live<load_save>},
    {"load a save: read it", 0x6B, 0x7781, {0xA9,0x00,0x85,0xFC,0xA9,0x08,0x85,0xFD}, kernel::live<load_save_read>},
    {"load a save: is it good?", 0x6B, 0x778F, {0xC9,0x00,0xD0,0x06,0x20,0x20,0x73,0x90}, kernel::live<load_save_good>},
    {"unpack a loaded save", 0x6B, 0x7320, {0xA9,0x34,0xA2,0x90,0x20,0xB6,0x73,0x20}, kernel::live<unpack_loaded>},
    {"load a save: sum is right?", 0x6B, 0x7796, {0x90,0x02,0x62,0x60,0xA9,0x02,0x60,0xA9}, kernel::live<load_save_right>},
    {"use the loaded save", 0x6B, 0x7956, {0x20,0x81,0x48,0x2C,0x83,0x63,0x44,0x0A}, kernel::live<use_save>},
    {"use the loaded save: settings", 0x6B, 0x795C, {0x44,0x0A,0x20,0x5D,0x48,0x2C,0x9B,0x7C}, kernel::live<use_save_settings>},
    {"use the loaded save: music", 0x6B, 0x7964, {0x20,0x9A,0x72,0x60,0xA2,0x04,0x9E,0x5C}, kernel::live<use_save_music>},
    {"save is in use", 0x6B, 0x7967, {0x60,0xA2,0x04,0x9E,0x5C,0xE9,0xCA,0x10}, kernel::live<save_in_use>},
    {"room for saves", 0x6B, 0x7971, {0x20,0x1E,0x3B,0x2C,0x4B,0xE0,0xA9,0x10}, kernel::live<saves_room>},
    {"room for saves: divide", 0x6B, 0x7977, {0xA9,0x10,0x18,0x65,0xFC,0x85,0xF8,0x62}, kernel::live<saves_room_divide>},
    {"room for saves: how many are there?", 0x6B, 0x7991, {0xA5,0xFC,0x48,0x44,0x15,0xA9,0x05,0x38}, kernel::live<saves_room_count>},
    {"room for saves: the smaller number", 0x6B, 0x7996, {0xA9,0x05,0x38,0xED,0x8F,0x34,0x8D,0xA1}, kernel::live<saves_room_smaller>},
    {"count the saves", 0x6B, 0x79AB, {0x9C,0x8F,0x34,0x62,0x48,0x20,0x42,0x78}, kernel::live<count_saves>},
    {"count the saves: read", 0x6B, 0x79B3, {0xA9,0x00,0x85,0xFC,0xA9,0x08,0x85,0xFD}, kernel::live<count_saves_read>},
    {"count the saves: next", 0x6B, 0x79C1, {0xC9,0x00,0xD0,0x03,0xEE,0x8F,0x34,0x68}, kernel::live<count_saves_next>},
    {"write a save", 0x6B, 0x78F9, {0x73,0xF8,0x20,0x17,0x26,0x08,0x00,0x44}, kernel::live<write_save>, true},
    {"write a save: is it this file?", 0x6B, 0x7935, {0xC9,0x00,0xD0,0x17,0x73,0x17,0x26,0xF8}, kernel::live<write_save_which>, true},
    {"write a save: new or old", 0x6B, 0x7902, {0xB0,0x13,0x20,0x4B,0xE0,0xC9,0x00,0xD0}, kernel::live<write_save_new>, true},
    {"write a save: enough memory?", 0x6B, 0x7907, {0xC9,0x00,0xD0,0x19,0xA5,0xFC,0xCD,0x1B}, kernel::live<write_save_room>, true},
    {"write a save: written", 0x6B, 0x7921, {0x60,0xA9,0x01,0x60,0xA9,0x01,0x48,0x85}, kernel::live<write_save_done>, true},
    {"portrait: load", 0x69, 0x75BF, {0x20,0xD3,0x76,0x44,0x25,0x20,0x6A,0x76}, kernel::live<portrait_load>},
    {"portrait for the saves", 0x69, 0x75C8, {0x20,0xD3,0x76,0xAD,0xEF,0xED,0x20,0xFE}, kernel::live<portrait_load>},
    {"portrait: who", 0x69, 0x76D3, {0x82,0x8E,0xEA,0xED,0xA9,0x7F,0x9D,0xFD}, kernel::live<portrait_who>},
    {"portrait: its tiles", 0x69, 0x76F6, {0x20,0x6A,0x46,0xAE,0xEA,0xED,0x9D,0x00}, kernel::live<portrait_tiles>},
    {"portrait: first tile", 0x69, 0x76F9, {0xAE,0xEA,0xED,0x9D,0x00,0xEE,0x20,0x57}, kernel::live<portrait_first_tile>},
    {"portrait: colours", 0x69, 0x7705, {0xA5,0x00,0x8D,0x1F,0x31,0xA5,0x01,0x8D}, kernel::live<portrait_take_colours>},
    {"portrait: load colours", 0x69, 0x7715, {0x62,0x20,0x2E,0x59,0x9C,0x00,0x36,0x9C}, kernel::live<portrait_load_colours>},
    {"portrait: background black", 0x69, 0x7719, {0x9C,0x00,0x36,0x9C,0x01,0x36,0x60,0x60}, kernel::live<portrait_black>},
    {"portrait for the saves: face", 0x69, 0x75CB, {0xAD,0xEF,0xED,0x20,0xFE,0x47,0xAD,0x1F}, kernel::live<saves_face>},
    {"portrait for the saves: shown", 0x69, 0x75D1, {0xAD,0x1F,0x31,0x85,0x00,0xAD,0x20,0x31}, kernel::live<saves_face_shown>},
    {"portrait for the saves is there", 0x69, 0x75E8, {0x60,0x9C,0x51,0x76,0x9C,0x5A,0x76,0xA9}, kernel::live<saves_face_there>},
    {"portrait's scenery", 0x69, 0x75C2, {0x44,0x25,0x20,0x6A,0x76,0x60,0x20,0xD3}, kernel::live<scenery_begins>},
    {"portrait's scenery: its size", 0x69, 0x75F4, {0xA0,0x01,0xB2,0x10,0x8D,0x42,0x76,0xAA}, kernel::live<scenery_size>},
    {"portrait's scenery: tiles", 0x69, 0x7605, {0xA5,0x00,0x1A,0x20,0x0A,0x57,0x8D,0x1C}, kernel::live<scenery_tiles>},
    {"portrait's scenery: where", 0x69, 0x760B, {0x8D,0x1C,0x76,0x20,0x5D,0x48,0x2C,0xE9}, kernel::live<scenery_where>},
    {"portrait's scenery: unpack", 0x69, 0x7614, {0x64,0xF7,0x03,0x00,0x9C,0x02,0x00,0xA9}, kernel::live<scenery_unpack>},
    {"portrait's scenery: shown", 0x69, 0x763F, {0xA9,0x00,0xA0,0x00,0x20,0x52,0x55,0x8D}, kernel::live<scenery_shown>, false, 1,3},
    {"portrait's scenery: colours", 0x69, 0x75C4, {0x20,0x6A,0x76,0x60,0x20,0xD3,0x76,0xAD}, kernel::live<scenery_colours>},
    {"portrait's scenery: its colours", 0x69, 0x766F, {0xB0,0x57,0x8D,0x7A,0x76,0xA9,0x04,0x20}, kernel::live<scenery_find_colours>},
    {"portrait's scenery: load colours", 0x69, 0x7679, {0xA9,0x00,0x20,0x2E,0x59,0x64,0xF7,0x03}, kernel::live<scenery_load_colours>, false, 1},
    {"portrait's scenery: keep the colours", 0x69, 0x767E, {0x64,0xF7,0x03,0x00,0xA9,0x80,0x8D,0x02}, kernel::live<scenery_keep_colours>},
    {"portrait is complete", 0x69, 0x75C7, {0x60,0x20,0xD3,0x76,0xAD,0xEF,0xED,0x20}, kernel::live<portrait_complete>},
    {"portrait's scenery is complete", 0x69, 0x76C7, {0x60,0x00,0xEA,0x60,0x82,0x20,0x57,0x48}, kernel::live<portrait_complete>},
    {"load tiles", 0x68, 0x466A, {0xB2,0x10,0xAA,0xA0,0x01,0xB1,0x10,0x29}, kernel::live<load_tiles>},
    {"load tiles: unpack", 0x68, 0x4681, {0x8D,0x27,0x2F,0x85,0x13,0x64,0x12,0x44}, kernel::live<load_tiles_unpack>},
    {"load tiles: done", 0x68, 0x468A, {0xAD,0x27,0x2F,0x60,0x64,0xF7,0x03,0x00}, kernel::live<load_tiles_done>},
    {"unpack tiles from here", 0x68, 0x468E, {0x64,0xF7,0x03,0x00,0xA5,0x12,0x8D,0x02}, kernel::live<unpack_tiles_here>},
    {"load colours", 0x68, 0x592E, {0x8D,0x28,0x2F,0x20,0x40,0x59,0x7F,0xF3}, kernel::live<load_colours>},
    {"load colours: show them", 0x68, 0x5934, {0x7F,0xF3,0x05,0xA9,0x02,0x8D,0x1F,0x22}, kernel::live<load_colours_show>},
    {"speech's subtitles, every frame", 0x68, 0x5EA4, {0x43,0x08,0x48,0x43,0x10,0x48,0xA9,0x71}, kernel::live<speech_frame>, true},
    {"frame interrupt: subtitles are drawn", 0x68, 0x4105, {0x80,0x2F,0xAD,0x28,0x22,0x83,0x08,0xB0}, kernel::live<speech_frame_over>, true},
    {"speech: find its text", 0x6C, 0x6450, {0x82,0xBD,0xEA,0x64,0x3D,0xEB,0x64,0xC9}, kernel::live<speech_find>},
    {"speech: clock to zero", 0x71, 0x794F, {0xF3,0x50,0x9C,0xBE,0x5E,0x08,0x00,0x60}, kernel::live<speech_clock>},
    {"speech: copy its text", 0x6C, 0x6490, {0xBD,0xED,0x64,0x8D,0xBA,0x64,0xBD,0xEE}, kernel::live<speech_copy>},
    {"speech's sprites", 0x69, 0x7AD6, {0xA9,0x02,0x85,0xF7,0x03,0x02,0x43,0x10}, kernel::live<speech_sprites>},
    {"speech's sprites: next one", 0x69, 0x7B0F, {0xAD,0x03,0x7B,0x18,0x69,0x08,0x8D,0x03}, kernel::live<speech_next_sprite>},
    {"speech: how many frames", 0x6E, 0x71E6, {0x68,0x85,0xF9,0x68,0x85,0xF8,0xA9,0x3C}, kernel::live<speech_frames>},
    {"speech: count them", 0x6E, 0x71FA, {0xA5,0xFE,0xA6,0xFD,0x44,0x11,0x4C,0x4D}, kernel::live<speech_count_task>},
    {"speech: counting begins", 0x6E, 0x7219, {0xAD,0x41,0x22,0x9D,0x78,0x27,0x68,0x9D}, kernel::live<speech_count_begins>},
    {"speech: goes on by itself", 0x6E, 0x7200, {0x4C,0x4D,0x64,0xA0,0x01,0xB1,0x93,0x85}, kernel::live<speech_command_over>},
    {"wait for voice, from its start", 0x6E, 0x72D0, {0x62,0x8D,0xDF,0x72,0x20,0xDC,0x66,0x20}, kernel::live<wait_for_voice_begins>},
    {"places to travel to", 0x69, 0x7950, {0x44,0x33,0xAA,0xBD,0x77,0x79,0xF0,0x1D}, kernel::live<places_to_go>},
    {"list: its task", 0x6A, 0x6B64, {0x86,0x8D,0x84,0x8E,0x20,0x16,0x4B,0x2C}, kernel::live<list_begins>},
    {"list of eight lines", 0x6A, 0x6B16, {0xA9,0x08,0x8D,0x26,0x6A,0xA9,0x0A,0x8D}, kernel::live<list_of_eight>},
    {"where to: the list", 0x69, 0x7913, {0xA2,0xA6,0xA0,0x35,0xF7,0x84,0x20,0x5D}, kernel::live<where_to_list>},
    {"where to: list is there", 0x69, 0x791F, {0x60,0xC2,0x82,0xA9,0x21,0x1F,0x84,0x12}, kernel::live<where_to_shown>},
    {"where to", 0x6E, 0x7863, {0x20,0x57,0x48,0x2C,0x13,0x79,0x20,0xC4}, kernel::live<where_to>},
    {"where to: wait", 0x6E, 0x7869, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<where_to_wait>},
    {"where to: chosen", 0x6E, 0x786C, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x03,0x62}, kernel::live<where_to_chosen>},
    {"where to: script goes on", 0x6E, 0x7881, {0xC6,0xA1,0x4C,0xE1,0x54,0xA5,0x99,0x20}, kernel::live<where_to_over>},

    {"start: the disc's own words", 0xF8, 0x2B26, {0xC2,0xA2,0x4A,0xA9,0x20,0x85,0xFA,0xA9}, kernel::live<boot_disc>, true},
    {"start: the first program is there", 0xF8, 0x2CCA, {0xC9,0x00,0xD0,0x06,0xA2,0xFF,0x9A,0x6C}, kernel::live<boot_program>, true},
    {"start: console", 0x80, 0x4000, {0x64,0x20,0xA9,0x7F,0x8D,0x1F,0x26,0x20}, kernel::live<boot_console>, true},
    {"start: which System Card", 0x80, 0x4027, {0xE0,0x03,0x90,0x01,0x60,0x62,0x4C,0x35}, kernel::live<boot_card>, true},
    {"start: Super System Card's memory", 0x80, 0x4095, {0x85,0x21,0x60,0x73,0x00,0x30,0x28,0x3C}, kernel::live<boot_memory>, true},
    {"start: interrupts", 0x80, 0x403F, {0x60,0x00,0x85,0xFB,0xA9,0x00,0x85,0xF8}, kernel::live<boot_interrupts>, true},
    {"start: is there a disc?", 0x80, 0x4057, {0x20,0xFF,0x3C,0x2C,0x7B,0xE0,0xAD,0x28}, kernel::live<boot_disc_there>, true},
    {"start: buttons held", 0x80, 0x405D, {0xAD,0x28,0x22,0x29,0xF7,0xC2,0xD9,0x83}, kernel::live<boot_buttons>, true},
    {"programs, one after another", 0xF8, 0x3B00, {0x4C,0x27,0x3B,0x4C,0x7C,0x3B,0x4C,0xA1}, kernel::live<programs>, true},
    {"programs, one after another", 0xF8, 0x3B27, {0x20,0x00,0x40,0x20,0x57,0x40,0x20,0x55}, kernel::live<programs>, true},
    {"programs: the first", 0xF8, 0x3B2A, {0x20,0x57,0x40,0x20,0x55,0x3B,0xAA,0x10}, kernel::live<first_program>, true},
};

} // namespace ed::links
