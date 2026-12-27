// Connects the film player (rules/film.hpp) to the original's memory. Every film
// on the disc brings its own copy of the player's code to bank $68, in one of
// six arrangements. The variables are at the same places in all of them.
#pragma once
#include "../rules/film.hpp"
#include "../rules/subtitles.hpp"
#include "live_routine.hpp"
#include "rewritten_routines.hpp"
#include <array>
#include <bit>
#include <string_view>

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
        visit(work(0x2632 + i), t.next); visit(work(0x2654 + i), t.priority); visit(work(0x26B6 + i), t.bank); visit(work(0x26D6 + i), t.rest); visit(work(0x26F6 + i), t.first);
        const int routine = i & 1 ? 0x2695 : 0x2676; visit(work(routine + i), work(routine + i + 1), t.routine);
        for (int c = 0; c < int(t.own.size()); ++c) visit(work(0x2716 + c * 0x20 + i), t.own[c]);
    }
    visit(work(0x2652), f.first); visit(work(0x2027), f.current);
    for (int i = 0; i < film_slots; ++i) { visit(work(0x2053 + i), f.figures[i]); visit(work(0x2063 + i), f.animations[i]); }
    visit(stats(0xE664), f.figure_count); visit(stats(0xE663), f.animation_count); visit(stats(0xE665), f.both_count);
    visit(stats(0xE261), f.fades); visit(stats(0xE262), f.colours_changed); visit(stats(0xE23A), f.pictures_loading);
    for (int i = 0; i < FilmPictures::most; ++i) { visit(work(0x2A78 + i), f.memory.start[i]); visit(work(0x2AA8 + i), f.memory.end[i]); }
    visit(in_code(film_bank, 0x425D), f.memory.lowest); visit(work(0x20F3), f.screen);
    visit(random_low, f.random.low); visit(random_high, f.random.high);
    visit(work(0x204F), f.scroll); visit(work(0x2050), f.scrolled);
    visit(work(0x2047), work(0x2048), f.scroll_x); visit(work(0x2049), work(0x204A), f.scroll_y);
    visit(work(0x220C), work(0x220D), f.shown_x); visit(work(0x2210), work(0x2211), f.shown_y);
    visit(work(0x204B), work(0x204C), f.moved_x); visit(work(0x204D), work(0x204E), f.moved_y);
    visit(work(0x2045), f.width); visit(work(0x2046), f.height); visit(work(0x2044), f.new_size);
    visit(stats(0xE66C), f.script_state); visit(stats(0xE66D), f.script_result); visit(stats(0xE671), f.next_program);
    visit(work(0x2073), f.slot); visit(stats(0xE666), f.pictures); visit(work(0x207A), f.look); visit(stats(0xE668), f.block); visit(stats(0xE667), f.with_background);
}
inline Film read_film(std::span<const std::uint8_t> ram) { Film f; each_film_byte(f, Reader{ram}); f.random.entropy = ram[random_entropy]; return f; }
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

inline Palettes read_palettes(Ram ram) {
    Palettes p;
    for (int i = 0; i < int(p.shown.size()); ++i) {
        const auto colour = [&](std::uint32_t table) { return std::uint16_t(ram[table + std::uint32_t(i) * 2] | ram[table + std::uint32_t(i) * 2 + 1] << 8); };
        p.shown[i] = colour(memory::shown_colours); p.wanted[i] = colour(memory::wanted_colours);
    }
    return p;
}
// The original notes which palettes a change was for.
inline void film_chosen(Effects& out, std::uint32_t which) {
    for (int i = 0; i < Palettes::count; ++i) out.writes.push_back({memory::palette_flags + std::uint32_t(i), std::uint8_t(which >> i & 1)});
    for (std::uint32_t i = 0; i < 4; ++i) out.writes.push_back({memory::palette_mask + i, 0});
}

// Compares code with a pattern; "...." stands for an address, ".." for a number.
inline bool film_code(const FilmMemory& reach, int at, std::string_view pattern) {
    for (std::size_t i = 0; i + 1 < pattern.size(); i += 2, ++at) {
        if (pattern[i] == '.') continue;
        const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
        if (reach.read(at) != std::optional(std::uint8_t(digit(pattern[i]) << 4 | digit(pattern[i + 1])))) return false;
    }
    return true;
}

// What a piece of code does that a film's script calls. The common ones are in
// every film's player, the others look the same wherever they are.
inline FilmCallee film_callee(const FilmMemory& reach, const FilmLayout& l, int at) {
    const auto word = [&](int i) { return reach.word(at + i).value_or(0); }; const auto byte = [&](int i) { return int(reach.read(at + i).value_or(0)); };
    const auto is = [&](std::string_view pattern) { return film_code(reach, at, pattern); };
    const int show = l.fades + 0x2D8, keep = show + 0x20, changed = l.fades + 0x3DD;
    if (at == keep) return {FilmCall::keep_colours};
    if (at == changed) return {FilmCall::colours_changed};
    if (at == 0x43EF) return {FilmCall::all_black};
    if (at == 0x424A) return {FilmCall::picture_memory_from};
    if (at == l.fades - 0x120) return {FilmCall::forget_pictures};
    if (is("a64fa9009d162760")) return {FilmCall::stop_scrolling};
    if (is("5aa820....7a4c....") && word(3) == l.figure - 0x9D) return {FilmCall::figure_picture};
    if (is("b45399b62960")) return {FilmCall::figure_palette};
    if (is("b45399962860")) return {FilmCall::figure_visible};
    if (is("b45399d62660")) return {FilmCall::figure_rest};
    if (is("20....4c....") && word(1) == show && word(4) == changed) return {FilmCall::show_colours};
    if (is("a9ff8d3ce2a9ff8d3de29c3ee29c3fe2a901a2ff20....4c....") && word(21) == show - 0x36) return {FilmCall::all_white, 0, 16};
    if (is("a9ff8d3ce2a9ff8d3de2a9ff8d3ee2a9ff8d3fe2a901a2ff20....4c....") && word(25) == show - 0x36) return {FilmCall::all_white, 0, 32};
    if (is("ee6240ee6f4060")) return {FilmCall::freeze, 0, 0x4062, 0x406F};
    if (is("9c62409c6f4060")) return {FilmCall::go_on, 0, 0x4062, 0x406F};
    if (is("a9019d....8e....60")) return {FilmCall::talk, 0, word(3), word(6)};
    if (is("9e....60")) return {FilmCall::be_quiet, 0, word(1)};
    if (is("48a9..8525a9..8526a92020c641689df62660")) return {FilmCall::start_speech, byte(2) | byte(6) << 8};
    if (is("860084018502a9..8525a9..8526a91420c641a5009df626a5019d1627a5029d362760")) return {FilmCall::start_twinkle, byte(7) | byte(11) << 8};
    if (is("850086018402a9..8525a9..8526a91420c641a5000aa8b9....8510b9....8511b2109df626e610d002e611b2109d1627e610d002e611a5109db628a5119dd6289e3627a5019d5627a5029d7627"))
        return {FilmCall::start_mouth, byte(7) | byte(11) << 8, word(24), film_code(reach, at + 78, "a9..9d962860") ? byte(79) : film_code(reach, at + 78, "60") ? -1 : 0};
    return {};
}

