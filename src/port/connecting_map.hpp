// The map screen (6C:721c): a window that shows the area as large dots, one for
// each square, and scrolls. connecting_routines.hpp explains how these pieces work.
#pragma once
#include "connecting_story.hpp"

namespace ed::links {

namespace map_window {
enum : int { from_x = 0x2046, from_y = 0x2048, back_x = 0x2F4B, back_y = 0x2F4D, last_x = 0x71F2, last_y = 0x71F4, columns = 0x71F6, rows = 0x71F7, wide = 0x71F8, high = 0x71F9,
    blinks = 0x721A, colours = 0x721B, colours_in_place = 0x743B, scrolls = 0x7284, arrow_set = 0x72A4, arrows_go = 0x76DD };

using letters::Desk;
inline constexpr unsigned dot_time = 57000;   // for a tile of 64 squares, as the original needed: it sets how fast one scrolls

// Left, right and so on: may the window go there? Up and left end at the first square, down and right at the last.
struct Step { int value; bool stops; };
inline Step back(Core& m, int from, int first, int by) { const int value = (m.word(from) + by) & 0xFFFF; return {value, ((value - m.word(first)) & 0x8000) != 0}; }
inline Step on(Core& m, int value, int last, int size) { return {value, ((value - 1 + m.get(size) - m.word(last)) & 0x8000) == 0}; }
inline Step way(Core& m, int which) {                               // 0 right, 1 down, 2 left, 3 up
    switch (which) {
    case 0: return on(m, (m.word(from_x) + 8) & 0xFFFF, last_x, wide);
    case 1: return on(m, (m.word(from_y) + 8) & 0xFFFF, last_y, high);
    case 2: return back(m, from_x, 0x2F53, -8);
    default: return back(m, from_y, 0x2F57, -8);
    }
}

// A row or a column of the window. The map is in memory in blocks of 16 by 16 squares;
// only four times four of them fit, so they are read as needed.
template <bool Column> bool strip(Core& m) {
    const int which = m.cpu.a, count = m.get(Column ? rows : columns), left = m.word(from_x) + (Column ? which * 8 : 0), top = m.word(from_y) + (Column ? 0 : which * 8);
    auto ram = directions::game(m); if (!directions::map_in_order(ram)) return false;
    const auto read_block = [&](int x, int y) {
        m.put(0x2050, x >> 4); m.put(0x2051, y >> 4); here(m, is_block_there); if (m.cpu.p & pce::C) return;
        const auto list = ram.subspan(memory::in_code(0x69, 0x620B), 16); while (std::any_of(list.begin(), list.end(), [](auto b) { return b & 0x80; })) directions::unpack_squares(ram, 1);
    };
    Desk desk(m.bus); const int bank = m.get(0x2042) << 13, look = m.get(colours_in_place) << 8;
    for (int i = 0; i < count; ++i) {
        const int x0 = left + (Column ? 0 : i * 8), y0 = top + (Column ? i * 8 : 0); Tile tile{};
        for (int corner = 0; corner < 4; ++corner) read_block(x0 + (corner & 1 ? 7 : 0), y0 + (corner & 2 ? 7 : 0));
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            const int dot = (m.ram(std::uint32_t(bank | (map_tile(m, x0 + x, y0 + y) & 0x1FFF) | 0x1000)) >> 4) + 1, bit = 7 - x;
            tile[std::size_t(y)] |= std::uint16_t((dot & 1) << bit | (dot >> 1 & 1) << (bit + 8)); tile[std::size_t(y + 8)] |= std::uint16_t((dot >> 2 & 1) << bit | (dot >> 3 & 1) << (bit + 8));
        }
        const int number = desk.pool.take(); if (!number) return false;
        desk.set_tile(number, tile); desk.set_place(m.get(0x2077) + 1 + (Column ? which : i), m.get(0x2078) + 1 + (Column ? i : which), std::uint16_t(number | look));
    }
    if (!desk.finish_work(m.bus)) return false;
    m.put(0x2073, Column ? 2 * which + 2 : 2); m.put(0x2074, Column ? 2 : 2 * which + 2); m.cpu.mpr[6] = m.get(0x2042); return m.done(unsigned(count) * dot_time);
}
inline void give_back(Desk& desk, int column, int row) { desk.pool.give_back(desk.place(column, row) & 0xFFF); }
// The picture moves by one, and what falls out is given back.
template <bool Column, int By> bool moves(Desk& desk) {
    const auto w = desk.window(); const int across = Column ? w.height - 2 : w.width, along = (Column ? w.width : w.height) - 2, first = Column ? 1 : 0;
    const auto place = [&](int a, int b) { return std::pair{w.left + (Column ? a : b), w.top + (Column ? b : a)}; };
    for (int i = across - 1; i >= 0; --i) { const auto [x, y] = place(By < 0 ? 1 : along, first + i); give_back(desk, x, y); }
    for (int n = 1; n < along; ++n) {
        const int from = By < 0 ? n + 1 : along - n;
        for (int i = 0; i < across; ++i) { const auto [x, y] = place(from, first + i); const auto [u, v] = place(from + By, first + i); desk.set_place(u, v, desk.place(x, y)); }
    }
    return true;
}
} // namespace map_window

