// Connects the drawing of letters and windows to the original's memory. These
// routines change picture memory too, so they are LiveRoutines; those
// that only measure are ordinary ones, in letter_rules.
#pragma once
#include "../rules/letters.hpp"
#include "../rules/translation.hpp"
#include "../rules/windows.hpp"
#include "language.hpp"
#include "live_routine.hpp"
#include "rewritten_routines.hpp"
#include "system_card.hpp"
#include <cstdio>
#include <map>
#include <utility>

namespace ed {
namespace memory {

inline constexpr std::uint32_t
    pen_x = work(0x2073), pen_y = work(0x2074),                      // in steps of 4 dots, from the window's corner
    pen_rest = in_code(0x68, 0x5EC6),                                // 0-3 dots more to the right
    line_start = work(0x311B), first_line = work(0x311C), centred = in_code(0x68, 0x5EC9),
    screen_x = work(0x2071), screen_y = work(0x2072),                // the same place from the screen's corner
    window_left = work(0x2077), window_top = work(0x2078), window_width = work(0x2079), window_height = work(0x207A), background_page = work(0x207B),
    text_modes = work(0x2080), pool_modes = work(0x2082), kana_modes = work(0x2083), window_modes = work(0x2084),
    letter = work(0x20F9), narrow_font = in_code(0x68, 0x5EC7), only_measuring = in_code(0x68, 0x5EC8), text_style = work(0x2B5B),
    frame_first = work(0x311F), frame_pictures = stats(0xEE00), menu_choices = stats(0xEC54), menu_number = work(0x3251),
    keep_frame = in_code(0x6C, 0x782C), keep_no_background = in_code(0x6C, 0x789B),
    // The pen as the last letter left it, inside the code that compares it.
    last_pen[] = {in_code(0x6C, 0x6812), in_code(0x6C, 0x6818), in_code(0x6C, 0x681E), in_code(0x6C, 0x6824), in_code(0x6C, 0x682A), in_code(0x6C, 0x6830)},
    pen_now[] = {pen_x, pen_y, window_left, window_top, window_width, window_height};

} // namespace memory

inline TextNotes text_notes;                                         // for renderers

namespace letters {

enum Bits : std::uint8_t { tall_letter_in_line = 2, bold = 8 /* text_modes */, even_page = 2 /* pool_modes */, no_digits = 2 /* kana_modes */,
    see_through = 0x20, throw_background_away = 0x40 /* window_modes */ };

// Works on the game's memory and the screen, and keeps the changes until the end:
// if there is no room for a tile, nothing has happened and the original runs.
class Desk : public TextScreen, public PictureMemory {
public:
    explicit Desk(pce::Bus& bus) : bus_(bus), ram_{bus.bytes->data(), bus.bytes->size()}, video_(*bus.vdc.vram) {
        for (int i = 0; i < PagePool::most; ++i) { pool.pages.start[i] = get(memory::work(0x2DA1 + i)); pool.pages.end[i] = get(memory::work(0x2E01 + i)); }
        pool.pages.used = get(memory::work(0x2E64)); pool.pages.first = get(memory::in_code(0x68, 0x5717));
        for (int i = 0; i < 64; ++i) { pool.page[i] = get(memory::work(0x2FF5 + i)); pool.low[i] = get(memory::work(0x3035 + i)); pool.high[i] = get(memory::work(0x3075 + i)); }
        pool.used = std::uint16_t(word_at(memory::work(0x30B5))); pool.even = get(memory::pool_modes) & even_page;
        map_x_ = word_at(memory::work(0x220C)) >> 3; map_y_ = word_at(memory::work(0x2210)) >> 3;
    }
    TilePool pool;
    bool odd = false;                                                // something the original wasn't made for

    std::uint8_t get(std::uint32_t at) const { const auto it = changed_.find(at); return it == changed_.end() ? ram_[at] : it->second; }
    void put(std::uint32_t at, int value) { changed_[at] = std::uint8_t(value); }
    const std::map<std::uint32_t, std::uint8_t>& changes() const { return changed_; }
    int word_at(std::uint32_t at) const { return get(at) | get(at + 1) << 8; }
    void bits(std::uint32_t at, int mask, bool on) { put(at, on ? get(at) | mask : get(at) & ~mask); }

    Window window() const { return {get(memory::window_left), get(memory::window_top), get(memory::window_width), get(memory::window_height)}; }
    Frame frame() const { return {std::uint16_t(word_at(memory::frame_first)), get(memory::frame_pictures) << 4}; }

