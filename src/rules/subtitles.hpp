// The subtitles of the English version. A small script of their own runs beside
// the film: it waits for moments in the speech, counted in frames since the
// disc track began, writes lines letter by letter into the graphics chip, shows
// them and takes them away. One small step is made in every frame.
//
// Two lines are drawn out of sight while the last ones are still shown. A line is
// a row of sprites, 32 x 16 pixels each, so letters are painted into cells of 16.
#pragma once
#include "listener.hpp"
#include "translation.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace ed {

// A number kept as two bytes somewhere in the game's memory.
struct ByteWord {
    std::uint8_t *low = nullptr, *high = nullptr;
    operator int() const { return *low | *high << 8; }
    ByteWord& operator=(int value) { *low = std::uint8_t(value); *high = std::uint8_t(value >> 8); return *this; }
    ByteWord& operator=(const ByteWord& other) { return *this = int(other); }
    ByteWord(std::uint8_t* at) : low(at), high(at + 1) {}
    ByteWord(const ByteWord&) = default;
};

// Everything the subtitles remember. It stays in the game's memory, where the
// script itself changes some of it.
struct SubtitleState {
    std::uint8_t &running, &showing, &shown_before, &sprites_age, &list_age, &edge, &next_edge;
    std::uint8_t &hold_colours, &colours_state;                                     // frames until the figures' colours come back
    ByteWord frame, total, track_frame; std::uint8_t &track, &busy;                 // busy: the game itself is using the graphics chip's memory
    ByteWord list; std::uint8_t &list_bytes; ByteWord place, hide_at; std::uint8_t &hide_set;
    std::uint8_t &fill_up, &bottom, &palette;                                       // fill_up: hide what is beside a line, too
    std::span<std::uint8_t, 30> letter;                                             // ten rows of three bytes
    std::uint8_t *cell, *outline, *outline_spill, *body, *body_spill;               // sixteen rows of 16 pixels each
    std::uint8_t &x, &cells, &sprites_in_line, &cell_changed, &sprite_done, &line, &sprites; std::span<std::uint8_t, 2> lines;
    ByteWord tile, list_end; std::uint8_t &next_tile; ByteWord tiles;               // tiles: a list of free places, or 0
    std::uint8_t &half, &whole_code, &line_ending, *halves, *filler;                // halves: the two sprite lists; filler: an empty sprite
    const std::uint8_t *font, *widths, *pairs;
    std::uint8_t& copying; ByteWord copy_to; int copy_start;                        // the next subtitles, which arrive a page at a time
};

// Which letters are in which cell, for a renderer that draws them from outlines
// (see TextNotes for the ones in windows). Letters can reach into the next cell.
class SubtitleNotes {
public:
    struct Piece { std::uint16_t code; int x, width; bool unicode = false; };               // x: of its place, from the cell's left edge
    struct Cell { std::array<std::uint16_t, 16> body; std::vector<Piece> pieces; };
    void letter(int code, int x, int width, bool unicode = false) { open_.push_back({std::uint16_t(code), x, width, unicode}); }
    void sent(int address, const std::uint8_t* rows) {               // sixteen rows of two bytes; the next cell begins
        Cell cell; for (std::size_t i = 0; i < 16; ++i) cell.body[i] = std::uint16_t(rows[i * 2] | rows[i * 2 + 1] << 8);
        cell.pieces = open_; if (cells_.size() > 4096) cells_.clear(); cells_[address] = std::move(cell);
        std::erase_if(open_, [](Piece& p) { p.x -= 16; return p.x + p.width + 2 <= 0; });
    }
    void next_line() { open_.clear(); }
    const Cell* find(int address, std::span<const std::uint16_t> now) const {      // `now`: the first sixteen words there
        const auto it = cells_.find(address); return it != cells_.end() && std::equal(it->second.body.begin(), it->second.body.end(), now.begin(), now.end()) ? &it->second : nullptr;
    }
private:
    std::vector<Piece> open_; std::unordered_map<int, Cell> cells_;
};
inline SubtitleNotes subtitle_notes;