// @6c:737e map: a row
inline bool map_row(Core& m) { return map_window::strip<false>(m); }
// @6c:73b3 map: a column
inline bool map_column(Core& m) { return map_window::strip<true>(m); }
// @6c:7372 map: all rows
inline bool map_all(Core& m) { m.push(0); m.cpu.a = 0; return short_call(m, 0x7374, 0x737E); }
// @6c:7376 map: next row
inline bool map_next_row(Core& m) { const int row = m.pop() + 1; m.cpu.a = std::uint8_t(row); if (row >= m.get(map_window::rows)) return m.done(20); m.push(row); return short_call(m, 0x7374, 0x737E); }

// @6c:721c map, to look at
inline bool map_to_look(Core& m) { m.put(map_window::scrolls, 0); return call(m, 0x7226, 0x4B16); }
// @6c:7221 map, to scroll
inline bool map_to_scroll(Core& m) { m.put(map_window::scrolls, 1); return call(m, 0x7226, 0x4B16); }
// @6c:722c map will answer
inline bool map_answers(Core& m) { return m.jump(0x4B61, 4); }
// @6c:722f map: colours
inline bool map_colours(Core& m) { for (int i = 0; i < 4; ++i) m.put(map_window::back_x + i, m.get(map_window::from_x + i)); return call(m, 0x7243, 0x75B1, 40); }
// @6c:7246 map: size
inline bool map_size(Core& m) { return call(m, 0x7246, 0x7465); }
// @6c:7249 map: window
inline bool map_opens(Core& m) { return call(m, 0x7249, 0x4978); }
// @6c:724c map: where it starts
inline bool map_start(Core& m) { return call(m, 0x724C, 0x74CF); }
// @6c:724f map: drawn
inline bool map_drawn(Core& m) { return call(m, 0x724F, 0x7372); }
// @6c:7252 map: where one is
inline bool map_here(Core& m) { return call(m, 0x7252, 0x760D); }
// @6c:7255 map: arrows
inline bool map_arrows(Core& m) { if (!m.get(map_window::scrolls)) return rest(m, 0x7280); m.cpu.a = 0x0A; m.cpu.x = 0x39; return other_bank(m, 0x725E, 0x6E); }
// @6c:7264 map: arrows, wait
inline bool map_arrows_wait(Core& m) { return rest(m, 0x7264); }
// @6c:7267 map: arrows, pictures are there
inline bool map_arrows_there(Core& m) { if (!answer_here(m)) return rest(m, 0x7264); return other_bank(m, 0x726C, 0x6E); }
inline bool map_arrow(Core& m, int which) { m.cpu.y = m.get(0x2BEC); m.put(map_window::arrow_set, m.cpu.y); m.cpu.a = std::uint8_t(which); return call(m, 0x727A, 0x76AE); }
// @6c:7272 map: four arrows
inline bool map_four_arrows(Core& m) { return map_arrow(m, 3); }
// @6c:727d map: next arrow  ~7
inline bool map_next_arrow(Core& m) { return m.cpu.a ? map_arrow(m, m.cpu.a - 1) : rest(m, 0x7280); }
// @6c:7283 map: a picture later  ~1
inline bool map_later(Core& m) { return m.get(map_window::scrolls) ? call(m, 0x7287, 0x72EB) : call(m, 0x728A, 0x768E); }
// @6c:728a map: blinks
inline bool map_blinks(Core& m) { return call(m, 0x728A, 0x768E); }
// @6c:728d map: buttons
inline bool map_buttons(Core& m) { if (!(m.get(0x222D) & 3)) return rest(m, 0x7280); m.put(map_window::arrows_go, 1); return call(m, 0x7298, 0x768B); }
// @6c:729b map closes: window
inline bool map_closes(Core& m) { return call(m, 0x729B, 0x4990); }
// @6c:729e map closes: arrows  ~6
inline bool map_closes_arrows(Core& m) { if (!m.get(map_window::scrolls)) { m.cpu.a = m.get(map_window::colours); return call(m, 0x72B1, 0x58BA); } m.cpu.x = m.get(map_window::arrow_set); m.put(0x2BEC, m.cpu.x); return call(m, 0x72A8, 0x4C72); }
// @6c:72ab map closes: figures
inline bool map_closes_figures(Core& m) { return call(m, 0x72AB, 0x5E13); }
// @6c:72ae map closes: colours
inline bool map_closes_colours(Core& m) { m.cpu.a = m.get(map_window::colours); return call(m, 0x72B1, 0x58BA); }
// @6c:72b4 map closes: back to where one is
inline bool map_closes_place(Core& m) { for (int i = 0; i < 4; ++i) { const int now_ = m.get(map_window::from_x + i); m.put(map_window::from_x + i, m.get(map_window::back_x + i)); m.put(map_window::back_x + i, now_); } m.spend(70); return other_bank(m, 0x72B6, 0x69); }
// @6c:72bc map closes: wait
inline bool map_closes_wait(Core& m) { return rest(m, 0x72BC); }
// @6c:72bf map is closed
inline bool map_is_closed(Core& m) { return m.jump(0x4B6C, 4); }

