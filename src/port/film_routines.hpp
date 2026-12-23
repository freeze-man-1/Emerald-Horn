// Connects the film player (rules/film.hpp) to the original's memory. Every film
// on the disc brings its own copy of the player's code to bank $68, in one of
// six arrangements. The variables are at the same places in all of them.
#pragma once
#include "../rules/film.hpp"
#include "live_routine.hpp"
#include "rewritten_routines.hpp"
#include <array>
#include <bit>

namespace ed {

// Where one arrangement has the routines that matter here.
struct FilmLayout { std::uint16_t fades, scroll, animation, figure, script; bool shakes; };
inline constexpr FilmLayout film_layouts[] = {
    {0x4A7A, 0x4FC3, 0x514E, 0x5401, 0x5684, false},                               // programs 20, 24, 25, 27, 2e to 37, 3f to 41, 49 to 4e
    {0x4B05, 0x5028, 0x520F, 0x54C2, 0x5745, true},                                // 23
    {0x4B18, 0x5061, 0x51EC, 0x549F, 0x5722, false},                               // 28
    {0x4B24, 0x506D, 0x51F8, 0x54AB, 0x572E, false},                               // 2a
    {0x4A7A, 0x4FB7, 0x519E, 0x5451, 0x56D4, true},                                // 3a
    {0x4A7A, 0x4FB3, 0x519A, 0x544D, 0x56D0, true},                                // 44, 47
};

namespace memory {
inline constexpr std::uint32_t film_bank = 0x68, shown_colours = work(0x3400), wanted_colours = stats(0xE263), palette_mask = stats(0xE23C), palette_flags = stats(0xE241);

// As in battle_memory.hpp: used for reading and for writing.
template <class FilmType, class Visit> void each_film_byte(FilmType& f, Visit visit) {
    for (int i = 0; i < film_tasks; ++i) {
        auto& t = f.tasks[i];
        visit(work(0x2632 + i), t.next); visit(work(0x2654 + i), t.priority); visit(work(0x26B6 + i), t.bank); visit(work(0x26D6 + i), t.rest);
        const int routine = i & 1 ? 0x2695 : 0x2676; visit(work(routine + i), work(routine + i + 1), t.routine);
        for (int c = 0; c < int(t.own.size()); ++c) visit(work(0x2716 + c * 0x20 + i), t.own[c]);
    }
    visit(work(0x2652), f.first); visit(work(0x2027), f.current);
    for (int i = 0; i < film_slots; ++i) { visit(work(0x2053 + i), f.figures[i]); visit(work(0x2063 + i), f.animations[i]); }
    visit(stats(0xE664), f.figure_count); visit(stats(0xE663), f.animation_count); visit(stats(0xE665), f.both_count);
    visit(stats(0xE261), f.fades); visit(stats(0xE262), f.colours_changed); visit(stats(0xE23A), f.pictures_loading);
    for (int i = 0; i < FilmPictures::most; ++i) { visit(work(0x2A78 + i), f.memory.start[i]); visit(work(0x2AA8 + i), f.memory.end[i]); }
    visit(work(0x204F), f.scroll); visit(work(0x2050), f.scrolled);
    visit(work(0x2047), work(0x2048), f.scroll_x); visit(work(0x2049), work(0x204A), f.scroll_y);
    visit(work(0x220C), work(0x220D), f.shown_x); visit(work(0x2210), work(0x2211), f.shown_y);
    visit(work(0x204B), work(0x204C), f.moved_x); visit(work(0x204D), work(0x204E), f.moved_y);
    visit(work(0x2045), f.width); visit(work(0x2046), f.height); visit(work(0x2044), f.new_size);
    visit(stats(0xE66C), f.script_state); visit(stats(0xE66D), f.script_result); visit(stats(0xE671), f.next_program);
    visit(work(0x2073), f.slot); visit(stats(0xE666), f.pictures); visit(work(0x207A), f.look); visit(stats(0xE668), f.block); visit(stats(0xE667), f.with_background);
}
inline Film read_film(std::span<const std::uint8_t> ram) { Film f; each_film_byte(f, Reader{ram}); return f; }
} // namespace memory

namespace routines {

inline const FilmLayout* film_layout(Ram ram) {
    static constexpr std::uint8_t script_code[] = {0xB2, 0x8A, 0xC9, 0xFF, 0xF0, 0x29, 0xAA, 0xE6};
    for (const auto& layout : film_layouts) if (std::equal(std::begin(script_code), std::end(script_code), ram.begin() + memory::in_code(memory::film_bank, layout.script))) return &layout;
    return nullptr;
}
inline Effects film_changes(Ram ram, const Film& film) {
    Effects out;
    memory::each_film_byte(film, memory::Writer{[&](std::uint32_t at, std::uint8_t value) { if (ram[at] != value) out.writes.push_back({at, value}); }});
    return out;
}
inline void film_word(Effects& out, std::uint32_t at, int value) { out.writes.push_back({at, std::uint8_t(value)}); out.writes.push_back({at + 1, std::uint8_t(value >> 8)}); }

// The places the player's scripts can refer to.
inline FilmMemory film_memory(Ram ram, std::uint8_t second_bank) {
    return {[ram, second_bank](int at) -> std::optional<std::uint8_t> {
        switch (at >> 13 & 7) {
        case 1: return ram[memory::work(std::uint32_t(at))];
        case 2: return ram[memory::in_code(memory::film_bank, std::uint32_t(at))];
        case 3: return ram[memory::in_code(second_bank, std::uint32_t(at))];
        case 7: return ram[memory::stats(std::uint32_t(at))];
        default: return std::nullopt;
        }
    }, {}};
}
inline std::uint32_t film_place(int at, std::uint8_t second_bank) {
    const int page = at >> 13 & 7;
    return page == 1 ? memory::work(std::uint32_t(at)) : page == 7 ? memory::stats(std::uint32_t(at)) : memory::in_code(page == 2 ? memory::film_bank : second_bank, std::uint32_t(at));
}

// One command of the film's script or of a figure's animation. The original's
// loop fetches the next one, so whatever C++ doesn't do goes the old way.
inline std::optional<Effects> film_command_at(Ram ram, bool animation) {
    const auto* layout = film_layout(ram); if (!layout) return std::nullopt;
    auto film = memory::read_film(ram);
    if (film.current >= film_tasks || film.scroll >= film_tasks) return std::nullopt;
    const auto bank = film.tasks[film.current].bank;
    auto reach = film_memory(ram, bank);
    FilmPlaces places{layout->figure, layout->animation, reach.word(layout->figure - 0x99).value_or(0), {}};      // this address is part of an instruction
    for (std::size_t i = 0; i < places.fades.size(); ++i) places.fades[i] = std::uint16_t(reach.word(layout->fades - 0x11B + int(i) * 2).value_or(0));
    const auto pointer = memory::work(animation ? 0x2051 : 0x208A);
    std::uint16_t place = std::uint16_t(ram[pointer] | ram[pointer + 1] << 8);
    FilmPlayer player(film, reach, places);
    const auto step = animation ? player.animation(place) : player.script(place);
    if (step == FilmStep::not_mine) return std::nullopt;
    // Changing what the original's command works with has to be left to it.
    for (const auto& [at, value] : reach.changed) if (at == 0x2010 || at == 0x2011 || at == 0x2027 || at == 0x208A || at == 0x208B) return std::nullopt;
    auto out = film_changes(ram, film);
    for (const auto& [at, value] : reach.changed) out.writes.push_back({film_place(at, bank), value});
    if (step == FilmStep::next) { film_word(out, pointer, place); out.go_on = animation ? std::uint16_t(layout->animation + 0x1A) : layout->script; }
    return out;
}
inline std::optional<Effects> film_script(Ram ram, Registers, const Tuning&) { return film_command_at(ram, false); }
inline std::optional<Effects> film_animation(Ram ram, Registers, const Tuning&) { return film_command_at(ram, true); }

template <bool later_version> std::optional<Effects> film_scroll(Ram ram, Registers in, const Tuning&) {
    const auto* layout = film_layout(ram);
    if (!layout || in.x >= film_tasks || (later_version && ram[memory::in_code(memory::film_bank, layout->scroll + 0x63u)])) return std::nullopt;   // shaking just now
    auto film = memory::read_film(ram); scroll_background(film, film.tasks[in.x], later_version);
    return film_changes(ram, film);
}
template <bool later_version> std::optional<Effects> film_show_scroll(Ram ram, Registers, const Tuning&) {
    auto film = memory::read_film(ram); show_scroll(film, later_version);
    return film_changes(ram, film);
}

// Moves a figure and hands it to the routine that draws it, unless it is hidden.
inline std::optional<Effects> film_figure(Ram ram, Registers in, const Tuning&) {
    const auto* layout = film_layout(ram);
    if (!layout || in.x >= film_tasks) return std::nullopt;
    auto film = memory::read_film(ram); auto& figure = film.tasks[in.x];
    move_figure(film, figure);
    using namespace figure_task;
    const auto& own = figure.own; const bool seen = own[visible];
    if (seen) film.look = own[look];
    auto out = film_changes(ram, film);
    const int px = figure.word(x_pixels, x_high) + (seen ? std::int8_t(own[shift_x]) : 0), py = figure.word(y_pixels, y_high) + (seen ? std::int8_t(own[shift_y]) : 0);
    out.writes.push_back({memory::work(0x2080), own[x]}); film_word(out, memory::work(0x2081), px);
    out.writes.push_back({memory::work(0x2083), own[y]}); film_word(out, memory::work(0x2084), py);
    if (!seen) return out;
    film_word(out, memory::work(0x207C), own[block] * 8); film_word(out, memory::work(0x207E), figure.word(picture, picture_high));
    out.go_on = std::uint16_t(layout->figure + 0x100);
    return out;
}

template <Fade kind> std::optional<Effects> film_fade(Ram ram, Registers in, const Tuning&) {
    const auto* layout = film_layout(ram);
    if (!layout || in.x >= film_tasks) return std::nullopt;
    auto film = memory::read_film(ram); auto& task = film.tasks[in.x]; auto& own = task.own;
    if (own[fade_task::step] > 7) return std::nullopt;
    const auto which = std::uint32_t(task.word(fade_task::palettes, fade_task::palettes + 1)) | std::uint32_t(task.word(fade_task::palettes + 2, fade_task::palettes + 3)) << 16;
    Palettes p;
    for (int i = 0; i < int(p.shown.size()); ++i) {
        const auto colour = [&](std::uint32_t table) { return std::uint16_t(ram[table + std::uint32_t(i) * 2] | ram[table + std::uint32_t(i) * 2 + 1] << 8); };
        p.shown[i] = colour(memory::shown_colours); p.wanted[i] = colour(memory::wanted_colours);
    }
    fade_step(p, kind, own[fade_task::step], which);
    film.colours_changed = 1;
    if (const auto next = next_fade_step(kind, own[fade_task::step])) { own[fade_task::step] = *next; task.rest = own[fade_task::frames_per_step]; }
    else task.routine = std::uint16_t(layout->fades + 0x129);                       // next time it only signs off
    auto out = film_changes(ram, film);
    for (int i = 0; i < Palettes::count; ++i) {
        out.writes.push_back({memory::palette_flags + std::uint32_t(i), std::uint8_t(which >> i & 1)});
        if (which >> i & 1) for (int c = i * Palettes::size; c < (i + 1) * Palettes::size; ++c) film_word(out, memory::shown_colours + std::uint32_t(c) * 2, p.shown[c]);
    }
    for (std::uint32_t i = 0; i < 4; ++i) out.writes.push_back({memory::palette_mask + i, 0});
    return out;
}

template <bool keep> std::optional<Effects> film_copy_colours(Ram ram, Registers, const Tuning&) {
    Effects out; const auto from = keep ? memory::shown_colours : memory::wanted_colours, to = keep ? memory::wanted_colours : memory::shown_colours;
    for (std::uint32_t i = 0; i < Palettes::count * Palettes::size * 2; ++i) if (ram[from + i] != ram[to + i]) out.writes.push_back({to + i, ram[from + i]});
    for (std::uint32_t i = 0; i < 4; ++i) out.writes.push_back({memory::palette_mask + i, 0});
    for (std::uint32_t i = 0; i < Palettes::count; ++i) out.writes.push_back({memory::palette_flags + i, 1});
    return out;
}

inline std::optional<Effects> film_take_memory(Ram ram, Registers in, const Tuning&) {
    auto film = memory::read_film(ram); const auto at = film.memory.take(in.a);
    auto out = film_changes(ram, film); out.carry = !at; out.a = at.value_or(FilmPictures::full);
    return out;
}
inline std::optional<Effects> film_give_memory(Ram ram, Registers in, const Tuning&) {
    auto film = memory::read_film(ram); const bool found = film.memory.give_back(in.a);
    auto out = film_changes(ram, film); out.carry = !found;
    return out;
}

// The next byte of a packed picture. Its state is spread over the original's code.
inline bool film_picture_byte(Machine m) {
    PictureUnpacker u; int from = m.word(0x2029); unsigned read = 0;
    u.here = m.get(0x4380); u.from = m.get(0x4377); u.copying = m.get(0x4342); u.flags = m.get(0x202B); u.spare = m.get(0x4324); u.have_spare = m.get(0x430C) != 0;
    const int counter = m.get(0x202D);                                              // a one that moves down
    if (!counter || (counter & (counter - 1))) return false;
    u.flags_left = std::uint8_t(std::countr_zero(unsigned(counter)));
    const bool copying = u.copying; const auto before = u;
    struct FilmWindow { Machine& m; int at; operator std::uint8_t() const { return m.get(at); } std::uint8_t operator=(std::uint8_t v) { m.put(at, v); return v; } std::uint8_t operator=(const FilmWindow& w) { return *this = std::uint8_t(w); } };
    const auto byte = u.next([&] { ++read; return m.get(from++ & 0xFFFF); }, [&](std::uint8_t at) { return FilmWindow{m, 0xE000 + at}; });
    m.word(0x2029, from); m.put(0x202B, u.flags); m.put(0x202D, 1 << u.flags_left);
    m.put(0x4380, u.here); m.put(0x4377, u.from); m.put(0x4342, u.copying);
    if (u.have_spare != before.have_spare) { m.put(0x430C, u.have_spare); m.put(0x4324, u.spare); }
    m.result(byte); m.go_back(); m.spend(copying ? 44 : 76 + 20 * read);
    return true;
}

// One of the sprites a figure is made of; the loop around it stays the original's.
inline bool film_sprite(Machine m) {
    std::array<std::uint8_t, 6> part; const int list = m.word(0x2074);
    for (int i = 0; i < 6; ++i) part[std::size_t(i)] = m.get(list + std::uint8_t(m.cpu.y + i));
    if (m.cpu.y > 0xFF - 6) return false;
    const FigurePlace figure{std::uint16_t(m.word(0x2076)), std::uint16_t(m.word(0x2078)), std::uint16_t(m.word(0x207C)), m.get(0x207A), (m.get(0x207B) & 2) != 0};
    m.word(0x221B, figure.tile + (part[0] | part[1] << 8));
    if (part[1] == 0xFF) { m.result(m.get(0x221C)); m.cpu.x = 0xFF; ++m.cpu.y; m.go_back(); m.spend(60); return true; }
    const auto sprite = place_sprite(part, figure, m.get(0x2045));
    if (sprite) {
        m.word(0x2217, sprite->y); m.word(0x2219, sprite->x); m.word(0x221D, sprite->look);
        if (const int count = m.get(0x2216); count < 64) {                         // all the chip can show
            m.put(0x20F7, 0); m.video(0, 0); m.video_word(m.word(0x2214) + count * 4);
            m.put(0x20F7, 2); m.video(0, 2); for (const int word : {sprite->y, sprite->x, sprite->tile, sprite->look}) m.video_word(word);
            m.put(0x2216, count + 1);
        }
    }
    m.cpu.y = std::uint8_t(m.cpu.y + 6); m.spend(sprite ? 600 : 125);
    return true;
}

} // namespace routines

namespace detail {
template <std::size_t most> struct FilmTable {
    std::array<Routine, most> all{}; std::size_t count = 0;
    constexpr void add(const char* name, int address, std::array<std::uint8_t, 8> code, decltype(Routine::run) run) {
        for (std::size_t i = 0; i < count; ++i) if (all[i].address == address && all[i].run == run) return;    // the same in another arrangement
        Routine r{name, memory::film_bank, std::uint16_t(address), {}, run};
        for (int i = 0; i < 8; ++i) r.code[i] = code[std::size_t(i)];
        all[count++] = r;
    }
};
constexpr auto film_routines() {
    FilmTable<80> t; using namespace routines;
    t.add("film: take picture memory", 0x4257, {0xDA,0x5A,0x8D,0xD8,0x2A,0xA9,0x10,0x82}, film_take_memory);
    t.add("film: free picture memory", 0x42B9, {0xDA,0x5A,0xAA,0xF0,0x2D,0x82,0xDD,0x78}, film_give_memory);
    for (const auto& l : film_layouts) {
        t.add("film: fade to black",   l.fades,         {0x64,0x3C,0xBD,0x16,0x28,0x85,0x3B,0x20}, film_fade<Fade::to_black>);
        t.add("film: fade from black", l.fades - 0x0D,  {0x64,0x3C,0xBD,0x16,0x28,0x85,0x3B,0x20}, film_fade<Fade::from_black>);
        t.add("film: fade to white",   l.fades + 0x0D,  {0xA0,0x07,0x84,0x3B,0xBD,0x16,0x28,0x85}, film_fade<Fade::to_white>);
        t.add("film: fade from white", l.fades + 0x1C,  {0xA9,0x07,0x85,0x3B,0xBD,0x16,0x28,0x85}, film_fade<Fade::from_white>);
        t.add("film: fade across",     l.fades + 0x2B,  {0xBD,0x16,0x28,0x85,0x3B,0x9C,0x62,0xE2}, film_fade<Fade::across>);
        t.add("film: show colours",    l.fades + 0x2D8, {0xA9,0xFF,0x8D,0x3C,0xE2,0x8D,0x3D,0xE2}, film_copy_colours<false>);
        t.add("film: keep colours",    l.fades + 0x2F8, {0xA9,0xFF,0x8D,0x3C,0xE2,0x8D,0x3D,0xE2}, film_copy_colours<true>);
        t.add("film: scrolling",       l.scroll,        {0xBD,0x16,0x27,0xC9,0x01,0xF0,0x03,0x4C}, l.shakes ? film_scroll<true> : film_scroll<false>);
        if (l.shakes) t.add("film: show scrolling", l.scroll + 0xE5, {0xA5,0x50,0xF0,0x16,0xA5,0x47,0x8D,0x0C}, film_show_scroll<true>);
        else t.add("film: show scrolling", l.scroll + 0x81, {0xA5,0x50,0xF0,0x1E,0xA5,0x47,0x8D,0x0C}, film_show_scroll<false>);
        const int moved = l.figure + 0xDE;
        t.add("film: figure",          l.figure + 3,    {0xBD,0x16,0x2A,0xF0,0x05,0x20,std::uint8_t(moved),std::uint8_t(moved >> 8)}, film_figure);
        t.add("film: animation",       l.animation + 0x1A, {0xB2,0x51,0xC9,0xFF,0xF0,0x36,0xC9,0xFE}, film_animation);
        t.add("film: script",          l.script,        {0xB2,0x8A,0xC9,0xFF,0xF0,0x29,0xAA,0xE6}, film_script);
    }
    return t;
}
template <std::size_t count> constexpr auto trimmed(const auto& table) { std::array<Routine, count> out{}; for (std::size_t i = 0; i < count; ++i) out[i] = table.all[i]; return out; }
} // namespace detail

// Bank $68 holds other code outside the films: compare the code bytes first and
// look at the other entries with the same address when they differ.
inline constexpr auto film_table = detail::trimmed<detail::film_routines().count>(detail::film_routines());

inline constexpr LiveRoutine film_live_table[] = {
    {"film: picture byte", 0x68, 0x4341, {0xA9,0x00,0xD0,0x31,0x46,0x2D,0x90,0x0C}, routines::film_picture_byte},   // its second byte is a counter
    {"film: sprite", 0x68, 0x555D, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
    {"film: sprite", 0x68, 0x561E, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
    {"film: sprite", 0x68, 0x55FB, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
    {"film: sprite", 0x68, 0x5607, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
    {"film: sprite", 0x68, 0x55AD, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
    {"film: sprite", 0x68, 0x55A9, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, routines::film_sprite},
};

} // namespace ed