// A subtitle in another language. When the script comes to its first letter, the
// whole of it is looked up. Its letters are then passed over, and these are written
// at the place where the script would end the line; everything else the script does
// in between it still does.
struct OtherSubtitle { bool on = false; std::string text; std::size_t next = 0; int less = 0; };      // less: dots taken off every space, where it would be too long
inline OtherSubtitle other_subtitle;
inline constexpr int widest_subtitle = 250;                          // dots; eight sprites have 256
// In at most two lines, as even as possible. `width` measures one letter.
template <class Width> std::string subtitle_lines(std::string text, Width width, int& less) {
    const auto dots = [&](std::string_view s) { int n = 0; for (const char c : s) n += width(std::uint8_t(c)) - (c == ' ' ? less : 0); return n; };
    if (const auto cut = text.find('\r'); (cut == std::string::npos && dots(text) <= widest_subtitle) ||
        (cut != std::string::npos && text.find('\r', cut + 1) == std::string::npos && dots(std::string_view(text).substr(0, cut)) <= widest_subtitle && dots(std::string_view(text).substr(cut + 1)) <= widest_subtitle)) return text;
    std::replace(text.begin(), text.end(), '\r', ' ');
    std::size_t best = std::string::npos; int least = 1 << 20;
    for (std::size_t i = 0; i < text.size(); ++i) if (text[i] == ' ') if (const int longer = std::max(dots(std::string_view(text).substr(0, i)), dots(std::string_view(text).substr(i + 1))); longer < least) { least = longer; best = i; }
    if (best != std::string::npos) text[best] = '\r';
    if (least > widest_subtitle && !less) { less = 1; return subtitle_lines(std::move(text), width, less); }
    for (std::size_t from = 0; from < text.size();) {                // what still doesn't fit is lost: nine sprites side by side are too many for the console
        auto end = std::min(text.find('\r', from), text.size()); while (end > from && dots(std::string_view(text).substr(from, end - from)) > widest_subtitle) text.erase(--end, 1);
        from = end + 1;
    }
    return text;
}

enum class SubtitleWork { nothing, command, letter, cell, sprite, cell_and_sprite, line, shown };