// The window goes on by eight squares: first the mark for where one is, then the picture, then what is new.
// @6c:72eb map: scroll
inline bool map_scroll(Core& m) {
    using namespace map_window; const int held = m.get(at::buttons), which = held & 0x10 ? 3 : held & 0x40 ? 1 : held & 0x20 ? 0 : held & 0x80 ? 2 : -1; m.cpu.a = std::uint8_t(held);
    if (which < 0) return m.done(40); const auto step = way(m, which); m.spend(110); if (step.stops) return m.done(12);
    m.word(which & 1 ? from_y : from_x, step.value); static constexpr int then[] = {0x7357, 0x7324, 0x733F, 0x730C}; m.come_back_to(then[which]); return m.jump(0x7612, 14);
}
// @6c:730c map up: picture
inline bool map_up(Core& m) { return other_bank(m, 0x730C, 0x6C); }
// @6c:7312 map up: new row
inline bool map_up_row(Core& m) { m.cpu.a = 0; return call(m, 0x7313, 0x737E); }
// @6c:7324 map down: picture
inline bool map_down(Core& m) { return other_bank(m, 0x7324, 0x6C); }
// @6c:732a map down: new row
inline bool map_down_row(Core& m) { m.cpu.a = std::uint8_t(m.get(map_window::rows) - 1); return call(m, 0x732E, 0x737E); }
// @6c:733f map left: picture
inline bool map_left(Core& m) { return other_bank(m, 0x733F, 0x6C); }
// @6c:7345 map left: new column
inline bool map_left_column(Core& m) { m.cpu.a = 0; return call(m, 0x7346, 0x73B3); }
// @6c:7357 map right: picture
inline bool map_right(Core& m) { return other_bank(m, 0x7357, 0x6C); }
// @6c:735d map right: new column
inline bool map_right_column(Core& m) { m.cpu.a = std::uint8_t(m.get(map_window::columns) - 1); return call(m, 0x7361, 0x73B3); }
// @6c:7316 map went up
// @6c:7331 map went down
// @6c:7349 map went left
// @6c:7364 map went right
// @6c:77c1 arrow has its place
inline bool map_went(Core& m) { return m.done(7); }
// @6c:6700 map picture up
inline bool map_picture_up(Core& m) { return letters::at_the_desk<map_window::moves<false, -1>>(m); }
// @6c:672c map picture down
inline bool map_picture_down(Core& m) { return letters::at_the_desk<map_window::moves<false, 1>>(m); }
// @6c:6755 map picture left
inline bool map_picture_left(Core& m) { return letters::at_the_desk<map_window::moves<true, -1>>(m); }
// @6c:6783 map picture right
inline bool map_picture_right(Core& m) { return letters::at_the_desk<map_window::moves<true, 1>>(m); }