    // The map is 64 x 32 tiles and wraps around.
    std::uint16_t word(int at) const override { looked_ = true; const auto it = drawn_.find(at); return it != drawn_.end() ? it->second : at < 0x8000 ? video_[at] : (outside_ = true, 0); }
    void set_word(int at, std::uint16_t value) override { looked_ = true; if (at < 0x8000) drawn_[at] = value; else odd = true; }
    std::uint16_t place(int column, int row) const override { return word(on_map(column, row)); }
    void set_place(int column, int row, std::uint16_t value) override { set_word(on_map(column, row), value); }
    Tile tile(int number) const override { Tile t; for (int i = 0; i < 16; ++i) t[i] = word(number * 16 + i); return t; }
    void set_tile(int number, const Tile& t) override { for (int i = 0; i < 16; ++i) set_word(number * 16 + i, t[i]); notes_.push_back({finish, number, 0, {}}); }
    void note_tile(int number, int from) override { if (language::is_japanese()) return; if (from >= 0 && !drawn_.contains(from * 16)) text_notes.check(from, tile(from)); if (number != from) notes_.push_back({start, number, from, {}}); }
    void note_letter(int number, int x, int y) override { if (language::is_japanese()) return; notes_.push_back({drawn, number, 0, {name, colours.number, colours.see_through, x, y, width, height}}); }
    // A Japanese letter from the System Card, or an empty one.
    std::array<std::uint16_t, 12> from_the_card(int code) { bool unknown = false; const auto rows = card::twelve_dots(bus_, code, unknown); if (unknown) odd = true; return rows.value_or(std::array<std::uint16_t, 12>{}); }
    LetterName name; int width = 8, height = 12; Ink colours;                                    // of the letter being drawn
    int port = 2;                                                    // the video register the original has chosen at the end