// The English version put a piece of its own around the command that switches the
// screen on and off. Nothing: it is another one, which the original handles.
inline bool film_screen_glue(Ram ram, const FilmMemory& reach, const FilmLayout& l, int routine, Effects& out) {
    const int handler = l.script + 0x1F3, operands = handler + 12;
    const auto put = [&](int at, int value) { out.writes.push_back({film_place(at, 0x69), std::uint8_t(value)}); };
    put(operands, routine); put(operands + 1, routine >> 8);
    if (film_code(reach, handler, "8d....b18a8d....")) return true;
    const int glue = reach.word(handler + 6).value_or(0);
    if (!film_code(reach, handler, "8d....b18a4c....") || !film_code(reach, glue, "8d....ad....c999d0..ad....c9e0d0..ee....a900f0")) return false;
    if (routine == 0xE08A && film_code(reach, glue + 0x27, "c98a")) return false;     // some films change more here
    if (routine != 0xE096 && routine != 0xE099) return true;
    const int count = reach.word(glue + 0x12).value_or(0); put(count, reach.read(count).value_or(0) + 1);
    // When the subtitles have hidden the colours, the screen is still on.
    const int state = reach.word(glue + 0x1B).value_or(0);
    (void)ram; return routine == 0xE099 || !(reach.read(state).value_or(1) & 1);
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
    const int command = reach.read(place).value_or(0xFF); const bool calls = !animation && (command == 0x00 || command == 0x14);
    const int address = calls || command == 0x36 ? reach.word(place + 1).value_or(0) : 0;
    Effects aside;                                                                  // what the original leaves in its own instructions
    if (!animation && command == 0x36 && !film_screen_glue(ram, reach, *layout, address, aside)) return std::nullopt;
    if (calls) film_word(aside, film_place(layout->script + (command ? 0x1D4 : 0x1EE), bank), address);
    FilmCallee callee; places.callee = [&](int at) { return callee = film_callee(reach, *layout, at); };
    Palettes colours; if (calls) colours = read_palettes(ram);
    FilmPlayer player(film, reach, places, colours);
    const auto step = animation ? player.animation(place) : player.script(place);
    if (step == FilmStep::not_mine) return std::nullopt;
    // Changing what the original's command works with has to be left to it.
    for (const auto& [at, value] : reach.changed) if (at == 0x2010 || at == 0x2011 || at == 0x2027 || at == 0x208A || at == 0x208B) return std::nullopt;
    auto out = film_changes(ram, film);
    for (const auto& [at, value] : reach.changed) out.writes.push_back({film_place(at, bank), value});
    out.writes.insert(out.writes.end(), aside.writes.begin(), aside.writes.end());
    if (calls) {
        const auto before = read_palettes(ram);
        for (std::uint32_t i = 0; i < colours.shown.size(); ++i) { if (colours.shown[i] != before.shown[i]) film_word(out, memory::shown_colours + i * 2, colours.shown[i]); if (colours.wanted[i] != before.wanted[i]) film_word(out, memory::wanted_colours + i * 2, colours.wanted[i]); }
        if (callee.call == FilmCall::show_colours || callee.call == FilmCall::keep_colours) film_chosen(out, 0xFFFFFFFF);
        if (callee.call == FilmCall::all_white) film_chosen(out, callee.data == 32 ? 0xFFFFFFFF : 0xFFFF);
        if (callee.call == FilmCall::all_black) {                                   // and where the console finds the colours
            for (std::uint32_t i = 0; i < 0x400; ++i) if (ram[memory::shown_colours + i]) out.writes.push_back({memory::shown_colours + i, 0});
            film_word(out, memory::work(0x2220), 0x3400); film_word(out, memory::work(0x2223), 0x3600);
            for (const auto& [at, value] : {std::pair{0x2222, 0x10}, {0x2225, 0x10}, {0x221F, 2}}) out.writes.push_back({memory::work(std::uint32_t(at)), std::uint8_t(value)});
        }
    }
    if (step == FilmStep::next) { film_word(out, pointer, place); out.go_on = animation ? std::uint16_t(layout->animation + 0x1A) : layout->script; }
    return out;
}
inline std::optional<Effects> film_script(Ram ram, Registers, const Tuning&) { return film_command_at(ram, false); }
inline std::optional<Effects> film_animation(Ram ram, Registers, const Tuning&) { return film_command_at(ram, true); }

template <bool later_version> std::optional<Effects> film_scroll(Ram ram, Registers in, const Tuning&) {
    const auto* layout = film_layout(ram);
    if (!layout || in.x >= film_tasks) return std::nullopt;
    const bool shaking = later_version && ram[memory::in_code(memory::film_bank, layout->scroll + 0x63u)];
    auto film = memory::read_film(ram); scroll_background(film, film.tasks[in.x], later_version, shaking);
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
    auto p = read_palettes(ram);
    fade_step(p, kind, own[fade_task::step], which);
    film.colours_changed = 1;
    if (const auto next = next_fade_step(kind, own[fade_task::step])) { own[fade_task::step] = *next; task.rest = own[fade_task::frames_per_step]; }
    else task.routine = std::uint16_t(layout->fades + 0x129);                       // next time it only signs off
    auto out = film_changes(ram, film);
    for (int i = 0; i < Palettes::count; ++i) {
        if (which >> i & 1) for (int c = i * Palettes::size; c < (i + 1) * Palettes::size; ++c) film_word(out, memory::shown_colours + std::uint32_t(c) * 2, p.shown[c]);
    }
    film_chosen(out, which);
    return out;
}