// @6c:75b1 map's colours
inline bool map_own_colours(Core& m) { m.cpu.a = 1; return call(m, 0x75B3, 0x57F0); }
// @6c:75b6 map's colours: of this area
inline bool map_area_colours(Core& m) { m.put(map_window::colours, m.cpu.a); m.put(map_window::colours_in_place, m.cpu.a << 4); m.cpu.a = m.get(0x2FDF); return call(m, 0x75C3, 0x47FE, 35); }
// @6c:75c6 map's colours: shown
inline bool map_colours_shown(Core& m) {
    const int list = m.word(0x2010), from = list + (m.get(list) - 1) * 18 + 1; m.cpu.a = m.get(map_window::colours); here(m, [](Core& c) { kernel::find_colours(c); }); const int to = m.word(0x2012);
    for (int half = 0; half < 2; ++half) { const int high = m.get(from + 9 * half); for (int i = 0; i < 8; ++i) { m.put(to + 16 * half + 2 * i, m.get(from + 9 * half + 1 + i)); m.put(to + 16 * half + 2 * i + 1, high >> (7 - i) & 1); } }
    m.word(0x2010, from + 18); m.word(0x2012, to + 32); m.put(at::colours_waiting, 2); m.cpu.a = 2; return m.done(1100);
}
// @6c:7465 map's size
inline bool map_its_size(Core& m) {
    using namespace map_window; m.word(last_x, m.word(0x2F51) + 32); m.word(last_y, m.word(0x2F55) + 30);
    const auto dots = [&](int last, int first) { const int size = (m.word(last) - m.word(first)) & 0xFFFF; return size > 0xFF ? 16 : std::min(size >> 3, 16); };
    const int w = dots(last_x, 0x2F53), h = dots(last_y, 0x2F57); m.put(columns, w); m.put(0x73A0, 2 * w); m.put(wide, 8 * w); m.put(0x2079, w + 2); m.put(0x2077, (32 - w - 2) >> 1);
    m.put(rows, h); m.put(0x73D5, 2 * h); m.put(high, 8 * h); m.put(0x207A, h + 2); m.put(0x2078, (30 - h - 2) >> 1); m.cpu.a = m.get(0x2078); return m.done(300);
}
// @6c:74cf map's start
inline bool map_its_start(Core& m) {
    using namespace map_window;
    const auto start = [&](int from, int first, int last, int size, int seen) {
        const auto left = back(m, from, first, -((m.get(size) - seen & 0xFF) >> 1)); const auto here_ = on(m, left.stops ? m.word(first) : left.value, last, size);
        m.word(from, here_.stops ? m.word(last) - m.get(size) : here_.value);
    };
    start(from_x, 0x2F53, last_x, wide, 32); start(from_y, 0x2F57, last_y, high, 30); return m.done(420);
}
// @6c:760d mark for where one is
inline bool map_mark(Core& m) { m.cpu.a = 2; return call(m, 0x760F, 0x4ABF); }
// @6c:7612 mark for where one is: its place
inline bool map_mark_place(Core& m) {
    using namespace map_window; m.put(blinks, 0); m.cpu.x = std::uint8_t(now(m)); const int figure = m.get(at::task_figure + m.cpu.x); m.cpu.y = std::uint8_t(figure);
    const auto put = [&](int to, int corner, int own, int from, int count, int size) {
        const int away = (m.word(own) - m.word(from)) & 0xFFFF; int dot = away & 0x8000 ? 4 : away > 0xFF || (away >> 3) >= m.get(count) ? m.get(size) * 8 - 4 : away + 8; m.put(to + figure, m.get(corner) * 8 + dot);
    };
    put(0x2D01, 0x2077, 0x2068, from_x, columns, 0x2079); put(0x2D41, 0x2078, 0x206A, from_y, rows, 0x207A); return m.done(230);
}
// @6c:768b mark goes
inline bool map_mark_goes(Core& m) { return m.jump(0x4AC6, 4); }
// @6c:768e mark blinks
inline bool map_mark_blinks(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.cpu.y = m.get(at::task_figure + m.cpu.x); m.add(map_window::blinks, 1); m.bits(0x2CC1 + m.cpu.y, 1, m.get(map_window::blinks) & 0x10); return m.done(45); }