template <class Host> class Subtitles {
public:
    Subtitles(SubtitleState& state, Host& host) : s(state), host(host) {}

    // Whether the next command is one that needs the original.
    bool can_step() const {
        if (!s.running) return true;
        if (s.sprite_done || s.cell_changed) return true;
        const int c = host.get(s.place);
        if (c >= 0x20) return true;
        return c <= 0x17 || (c == 0x18 && host.can_call(host.get(s.place + 1) | host.get(s.place + 2) << 8));
    }

    SubtitleWork step() {
        if (!s.running) return SubtitleWork::nothing;
        s.frame = s.frame + 1; s.total = s.total + 1;
        if (s.list_age) s.edge = s.next_edge;
        if (s.showing != s.shown_before) { s.shown_before = s.showing; s.sprites_age = 0; }
        else if (s.sprites_age == 1) s.sprites_age = 2;
        if (s.hide_set && s.hide_at < s.frame) { s.showing = 0; s.hide_set = 0; }
        if (s.hold_colours && !--s.hold_colours) s.colours_state = 0;
        if (s.colours_state & 0x80) {                                               // everything goes black but the letters
            s.colours_state &= 0x7F;
            if (s.colours_state) { host.all_black(s.palette); return SubtitleWork::nothing; }
        }
        if (s.showing && !(s.palette & 0x80)) host.letter_colours(s.palette);
        const bool changed = s.cell_changed;
        if (changed && s.busy) return SubtitleWork::nothing;
        if (changed) send_cell();
        if (s.sprite_done) { finish_sprite(); return changed ? SubtitleWork::cell_and_sprite : SubtitleWork::sprite; }
        if (changed) return SubtitleWork::cell;
        if (nothing_yet() && talk::listener) talk::next_subtitle.text = subtitle_here();
        if (other_line()) return SubtitleWork::letter;
        const int c = host.get(s.place); command();
        return c >= 0x20 ? SubtitleWork::letter : c == 0x02 || c == 0x07 || c == 0x0B ? SubtitleWork::line : c == 0x05 || c == 0x16 ? SubtitleWork::shown : SubtitleWork::command;
    }

    // Puts the subtitles in front of the film's figures, before those are drawn.
    template <class Put> void sprites(Put put) {
        if (s.showing) for (int i = 0; i < s.list_bytes / 8; ++i) put(int(s.list) + i * 8);
        if (!s.sprites_age) s.sprites_age = 1;
        if (!s.list_age) s.list_age = 1;
    }

private:
    SubtitleState& s; Host& host;
    void go_on(int bytes) { s.place = s.place + bytes; }
    int byte(int i) const { return host.get(s.place + i); }
    int word(int i) const { return byte(i) | byte(i + 1) << 8; }
    static int row(const std::uint8_t* rows, int i) { return rows[i * 2] | rows[i * 2 + 1] << 8; }
    static void row(std::uint8_t* rows, int i, int value) { rows[i * 2] = std::uint8_t(value); rows[i * 2 + 1] = std::uint8_t(value >> 8); }

    // --- another language
    int width_of(int c) const { return c < 0x80 ? s.widths[(c - 0x20) & 0xFF] : shape_of(c).width; }
    translation::Shape shape_of(int c) const {
        const auto font = [&](char l) { translation::Shape shape; for (int i = 0; i < 10; ++i) shape.rows[std::size_t(i + 1)] = s.font[(l - 0x20) * 10 + i]; shape.width = s.widths[l - 0x20]; return shape; };
        const auto* pack = translation::now; const auto n = std::size_t(c - 0x80);
        const auto made = pack && n < pack->letters.size() ? translation::shape_of(pack->letters[n], font) : std::nullopt; return made ? *made : font('?');
    }
    static int length_of(int c) { constexpr std::uint8_t bytes[] = {1, 3, 1, 1, 1, 1, 1, 1, 2, 5, 6, 3, 2, 1, 8, 3, 7, 7, 7, 3, 3, 1, 1, 6, 3}; return c < int(sizeof bytes) ? bytes[c] : 1; }
    // The subtitle that begins here, as list_text.hpp writes it too.
    std::string subtitle_here() const {
        std::string out;
        for (int at = s.place, guard = 0; guard < 600; ++guard) {
            const int c = host.get(at);
            if (c == 0x07 || c == 0x00 || c == 0x0B || c == 0x0F) break;
            if (c == 0x02) out += '\r'; else if (c >= 0x80) { out += char(s.pairs[(c & 0x7F) * 2]); out += char(s.pairs[(c & 0x7F) * 2 + 1]); } else if (c >= 0x20) out += char(c);
            at += length_of(c);
        }
        return out;
    }
    bool nothing_yet() const { return host.get(s.place) >= 0x20 && s.whole_code && !(s.x || s.cells || s.sprites_in_line || s.line || s.sprites); }       // of the next one is written
    // True if this step has gone into another language's letters.
    bool other_line() {
        auto& o = other_subtitle; int c = host.get(s.place);
        if (!translation::now) { o.on = false; return false; }
        if (!o.on) {
            if (!nothing_yet()) return false;
            const auto* found = translation::now->find(translation::readable(subtitle_here(), [](std::uint8_t) { return std::string(); })); if (!found) return false;
            auto text = *found; if (text.starts_with(translation::own_letters)) text.erase(0, 2);
            std::erase_if(text, [](char l) { return std::uint8_t(l) < 0x20 && l != '\r'; });
            int less = 0; auto lines = subtitle_lines(text, [&](int l) { return l == '\r' ? 0 : width_of(l); }, less); o = {true, std::move(lines), 0, less};
        }
        while (c >= 0x20 || c == 0x02) { go_on(1); c = host.get(s.place); }
        // Whatever the script does between the letters comes first, but no waiting.
        if (c == 0x0B || c == 0x00 || (c != 0x07 && c != 0x01)) return false;
        for (int n = 0; o.next < o.text.size() && n < 3 && !s.cell_changed; ++n) {
            const int l = std::uint8_t(o.text[o.next]);
            if (l == '\r') { if (end_of_line()) ++o.next; return true; }
            ++o.next; if (l < 0x80) { const auto* shape = s.font + (l - 0x20) * 10; put_letter(shape, s.widths[l - 0x20] - (l == ' ' ? o.less : 0), l, false); }
            else { const auto shape = shape_of(l); put_letter(translation::ten_rows(shape).data(), shape.width, int(translation::now->letters[std::size_t(l - 0x80)]), true); }
            if (o.next == o.text.size()) return true;
        }
        if (o.next < o.text.size()) return true;
        if (c == 0x07) o.on = false;
        return false;
    }

    // The line is full: first its last letters have to get out. True once that's done.
    bool end_of_line() {
        if (!s.line_ending && s.x) {
            ++s.lines[std::size_t(s.line / 2)]; if (!(s.x & 15)) ++s.x;
            ++s.sprite_done; ++s.cell_changed; ++s.line_ending; return false;
        }
        s.line_ending = 0; end_line(); return true;
    }

    void command() {
        const int c = byte(0);
        if (c >= 0x20) return draw(c);
        const auto holds = [&](auto compare) { if (compare(host.get(word(1)) & byte(3), byte(4))) s.place = s.place + word(5); else go_on(7); };
        switch (c) {
        case 0x00: s.running = 0; return;
        case 0x01: if (word(1) < s.frame) go_on(3); return;                         // wait until this frame of the track
        case 0x02: case 0x07:
            if (end_of_line()) go_on(1);
            return;
        case 0x03: s.showing = 0; go_on(1); return;
        case 0x04: s.showing = 1; go_on(1); return;
        case 0x05: present(); s.showing = 1; go_on(1); return;
        case 0x16: present(); s.showing = 0; go_on(1); return;
        case 0x06: s.showing = 0; go_on(1); return;
        case 0x08: s.palette = std::uint8_t(byte(1)); go_on(2); return;
        case 0x09: { const int bank = byte(1), at = word(2), value = byte(4); go_on(5); host.put_in(bank, at, value, 6); return; }
        case 0x0A: { const int bank = byte(1), at = word(2), low = byte(4), high = byte(5); go_on(6);
            host.put_in(bank, at, low, 5); host.put_in(bank, at + 1, high, 5); return; }
        case 0x0B:                                                                  // new lines, with their place in the graphics chip
            clear(); s.line = s.sprites = s.lines[0] = s.lines[1] = 0; s.list_end = half(s.half);
            if (!s.tiles) s.tile = word(1); else if (!s.next_tile) take_tile();
            go_on(3); return;
        case 0x0C: if (byte(1) <= s.track) { s.frame = s.frame - s.track_frame; go_on(2); } return;      // wait for this track
        case 0x0D: { const int count = word(1), to = word(3), from = s.place + 5; host.colours(to, from, count); go_on(5 + count); return; }
        case 0x17: {                                                                // one page in every frame; the script itself keeps count
            const int pages = byte(4), rest = byte(5), from = word(2) + 0xA000;
            if (!s.copying) { s.copy_to = s.copy_start; ++s.copying; } else s.copy_to = s.copy_to + 0x100;
            if (!pages && !rest) { s.copying = 0; go_on(6); return; }
            if (pages) host.put(s.place + 4, pages - 1); else host.put(s.place + 5, 0);
            host.copy_from(byte(1), from, s.copy_to, pages ? 0x100 : rest); host.put(s.place + 3, byte(3) + 1);
            return; }
        case 0x18: if (host.call(word(1))) go_on(3); return;
        case 0x15: if (!s.busy) { send_list(word(1)); go_on(3); } return;
        case 0x0E: if (!s.busy) { host.copy_picture(byte(1), word(2), word(4), word(6)); go_on(8); } return;
        case 0x0F: s.place = s.place + word(1); return;
        case 0x10: holds([](int a, int b) { return a == b; }); return;
        case 0x11: holds([](int a, int b) { return a != b; }); return;
        case 0x12: holds([](int a, int b) { return a < b; }); return;
        case 0x13: s.hide_at = word(1); s.hide_set = 3; go_on(3); return;
        case 0x14: host.sprite_table(word(1)); go_on(3); return;
        default: return;
        }
    }

    // One letter, ten rows high, at any pixel. Codes from 0x80 stand for two.
    void draw(int c) {
        if (c & 0x80) { s.whole_code ^= 1; c = s.pairs[(c & 0x7F) * 2 + s.whole_code]; }
        put_letter(s.font + std::uint16_t((c - 0x20) & 0xFF) * 10, s.widths[(c - 0x20) & 0xFF], c, false);
        go_on(s.whole_code);
    }
    void put_letter(const std::uint8_t* shape, int width, int name, bool unicode) {
        std::fill(s.letter.begin(), s.letter.end(), std::uint8_t(0));
        const int before = s.x;
        for (int i = 0; i < 10; ++i) {
            const std::uint32_t pixels = std::uint32_t(shape[i]) << (16 - (before & 15));
            for (int k = 0; k < 3; ++k) s.letter[std::size_t(i * 3 + k)] = std::uint8_t(pixels >> (16 - k * 8));
            row(s.cell, i + 1, row(s.cell, i + 1) | int(pixels >> 8));
        }
        s.x = std::uint8_t(before + width); subtitle_notes.letter(name, before & 15, width, unicode);
        if ((s.x ^ before) & 0xF0) ++s.cell_changed;
    }

    // Sends a cell of 16 pixels: the letters a little fatter, and an outline
    // around them that reaches one pixel up and down. What sticks out to the
    // right goes on in the next cell.
    void send_cell() {
        std::copy_n(s.cell, 32, s.body); std::copy_n(s.body, 32, s.outline);
        for (int i = 1; i <= 10; ++i) {
            const int letters = row(s.cell, i), body = letters >> 1 | s.body_spill[i * 2 + 1] << 8;
            const int right = letters & 1 ? 0x80 : 0;
            row(s.outline, i, letters | body | s.outline_spill[i * 2 + 1] << 8); row(s.body, i, body);
            s.body_spill[i * 2 + 1] = s.outline_spill[i * 2 + 1] = std::uint8_t(right);
        }
        host.video_at((int(s.tile) + s.cells) << 6 & 0xFFFF); host.video(s.body, 32); subtitle_notes.sent((int(s.tile) + s.cells) << 6 & 0xFFFF, s.body);
        for (int i = 1; i <= 10; ++i) {
            const int body = row(s.body, i);
            row(s.outline, i, row(s.outline, i) | body >> 1);
            s.outline_spill[i * 2 + 1] = std::uint8_t(s.outline_spill[i * 2 + 1] >> 1 | (body & 1) << 7);
        }
        host.video(s.outline - 2, 32); host.video(s.outline, 32); host.video(s.outline + 2, 32);
        for (int i = 0; i < 10; ++i) row(s.cell, i + 1, s.letter[std::size_t(i * 3 + 2)] << 8);
        if (s.cells) s.sprite_done = s.cells;                                       // two cells are a sprite
        ++s.cells; s.cell_changed = 0;
    }

    void finish_sprite() {
        const int at = s.list_end + s.sprites_in_line * 8, tile = s.tile * 2, wide = (s.cells - 1) & 0xFF;
        const auto word = [&](int i, int value) { host.put(at + i, value); host.put(at + i + 1, value >> 8); };
        word(0, (s.line * 16 & 0xFF) + 0x40); word(2, (s.sprites_in_line * 32 & 0xFF) + 0x1F); word(4, tile); word(6, 0x80 | s.palette | wide << 8);
        s.tile = s.tile + 2; if (s.tiles) take_tile();
        s.cells = 0; ++s.sprites_in_line; ++s.sprites; s.sprite_done = 0;
    }

    // The next free place: a list of numbers, 255 before the end or a large one.
    void take_tile() {
        for (int tries = 0; tries < 512; ++tries) {
            int value = host.get(s.tiles + s.next_tile);
            if (value != 0xFF) { s.tile = value * 2; ++s.next_tile; return; }
            const int more = (s.next_tile + 1) & 0xFF;
            if (host.get(s.tiles + more) != 0xFF) { s.tile = 0x1FE; s.next_tile = std::uint8_t(more); return; }
            s.next_tile = 0;
        }
    }

    void end_line() {
        const auto add = [&](int at, int value) { const int sum = (host.get(at) | host.get(at + 1) << 8) + value; host.put(at, sum); host.put(at + 1, sum >> 8); };
        if (s.x) { const int middle = (-s.x & 0xFF) >> 1; for (int i = 0; i < s.sprites_in_line; ++i) add(s.list_end + i * 8 + 2, middle); }
        s.list_end = s.list_end + (s.sprites_in_line * 8 & 0xFF);
        if (s.fill_up && s.sprites_in_line && s.sprites_in_line < 9) {
            s.filler[0] = std::uint8_t(s.line * 16 + 0x40);
            for (int i = s.sprites_in_line; i < 9; ++i, ++s.sprites) { for (int k = 0; k < 8; ++k) host.put(s.list_end + k, s.filler[k]); s.list_end = s.list_end + 8; }
        }
        clear(); ++s.line;
    }

    // The lines just written become the ones to show, at the bottom.
    void present() {
        talk::next_subtitle.show(true);
        s.list = half(s.half); s.list_bytes = std::uint8_t(s.sprites * 8); s.half = std::uint8_t((s.half + 1) & 1);
        const auto up = [&](int i) { return std::uint8_t(s.bottom - s.lines[std::size_t(i)] * 8); };
        const std::uint8_t top = up(0), low = std::uint8_t(up(1) - 0xA8);
        for (int i = 0; i < s.sprites; ++i) {
            const int at = s.list + i * 8; int y = host.get(at); const bool second = y >= 0x60;
            if (second) y -= 0x20;
            y += second ? low : top; host.put(at, y); host.put(at + 1, host.get(at + 1) + (y >> 8));
        }
        s.next_edge = std::uint8_t(s.lines[0] - 1); s.list_age = 0;
        if (!s.showing) s.edge = s.next_edge;
    }
    // The lines just written go straight into the graphics chip's list of sprites; the rest of it is emptied.
    void send_list(int to) {
        talk::next_subtitle.show(true);
        host.video_at(to); const int list = half(s.half), down = (s.bottom - s.line * 8) & 0xFF, end = s.sprites * 8 & 0xFF; int i = 0;
        do {
            const int y = (host.get(list + i) | host.get(list + i + 1) << 8) + down; std::uint8_t bytes[8] = {std::uint8_t(y), std::uint8_t(y >> 8)};
            for (int k = 2; k < 8; ++k) bytes[k] = host.get(list + i + k);
            host.video(bytes, 8); i = (i + 8) & 0xFF;
        } while (i != end);
        constexpr std::uint8_t none[8]{}; for (int n = 64 - s.sprites; n > 0; --n) host.video(none, 8);
    }
    int half(int number) const { return s.halves[number * 2] | s.halves[number * 2 + 1] << 8; }
    // The whole painting area, up to the marks that something has changed.
    void clear() { subtitle_notes.next_line(); std::fill(s.letter.data(), &s.sprite_done + 1, std::uint8_t(0)); }
};

} // namespace ed
