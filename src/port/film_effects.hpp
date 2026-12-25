// What films do that the common player (film_routines.hpp) has no part in:
// drawing the shapes of a figure, and the effects of single films. Most of those
// move every line of the picture on its own: a list tells the line interrupt
// where the picture goes on.
#pragma once
#include "film_routines.hpp"
#include "minigame_routines.hpp"

namespace ed::glue::films {

using minigame::rest; using minigame::task_now;

// A figure is one shape, or several with places of their own. The parts of a
// shape are drawn by "film: sprite".
inline bool draw_figure(Machine m) {
    const int base = m.cpu.pc, look = m.get(m.word(0x207E)); int at = m.word(0x207E) + 1;
    if (!routines::film_layout({m.bus.bytes->data(), m.bus.bytes->size()})) return false;
    m.put(0x207B, look);
    const bool single = look & 1; const int x = m.word(0x2081), y = m.word(0x2084);
    for (;;) {
        const int shape = m.word(at); at += 2; m.word(0x2074, shape); m.spend(60);
        if (!single && !shape) { m.go_back(); return true; }
        m.word(0x2076, x + (single ? 0 : m.word(at))); m.word(0x2078, y + (single ? 0 : m.word(at + 2))); at += single ? 0 : 4;
        if (!single) { pce::push(m.bus, m.cpu, std::uint8_t(at - m.word(0x207E))); call(m, base + 0x5C, base + 0x59); }
        const int bottom = m.cpu.sp + 2; m.cpu.y = 0;
        while (m.cpu.sp != std::uint8_t(bottom)) if (!routines::film_sprite(m)) { m.cpu.pc = std::uint16_t(base + 0x5C); return true; }      // the original goes on
        if (single) return true;
        pce::pop(m.bus, m.cpu);
    }
}

enum : int { effect_on = 0xE686, list = 0x2DDD, own_first = 0x2716, own_second = 0x2736 };
inline int roll(Machine& m) { Random r{m.get(0x2249), m.get(0x224A), m.get(0x224B)}; const int n = r.byte(); m.put(0x2249, r.low); m.put(0x224A, r.high); return n; }

// Film 23: stripes of 32 lines, each pushed sideways by another step of a wave, move up.
inline bool wave(Machine m) {
    if (!m.get(effect_on)) { m.cpu.pc = 0x7424; return true; }
    const int task = m.get(task_now); int phase = m.get(own_first + task), to = list;
    for (int line = m.get(own_second + task);; line += 32) {
        m.put(to++, m.get(0x7382 + phase)); m.put(to++, 0);
        if (line > 0xFF) break;
        m.put(to++, line); phase = (phase + 1) % 14;
    }
    m.put(to, 0xFF);
    int first = m.get(own_second + task) - 1;
    if (first == 4) { first = 0x24; m.put(own_first + task, (m.get(own_first + task) + 1) % 14); }
    m.put(own_second + task, first); m.spend(500);
    return rest(m, 0x7416);
}
// Film 23: the picture is stretched from the middle; the step, in 1/256 lines, is at $00.
inline bool stretch(Machine m) {
    const int step = m.word(0x2000); int at = 0x7F00;
    for (int line = 0x7F; line >= 0; --line) { if (at > 0xFF) { at -= step; if (at < 0) at &= 0xFF; } m.put(list + line, at >> 8); }
    at = 0x7F00;
    for (int line = 0x7F; line < 0x100; ++line) { if (at > 0xFF) { at += step; if (at > 0xFFFF) at &= 0xFF; } m.put(list + line, at >> 8); }
    m.cpu.y = 0; m.spend(6000); m.go_back();
    return true;
}
// Film 23: parts of the picture tremble.
inline bool tremble(Machine m) {
    if (!m.get(effect_on)) { m.cpu.pc = 0x757D; return true; }
    const int line = 0x96 + (roll(m) & 7);
    const std::uint8_t lines[] = {0xDB, 0, std::uint8_t(line), 0, 0, std::uint8_t(line + 3), 0x92, 0, 0xFF};
    for (int i = 0; i < 9; ++i) m.put(list + i, lines[i]);
    m.cpu.pc = 0x756B; m.spend(150);
    return true;
}
// Film 2a: blinds. In every 32 lines the picture shows fewer and fewer of its own; the last one fills the rest.
inline bool blinds(Machine m) {
    const int open = m.get(own_first + m.cpu.x); int line = 0, held = 0;
    if (!open || open > 31) return false;
    while (line < 0xDF) {
        for (int i = 0; i < 32; ++i, ++line) { if (i <= open) held = line; m.put(0x2EDD + line, held); m.put(0x2FDD + line, 0); }
    }
    m.cpu.x = std::uint8_t(line); m.cpu.pc = 0x6AEB; m.spend(6000);
    return true;
}

// Film 49: where the sound's data is. The code lies across two banks, so it has a fixed place here.
inline bool sound_banks_49(Machine m) {
    const int bank = m.get(0x2021) + m.get(m.cpu.pc + 1); m.put(0x20F8, bank); m.put(0x20F9, bank + 1); m.result(3);
    const int from = m.cpu.pc + 12, to = m.word(from + 1); call(m, to, from + 3); m.spend(40); return true;
}

namespace detail {
constexpr auto figures() {
    std::array<LiveRoutine, std::size(film_layouts)> all{}; std::size_t n = 0;
    for (const auto& l : film_layouts) all[n++] = {"film: shapes", 0x68, std::uint16_t(l.figure + 0x100), {0xA0,0x01,0xB2,0x7E,0x85,0x7B,0x89,0x01}, draw_figure};
    return all;
}
}
inline constexpr auto figure_table = detail::figures();
inline constexpr auto effect_table = std::to_array<LiveRoutine>({
    {"film 23: wave",    0x69, 0x739A, {0xAD,0x86,0xE6,0xD0,0x03,0x4C,0x24,0x74}, wave},
    {"film 23: stretch", 0x69, 0x74D3, {0xA9,0x00,0x85,0x02,0xA9,0x7F,0x85,0x03}, stretch},
    {"film 23: tremble", 0x69, 0x7524, {0xAD,0x86,0xE6,0xD0,0x03,0x4C,0x7D,0x75}, tremble},
    {"film 49: sound's banks", 0x68, 0x5FFC, {0xA9,0x15,0x18,0x65,0x21,0x85,0xF8,0x1A}, sound_banks_49},
    {"film 2a: blinds",  0x69, 0x6AA0, {0xBD,0x16,0x27,0x85,0x0E,0xBD,0x36,0x27}, blinds},
});

} // namespace ed::glue::films