// @6c:76ae arrow at an edge
inline bool arrow_at_edge(Core& m) { m.push(m.cpu.a); m.push(m.cpu.y); return call(m, 0x76B0, 0x4B16); }
// @6c:76b6 arrow at an edge: which
inline bool arrow_which(Core& m) { m.put(0x279E + m.cpu.x, m.pop()); m.cpu.a = m.pop(); m.put(0x2778 + m.cpu.x, m.cpu.a); m.put(map_window::arrows_go, 0); m.cpu.nz(m.cpu.a); return m.done(35); }
// @6c:76c2 arrow at an edge: figure
inline bool arrow_its_figure(Core& m) { m.cpu.x = std::uint8_t(now(m)); m.put(0x2BEC, m.get(0x279E + m.cpu.x)); return call(m, 0x76CA, 0x4FAA); }
// @6c:76cd arrow at an edge: place
inline bool arrow_its_place(Core& m) {
    m.cpu.x = std::uint8_t(now(m)); const int which = m.get(0x2778 + m.cpu.x), figure = m.get(at::task_figure + m.cpu.x), width = m.get(0x2079), height = m.get(0x207A); m.put(0x2CA1 + figure, which); m.cpu.y = std::uint8_t(figure);
    int x = m.get(0x2077) * 8, y = m.get(0x2078) * 8, more_x = 0, more_y = 0;
    for (int i = 0; i < 2; ++i) switch (m.get(0x7776 + ((which * 2 + i) & 0xFF))) {                  // to the right or lower edge, or to the middle
        case 0: x += width * 8 & 0xFF; break; case 1: x += (width >> 1) * 8 & 0xFF; break; case 2: y += height * 8 & 0xFF; break; case 3: y += (height >> 1) * 8 & 0xFF; break; default: break;
    }
    more_x = x >> 8; more_y = y >> 8; m.put(0x2D01 + figure, x); m.put(0x2D21 + figure, more_x); m.put(0x2D41 + figure, y); m.put(0x2D61 + figure, more_y); m.spend(230); return rest(m, 0x76D7);
}
// @6c:76da arrow at an edge: is there more that way?  ~3
inline bool arrow_more(Core& m) {
    m.cpu.x = std::uint8_t(now(m)); const int figure = m.get(at::task_figure + m.cpu.x); m.cpu.y = std::uint8_t(figure); m.bits(0x2CC1 + figure, 1, map_window::way(m, m.get(0x2778 + m.cpu.x) & 3).stops); m.spend(140);
    if (!m.get(map_window::arrows_go)) return rest(m, 0x76D7); m.cpu.a = std::uint8_t(figure); return call(m, 0x76E5, 0x5C11);
}
// @6c:76e8 arrow is gone
inline bool arrow_is_gone(Core& m) { return m.jump(0x54E1, 4); }
// A set of pictures that nobody uses any more is given back.
// @68:4c72 set is used once less
inline bool set_once_less(Core& m) { const int users = m.get(0x2BC8 + m.cpu.x) - 1; m.put(0x2BC8 + m.cpu.x, users); if (users & 0xFF) return m.done(18); m.put(0x2BD8 + m.cpu.x, 0xFF); m.put(0x2BEC, m.cpu.x); m.come_back_to(0x4C7E); return call(m, 0x4C82, 0x5E13, 40); }
// @68:4c7e set was given back
inline bool set_given_back(Core& m) { return m.done(7); }
// @68:4c85 set is given back: tiles
inline bool set_tiles_back(Core& m) { m.cpu.a = m.get(0x2BEA); return call(m, 0x4C88, 0x5777); }
// @68:4c8b set is given back: colours
inline bool set_colours_back(Core& m) { m.cpu.a = m.get(0x2BEB); return m.jump(0x58B2, 9); }
// @68:4faa figure for a task
inline bool figure_for_task(Core& m) { m.push(m.cpu.x); m.cpu.a = m.get(0x2FE7); return call(m, 0x4FAE, 0x5BD4); }