template <bool keep> std::optional<Effects> film_copy_colours(Ram ram, Registers, const Tuning&) {
    Effects out; const auto from = keep ? memory::shown_colours : memory::wanted_colours, to = keep ? memory::wanted_colours : memory::shown_colours;
    for (std::uint32_t i = 0; i < Palettes::count * Palettes::size * 2; ++i) if (ram[from + i] != ram[to + i]) out.writes.push_back({to + i, ram[from + i]});
    film_chosen(out, 0xFFFFFFFF);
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

// Reads a packed picture from memory or from the voice chip's memory, a page at
// a time. The state of both is spread over the original's code.
struct PackedReader {
    struct Places { int here, from, copying, spare, have_spare, flags, counter, window; };
    static constexpr Places memory_places{0x4380, 0x4377, 0x4342, 0x4324, 0x430C, 0x202B, 0x202D, 0xE000}, store_places{0x4583, 0x4578, 0x4511, 0x456C, 0x454F, 0x2036, 0x2037, 0x2BDD};
    Machine& m; bool store; const Places& p; PictureUnpacker u; int from; unsigned read = 0; bool fine;
    PackedReader(Machine& m, bool store) : m(m), store(store), p(store ? store_places : memory_places) {
        u.here = m.get(p.here); u.from = m.get(p.from); u.copying = m.get(p.copying); u.flags = m.get(p.flags); u.spare = m.get(p.spare); u.have_spare = m.get(p.have_spare) != 0;
        const int counter = m.get(p.counter);                                       // a one that moves down
        fine = counter && !(counter & (counter - 1)); u.flags_left = std::uint8_t(std::countr_zero(unsigned(counter ? counter : 1)));
        from = store ? m.get(0x2035) : m.word(0x2029);
    }
    // While the voice chip's memory is being filled, nothing can be read from it.
    bool busy() const { return store && (m.get(0x180B) & 3); }
    // The next page of a picture in the store.
    static void next_page(Machine& m) {
        const int from = m.word(0x2ADB); for (int i = 0; i < 256; ++i) m.put(0x2ADD + i, m.bus.adpcm.ram[std::size_t((from + i) & 0xFFFF)]);
        m.put(0x2ADC, (from >> 8) + 1); m.spend(page_time);
    }
    static constexpr unsigned page_time = 18350;
    std::uint8_t next() {
        struct Cell { Machine& m; int at; operator std::uint8_t() const { return m.get(at); } std::uint8_t operator=(std::uint8_t v) { m.put(at, v); return v; } std::uint8_t operator=(const Cell& w) { return *this = std::uint8_t(w); } };
        return u.next([&] { ++read; if (store && !(from & 0xFF)) next_page(m); return m.get(store ? 0x2ADD + (from++ & 0xFF) : from++ & 0xFFFF); }, [&](std::uint8_t at) { return Cell{m, p.window + at}; });
    }
    void keep() {
        if (store) m.put(0x2035, from); else m.word(0x2029, from);
        m.put(p.flags, u.flags); m.put(p.counter, 1 << u.flags_left); m.put(p.here, u.here); m.put(p.from, u.from); m.put(p.copying, u.copying);
        m.put(p.have_spare, u.have_spare); m.put(p.spare, u.spare);
    }
    static void begin(Machine& m, bool store, int from) {
        const auto& p = store ? store_places : memory_places;
        for (int i = 0; i < 256; ++i) m.put(p.window + i, 0);
        m.put(p.here, 0xEF); m.put(p.copying, 0); m.put(p.have_spare, 0); m.put(p.counter, 1);
        if (store) { m.word(0x2ADB, from); m.put(0x2035, 0); } else m.word(0x2029, from);
    }
};

template <bool store> bool film_picture_byte(Machine m) {
    PackedReader reader(m, store);
    if (!reader.fine) return false;
    if (reader.busy()) { m.spend(60); return true; }
    const bool copying = reader.u.copying; const auto byte = reader.next(); reader.keep();
    m.result(byte); m.go_back(); m.spend(copying ? 50 : (store ? 29 : 19) + 56 * reader.read);
    return true;
}


// 32 bytes of a picture: a tile, or a quarter of a figure's part.
template <bool tile> bool film_picture_piece(Machine m) {
    m.spaced = true; PackedReader reader(m, false); if (!reader.fine) return false;
    const int depth = tile ? m.get(0x201F) : 0;
    for (int i = 0; i < 16; ++i) {
        const bool second = i >= 8;                                                 // a tile's other two bit planes can be missing
        const int low = second && depth == 1 ? 0 : reader.next(), high = second && depth ? 0 : reader.next();
        m.video(1, low); m.video(2, high);
    }
    reader.keep(); m.cpu.y = 0; m.go_back(); m.spend(1980 + 24 * reader.read);
    return true;
}

// Up to eight places of a row of the background: packed as differences.
template <bool store> bool film_background_row(Machine m) {
    PackedReader reader(m, store); if (!reader.fine) return false;
    const auto* layout = film_layout({m.bus.bytes->data(), m.bus.bytes->size()}); if (!layout) return false;
    const int moved = layout->fades - 0x4A7A, palette = m.get((store ? 0x48F8 : 0x485F) + moved); int left = m.get(0x2015), value = m.word(0x2012), done = 0;
    if (!left) return false;
    if (reader.busy()) { m.spend(60); return true; }
    m.spaced = true; while (left && done < 8) { value += reader.next(); value += reader.next() << 8; m.video_word(value + (palette << 8)); --left; ++done; }
    if (!done) return false;
    reader.keep(); m.word(0x2012, value); m.put(0x2015, left); if (!left) m.cpu.pc = std::uint16_t((store ? 0x4900 : 0x4867) + moved);
    m.spend(unsigned(done) * (store ? 196 : 214) + 24 * reader.read);
    return true;
}

// One palette of sixteen colours.
template <bool store> bool film_palette_row(Machine m) {
    const int from = store ? 0x2ADD + m.get(0x2035) : m.word(0x2010), to = m.word(0x2012), next = m.get(0x2035);
    if (store && (m.get(0x180B) & 3)) { m.spend(60); return true; }
    if (store) for (int i = 0; i < 32; ++i) { const int at = (next + i) & 0xFF; if (!at) PackedReader::next_page(m); m.put(to + i, m.get(0x2ADD + at)); }
    else for (int i = 0; i < 32; ++i) m.put(to + i, m.get(from + i));
    if (store) m.put(0x2035, next + 32); else m.word(0x2010, from + 32);
    m.word(0x2012, to + 32); m.cpu.y = 32; --m.cpu.x; m.cpu.nz(m.cpu.x);
    if (!m.cpu.x) m.go_back();
    m.spend(store ? 1980 : 700);
    return true;
}

// The live game's version of a fade's step: one palette at a time, because the
// step takes a whole frame, and the film's speed depends on that.
template <Fade kind> bool film_fade_begins(Machine m) {
    const int at = 0x2000 | m.cpu.x; const auto* layout = film_layout({m.bus.bytes->data(), m.bus.bytes->size()});
    if (!layout || m.cpu.x >= film_tasks) return false;
    const auto own = [&](int column) { return int(m.get(at + 0x716 + column * 0x20)); };
    const int step = own(fade_task::step); if (step > 7) return false;
    constexpr bool white = kind == Fade::to_white || kind == Fade::from_white, across = kind == Fade::across;
    m.put(0x203B, white ? 7 : step); if (!across) m.put(0x203C, white ? step : 0);
    m.put(0xE262, 0);
    for (int i = 0; i < 4; ++i) for (int bit = 0; bit < 8; ++bit) m.put(0xE241 + i * 8 + bit, own(fade_task::palettes + i) >> bit & 1);
    for (int i = 0; i < 4; ++i) m.put(0xE23C + i, 0);
    // From, to, and which palette.
    m.word(across ? 0x2016 : 0x2010, 0xE263); m.word(across ? 0x2018 : 0x2012, 0x3400); m.put(0x2014, 0);
    if (!across) { const int back = m.cpu.pc + (white ? 0x0C : 0x0A) - 1; pce::push(m.bus, m.cpu, std::uint8_t(back >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(back)); }
    m.cpu.pc = std::uint16_t(layout->fades + (across ? 0x48 : 0xAF)); m.spend(2000);
    return true;
}
template <bool across> bool film_fade_palette(Machine m) {
    const int from = across ? 0x2016 : 0x2010, to = across ? 0x2018 : 0x2012, wanted = m.word(from), shown = m.word(to), palette = m.get(0x2014); const bool chosen = m.get(0xE241 + palette);
    if (chosen) for (int i = 0; i < Palettes::size; ++i) {
        const auto colour = std::uint16_t(m.word(wanted + i * 2));
        m.word(shown + i * 2, across ? nudged(std::uint16_t(m.word(shown + i * 2)), colour) : dimmed(colour, m.get(0x203B), m.get(0x203C)));
    }
    m.word(from, wanted + 32); m.word(to, shown + 32); m.put(0x2014, palette + 1);
    if (palette + 1 == Palettes::count) m.cpu.pc = std::uint16_t(m.cpu.pc + (across ? 0x4C : 0x40));
    m.spend(chosen ? 3700 : 100);
    return true;
}
// One palette from the wanted colours to the shown ones, or back.
inline bool film_copy_palette(Machine m) {
    const int from = m.word(0x2010), to = m.word(0x2012); const bool chosen = m.get(0xE241 + m.cpu.x);
    if (chosen) for (int i = 0; i < 32; ++i) m.put(to + i, m.get(from + i));
    m.word(0x2010, from + 32); m.word(0x2012, to + 32); ++m.cpu.x;
    if (m.cpu.x == Palettes::count) m.go_back();
    m.spend(chosen ? 790 : 80);
    return true;
}

// Fills the graphics chip's memory, a little at a time; the last word is the original's.
template <bool background> bool film_clear(Machine m) {
    const int left = m.word(background ? 0x2000 : 0x2010), now = std::min(((left - 1) & 0xFFFF), 64);
    if (!now) return false;
    for (int i = 0; i < now; ++i) m.video(2, background ? 7 : 0);                   // the low byte stays as it was
    m.word(background ? 0x2000 : 0x2010, left - now); m.spend(unsigned(now) * (background ? 33 : 36));
    return true;
}

// The commands that load and draw. C++ finds the picture and prepares everything;
// the unpacking then goes on at the original's own places, bit by bit.
inline bool film_loading_command(Machine m) {
    auto* ram = m.bus.bytes->data(); const Ram view{ram, m.bus.bytes->size()};
    const auto* layout = film_layout(view); if (!layout) return false;
    const int moved = layout->fades - 0x4A7A, commands = layout->script - 0x5684, place = m.word(0x208A), command = m.get(place);
    const auto op = [&](int i) { return int(m.get(place + 1 + i)); }; const auto target = op(0) | op(1) << 8;
    const auto calls = [&](int returns_to) { pce::push(m.bus, m.cpu, std::uint8_t((returns_to - 1) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(returns_to - 1)); };
    const auto show = [&](int bank, int at) {                                       // three banks from there
        bank += at >> 13; for (int i = 0; i < 3; ++i) m.cpu.mpr[std::size_t(4 + i)] = std::uint8_t(bank + i); return 0x8000 | (at & 0x1FFF); };
    const int films = m.get(0x2021);
    const auto from_table = [&](int bank, int number) {                             // a list of 16-bit places at the bank's start
        m.cpu.mpr[4] = std::uint8_t(bank); const int at = 0x8000 + (number * 2 & 0xFF), found = m.get(at) | m.get(at + 1) << 8; return show(bank, found); };
    m.word(0x208A, place + 1);
    const auto palette_place = [&](int number) { m.word(0x2012, 0xE263 + number * 32); };
    const auto drawing = [&](bool store) {
        m.put(0x2011, op(2)); m.put(0x2010, op(3)); m.put(0x2001, op(4)); m.put(0x2000, op(5)); m.put(0x2002, op(6)); m.word(0x208C, target);
        m.word(0x2012, m.get(target) * 16);
        for (const int at : {store ? 0x48D0 : 0x4837, store ? 0x48F8 : 0x485F}) m.put(at + moved, op(6) << 4);
        calls(0x5694 + commands); calls((store ? 0x598C : 0x59B9) + commands); calls((store ? 0x488B : 0x47F0) + moved);
    };
    switch (command) {
    case 0x1C: case 0x22: {                                                         // where to remember it, at once or pieces per frame, number, blocks
        auto film = memory::read_film(view); std::uint8_t block = m.get(target);
        if (film.memory.lowest != ram[memory::in_code(memory::film_bank, 0x425D)]) return false;
        if (command == 0x1C) { const auto found = film.memory.take(std::uint8_t(op(4))); if (!found) { m.word(0x208A, place); return false; } block = *found; }
        // The file starts with the first picture's size, then the picture, and so on.
        const int bank = films + m.get(0x202F); int at = 0;
        const auto file = [&](int i) { return int(ram[(std::uint32_t(bank) << 13) + std::uint32_t(i)]); };
        for (int i = 0; i < op(3); ++i) { at += file(at) | file(at + 1) << 8; if (at >= 0x18000) { m.word(0x208A, place); return false; } }
        const int number = film.start_task(0x4609 + moved, 0x0A); if (number < 0) { m.word(0x208A, place); return false; }
        using namespace loading_task; auto& loading = film.tasks[number]; auto& its = loading.own;
        its[at_once] = std::uint8_t(op(2)); its[pieces] = std::uint8_t(file(at + 3)); its[pieces_high] = std::uint8_t(file(at + 4)); its[loading_task::place] = 0; its[loading_task::place_high] = block;
        its[loading_task::figure] = file(at + 2) & 0x40 ? 1 : 0; its[depth] = file(at + 2) & 3; its[loading_task::number] = std::uint8_t(op(3));
        ++film.pictures_loading;
        for (const auto& w : film_changes(view, film).writes) ram[w.address] = w.value;
        const int bank_shown = at >> 13; show(bank, at); m.put(0xE23B, block);
        PackedReader::begin(m, false, 0x8000 + at - (bank_shown << 13) + 5);
        if (command == 0x1C) m.put(target, block);
        m.word(0x208A, place + 6); m.spend(4800); return true; }
    case 0x28: drawing(false); PackedReader::begin(m, false, from_table(films + m.get(0x2030), op(7))); m.cpu.pc = std::uint16_t(0x4808 + moved); m.spend(4200); return true;
    case 0x30: drawing(true); PackedReader::begin(m, true, m.word(m.word(0x4452) + (op(7) * 2 & 0xFF))); m.cpu.pc = std::uint16_t(0x48A1 + moved); m.spend(4100); return true;
    case 0x2A: palette_place(op(1)); m.word(0x2ADB, m.word(m.word(0x4446) + (op(0) * 2 & 0xFF))); m.put(0x2035, 0);
        calls(0x5694 + commands); calls(0x5956 + commands); m.cpu.pc = std::uint16_t(0x4DE6 + moved); m.spend(250); return true;
    case 0x40: { palette_place(op(1)); const int at = from_table(films + m.get(0x2030), op(0)); m.word(0x2010, at + 2); m.cpu.x = m.get(at + 1);
        calls(0x5694 + commands); calls(0x595F + commands); m.cpu.pc = std::uint16_t(0x4E31 + moved); m.spend(420); return true; }
    case 0x00: case 0x14: {                                                         // showing the colours takes long enough to do it in pieces
        const auto call = film_callee(film_memory(view, m.cpu.mpr[3]), *layout, target).call;
        if (call != FilmCall::show_colours && call != FilmCall::keep_colours && call != FilmCall::all_black) { m.word(0x208A, place); return false; }
        m.word(0x208A, place); m.cpu.a = std::uint8_t(command); m.cpu.pc = std::uint16_t(layout->script + 6); m.spend(13); return true; }
    default: m.word(0x208A, place); return false;
    }
}

// ---- Code that only some films have -------------------------------------------

// Mouths and other pictures that are redrawn: where the task begins, where it
// waits, and its three slightly different versions.
struct FilmMouth { std::uint8_t bank; std::uint16_t start, wait, row, flags; int kind; };   // kind 0: older, 1: later, 2: simple
inline constexpr FilmMouth film_mouths[] = {
    {0x69, 0x69EE, 0x6A5D, 0x6ACD, 0xE686, 1}, {0x69, 0x658C, 0x65FB, 0x666B, 0xE686, 1}, {0x69, 0x64D1, 0x653E, 0x65AD, 0xE686, 0}, {0x69, 0x6CA4, 0x6D11, 0x6D80, 0xE686, 0},
    {0x69, 0x643E, 0x64AD, 0x651D, 0xE692, 1}, {0x69, 0x647B, 0x64EA, 0x655A, 0xE686, 1}, {0x69, 0x6A52, 0x6AC1, 0x6B31, 0xE686, 1}, {0x69, 0x63DE, 0x644D, 0x64BD, 0xE686, 1},
    {0x68, 0x5D6A, 0x5DAE, 0x5E1A, 0xE689, 2}, {0x68, 0x5DE0, 0x5E24, 0x5E90, 0xE689, 2},
};
inline bool film_mouth(Machine m) {
    const auto* mouth = std::find_if(std::begin(film_mouths), std::end(film_mouths), [&](const auto& f) { return f.start == m.cpu.pc; });
    if (mouth == std::end(film_mouths)) return false;
    auto* ram = m.bus.bytes->data(); const Ram view{ram, m.bus.bytes->size()};
    auto film = memory::read_film(view); if (film.current >= film_tasks) return false;
    auto& task = film.tasks[film.current]; const int pictures = task.first | task.own[mouth_task::cells] << 8;
    const auto next = next_mouth(task, [&](int at) { return m.get(at); }, mouth->kind == 2, mouth->kind == 1);
    if (!next) { if (!film.stop_task(film.current)) return false; }
    for (const auto& w : film_changes(view, film).writes) ram[w.address] = w.value;
    if (!next) { m.go_back(); m.spend(200); return true; }
    m.word(0x201E, pictures); m.cpu.a = next->number; m.cpu.x = task.own[mouth_task::column]; m.cpu.y = task.own[mouth_task::row];
    const int call = mouth->start + (mouth->kind == 0 ? 0x67 : mouth->kind == 1 ? 0x69 : 0x3E);
    pce::push(m.bus, m.cpu, std::uint8_t((call + 2) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(call + 2)); m.cpu.pc = std::uint16_t(m.word(call + 1));
    m.spend(113);
    return true;
}
inline std::optional<Effects> film_mouth_waits(Ram ram, Registers in, const Tuning&) {
    auto film = memory::read_film(ram); const int who = film.current; if (who >= film_tasks || in.x != who) return std::nullopt;
    auto& task = film.tasks[who]; auto& own = task.own;
    const auto mouth = std::find_if(std::begin(film_mouths), std::end(film_mouths), [&](const auto& f) { return f.wait == task.routine; });
    if (mouth == std::end(film_mouths)) return std::nullopt;
    bool again = false;
    if (!ram[memory::stats(mouth->flags + (mouth->kind == 2 ? 0u : own[mouth_task::flag]))]) { if (!film.stop_task(who)) return std::nullopt; }
    else again = !--own[mouth_task::frames];
    auto out = film_changes(ram, film); if (again) out.go_on = mouth->start;
    return out;
}
// Copies a row of a picture from elsewhere in the graphics chip's memory.
inline bool film_copy_row(Machine m) {
    const int row = m.cpu.pc, width = m.get(row + 0x29), to = m.word(0x2010), from = m.word(0x2012), done = m.get(0x2000) + 1;
    if (!width || width > 64) return false;
    m.put(0x20F4, m.get(0x20F4) & ~0x18); m.put(0x20F7, 5); m.video(0, 5); m.video(2, m.get(0x20F4));          // step by one word
    m.video(0, 0); m.video_word(to); m.video(0, 1); m.video_word(from); m.put(0x20F7, 2); m.video(0, 2);
    for (int i = 0; i < width; ++i) { const int low = m.get(0x0002), high = m.get(0x0003); m.video(1, low); m.video(2, high); }
    m.word(0x2010, to + 64); m.word(0x2012, from + 64); m.put(0x2000, done); m.cpu.y = std::uint8_t(width); m.result(done);
    if ((done & 0xFF) == m.get(row + 0x49)) m.go_back();
    m.spend(520 + unsigned(width) * 38);
    return true;
}

// ---- Subtitles ----------------------------------------------------------------

// The console calls `hook` in every frame. `state` is where the subtitles keep
// what the film can see, `moved` how far the rest is from film 25's.
struct FilmSubtitles { std::uint16_t hook, state; int moved; std::uint16_t sprites; std::uint8_t changed; };
inline constexpr FilmSubtitles film_subtitles[] = {
    {0x6933, 0x6944, 0, 0xF920, 0x5D}, {0x77E8, 0x77F9, 0x14, 0xF934, 0xE8}, {0x6B8B, 0x6B9C, 0, 0xF920, 0x5D}, {0x6384, 0x6395, 0, 0xF920, 0x5D}, {0x6DC2, 0x6DD3, 0, 0xF920, 0xFB},
    {0x6D7C, 0x6D8D, 0x2A, 0xF94A, 0x07}, {0x7C61, 0x7C7D, 0x1F, 0xF93F, 0x5D}, {0x6D5E, 0x6D7D, 0, 0xF920, 0x5D}, {0x6F1B, 0x6F2C, 0, 0xF920, 0x5D}, {0x77E9, 0x7808, 0, 0xF920, 0x5D},
    {0x6F42, 0x6F53, 0, 0xF920, 0x5D}, {0x6C4D, 0x6C5E, 0, 0xF920, 0x5D}, {0x77BE, 0x77CF, 0, 0xF920, 0x5D}, {0x7FD5, 0x7FE6, -0x1C, 0xF904, 0x5D}, {0x6180, 0x619F, 0, 0xF920, 0x5D}, {0x633E, 0x635D, 0, 0xF920, 0x5D},
};
inline SubtitleState subtitle_state(std::uint8_t* ram, const FilmSubtitles& f) {
    const auto own = [&](int at) { return ram + memory::stats(std::uint32_t(at + f.moved)); };
    const auto seen = [&](int i) { return ram + memory::in_code(f.state < 0x6000 ? 0x68 : 0x69, std::uint32_t(f.state + i)); };
    return {*seen(0), *seen(3), *seen(4), *seen(5), *seen(6), *seen(1), *seen(2), *own(0xEA29), *seen(7),
        own(0xE97E), own(0xE980), own(0xE983), *own(0xE982), *own(0xE985),
        own(0xF842), *own(0xF844), own(0xF845), own(0xF847), *own(0xF849), *own(0xF84A), *own(0xF84B), *own(0xF84C),
        std::span<std::uint8_t, 30>(own(0xF84D), 30), own(0xF86B), own(0xF88D), own(0xF8AD), own(0xF8CD), own(0xF8ED),
        *own(0xF90D), *own(0xF90E), *own(0xF90F), *own(0xF910), *own(0xF911), *own(0xF912), *own(0xF913), std::span<std::uint8_t, 2>(own(0xF914), 2),
        own(0xF916), own(0xF918), *own(0xF91B), own(0xF91D), *own(0xF63B), *own(0xEAF5), *own(0xEB7B), own(0xF63C), own(0xF18F), own(0xF21B), own(0xF5DB), ram + memory::stats(0xE800),
        *own(0xEE19), own(0xEE58), *own(0xEE1D) | *own(0xEE22) << 8};
}
struct SubtitleHost {
    Machine& m; std::uint8_t* ram; const std::uint8_t* letter_look; unsigned cycles = 0;
    std::uint8_t get(int at) const { return m.get(at & 0xFFFF); }
    void put(int at, int value) { m.put(at & 0xFFFF, value); }
    // `bank` is shown from page `page` on, up to $c000; other addresses are what they always are.
    void put_in(int bank, int at, int value, int page) {
        at &= 0xFFFF; const int here = at >> 13;
        if (here >= page && here <= 6) ram[std::uint32_t((bank + here - page) & 0xFF) << 13 | (std::uint32_t(at) & 0x1FFF)] = std::uint8_t(value); else put(at, value);
    }
    void colours(int to, int from, int count) { m.put(0x0402, to); m.put(0x0403, to >> 8); for (int i = 0; i < count; ++i) m.put(0x0404 + (i & 1), get(from + i)); cycles += 60 + 6 * unsigned(count); }
    void all_black(int but) {                                                       // letter_look is followed by a palette of black
        m.put(0x0402, 0); m.put(0x0403, 0); const auto* black = letter_look + 30;
        for (int palette = 0; palette < 32; ++palette) {
            const bool letters = palette >= 16 && palette - 16 == but;
            if (letters) { m.put(0x0404, 0); m.put(0x0405, 0); }
            for (int i = 0; i < (letters ? 30 : 32); ++i) m.put(0x0404 + (i & 1), letters ? letter_look[i] : black[i]);
        }
        cycles += 7100;
    }
    void video_at(int at) { m.video(0, 0); m.video_word(at); m.video(0, 2); cycles += 30; }
    void video(const std::uint8_t* bytes, int count) { for (int i = 0; i < count; ++i) m.video(1 + (i & 1), bytes[i]); cycles += 17 + 6 * unsigned(count); }
    void letter_colours(int palette) { m.put(0x0402, palette * 16 + 1); m.put(0x0403, 1); for (int i = 0; i < 30; ++i) m.put(0x0404 + (i & 1), letter_look[i]); cycles += 230; }
    void copy_from(int bank, int from, int to, int count) {                         // two banks from $a000 on
        for (int i = 0; i < count; ++i) { const int at = from + i & 0xFFFF; put(to + i, at >> 13 == 5 || at >> 13 == 6 ? ram[std::uint32_t((bank + (at >> 13) - 5) & 0xFF) << 13 | std::uint32_t(at & 0x1FFF)] : get(at)); }
        cycles += 90 + 22 * unsigned(count);
    }
    // The script can call a routine. Films use it to switch the figures or the background, to put a
    // few numbers somewhere, and film 37 to move its letters to another place in the video memory.
    bool is(int at, std::string_view pattern) const { return film_code(film_memory({ram, m.bus.bytes->size()}, 0x69), at, pattern); }
    bool can_call(int at) const { return is(at, "67f360") || is(at, "e7f360") || is(at, "77f360") || is(at, "f7f360") || puts_numbers(at) || is(at, "03..13..23..60") || is(at, "03..13..23..03..13..23..60") || moves_letters(at); }
    bool puts_numbers(int at) const {                                                // a number and where it goes, to one place or more
        for (int n = 0; n < 8 && is(at, "a9..8d...."); ++n) { at += 5; while (get(at) == 0x8D) at += 3; if (get(at) == 0x60) return true; }
        return false;
    }
    bool moves_letters(int at) const { return is(at, "ad....f003686860031013..23..031113..23..031213..23..a9..20....03001300237f0302ad....4a4a4aa8ad"); }
    bool call(int at) {                                                             // false: not yet
        if (get(at) == 0xA9) { while (get(at) == 0xA9) { const int value = get(at + 1); for (at += 2; get(at) == 0x8D; at += 3) put(m.word(at + 1), value); } cycles += 40; return true; }
        if (get(at) == 0x03) { for (; get(at) == 0x03; at += 6) { m.video(0, get(at + 1)); m.video(1, get(at + 3)); m.video(2, get(at + 5)); } cycles += 30; return true; }      // the screen's edges
        if (get(at) == 0xAD) {
            if (get(m.word(at + 1))) { cycles += 20; return false; }
            for (int i = 0; i < 3; ++i) { m.video(0, 0x10 + i); m.video(1, get(at + 11 + i * 6)); m.video(2, get(at + 13 + i * 6)); }                    // copies the letters
            const int bytes = get(m.word(at + 0x28)), list = m.word(m.word(at + 0x2F));
            for (int i = 0; i < bytes; i += 8) m.word(list + i + 4, m.word(list + i + 4) + get(at + 0x1B) * 2);
            m.video(0, 0); m.video_word(0x7F00); m.video(0, 2); for (int i = 0; i < (bytes & ~7); ++i) m.video(1 + (i & 1), get(list + i));
            sprite_table(0x7F00); cycles += 200 + 17 * unsigned(bytes); return true;
        }
        const int bit = get(at) & 0x10 ? 0x80 : 0x40; m.put(0x20F3, get(at) & 0x80 ? m.get(0x20F3) | bit : m.get(0x20F3) & ~bit); cycles += 30; return true;
    }
    void sprite_table(int at) { m.video(0, 0x13); m.video_word(at); cycles += 20; }
    void copy_picture(int bank, int from, int count, int to) {
        video_at(to); const auto* bytes = ram + (std::uint32_t(bank) << 13) + (std::uint32_t(from) & 0x3FFF); video(bytes, count);
    }
};
// Two films show their subtitles on a bar below the picture. It is a second part
// of the screen that the line interrupt switches to; this moves its upper edge.
struct SubtitleBar {
    static constexpr int up = 0xB7;                                                // the lines where it stands
    int part, motion, edge, speed, there;                                          // places of its state: motion 1 goes up, 2 goes down, bit 7 begins anew
    int down = 0xDE; bool stays = false; int still = 0xF7; int only_split = 0;                                           // stays: it can only go down
    static std::optional<SubtitleBar> find(const FilmMemory& reach, int at) {
        // Before the film ends it can stop moving: then two lines take turns, each with a routine of its own.
        if (film_code(reach, at, "a9..f012a9..8dfe40a9..8dff40030613..23..80") && *reach.read(at + 1)) { SubtitleBar bar{}; bar.only_split = at + 4; return bar; }
        if (film_code(reach, at, "a900f012")) at += 0x16;                          // something that is only used at the end
        const bool stays = film_code(reach, at, "a9018d....ad....480a68297f8d....f0313af02e9007a9b78d");
        if (!stays && !film_code(reach, at, "a9018d....ad....480a68297f8d....f04d3af02e9007a9b78d")) return std::nullopt;
        const int motion = *reach.word(at + 6);
        SubtitleBar bar{*reach.word(at + 3), motion, motion + 1, motion + 2, *reach.word(at + 0x2D), *reach.read(at + 0x29), stays};
        // The line where the picture ends; film 2e changes it in the code.
        for (int i = 0x30; i < 0x80; ++i) if (film_code(reach, at + i, "030613..2300a7f3")) { bar.still = *reach.read(at + i + 3); break; }
        return bar;
    }
    void step(Machine& m) const {
        if (const int at = only_split) {
            m.put(0x40FE, m.get(at + 1)); m.put(0x40FF, m.get(at + 6)); m.video(0, 6); m.video(1, m.get(at + 13)); m.video(2, m.get(at + 15));
            m.put(0x20F3, m.get(0x20F3) | 4); m.video(0, 5); m.video(1, m.get(0x20F3)); return;
        }
        m.put(part, 1);
        const int now = m.get(motion), way = now & 0x7F; const bool anew = now & 0x80; m.put(motion, way);
        const auto split_at = [&](int line) { m.video(0, 6); m.video_word(line); };         // not noted in $F7: that belongs to whoever was interrupted
        if (way == 1 && !stays) {
            const int line = anew ? down : m.get(edge) - m.get(speed); m.put(edge, line);
            if (!anew && line <= up) { m.put(motion, 0); split_at(still); } else split_at(line + 0x40);
        } else if (way > 1) {
            const int line = anew ? up : (m.get(edge) + m.get(speed)) & 0xFF; m.put(edge, line);
            if (!anew && line >= down) { m.put(there, 0); m.put(motion, 0); return; }
            split_at(line + 0x40);
        } else split_at(still);
        m.put(0x20F3, m.get(0x20F3) | 4); m.video(0, 5); m.video(1, m.get(0x20F3));          // the interrupt is wanted
    }
};
// What the film's routine does around the subtitles: it begins with a call to the film's
// own part, moves the bar, and can give the line interrupt back to the console.
struct SubtitleCaller { int own = 0, bar = 0, step = 0, shift = 0; bool can_rest = false; int gives_back = 0; };
inline std::optional<SubtitleCaller> subtitle_caller(const FilmMemory& reach, int at) {
    SubtitleCaller c; const auto is = [&](std::string_view pattern) { return film_code(reach, at, pattern); };
    if (!is("20....")) return std::nullopt;
    c.own = *reach.word(at + 1); at += 3;
    if (is("a9..f0069c....20....a9..f011ad....f00c1f44099c....20....ee")) { c.shift = at; at += 31; }      // film 2e: the picture becomes smaller, and larger again
    if (is("a900f0069c....20....")) at += 10;
    if (is("a900f011ad....f00c")) at += 21;
    if (is("ad....f00320....")) { c.bar = *reach.word(at + 6); at += 8; }
    else if (is("ad....f006ef2e0320....")) { c.can_rest = true; c.bar = *reach.word(at + 9); at += 11; }
    else if (is("ad....f0068f2e0320....")) { c.bar = *reach.word(at + 9); at += 11; }
    if (is("a9..f00da9..8d....a9..8d....9c....")) { if (*reach.read(at + 1)) c.gives_back = at; at += 17; }
    else if (is("a900f0")) at += 4 + *reach.read(at + 3);
    if (is("9c....20....a900f0")) at += 10 + *reach.read(at + 9);
    if (!is("20....60")) return std::nullopt;
    c.step = *reach.word(at + 1);
    return c;
}
// Film 2e makes its picture 32 lines smaller for a while and moves the subtitles along.
// Its script puts in what is to be done, and the code changes numbers in itself: the
// lines where the picture ends and where the letters begin and end.
struct SubtitleShift {
    Machine& m; const FilmMemory& reach; SubtitleState& s;
    void now(int at) {                                                             // at: two switches, each with the routine it is for
        if (m.get(at + 1)) { m.put(at + 1, 0); run(m.word(at + 8)); }
        if (m.get(at + 11) && m.get(m.word(at + 15)) && m.get(0x2044) & 2) { m.put(at + 11, 0); run(m.word(at + 26)); m.put(at + 1, m.get(at + 1) + 1); }
    }
private:
    void run(int at) {
        if (film_code(reach, at, "a9..8d....a9..20....20....")) { s.bottom = std::uint8_t(m.get(at + 1)); letters(std::int8_t(m.get(at + 6))); at += 13; }
        for (; film_code(reach, at, "ad....1869..8d....ad....69..8d...."); at += 17) {
            const int low = m.word(at + 1), high = m.word(at + 10), line = (m.get(low) | m.get(high) << 8) + (m.get(at + 5) | m.get(at + 13) << 8);
            m.put(low, line); m.put(high, line >> 8); m.spend(45);
        }
        if (film_code(reach, at, "a9..8d....60")) m.put(m.word(at + 3), m.get(at + 1));       // the bar is there at once
    }
    void letters(int down) {                                                       // those that are shown now
        const int count = s.list_bytes / 8; if (!count) return;
        for (int i = 0; i < count; ++i) { const int at = int(s.list) + i * 8, y = m.word(at) + down; m.word(at, y); }
        if (s.busy) return;
        m.video(0, 0); m.video_word(0x7F00); m.video(0, 2); for (int i = 0; i < count * 8; ++i) m.video(1 + (i & 1), m.get(int(s.list) + i));
        m.video(0, 0x13); m.video_word(0x7F00); m.spend(unsigned(count) * 190);
    }
};
// Everything after the film's own part. `after`: where that comes back to.
inline bool film_subtitles_frame(Machine& m, const FilmSubtitles& film, const SubtitleCaller& caller) {
    auto* ram = m.bus.bytes->data(); auto state = subtitle_state(ram, film); const Ram view{ram, m.bus.bytes->size()}; const auto reach = film_memory(view, 0x69);
    std::optional<SubtitleBar> bar;
    if (caller.bar && m.get(film.state + 8) && !(caller.can_rest && m.get(0x202E) & 0x40)) { bar = SubtitleBar::find(reach, caller.bar); if (!bar) return false; }
    SubtitleHost host{m, ram, ram + memory::stats(std::uint32_t(0xE987 + film.moved))}; Subtitles subtitles(state, host);
    if (!subtitles.can_step()) return false;
    const bool idle = !state.running;
    if (caller.shift) { SubtitleShift{m, reach, state}.now(caller.shift); if (bar) bar = SubtitleBar::find(reach, caller.bar); else if (caller.bar && m.get(film.state + 8)) bar = SubtitleBar::find(reach, caller.bar); }
    if (bar) bar->step(m);
    if (const int at = caller.gives_back) { m.put(m.word(at + 7), m.get(at + 5)); m.put(m.word(at + 12), m.get(at + 10)); m.put(m.word(at + 15), 0); }
    const auto work = subtitles.step();
    constexpr unsigned times[] = {300, 400, 2190, 2410, 700, 2660, 1700, 1400};
    m.spend(idle ? 90 : times[int(work)] + host.cycles);
    return true;
}
inline bool film_subtitles_step(Machine m) {
    const auto* film = std::find_if(std::begin(film_subtitles), std::end(film_subtitles), [&](const auto& f) { return f.hook == m.cpu.pc; });
    if (film == std::end(film_subtitles) || m.get(0x2021) != 0x68) return false;
    auto* ram = m.bus.bytes->data(); const Ram view{ram, m.bus.bytes->size()};
    const int entry = m.get(m.cpu.pc + 11) | m.get(m.cpu.pc + 12) << 8;
    const auto reach = film_memory(view, 0x69); const auto caller = subtitle_caller(reach, entry); if (!caller) return false;
    // Some films also begin their line effects here, if they have any.
    const bool nothing = reach.read(caller->own) == std::optional<std::uint8_t>(0x60), lines = film_code(reach, caller->own, "648e648f7f2e0973........00..772e030613402300");
    const auto e000 = m.cpu.mpr[7];
    if (!nothing && !lines) {                                                       // film 2a has more to do there: comes back to film_subtitles_go_on
        m.cpu.mpr[7] = 0x87; const auto returns = [&](int at) { pce::push(m.bus, m.cpu, std::uint8_t((at - 1) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(at - 1)); };
        const int hook = m.cpu.pc; pce::push(m.bus, m.cpu, e000); returns(hook + 13); returns(entry + 3); m.cpu.pc = std::uint16_t(caller->own); m.spend(45);
        return true;
    }
    // It works with the console's memory where the film has it, and with $e000 mapped.
    m.cpu.mpr[7] = 0x87;
    { auto state = subtitle_state(ram, *film); SubtitleHost host{m, ram, nullptr}; if (!Subtitles(state, host).can_step()) { m.cpu.mpr[7] = e000; return false; } }
    if (caller->bar && m.get(film->state + 8) && !(caller->can_rest && m.get(0x202E) & 0x40) && !SubtitleBar::find(reach, caller->bar)) { m.cpu.mpr[7] = e000; return false; }
    if (lines) {                                                                    // the new list, if there is one, and the first line it is for
        m.put(0x208E, 0); m.put(0x208F, 0); const int effects = m.get(0x202E), list = caller->own + 7;
        if (effects & 0x80) {
            const int from = m.word(list + 1), to = m.word(list + 3), size = m.word(list + 5);
            for (int i = 0; i < size; ++i) m.put(to + i, m.get(from + i));
            m.put(0x202E, effects & 0x7F); m.spend(20 + 6 * unsigned(size));
        }
        m.video(0, 6); m.video_word(0x40);
    }
    film_subtitles_frame(m, *film, *caller);
    m.cpu.mpr[7] = e000; m.go_back();
    return true;
}
// Behind the call to the film's own part.
inline bool film_subtitles_go_on(Machine m) {
    const Ram view{m.bus.bytes->data(), m.bus.bytes->size()}; const auto reach = film_memory(view, 0x69); const int entry = m.cpu.pc - 3;
    const auto* film = std::find_if(std::begin(film_subtitles), std::end(film_subtitles), [&](const auto& f) { return film_code(reach, f.hook, "438048a91f186521538020") && reach.word(f.hook + 11) == std::optional(entry); });
    const auto caller = subtitle_caller(reach, entry);
    if (film == std::end(film_subtitles) || !caller || !film_subtitles_frame(m, *film, *caller)) return false;
    m.go_back(); return true;
}
// Once a frame, before the figures: takes last frame's sprites away and shows the subtitles.
inline bool film_subtitles_show(Machine m) {
    const int routine = m.word(m.cpu.pc + 1), changed = m.get(m.cpu.pc + 7); auto* ram = m.bus.bytes->data(); const Ram view{ram, m.bus.bytes->size()};
    const auto reach = film_memory(view, 0x69);
    const auto film = std::find_if(std::begin(film_subtitles), std::end(film_subtitles), [&](const auto& f) { return f.sprites == routine && f.changed == changed && film_code(reach, f.hook, "438048a91f1865215380"); });
    if (film == std::end(film_subtitles) || !film_code(reach, routine, "a9..f00160a9ff8d....20db43ad")) return false;
    if (m.get(routine + 1)) { m.cpu.pc += 3; m.spend(20); return true; }            // the film does without for now
    auto state = subtitle_state(ram, *film);
    const int table = m.get(0x43DC) | m.get(0x43E1) << 8;                           // the chip's list of sprites; some films move it
    m.word(0x2214, table); m.put(0x2216, 0); m.video(0, 0); m.video_word(table); m.put(0x20F7, 2); m.video(0, 2);
    for (int i = 0; i < 256; ++i) m.video_word(0);
    SubtitleHost host{m, ram, nullptr}; Subtitles subtitles(state, host); unsigned shown = 0;
    subtitles.sprites([&](int at) {
        for (int i = 0; i < 8; ++i) m.put(0x2217 + i, m.get(at + i));
        if (const int count = m.get(0x2216); count < 64) { m.video(0, 0); m.video_word(table + count * 4); m.video(0, 2); for (int i = 0; i < 4; ++i) m.video_word(m.word(at + i * 2)); m.put(0x2216, count + 1); ++shown; }
    });
    state.busy = 0; m.cpu.pc += 3; m.spend(2850 + 423 * shown);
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
    m.cpu.y = std::uint8_t(m.cpu.y + 6); m.spend(sprite ? 575 : 100);
    return true;
}

} // namespace routines

namespace detail {
template <std::size_t most> struct FilmTable {
    std::array<Routine, most> all{}; std::size_t count = 0;
    constexpr void add(const char* name, int address, std::array<std::uint8_t, 8> code, decltype(Routine::run) run, std::uint8_t bank = memory::film_bank) {
        for (std::size_t i = 0; i < count; ++i) if (all[i].address == address && all[i].run == run && std::equal(code.begin(), code.end(), all[i].code)) return;    // the same in another arrangement
        Routine r{name, bank, std::uint16_t(address), {}, run};
        for (int i = 0; i < 8; ++i) r.code[i] = code[std::size_t(i)];
        all[count++] = r;
    }
};
constexpr auto film_routines() {
    FilmTable<120> t; using namespace routines;
    t.add("film: take picture memory", 0x4257, {0xDA,0x5A,0x8D,0xD8,0x2A,0xA9,0x10,0x82}, film_take_memory);
    t.add("film: take picture memory", 0x4257, {0xDA,0x5A,0x8D,0xD8,0x2A,0xA9,0x08,0x82}, film_take_memory);     // the lowest block is part of the code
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
    for (const auto& f : film_mouths) {
        const std::uint8_t low = std::uint8_t(f.flags), high = std::uint8_t(f.flags >> 8);
        if (f.kind == 2) t.add("film: mouth waits", f.wait, {0xAD,low,high,0xD0,0x03,0x4C,0x2B,0x42}, film_mouth_waits, f.bank);
        else t.add("film: mouth waits", f.wait, {0xBC,0x96,0x28,0xB9,low,high,0xD0,0x03}, film_mouth_waits, f.bank);
    }
    return t;
}
template <std::size_t count> constexpr auto trimmed(const auto& table) { std::array<Routine, count> out{}; for (std::size_t i = 0; i < count; ++i) out[i] = table.all[i]; return out; }
} // namespace detail

// Bank $68 holds other code outside the films: compare the code bytes first and
// look at the other entries with the same address when they differ.
inline constexpr auto film_table = detail::trimmed<detail::film_routines().count>(detail::film_routines());

namespace detail {
struct FilmLiveTable {
    std::array<LiveRoutine, 120> all{}; std::size_t count = 0;
    constexpr void add(const char* name, std::uint8_t bank, int address, std::array<std::uint8_t, 8> code, bool (*run)(Machine), bool anywhere = false) {
        LiveRoutine r{name, bank, std::uint16_t(address), {}, run, anywhere}; for (std::size_t i = 0; i < 8; ++i) r.code[i] = code[i];
        for (std::size_t i = 0; i < count; ++i) if (all[i].address == r.address && all[i].bank == bank && all[i].run == run && std::equal(code.begin(), code.end(), all[i].code)) return;
        all[count++] = r;
    }
};
constexpr auto film_live_routines() {
    FilmLiveTable t; using namespace routines; constexpr auto bank = std::uint8_t(memory::film_bank);
    t.add("film: picture byte", bank, 0x4341, {0xA9,0x00,0xD0,0x31,0x46,0x2D,0x90,0x0C}, film_picture_byte<false>);      // the second byte is a counter
    t.add("film: stored picture byte", bank, 0x450F, {0x5A,0xA9,0x00,0xD0,0x63,0x46,0x37,0x90}, film_picture_byte<true>);
    for (const auto& l : film_layouts) {
        const int moved = l.fades - 0x4A7A;
        t.add("film: sprite", bank, l.figure + 0x15C, {0xB1,0x74,0x18,0x65,0x7C,0x8D,0x1B,0x22}, film_sprite);
        t.add("film: load and draw", bank, l.script, {0xB2,0x8A,0xC9,0xFF,0xF0,0x29,0xAA,0xE6}, film_loading_command);
        t.add("film: fade to black", bank, l.fades, {0x64,0x3C,0xBD,0x16,0x28,0x85,0x3B,0x20}, film_fade_begins<Fade::to_black>);
        t.add("film: fade from black", bank, l.fades - 0x0D, {0x64,0x3C,0xBD,0x16,0x28,0x85,0x3B,0x20}, film_fade_begins<Fade::from_black>);
        t.add("film: fade to white", bank, l.fades + 0x0D, {0xA0,0x07,0x84,0x3B,0xBD,0x16,0x28,0x85}, film_fade_begins<Fade::to_white>);
        t.add("film: fade from white", bank, l.fades + 0x1C, {0xA9,0x07,0x85,0x3B,0xBD,0x16,0x28,0x85}, film_fade_begins<Fade::from_white>);
        t.add("film: fade across", bank, l.fades + 0x2B, {0xBD,0x16,0x28,0x85,0x3B,0x9C,0x62,0xE2}, film_fade_begins<Fade::across>);
        t.add("film: faded palette", bank, l.fades + 0xAF, {0xA6,0x14,0xBD,0x41,0xE2,0xF0,0x19,0xC2}, film_fade_palette<false>);
        t.add("film: mixed palette", bank, l.fades + 0x48, {0xA5,0x18,0x85,0x12,0xA5,0x19,0x85,0x13}, film_fade_palette<true>);
        t.add("film: copied palette", bank, l.fades + 0x31A, {0xBD,0x41,0xE2,0xF0,0x0A,0xC2,0xB1,0x10}, film_copy_palette);
        t.add("film: tile", bank, 0x46DA + moved, {0xA0,0x04,0x20,0x41,0x43,0x8D,0x02,0x00}, film_picture_piece<true>);
        t.add("film: figure piece", bank, 0x475F + moved, {0xA0,0x10,0x20,0x41,0x43,0x8D,0x02,0x00}, film_picture_piece<false>);
        t.add("film: background", bank, 0x4849 + moved, {0x20,0x41,0x43,0x18,0x65,0x12,0x85,0x12}, film_background_row<false>);
        t.add("film: stored background", bank, 0x48E2 + moved, {0x20,0x0F,0x45,0x18,0x65,0x12,0x85,0x12}, film_background_row<true>);
        t.add("film: palette", bank, 0x4E31 + moved, {0xC2,0xB1,0x10,0x91,0x12,0xC8,0xC0,0x20}, film_palette_row<false>);
        t.add("film: stored palette", bank, 0x4DFB + moved, {0xC2,0x20,0xDF,0x44,0x91,0x12,0xC8,0xC0}, film_palette_row<true>);
        t.add("film: clear everything", bank, 0x47D0 + moved, {0x23,0x00,0xA5,0x10,0xD0,0x02,0xC6,0x11}, film_clear<false>);
        t.add("film: clear background", bank, 0x4949 + moved, {0x23,0x07,0xA5,0x00,0xD0,0x02,0xC6,0x01}, film_clear<true>);
    }
    for (const auto& f : film_mouths) {
        t.add("film: mouth", f.bank, f.start, {0xBD,0xF6,0x26,0x85,0x1E,0xBD,0x16,0x27}, film_mouth);
        t.add("film: copy a row", f.bank, f.row, {0x20,0x1E,0x3B,0x2C,0x78,0xE0,0xA6,0x11}, film_copy_row);
    }
    for (const auto& f : film_subtitles) {
        t.add("film: subtitles", 0x69, f.hook, {0x43,0x80,0x48,0xA9,0x1F,0x18,0x65,0x21}, film_subtitles_step, true);      // from the frame interrupt
        t.add("film: show subtitles", bank, 0x4065, {0x20,std::uint8_t(f.sprites),std::uint8_t(f.sprites >> 8),0x20,0x90,0x41,0x20,f.changed}, film_subtitles_show);
    }
    return t;
}
template <std::size_t count> constexpr auto trimmed_live(const auto& table) { std::array<LiveRoutine, count> out{}; for (std::size_t i = 0; i < count; ++i) out[i] = table.all[i]; return out; }
} // namespace detail
inline constexpr auto film_live_table = detail::trimmed_live<detail::film_live_routines().count>(detail::film_live_routines());

} // namespace ed