    bool looked() const { return looked_; }
    // Makes it all real. Picture memory changes at once, without waiting for the
    // console's slow port and without touching what its registers point at.
    bool finish_work(pce::Bus& bus) {
        if (odd || outside_) return false;
        for (int i = 0; i < PagePool::most; ++i) { put(memory::work(0x2DA1 + i), pool.pages.start[i]); put(memory::work(0x2E01 + i), pool.pages.end[i]); }
        put(memory::work(0x2E64), pool.pages.used); bits(memory::pool_modes, even_page, pool.even);
        for (int i = 0; i < 64; ++i) { put(memory::work(0x2FF5 + i), pool.page[i]); put(memory::work(0x3035 + i), pool.low[i]); put(memory::work(0x3075 + i), pool.high[i]); }
        put(memory::work(0x30B5), pool.used); put(memory::work(0x30B6), pool.used >> 8);
        for (const auto& [at, value] : changed_) ram_[at] = value;
        for (const auto& [at, value] : drawn_) if (video_[at] != value) { video_[at] = value; ++bus.vdc.vram_changes; }
        for (const auto& n : notes_)
            if (n.what == start) text_notes.start(n.tile, n.from);
            else if (n.what == drawn) text_notes.add(n.tile, n.piece);
        for (const auto& n : notes_) if (n.what == finish) text_notes.finish(n.tile, tile(n.tile));      // only what they are like at the end is ever seen
        return true;
    }
private:
    enum What { start, drawn, finish };
    struct Event { What what; int tile, from; TextNotes::Piece piece; };
    pce::Bus& bus_; std::span<std::uint8_t> ram_; std::array<std::uint16_t, 32768>& video_;
    std::map<std::uint32_t, std::uint8_t> changed_; std::map<int, std::uint16_t> drawn_; std::vector<Event> notes_;
    int map_x_ = 0, map_y_ = 0; mutable bool outside_ = false, looked_ = false;
    int on_map(int column, int row) const { return ((map_y_ + row) & 31) << 6 | ((map_x_ + column) & 63); }
};

// Codes from 0x80 on are the letters of another language; see translation.hpp.
inline char32_t own_letter(int code) { const auto* pack = translation::now; return code >= 0x80 && pack && std::size_t(code - 0x80) < pack->letters.size() ? pack->letters[std::size_t(code - 0x80)] : 0; }
template <class Get> LetterShape own_shape(Get get, int code, bool narrow, bool bold) {
    const auto font = [&](char c) {
        translation::Shape s; const auto from = (narrow ? memory::in_code(0x6C, 0x699C) : memory::in_code(0x6B, 0x7AA8)) + std::uint32_t(c - 0x20) * 10;
        for (int i = 0; i < 10; ++i) s.rows[std::size_t(i + 1)] = get(from + std::uint32_t(i));
        s.width = narrow ? get(memory::in_code(0x69, 0x7483) + std::uint32_t(c)) : get(memory::in_code(0x6B, 0x7EB8) + std::uint32_t(c)); return s;
    };
    const auto letter = own_letter(code); const auto made = letter ? translation::shape_of(letter, font) : std::nullopt;
    const auto s = made ? *made : font('?');
    LetterShape out; out.rows = s.rows; out.width = s.width; if (bold && !narrow && out.width < 9) out = thicken(out, {});
    return out;
}

// The two fonts for text are ten dots high. Their widths, and how to make them
// bold, are in tables beside them.
template <class Get> int width_of(Get get, int code, bool narrow, bool bold) {
    if (code >= 0x80) return own_shape(get, code, narrow, bold).width;
    if (narrow) return get(memory::in_code(0x69, 0x7483 + code));
    return get(memory::in_code(0x6B, 0x7EB8 + code)) + (bold && !(get(memory::in_code(0x6B, 0x7E48 + code)) & 0x80));
}

// The slot machine is loaded over the normal font, which is gone meanwhile.
template <class Get> bool has_font(Get get, bool narrow) { return narrow || (get(memory::in_code(0x6B, 0x7EC8)) == 0xA6 && get(memory::in_code(0x6B, 0x7ECA)) == 0xBD); }

inline LetterShape text_letter(const Desk& desk, int code, bool narrow, bool bold) {
    if (code >= 0x80) return own_shape([&](std::uint32_t at) { return desk.get(at); }, code, narrow, bold);
    LetterShape shape;
    const auto from = (narrow ? memory::in_code(0x6C, 0x699C) : memory::in_code(0x6B, 0x7AA8)) + std::uint32_t((code - 0x20) & 0xFF) * 10;
    for (int i = 0; i < 10; ++i) shape.rows[i + 1] = desk.get(from + i);
    if (bold && !narrow) {
        const int hint = desk.get(memory::in_code(0x6B, 0x7E48 + code)); const bool to_the_left = hint & 0x80;
        shape = thicken(shape, {to_the_left, (to_the_left ? 2 : 1) - (hint & 1), bool(hint & 2)});
    }
    shape.width = width_of([&](std::uint32_t at) { return desk.get(at); }, code, narrow, bold);
    return shape;
}

// Menus use the System Card's 8 x 8 letters, but with the game's own digits.
inline LetterShape small_letter(const Desk& desk, int code) {
    LetterShape shape; shape.height = 8; auto from = memory::in_code(0x01, 0) + std::uint32_t(code) * 8;
    if (!(desk.get(memory::kana_modes) & no_digits)) for (int i = 0; i < 10; ++i) if (desk.get(memory::in_code(0x6C, 0x68A7 + i)) == code) { from = memory::in_code(0x6C, 0x68B1 + i * 8); break; }
    for (int i = 0; i < 8; ++i) shape.rows[i] = desk.get(from + i);
    return shape;
}

// The colour is stored in the instructions that paint: one is skipped if its bit is off.
inline Ink ink(const Desk& desk) {
    Ink out; int bit = 1;
    for (const int at : {0x6210, 0x621D, 0x622A}) { if (!desk.get(memory::in_code(0x6C, at))) out.number |= bit; bit <<= 1; }
    out.see_through = desk.get(memory::window_modes) & see_through;
    out.look = std::uint16_t(desk.get(memory::in_code(0x6C, 0x61C1)) << 8); out.copied_look = std::uint16_t(desk.get(memory::in_code(0x6C, 0x6195)) << 8);
    return out;
}

// Moving whole lines, frames and what lies behind a window don't depend on the pen or its colours.
// The pen can stand anywhere then: in a short list, right and up move the cursor to a line that isn't there.
inline bool window_is_sensible(const Desk& desk) { const auto w = desk.window(); return w.width >= 3 && w.width <= 64 && w.height >= 3 && w.height <= 32; }
inline bool sensible(const Desk& desk) {
    const auto paint = [&](int at) { const int skip = desk.get(memory::in_code(0x6C, at)); return skip == 0 || skip == 3; };
    return paint(0x6210) && paint(0x621D) && paint(0x622A);
}

// Makes room below by moving the text up a line, if the pen is too low.
inline bool make_room(Desk& desk, int needed) {
    if (std::uint8_t(desk.get(memory::pen_y) + needed) <= std::uint8_t(desk.window().height * 2 - 1)) return true;
    if (!window_is_sensible(desk) || !scroll_up(desk, desk.pool, desk.window(), desk.frame())) return false;
    desk.put(memory::pen_y, desk.get(memory::pen_y) - 4); desk.port = 2;
    return true;
}

inline bool new_line(Desk& desk) {
    if (!sensible(desk)) return false;
    desk.put(memory::pen_x, desk.get(memory::line_start));
    const bool tall = desk.get(memory::text_modes) & tall_letter_in_line; desk.bits(memory::text_modes, tall_letter_in_line, false);
    desk.put(memory::pen_y, desk.get(memory::pen_y) + (tall ? 4 : 2));
    return make_room(desk, 0);
}

// If anything moved the pen since the last letter, it stands on a full step again.
inline void check_pen(Desk& desk) {
    if (language::is_japanese()) return;                             // there the pen moves in whole steps
    for (std::size_t i = 0; i < std::size(memory::last_pen); ++i) if (desk.get(memory::last_pen[i]) != desk.get(memory::pen_now[i])) desk.put(memory::pen_rest, 0);
}

inline bool new_line_unless_empty(Desk& desk) {
    check_pen(desk);
    return ((language::is_japanese() || !desk.get(memory::pen_rest)) && desk.get(memory::pen_x) == desk.get(memory::line_start)) || new_line(desk);
}

inline bool paint(Desk& desk, const LetterShape& shape, int x, int y, LetterName name) {
    desk.name = name; desk.width = shape.width; desk.height = shape.height; desk.colours = ink(desk);
    return draw_letter(desk, desk.pool, shape, x, y, desk.colours);
}

inline LetterName name_of(int code, bool narrow, bool thick) {
    if (code >= 0x80) return {narrow ? LetterName::narrow : LetterName::normal, std::uint16_t(own_letter(code)), thick && !narrow, true};
    return {narrow ? LetterName::narrow : LetterName::normal, std::uint16_t(code), thick && !narrow};
}

inline void put_on_screen(Desk& desk) {
    desk.put(memory::screen_x, desk.get(memory::window_left) * 2 + desk.get(memory::pen_x)); desk.put(memory::screen_y, desk.get(memory::window_top) * 2 + desk.get(memory::pen_y));
}

// ---- the Japanese version's letters: twelve dots wide, or eight, and the menus' small ones.
// In a text, a byte from 20 to 7f or a0 to df is a letter by itself, as in the old
// one-byte code: signs, digits, capitals and kana. Everything else is Shift-JIS.
namespace in_japanese {
enum Size { full, narrow, tiny };
enum : std::uint32_t { second_byte = memory::work(0x20F8), signs = memory::in_code(0x71, 0x63A6), kana = memory::in_code(0x71, 0x6326),
    own_codes = memory::in_code(0x6C, 0x67D7), own_letters = memory::in_code(0x6C, 0x67E7), narrow_codes = memory::in_code(0x6C, 0x6959), narrow_letters = memory::in_code(0x6C, 0x69D4) };
inline constexpr int narrow_count = 0x7B, small_v = 0x8394, first_kana = 0x82;
inline bool one_byte(int code) { return (code >= 0x20 && code < 0x80) || (code >= 0xA0 && code < 0xE0); }
// The two-byte letter that stands for a one-byte one: hiragana, or katakana if the text is "bold".
inline int full_code(const Desk& desk, int code, bool katakana) {
    const auto at = code < 0x80 ? signs + std::uint32_t(code - 0x20) * 2 : kana + std::uint32_t(code - 0xA0) * 2; int high = desk.get(at), low = desk.get(at + 1);
    if (high == first_kana && low >= 0x9F && katakana) { low += 0xA1 + (low >= 0xDE); ++high; }
    return high << 8 | (low & 0xFF);
}
inline LetterShape twelve_wide(Desk& desk, int code) {
    LetterShape shape; shape.width = 12;
    for (std::uint32_t i = 0; i < 8; ++i) if (desk.get(own_codes + i * 2) == (code & 0xFF) && desk.get(own_codes + i * 2 + 1) == code >> 8) {      // the game's own signs
        for (std::uint32_t k = 0; k < 12; ++k) { shape.rows[k] = desk.get(own_letters + i * 24 + k * 2); shape.right[k] = desk.get(own_letters + i * 24 + k * 2 + 1); }
        return shape;
    }
    const auto rows = desk.from_the_card(code); for (std::size_t k = 0; k < 12; ++k) { shape.rows[k] = std::uint8_t(rows[k] >> 8); shape.right[k] = std::uint8_t(rows[k]); }
    return shape;
}
inline LetterShape eight_wide(Desk& desk, int code, int second, bool katakana) {
    const auto own = [&](int i) { LetterShape shape; for (std::uint32_t k = 0; k < 12; ++k) shape.rows[k] = desk.get(narrow_letters + std::uint32_t(i) * 12 + k); return shape; };
    for (int i = 0; i < narrow_count; ++i) if (desk.get(narrow_codes + std::uint32_t(i)) == code) return own(i);
    const int large = code < 0x20 ? full_code(desk, 0x20, katakana) : one_byte(code) ? full_code(desk, code, katakana) : code << 8 | second;
    if (large == small_v) return own(narrow_count);
    LetterShape shape; const auto rows = desk.from_the_card(large);
    // Twelve dots become eight: of three, one stays and two become one.
    for (std::size_t k = 0; k < 12; ++k) { const auto dot = [&](int i) { return rows[k] >> (15 - i) & 1; }; for (int i = 0; i < 12; i += 3) shape.rows[k] = std::uint8_t(shape.rows[k] << 2 | dot(i) << 1 | dot(i + 1) | dot(i + 2)); }
    return shape;
}
inline LetterShape tiny_letter(const Desk& desk, int code, bool as_it_is) {
    if (!(desk.get(memory::kana_modes) & no_digits) && code >= '0' && code <= '9') return small_letter(desk, code);
    if (!as_it_is && code >= 0xA0 && code < 0xE0) code += code < 0xC0 ? -0x20 : 0x20;      // the card has both kinds of kana there
    LetterShape shape; shape.height = 8; for (std::uint32_t i = 0; i < 8; ++i) shape.rows[i] = desk.get(memory::in_code(0x01, 0) + std::uint32_t(code) * 8 + i);
    return shape;
}
inline void place_pen(Desk& desk) { desk.put(memory::screen_x, desk.get(memory::window_left) * 2 + desk.get(memory::pen_x)); desk.put(memory::screen_y, desk.get(memory::window_top) * 2 + desk.get(memory::pen_y)); }
template <Size size> inline constexpr int steps = size == full ? 3 : 2;
template <Size size> bool draw(Desk& desk) {
    const int code = desk.get(memory::letter), second = desk.get(second_byte); const bool katakana = desk.get(memory::text_modes) & bold;
    const auto shape = size == full ? twelve_wide(desk, code << 8 | second) : size == narrow ? eight_wide(desk, code, second, katakana) : tiny_letter(desk, code, katakana);
    return paint(desk, shape, desk.get(memory::screen_x) * 4, desk.get(memory::screen_y) * 4 + (size == tiny ? 0 : 2), {});
}
// In a window, where lines end, and at any place of the screen.
template <Size size> bool type(Desk& desk) {
    if (!sensible(desk)) return false;
    if (desk.window().width * 2 - 1 < desk.get(memory::pen_x) + steps<size> && !new_line(desk)) return false;
    if (!make_room(desk, size == tiny ? 2 : 4)) return false;
    place_pen(desk); if (!draw<size>(desk)) return false;
    if (size != tiny) desk.bits(memory::text_modes, tall_letter_in_line, true);
    desk.put(memory::pen_x, desk.get(memory::pen_x) + steps<size>);
    return desk.get(memory::pen_x) <= desk.window().width * 2 - 1 || new_line(desk);
}
template <Size size> bool put(Desk& desk) { if (!draw<size>(desk)) return false; desk.put(memory::screen_x, desk.get(memory::screen_x) + steps<size>); return true; }
// A letter of a text: `second` only counts if the first byte isn't a letter by itself. `font` as in Telling.
inline bool letter(Desk& desk, int code, int second, int font, bool katakana, bool at_any_place) {
    if (one_byte(code)) desk.bits(memory::text_modes, bold, katakana);
    else if (code == first_kana && second >= 0xF2) { ++code; second = (second + 0xA2) & 0xFF; }
    desk.put(memory::letter, code); if (!one_byte(code)) desk.put(second_byte, second);
    if (one_byte(code) && font == 3) return true;
    if (one_byte(code) && font == 1) return at_any_place ? put<tiny>(desk) : type<tiny>(desk);
    if (font == 2) return at_any_place ? put<narrow>(desk) : type<narrow>(desk);
    if (one_byte(code)) { const int large = full_code(desk, code, katakana); desk.put(memory::letter, large >> 8); desk.put(second_byte, large); }
    return at_any_place ? put<full>(desk) : type<full>(desk);
}
} // namespace in_japanese

inline bool type_letter(Desk& desk) {
    if (!sensible(desk)) return false;
    check_pen(desk);
    if (!make_room(desk, 4)) return false;
    const std::uint8_t code = desk.get(memory::letter); const bool narrow = desk.get(memory::narrow_font), thick = desk.get(memory::text_modes) & bold;
    if (!has_font([&](std::uint32_t at) { return desk.get(at); }, narrow)) return false;
    const auto shape = text_letter(desk, code, narrow, thick);
    const int next = pen_after(desk.get(memory::pen_x), desk.get(memory::pen_rest), shape.width);      // nothing stops at the window's side: only spaces and hyphens start a new line
    if (code < 0x20 || (code >= 0x80 && language::is_japanese()) || desk.get(memory::pen_rest) > 3) return false;
    if (!desk.get(memory::only_measuring)) {
        put_on_screen(desk);
        if (!paint(desk, shape, desk.get(memory::screen_x) * 4 + desk.get(memory::pen_rest), desk.get(memory::screen_y) * 4 + 2, name_of(code, narrow, thick))) return false;
    }
    desk.bits(memory::text_modes, tall_letter_in_line, true);
    desk.put(memory::pen_x, next >> 2); desk.put(memory::pen_rest, next & 3);
    for (std::size_t i = 0; i < std::size(memory::last_pen); ++i) desk.put(memory::last_pen[i], desk.get(memory::pen_now[i]));
    return true;
}

// The dialogue window: its text starts a little higher, and lines can be centred.
inline bool type_letter_in_dialogue(Desk& desk) {
    if (desk.get(memory::window_width) == 19 && desk.get(memory::window_height) == 11 && desk.get(memory::pen_y) == 2) { desk.put(memory::first_line, 1); desk.put(memory::pen_y, 1); }
    if (const int dots = desk.get(memory::centred)) {
        check_pen(desk);
        desk.put(memory::pen_x, desk.get(memory::pen_x) + (dots >> 2)); desk.put(memory::pen_rest, dots & 3); desk.put(memory::centred, 0);
        // The pen was moved on purpose: this rest counts.
        for (std::size_t i = 0; i < std::size(memory::last_pen); ++i) desk.put(memory::last_pen[i], desk.get(memory::pen_now[i]));
    }
    return type_letter(desk);
}

inline bool paint_small(Desk& desk) {
    if (desk.get(memory::letter) == 0x7E) desk.put(memory::letter, 0x20);
    // These are only eight dots high: letters go without their marks, others lose a row.
    if (const auto own = own_letter(desk.get(memory::letter))) {
        if (const char plain = translation::stand_in(own)) desk.put(memory::letter, plain);
        else {
            const auto tall = own_shape([&](std::uint32_t at) { return desk.get(at); }, desk.get(memory::letter), false, false); LetterShape low; low.height = 8;
            for (int i = 0; i < 8; ++i) low.rows[std::size_t(i)] = tall.rows[std::size_t(i < 4 ? i + 1 : i + 2)];
            if (desk.get(memory::screen_y) & 1 && !(desk.get(memory::screen_x) & 1)) desk.port = 5;
            return paint(desk, low, desk.get(memory::screen_x) * 4, desk.get(memory::screen_y) * 4, {LetterName::small, std::uint16_t(own), false, true});
        }
    }
    const std::uint8_t code = desk.get(memory::letter);
    if (code >= 0x80) return false;                                  // Japanese letters, not in the English version
    if (desk.get(memory::screen_y) & 1 && !(desk.get(memory::screen_x) & 1)) desk.port = 5;
    return paint(desk, small_letter(desk, code), desk.get(memory::screen_x) * 4, desk.get(memory::screen_y) * 4, {LetterName::small, code, false});
}
inline bool type_small_letter(Desk& desk) {
    if (language::is_japanese()) return in_japanese::type<in_japanese::tiny>(desk);
    if (!sensible(desk) || !make_room(desk, 2)) return false;
    put_on_screen(desk);
    if (!paint_small(desk)) return false;
    desk.put(memory::pen_x, desk.get(memory::pen_x) + 2);
    return desk.get(memory::pen_x) <= desk.window().width * 2 - 1 || new_line(desk);
}
inline bool put_small_letter(Desk& desk) {
    if (language::is_japanese()) return in_japanese::put<in_japanese::tiny>(desk);
    if (!paint_small(desk)) return false;
    desk.put(memory::screen_x, desk.get(memory::screen_x) + 2);
    return true;
}

// For data/last-run.txt: C++ that stepped aside, and in what state.
inline bool declined(const Desk& desk, const char* what) {
    static int told = 0; const auto w = desk.window();
    if (told++ < 20) std::fprintf(stderr, "left to the original: %s, window %d %d %d %d, pen %d, colours %02x %02x %02x, tiles %d\n", what, w.left, w.top, w.width, w.height, desk.get(memory::pen_y),
        desk.get(memory::in_code(0x6C, 0x6210)), desk.get(memory::in_code(0x6C, 0x621D)), desk.get(memory::in_code(0x6C, 0x622A)), desk.pool.used);
    return false;
}
inline bool text_up(Desk& desk) { return (window_is_sensible(desk) && scroll_up(desk, desk.pool, desk.window(), desk.frame())) || declined(desk, "text up"); }
inline bool text_down(Desk& desk) { return (window_is_sensible(desk) && scroll_down(desk, desk.pool, desk.window(), desk.frame())) || declined(desk, "text down"); }
inline bool frame_around(Desk& desk) {
    if (desk.get(memory::keep_frame)) { desk.put(memory::keep_frame, 0); return true; }
    if (!window_is_sensible(desk)) return false;
    draw_frame(desk, desk.window(), desk.frame());
    return true;
}
inline bool forget_text(Desk& desk) { return window_is_sensible(desk) && forget_all(desk, desk.pool, desk.window()); }
inline bool clear_window(Desk& desk) {
    desk.put(memory::menu_choices + desk.get(memory::menu_number), 0);
    desk.put(memory::pen_x, desk.get(memory::line_start)); desk.put(memory::pen_y, desk.get(memory::first_line));
    return forget_text(desk) && frame_around(desk);
}
inline bool keep_behind(Desk& desk) {
    if (desk.get(memory::keep_no_background)) { desk.put(memory::keep_no_background, 0); desk.put(memory::background_page, 0); return true; }
    if (!window_is_sensible(desk)) return false;
    const int page = desk.pool.pages.take(pages_for(desk.window()), desk.pool.even); desk.pool.even = false;
    if (!page) return false;
    desk.put(memory::background_page, page);
    keep_background(desk, desk, desk.window(), page);
    return true;
}
inline bool bring_back(Desk& desk) {
    if (const int page = desk.get(memory::background_page)) {
        if (!window_is_sensible(desk) || !desk.pool.pages.give_back(page)) return false;
        if (!(desk.get(memory::window_modes) & throw_background_away)) bring_back_background(desk, desk, desk.window(), page);
    }
    desk.bits(memory::window_modes, throw_background_away, false);
    return true;
}

template <bool (*work)(Desk&)> bool at_the_desk(Machine m) {
    if (!m.bus.vdc.enabled || m.cpu.mpr[1] != 0xF8 || m.cpu.mpr[7] != 0x87) return false;
    m.bus.sync_now(m.cpu);
    if (m.bus.vdc.vram_dma_pending) { m.spend(300); return true; }              // a block is being copied: once more afterwards
    if (!picture_memory_ready(m)) return false;
    Desk desk(m.bus);
    if (!work(desk) || !desk.finish_work(m.bus)) return false;
    if (desk.looked()) { m.put(0x20F7, desk.port); m.video(0, desk.port); }
    m.cpu.p &= std::uint8_t(~pce::T);
    m.spend(40);                                                     // text speed counts frames, not work
    m.go_back();
    return true;
}

// How far a letter moves the pen; the original also stores it as the current one.
inline std::optional<Effects> letter_width(std::span<const std::uint8_t> ram, Registers in, const Tuning&) {
    const int style = ram[memory::text_style];
    if (in.a >= 0x80 || !has_font([&](std::uint32_t at) { return ram[at]; }, style & 3)) return std::nullopt;
    const int modes = (ram[memory::text_modes] & ~bold) | (style & 0x80 ? bold : 0);
    Effects out; out.a = std::uint8_t(width_of([&](std::uint32_t at) { return ram[at]; }, in.a, style & 3, style & 0x80));
    out.writes = {{memory::letter, in.a}, {memory::text_modes, std::uint8_t(modes)}};
    return out;
}

// At a space or a hyphen: does the next word, A dots wide, still fit?
inline std::optional<Effects> next_word(std::span<const std::uint8_t> ram, Registers in, const Tuning&) {
    const int width = ram[memory::window_width], x = pen_dots(ram[memory::pen_x], ram[memory::pen_rest]);
    const bool wide_margin = width == 30 && ram[memory::window_height] == 9 && ram[memory::line_start] == 2;
    Effects out; out.go_on = word_fits(x, in.a, width, wide_margin) ? 0x6411 : 0x6403;
    return out;
}

// Captions are typed twice: first only to measure them, which leaves the pen at
// the end of the line. Then their window is made.
inline std::optional<Effects> caption_window(std::span<const std::uint8_t> ram, Registers, const Tuning&) {
    const auto caption = caption_for(pen_dots(ram[memory::pen_x], ram[memory::pen_rest]));
    Effects out;
    out.writes = {{memory::window_width, std::uint8_t(caption.width)}, {memory::window_left, std::uint8_t(caption.left)}};
    if (caption.indent >= 0) out.writes.push_back({memory::centred, std::uint8_t(caption.indent)});
    return out;
}

} // namespace letters

inline constexpr LiveRoutine letter_table[] = {
    {"letter",          0x6C, 0x60D5, {0xA5,0x79,0xC9,0x13,0xD0,0x13,0xA5,0x7A}, letters::at_the_desk<letters::type_letter_in_dialogue>},
    {"letter at place", 0x6C, 0x6F95, {0x20,0x0F,0x68,0x20,0xFF,0x6E,0x4C,0x1F}, letters::at_the_desk<letters::type_letter>},
    {"small letter",    0x6C, 0x62E5, {0xA9,0x02,0xA8,0x20,0x8A,0x66,0x20,0xEF}, letters::at_the_desk<letters::type_small_letter>},
    {"small at place",  0x6C, 0x62F5, {0x44,0x08,0xA9,0x02,0x18,0x65,0x71,0x85}, letters::at_the_desk<letters::put_small_letter>},
    {"new line",        0x6C, 0x66CB, {0x20,0x28,0x66,0xA9,0x02,0x1F,0x80,0x04}, letters::at_the_desk<letters::new_line>},
    {"end of line",     0x6C, 0x6F79, {0x20,0x0F,0x68,0xAD,0xC6,0x5E,0xF0,0x03}, letters::at_the_desk<letters::new_line_unless_empty>},
    {"text up",         0x6C, 0x6FA4, {0x9C,0xCA,0x71,0x62,0x20,0x4B,0x66,0xA9}, letters::at_the_desk<letters::text_up>},
    {"text down",       0x6C, 0x7131, {0x9C,0xCA,0x71,0xA5,0x7A,0x3A,0x48,0x20}, letters::at_the_desk<letters::text_down>},
    {"forget text",     0x6C, 0x666A, {0xA5,0x7A,0x3A,0x48,0x20,0x4B,0x66,0x68}, letters::at_the_desk<letters::forget_text>},
    {"clear window",    0x6C, 0x6677, {0x20,0x6F,0x48,0x2C,0x1A,0x76,0x20,0x23}, letters::at_the_desk<letters::clear_window>},
    {"window frame",    0x6C, 0x782B, {0xA9,0x00,0xF0,0x04,0x9C,0x2C,0x78,0x60}, letters::at_the_desk<letters::frame_around>, false, 1},
    {"keep background", 0x6C, 0x789A, {0xA9,0x00,0xF0,0x06,0x9C,0x9B,0x78,0x64}, letters::at_the_desk<letters::keep_behind>, false, 1},
    {"background back", 0x6C, 0x78E9, {0xA5,0x7B,0xF0,0x3A,0x20,0x77,0x57,0xEF}, letters::at_the_desk<letters::bring_back>},
    // The Japanese version's own.
    {"jp: letter",                0x6C, 0x6000, {0xA9,0x03,0xA0,0x04,0x20,0x8A,0x66,0x20}, letters::at_the_desk<letters::in_japanese::type<letters::in_japanese::full>>},
    {"jp: letter at place",       0x6C, 0x6014, {0x44,0x08,0xA9,0x03,0x18,0x65,0x71,0x85}, letters::at_the_desk<letters::in_japanese::put<letters::in_japanese::full>>},
    {"jp: narrow letter",         0x6C, 0x6432, {0xA9,0x02,0xA0,0x04,0x20,0x8A,0x66,0x20}, letters::at_the_desk<letters::in_japanese::type<letters::in_japanese::narrow>>},
    {"jp: narrow at place",       0x6C, 0x6446, {0x44,0x08,0xA9,0x02,0x18,0x65,0x71,0x85}, letters::at_the_desk<letters::in_japanese::put<letters::in_japanese::narrow>>},
    {"jp: end of line",           0x6C, 0x66C4, {0xA5,0x73,0xCD,0x1B,0x31,0xF0,0x23,0x20}, letters::at_the_desk<letters::new_line_unless_empty>},
};

inline constexpr Routine letter_rules[] = {
    {"letter width",    0x71, 0x7EEA, {0x85,0xF9,0x37,0x80,0xAD,0x5B,0x2B,0x10}, letters::letter_width},
    {"next word",       0x71, 0x63C8, {0x8D,0xFC,0x63,0xA2,0x01,0xA5,0x79,0xC9}, letters::next_word},
    {"caption window",  0x69, 0x6810, {0xA5,0x73,0x0A,0x0A,0x18,0x6D,0xC6,0x5E}, letters::caption_window},
};

} // namespace ed