// table made by tools/make_entries.py
inline constexpr LiveRoutine map_live_table[] = {
    {"map: a row", 0x6C, 0x737E, {0x0A,0xA8,0x18,0x69,0x02,0x85,0x74,0x98}, kernel::live<map_row>},
    {"map: a column", 0x6C, 0x73B3, {0x0A,0xA8,0x18,0x69,0x02,0x85,0x73,0x98}, kernel::live<map_column>},
    {"map: all rows", 0x6C, 0x7372, {0x62,0x48,0x44,0x08,0x68,0x1A,0xCD,0xF7}, kernel::live<map_all>},
    {"map: next row", 0x6C, 0x7376, {0x68,0x1A,0xCD,0xF7,0x71,0x90,0xF6,0x60}, kernel::live<map_next_row>},
    {"map, to look at", 0x6C, 0x721C, {0x9C,0x84,0x72,0x80,0x05,0xA9,0x01,0x8D}, kernel::live<map_to_look>},
    {"map, to scroll", 0x6C, 0x7221, {0xA9,0x01,0x8D,0x84,0x72,0x20,0x16,0x4B}, kernel::live<map_to_scroll>},
    {"map will answer", 0x6C, 0x722C, {0x4C,0x61,0x4B,0xA5,0x46,0x8D,0x4B,0x2F}, kernel::live<map_answers>},
    {"map: colours", 0x6C, 0x722F, {0xA5,0x46,0x8D,0x4B,0x2F,0xA5,0x47,0x8D}, kernel::live<map_colours>},
    {"map: size", 0x6C, 0x7246, {0x20,0x65,0x74,0x20,0x78,0x49,0x20,0xCF}, kernel::live<map_size>},
    {"map: window", 0x6C, 0x7249, {0x20,0x78,0x49,0x20,0xCF,0x74,0x20,0x72}, kernel::live<map_opens>},
    {"map: where it starts", 0x6C, 0x724C, {0x20,0xCF,0x74,0x20,0x72,0x73,0x20,0x0D}, kernel::live<map_start>},
    {"map: drawn", 0x6C, 0x724F, {0x20,0x72,0x73,0x20,0x0D,0x76,0xAD,0x84}, kernel::live<map_drawn>},
    {"map: where one is", 0x6C, 0x7252, {0x20,0x0D,0x76,0xAD,0x84,0x72,0xF0,0x26}, kernel::live<map_here>},
    {"map: arrows", 0x6C, 0x7255, {0xAD,0x84,0x72,0xF0,0x26,0xA9,0x0A,0xA2}, kernel::live<map_arrows>},
    {"map: arrows, wait", 0x6C, 0x7264, {0x20,0xC4,0x54,0xBD,0x24,0x2A,0xF0,0xF8}, kernel::live<map_arrows_wait>},
    {"map: arrows, pictures are there", 0x6C, 0x7267, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x75,0x48}, kernel::live<map_arrows_there>},
    {"map: four arrows", 0x6C, 0x7272, {0xA9,0x03,0xAC,0xEC,0x2B,0x8C,0xA4,0x72}, kernel::live<map_four_arrows>},
    {"map: next arrow", 0x6C, 0x727D, {0x3A,0x10,0xF4,0x20,0xC4,0x54,0xA9,0x00}, kernel::live<map_next_arrow>, false, 7},
    {"map: a picture later", 0x6C, 0x7283, {0xA9,0x00,0xF0,0x03,0x20,0xEB,0x72,0x20}, kernel::live<map_later>, false, 1},
    {"map: blinks", 0x6C, 0x728A, {0x20,0x8E,0x76,0x93,0x03,0x2D,0x22,0xF0}, kernel::live<map_blinks>},
    {"map: buttons", 0x6C, 0x728D, {0x93,0x03,0x2D,0x22,0xF0,0xED,0xA9,0x01}, kernel::live<map_buttons>},
    {"map closes: window", 0x6C, 0x729B, {0x20,0x90,0x49,0xAD,0x84,0x72,0xF0,0x0B}, kernel::live<map_closes>},
    {"map closes: arrows", 0x6C, 0x729E, {0xAD,0x84,0x72,0xF0,0x0B,0xA2,0x00,0x8E}, kernel::live<map_closes_arrows>, false, 6},
    {"map closes: figures", 0x6C, 0x72AB, {0x20,0x13,0x5E,0xAD,0x1B,0x72,0x20,0xBA}, kernel::live<map_closes_figures>},
    {"map closes: colours", 0x6C, 0x72AE, {0xAD,0x1B,0x72,0x20,0xBA,0x58,0x44,0x0C}, kernel::live<map_closes_colours>},
    {"map closes: back to where one is", 0x6C, 0x72B4, {0x44,0x0C,0x20,0x57,0x48,0x2C,0xBC,0x63}, kernel::live<map_closes_place>},
    {"map closes: wait", 0x6C, 0x72BC, {0x20,0xC4,0x54,0x4C,0x6C,0x4B,0xA5,0x46}, kernel::live<map_closes_wait>},
    {"map is closed", 0x6C, 0x72BF, {0x4C,0x6C,0x4B,0xA5,0x46,0xAE,0x4B,0x2F}, kernel::live<map_is_closed>},
    {"map: scroll", 0x6C, 0x72EB, {0xAD,0x28,0x22,0x89,0x10,0xD0,0x0D,0x89}, kernel::live<map_scroll>},
    {"map up: picture", 0x6C, 0x730C, {0x20,0x69,0x48,0x2C,0x2C,0x67,0x62,0x20}, kernel::live<map_up>},
    {"map up: new row", 0x6C, 0x7312, {0x62,0x20,0x7E,0x73,0x60,0xA9,0x08,0x20}, kernel::live<map_up_row>},
    {"map down: picture", 0x6C, 0x7324, {0x20,0x69,0x48,0x2C,0x00,0x67,0xAD,0xF7}, kernel::live<map_down>},
    {"map down: new row", 0x6C, 0x732A, {0xAD,0xF7,0x71,0x3A,0x20,0x7E,0x73,0x60}, kernel::live<map_down_row>},
    {"map left: picture", 0x6C, 0x733F, {0x20,0x69,0x48,0x2C,0x83,0x67,0x62,0x20}, kernel::live<map_left>},
    {"map left: new column", 0x6C, 0x7345, {0x62,0x20,0xB3,0x73,0x60,0xA9,0x08,0x20}, kernel::live<map_left_column>},
    {"map right: picture", 0x6C, 0x7357, {0x20,0x69,0x48,0x2C,0x55,0x67,0xAD,0xF6}, kernel::live<map_right>},
    {"map right: new column", 0x6C, 0x735D, {0xAD,0xF6,0x71,0x3A,0x20,0xB3,0x73,0x60}, kernel::live<map_right_column>},
    {"map went up", 0x6C, 0x7316, {0x60,0xA9,0x08,0x20,0x38,0x75,0x20,0x5E}, kernel::live<map_went>},
    {"map went down", 0x6C, 0x7331, {0x60,0xA9,0xF8,0x20,0x2C,0x75,0x20,0x78}, kernel::live<map_went>},
    {"map went left", 0x6C, 0x7349, {0x60,0xA9,0x08,0x20,0x2C,0x75,0x20,0x44}, kernel::live<map_went>},
    {"map went right", 0x6C, 0x7364, {0x60,0x86,0x48,0x85,0x49,0x80,0x04,0x86}, kernel::live<map_went>},
    {"arrow has its place", 0x6C, 0x77C1, {0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, kernel::live<map_went>},
    {"map picture up", 0x6C, 0x6700, {0xA9,0x01,0x20,0x4B,0x66,0xA5,0x7A,0x3A}, kernel::live<map_picture_up>},
    {"map picture down", 0x6C, 0x672C, {0xA5,0x7A,0x3A,0x3A,0x20,0x4B,0x66,0xA5}, kernel::live<map_picture_down>},
    {"map picture left", 0x6C, 0x6755, {0xA9,0x01,0x20,0xAE,0x67,0xA5,0x79,0x3A}, kernel::live<map_picture_left>},
    {"map picture right", 0x6C, 0x6783, {0xA5,0x79,0x3A,0x3A,0x20,0xAE,0x67,0xA5}, kernel::live<map_picture_right>},
    {"map's colours", 0x6C, 0x75B1, {0xA9,0x01,0x20,0xF0,0x57,0x8D,0x1B,0x72}, kernel::live<map_own_colours>},
    {"map's colours: of this area", 0x6C, 0x75B6, {0x8D,0x1B,0x72,0x0A,0x0A,0x0A,0x0A,0x8D}, kernel::live<map_area_colours>},
    {"map's colours: shown", 0x6C, 0x75C6, {0xB2,0x10,0x3A,0xA0,0x12,0x20,0xBB,0x45}, kernel::live<map_colours_shown>},
    {"map's size", 0x6C, 0x7465, {0x20,0xEC,0x75,0xAD,0xF2,0x71,0x38,0xED}, kernel::live<map_its_size>},
    {"map's start", 0x6C, 0x74CF, {0xAD,0xF8,0x71,0x38,0xE9,0x20,0x4A,0x49}, kernel::live<map_its_start>},
    {"mark for where one is", 0x6C, 0x760D, {0xA9,0x02,0x20,0xBF,0x4A,0x9C,0x1A,0x72}, kernel::live<map_mark>},
    {"mark for where one is: its place", 0x6C, 0x7612, {0x9C,0x1A,0x72,0xA6,0x2C,0xBC,0x8C,0x29}, kernel::live<map_mark_place>},
    {"mark goes", 0x6C, 0x768B, {0x4C,0xC6,0x4A,0xA6,0x2C,0xBC,0x8C,0x29}, kernel::live<map_mark_goes>},
    {"mark blinks", 0x6C, 0x768E, {0xA6,0x2C,0xBC,0x8C,0x29,0xEE,0x1A,0x72}, kernel::live<map_mark_blinks>},
    {"arrow at an edge", 0x6C, 0x76AE, {0x48,0x5A,0x20,0x16,0x4B,0x2C,0xC2,0x76}, kernel::live<arrow_at_edge>},
    {"arrow at an edge: which", 0x6C, 0x76B6, {0x68,0x9D,0x9E,0x27,0x68,0x9D,0x78,0x27}, kernel::live<arrow_which>},
    {"arrow at an edge: figure", 0x6C, 0x76C2, {0xA6,0x2C,0xBD,0x9E,0x27,0x8D,0xEC,0x2B}, kernel::live<arrow_its_figure>},
    {"arrow at an edge: place", 0x6C, 0x76CD, {0xA6,0x2C,0xBD,0x78,0x27,0x99,0xA1,0x2C}, kernel::live<arrow_its_place>},
    {"arrow at an edge: is there more that way?", 0x6C, 0x76DA, {0x44,0x0F,0xA9,0x00,0xF0,0xF7,0xA6,0x2C}, kernel::live<arrow_more>, false, 3},
    {"arrow is gone", 0x6C, 0x76E8, {0x4C,0xE1,0x54,0x44,0x17,0xA6,0x2C,0xBC}, kernel::live<arrow_is_gone>},
    {"set is used once less", 0x68, 0x4C72, {0xDE,0xC8,0x2B,0xD0,0x07,0xA9,0xFF,0x9D}, kernel::live<set_once_less>},
    {"set was given back", 0x68, 0x4C7E, {0x60,0x8E,0xEC,0x2B,0x20,0x13,0x5E,0xAD}, kernel::live<set_given_back>},
    {"set is given back: tiles", 0x68, 0x4C85, {0xAD,0xEA,0x2B,0x20,0x77,0x57,0xAD,0xEB}, kernel::live<set_tiles_back>},
    {"set is given back: colours", 0x68, 0x4C8B, {0xAD,0xEB,0x2B,0x4C,0xB2,0x58,0xA2,0x01}, kernel::live<set_colours_back>},
    {"figure for a task", 0x68, 0x4FAA, {0xDA,0xAD,0xE7,0x2F,0x20,0xD4,0x5B,0xFA}, kernel::live<figure_for_task>},
};

} // namespace ed::links
