// What the menus are made of: windows, text with places and colours, lists of
// choices, and the tasks that wait for an answer. menu_routines.hpp builds the
// screens from these.
//
// A screen is described by a string, as everywhere in the game's text. These are
// its codes (numbers in decimal, places in steps of 4 dots from the window's corner):
//   18 left top width height   opens a window (in tiles of 8 dots); 16 is the same with a wider margin
//   19                         closes it
//   02 x  /  03 y              moves the pen; 08 09 0a 0b move it by one step
//   0d                         next line; 0c clears the window
//   01                         a choice of the menu starts here: the cursor will stand at this place
//   15 colour  /  14           changes the colour (4 = grey), and back
//   04 05 06 07                normal, small and narrow letters, and back; 0e 0f bold on and off
//   13 who                     a member's name: 0 and up a figure's number, 126 and 127 by the place or slot that was given
//   1a  /  1d n                the next text that was filled in, or text n
//   1b  /  1c  /  1e n         the next number that was filled in (1c: small), or number n
// The strings themselves are the game's data and stay in its memory; the names
// below say where. To change a screen, give `print` a string of your own instead.
#pragma once
#include "../rules/menu.hpp"
#include "direction_routines.hpp"
#include "letter_routines.hpp"
#include "party_memory.hpp"
#include "story_memory.hpp"
#include <string>
#include <string_view>

namespace ed::menu {

// A string in the game's memory. In the Japanese version the same one lies somewhere else;
// without that place, a screen that needs it is left to the original.
struct Text {
    std::uint8_t bank; std::uint16_t at, in_japanese = 0;
    Text here() const { return language::is_japanese() ? Text{bank, in_japanese, in_japanese} : *this; }
};
struct Place { int x, y; };
enum Colour { grey = 4, white = 1, title = 2 };

// The processor's registers when a routine was called.
struct Called { int a, x, y, from; };                                // from: the last byte of the call

class Screen : public letters::Desk {
public:
    explicit Screen(Machine m) : Desk(m.bus), called{m.cpu.a, m.cpu.x, m.cpu.y, m.word(0x2100 + ((m.cpu.sp + 1) & 0xFF))}, bank(m.cpu.mpr[3]), data_banks{m.cpu.mpr[4], m.cpu.mpr[5]}, with(called), game(m.bus.bytes->data(), m.bus.bytes->size()) {}
    const Called called;
    std::uint32_t in_data(int at) const { return std::uint32_t(data_banks[at >> 13 & 1]) << 13 | std::uint32_t(at & 0x1FFF); }      // scripts: $8000-$bfff
    int bank;                                                        // of the code that runs at $6000
    const int data_banks[2];
    std::span<const std::uint8_t> game_before() const { return game; } // without our changes

    // Memory by the original's addresses; $6000-$7fff is in `bank`.
    std::uint32_t where(int at) const { return at < 0x4000 ? memory::work(std::uint32_t(at)) : at < 0x6000 ? memory::in_code(0x68, std::uint32_t(at)) : at < 0x8000 ? memory::in_code(std::uint32_t(bank), std::uint32_t(at)) : memory::stats(std::uint32_t(at)); }
    int look(int at) const { return get(where(at)); }
    void set(int at, int value) { put(where(at), value); }
    int look16(int at) const { return look(at) | look(at + 1) << 8; }
    void set16(int at, int value) { set(at, value); set(at + 1, value >> 8); }
    bool bit(int at, int number) const { return look(at) >> number & 1; }
    void bit(int at, int number, bool on) { bits(where(at), 1 << number, on); }

    // Gives up: nothing has happened, and the original does it.
    bool give_up() { failed_ = true; return false; }
    bool fine() const { return !failed_ && !odd; }

    // ---- text
    void pen(int x, int y) { put(memory::pen_x, x); put(memory::pen_y, y); }
    void pen_to_line(int y) { put(memory::pen_y, y); }
    void colour(int c) {
        put(old_colour, get(current_colour)); put(current_colour, c);
        for (int i = 0; i < 3; ++i) put(memory::in_code(0x6C, std::uint32_t(0x6210 + 13 * i)), c >> i & 1 ? 0 : 3);     // the paint instruction is skipped or not
    }
    void colour_back() { colour(get(old_colour)); }
    // `who` is what the code 13 127 names.
    bool print(Text text, int who = 0) { text = text.here(); if (!text.at) return give_up(); return print(Source{text.bank, text.at, {}, 0}, who, 0); }
    bool print(std::string_view text, int who = 0) { return print(Source{0, 0, std::string(text), 0}, who, 0); }
    // Names of items and people are printed in narrow letters.
    bool print_name(Text list, int number) {
        if (language::is_japanese()) return print(nth(list, number));
        const int style = look(0x2B5B); set(0x2B5B, 2);
        const bool ok = print(Source{list.bank, nth(list, number).at, {}, 0}, 0, 2); set(0x2B5B, style); return ok;
    }
    bool print_people(int figure) { return print(nth({0x71, 0x6AF6, 0x6C28}, figure < 0x10 ? figure : 0)); }
    Text nth(Text list, int number) const { list = list.here(); if (!list.at) return list; if (language::is_japanese()) { while (number-- > 0) while (get(memory::in_code(list.bank, list.at++))) {} list.in_japanese = list.at; return list; } while (number-- > 0) while (get(memory::in_code(list.bank, list.at++))) {} return list; }
    // Fills in the text that the code 1a of the next string stands for.
    void fill_in(Text text) {
        text = text.here(); if (!text.at) { give_up(); return; }
        constexpr int buffer = 0xE200; int to = buffer, c;
        do { c = get(memory::in_code(text.bank, text.at++)); set(to++, c); } while (c && to < buffer + 0x100);
        set(0xEDDE, buffer); set(0xEDE4, buffer >> 8); set(0x20AC, 1); set(0x68, 0x527A, to); set(0x68, 0x5281, to >> 8);
    }
    // Fills in number `i` of the next string. digits 0: up to six, without a gap before short ones.
    void number(int i, std::uint32_t value, int digits) { set(0xEDBA + i, int(value)); set(0xEDC3 + i, int(value >> 8)); set(0xEDCC + i, int(value >> 16)); set(0xEDD5 + i, digits); }

    // ---- windows
    void window_at(int left, int top, int width, int height) { set(0x2077, left); set(0x2078, top); set(0x2079, width); set(0x207A, height); }
    bool open_window() {
        for (const auto side : {memory::window_width, memory::window_height}) if (get(side) < 3) put(side, 3);
        if (!letters::keep_behind(*this) || !letters::frame_around(*this)) return give_up();
        push(look(0x311B)); push(look(0x2073)); push(look(0x2074));
        bit(0x2080, 1, false); colour(white); set(0x311B, 1); set(0x311C, 1); pen(1, 1);
        new_choices();
        remember_window(windows_open()); background_changed = true;
        set(0x3121, windows_open() + 1);
        return windows_open() < 8 || give_up();
    }
    bool open_window(int left, int top, int width, int height) { window_at(left, top, width, height); return open_window(); }
    bool close_window() {
        if (!windows_open()) return true;
        set(0x6C, 0x797D, 0);
        set(0x3121, windows_open() - 1); recall_window(windows_open());
        if (windows_open()) set(menu_start, pop());
        if (!letters::forget_text(*this)) return give_up();
        set(0x2074, pop()); set(0x2073, pop()); set(0x311B, pop());
        if (!letters::bring_back(*this)) return give_up();
        background_changed = true;
        if (windows_open()) recall_window(windows_open() - 1);
        return true;
    }
    int windows_open() const { return look(0x3121); }
    void remember_window(int i) { for (int k = 0; k < 5; ++k) put(memory::in_code(0x6C, std::uint32_t(0x77C2 + 8 * k + i)), look(0x2077 + k)); }
    void recall_window(int i) { for (int k = 0; k < 5; ++k) set(0x2077 + k, get(memory::in_code(0x6C, std::uint32_t(0x77C2 + 8 * k + i)))); }
    void line_across(int row) { draw_frame_row(*this, window(), frame(), row, {FramePart(10), FramePart(11), FramePart(12)}); }
    bool clear() { return letters::clear_window(*this) || give_up(); }
    // Writes in another open window for a while.
    template <class F> void in_window(int number, F f) { remember_window(windows_open()); recall_window(number); f(); recall_window(windows_open()); }

    // ---- choices. Every open window has a list of the places where the cursor can stand.
    static constexpr int menu_start = 0x3251;
    void new_choices() {                                             // after those of the windows below
        if (!windows_open()) set(menu_start, 0); else { const int start = look(menu_start); push(start); set(menu_start, start + look(0xEC54 + start) * 2 + 1); }
        forget_choices();
    }
    void forget_choices() { set(0xEC54 + look(menu_start), 0); }
    void add_choice() {
        const int start = look(menu_start), n = look(0xEC54 + start), at = (n * 2 + 1 + start) & 0xFF;
        set(0xEC54 + start, n + 1); set(0xEC54 + at, look(0x2073)); set(0xEC55 + at, look(0x2074));
    }
    Place choice(int i) const { const int at = (i * 2 + 1 + look(menu_start)) & 0xFF; return {look(0xEC54 + at), look(0xEC55 + at)}; }
    void pen_at_choice(int i) { const auto p = choice(i); pen(p.x, p.y); }
    int choices() const { return look(0xEC54 + look(menu_start)); }
    // Lets the player choose. The answer comes in our mailbox: 1 and up, or with
    // bit 7 if they pressed the button to go back.
    bool choose(int first, int cursor_picture) {
        const int task = start_task(0x20, 0x6D, 0x7662); if (task < 0) return false;
        set(0x2A24 + me(), 0);
        set(0x2752 + task, (first & 0x7F) - 1); set(0x272C + task, (first & 0x7F) - 1);
        for (const int at : {0x2778, 0x279E, 0x27C4}) set(at + task, 0);
        set(0x27EA + task, cursor_picture); set(0x2091, task);
        cursor_task = task; return true;
    }
    int cursor_task = 0;
    bool background_changed = false;                                 // people may stand behind a window now, or no longer

    // ---- tasks. Each has a place in a list ordered by rank, a delay, and an address to go on at.
    int me() const { return look(0x202C); }
    int answer() const { return look(0x2A24 + me()); }
    int start_task(int rank, int task_bank, int at, bool will_answer = true) {
        int task = 0; while (task < 38 && look(0x266C + task)) ++task;
        if (task == 38) { give_up(); return -1; }
        set(0x266C + task, rank);
        int before = 38; for (int guard = 0; ; before = look(0x2644 + before)) { if (++guard > 40 || before > 38) { give_up(); return -1; } if (rank < look(0x266C + look(0x2644 + before))) break; }
        set(0x2644 + task, look(0x2644 + before)); set(0x2644 + before, task);
        set(0x202D, task); set(0x2706 + task, 0); set(0x26E0 + task, task_bank); goes_on(task, at); set(0x298C + task, 0xFF);
        if (will_answer) { set(0x29FE + task, me()); set(0x2A24 + me(), 0); }
        return task;
    }
    int start_task(int at) { return start_task(look(0x266C + me()), bank, at); }
    int start_helper(int at) { return start_task(look(0x266C + me()), bank, at, false); }
    void goes_on(int task, int at) { set16((task & 1 ? 0x26B9 : 0x2694) + task, at); }

    // ---- how a stretch ends
    // Either waiting, or going on with a part of the original (or another one of
    // ours), which returns to where we would have, or to `then`.
    int next = 0, then = 0, x_after = -1; Called with;
    bool forget_caller = false;                                      // a routine that waits must take its return address off the stack, which all tasks share
    bool call(int at, int a, int x, int y, int back_to = 0) { next = at; with = {a, x, y, 0}; then = back_to; return fine(); }
    void sound(int number) { next = 0x4ACD; with.a = number; }       // after everything else
    bool wait() { return fine(); }                                   // until the next picture; goes on where it did last time
    bool wait(int at) { goes_on(me(), at); return fine(); }
    bool wait(int at, int pictures) { set(0x2706 + me(), pictures); return wait(at); }
    bool go(int at) { next = at; return fine(); }
    bool remove_task(int task) {
        int before = 38; for (int guard = 0; look(0x2644 + before) != task; before = look(0x2644 + before)) if (++guard > 40 || before > 38) return give_up();
        set(0x202D, task); set(0x2644 + before, look(0x2644 + task)); set(0x266C + task, 0);
        return fine();
    }
    bool answers(int value) {                                        // tells the one who waits for us, and ends this task
        if (look(0x298C + me()) != 0xFF) return give_up();           // still has a figure
        set(0x2A24 + look(0x29FE + me()), value);
        return remove_task(me());
    }

    // ---- the original's stack for nested things
    void push(int value) { const int n = look(0x208C); set(0xEB94 + n, value); set(0x208C, n + 1); }
    int pop() { const int n = look(0x208C) - 1; set(0x208C, n); return look(0xEB94 + n); }

    void set(int other_bank, int at, int value) { put(memory::in_code(std::uint32_t(other_bank), std::uint32_t(at)), value); }
    int look(int other_bank, int at) const { return get(memory::in_code(std::uint32_t(other_bank), std::uint32_t(at))); }

private:
    static constexpr std::uint32_t old_colour = memory::in_code(0x6C, 0x623F), current_colour = memory::in_code(0x6C, 0x6241);
    static constexpr int filled_in = 0xE78E;                         // where names and numbers are put together
    bool failed_ = false; std::span<const std::uint8_t> game;

    struct Source {
        int bank; int at; std::string spelled; std::size_t next;     // letter groups are spelled out first
        bool own = false;                                            // letters of another language instead of groups
        int raw(const Screen& s) { if (next < spelled.size()) return std::uint8_t(spelled[next++]); return bank ? s.get(at < 0x4000 ? memory::work(std::uint32_t(at++)) : at < 0x6000 ? memory::in_code(0x68, std::uint32_t(at++)) : at < 0x8000 ? memory::in_code(std::uint32_t(bank), std::uint32_t(at++)) : memory::stats(std::uint32_t(at++))) : 0; }
    };
    struct Printing { Source from; int who, style, strings = 0, numbers = 0; std::vector<std::pair<Source, int>> outer; };

    std::string group(int code, int depth = 0) const {
        std::string out;
        for (int i = 0; i < 4 && depth < 8; ++i) {
            const int c = get(memory::in_code(0x71, std::uint32_t(0x6E74 + (code & 0x7F) * 4 + i)));
            if (!c) break;
            if (c & 0x80) out += group(c, depth + 1); else out += char(c);
        }
        return out;
    }
    int letter(Printing& p) {
        int c = p.from.raw(*this);
        if (language::is_japanese()) return c;
        if (c == 0x17) { auto after = p.from; if (after.raw(*this) == 0x17) { p.from = after; p.from.own = true; c = p.from.raw(*this); } }
        if (c >= 0x80 && !p.from.own) { p.from.spelled = group(c); p.from.next = 0; c = p.from.raw(*this); }
        return c;
    }
    bool print(Source from, int who, int style) {
        if (bit(0x2084, 3) || (!language::is_japanese() && get(memory::only_measuring)) || style < 0) return give_up();
        Printing p{in_other_words(std::move(from)), who, style, 0, 0, {}};
        set(0x2B81, who); set(0x2B57, 0); set(0x2B56, 0); set(0x2B5C, 0); set(0x2B58, 0x10);
        for (int guard = 0; guard < 4000; ++guard) {
            const int c = letter(p);
            if (!c) {
                if (p.outer.empty()) { set(0x2B5B, p.style); set(0x2B7F, p.strings); set(0x2B80, p.numbers); return fine(); }
                p.style = p.outer.back().second; p.from = std::move(p.outer.back().first); p.outer.pop_back(); continue;
            }
            if (language::is_japanese()) {
                if (c < 0x20) { if (!code(p, c)) return give_up(); continue; }
                if (c == '`') { put(memory::pen_x, get(memory::pen_x) + 1); put(memory::screen_x, get(memory::screen_x) + 1); continue; }
                const int second = letters::in_japanese::one_byte(c) ? 0 : p.from.raw(*this); set(0x3122, look(0x3122) + 1);
                if (!letters::in_japanese::letter(*this, c, second, p.style & 3, p.style & 0x80, false)) return give_up();
                continue;
            }
            const bool new_line_first = breaks_here(p, c);
            if (failed_) return false;
            if (new_line_first && c != ' ' && !type(p, c)) return give_up();
            if (!(new_line_first ? code(p, 0x0D) : c < 0x20 ? code(p, c) : type(p, c))) return give_up();
        }
        return give_up();
    }
    bool type(const Printing& p, int c) {
        set(0x20F9, c); bit(0x2080, 3, p.style & 0x80); set(0x3122, look(0x3122) + 1);
        if ((p.style & 3) == 1) return letters::type_small_letter(*this);
        put(memory::narrow_font, (p.style & 3) == 2);
        return letters::type_letter_in_dialogue(*this);
    }
    int width(const Printing& p, int c) const { return letters::width_of([this](std::uint32_t at) { return get(at); }, c, p.style & 3, p.style & 0x80); }
    static bool may_break(int c) { return c == '-' || c == '^' || c == '_'; }
    // The next word doesn't fit any more.
    bool breaks_here(Printing& p, int c) {
        if ((p.style & 3) == 1 || (c != ' ' && !may_break(c))) return false;
        const auto ends_sentence = [&](Printing look_ahead) { const int n = letter(look_ahead); return n == '?' || n == '!'; };
        if (c != ' ' && ends_sentence(p)) return false;
        const auto dots = [&] { auto ahead = p; const bool nested = !p.outer.empty(); int sum = width(p, c); bool left = false;
            for (int guard = 0; guard < 400; ++guard) {
                int n = letter(ahead);
                if (!n) { if (ahead.outer.empty()) return sum; left = true; ahead.style = ahead.outer.back().second; ahead.from = ahead.outer.back().first; ahead.outer.pop_back(); continue; }
                if (n < 0x20) {
                    const int kind = std::int8_t(get(memory::in_code(0x71, std::uint32_t(0x7ECA + n))));      // how many bytes follow, or -2: ends a word, -3: counts
                    if (kind >= 0) { for (int i = 0; i < kind; ++i) ahead.from.raw(*this); continue; }
                    if (kind == -2 || (n >= 0x1A && n < 0x1F && nested && left)) return sum;
                    if (!code(ahead, n)) { give_up(); return 0; }
                    continue;
                }
                if (n == '`' || n == ' ') return sum;
                sum += width(ahead, n);
                if (may_break(n) && !ends_sentence(ahead)) return sum;
            }
            give_up(); return 0; }() & 0xFF;
        const int w = window().width, x = get(memory::pen_x) * 4 + get(memory::pen_rest);
        if (w > 32 || x > 255) return give_up();
        return !word_fits(x, dots, w, w == 30 && window().height == 9 && get(memory::line_start) == 2);
    }
    void insert(Printing& p, int at) { p.outer.emplace_back(p.from, p.style); p.from = in_other_words(Source{0x6D, at, {}, 0}); }
    // What stands there in the player's language, if it isn't the game's own.
    Source in_other_words(Source from) const {
        if (!translation::now) return from;
        auto reader = from; const auto text = story::whole_text([&](int) { return std::uint8_t(reader.raw(*this)); }, 0);
        const auto* other = story::other_words(game, text); return other ? Source{0, 0, *other, 0} : from;
    }
    bool code(Printing& p, int c) {
        const auto parameter = [&] { return p.from.raw(*this); };
        const auto place = [&] { const int n = parameter(); return n & 0x40 ? n : n & 0x7F; };
        const auto move = [&](int at, int by) { set(at, look(at) + by); set(at - 2, look(at - 2) + by); return true; };
        switch (c) {
        case 0x01: add_choice(); return true;
        case 0x02: set(0x2073, place()); return true;
        case 0x03: set(0x2074, place()); return true;
        case 0x04: case 0x05: case 0x06: set(0x71, 0x6122, p.style); p.style = (p.style & 0x80) | (c - 4); return true;
        case 0x07: p.style = look(0x71, 0x6122); return true;
        case 0x08: return move(0x2073, 1);
        case 0x09: return move(0x2073, -1);
        case 0x0A: return move(0x2074, 1);
        case 0x0B: return move(0x2074, -1);
        case 0x0C: return clear();
        case 0x0D: return letters::new_line_unless_empty(*this);
        case 0x0E: p.style |= 0x80; return true;
        case 0x0F: p.style &= 0x7F; return true;
        case 0x13: return name(p, parameter() & 0x7F);
        case 0x14: colour_back(); return true;
        case 0x15: colour(parameter() & 7); return true;
        case 0x16: case 0x18: for (int i = 0; i < 4; ++i) set(0x2077 + i, parameter() & 0x7F);
            if (!open_window()) return false;
            if (c == 0x16) { set(0x311B, 2); set(0x2073, 2); }
            return true;
        case 0x19: return close_window();
        case 0x1A: { const int i = p.strings++; insert(p, look(0xEDDE + i) | look(0xEDE4 + i) << 8); return true; }
        case 0x1D: { const int i = parameter() - 1; insert(p, look(0xEDDE + i) | look(0xEDE4 + i) << 8); return true; }
        case 0x1B: case 0x1C: digits(p.numbers++, c == 0x1C); insert(p, filled_in); return true;
        case 0x1E: digits(parameter() - 1, false); insert(p, filled_in); return true;
        case 0x00: case 0x17: case 0x1F: return true;
        default: return false;                                       // waits for time or a button: the original's text loop does that
        }
    }
    // Right-aligned: short numbers have wide gaps before them, or nothing at all.
    void digits(int i, bool small) {
        std::uint32_t value = std::uint32_t(look(0xEDBA + i) | look(0xEDC3 + i) << 8 | look(0xEDCC + i) << 16);
        const int places = look(0xEDD5 + i), count = places ? places + 1 : 7;
        set(filled_in + count, 0);
        for (int k = count; k-- > 0; value /= 10) set(filled_in + k, int('0' + value % 10));
        for (int k = 0; k + 1 < count && look(filled_in + k) == '0'; ++k) set(filled_in + k, places ? language::is_japanese() ? ' ' : 0x7E : 0x1F);
        set(filled_in, small ? 5 : language::is_japanese() ? 6 : 4);                               // a letter size takes the first place
    }
    bool name(Printing& p, int who) {
        int figure = who;
        if (who >= 0x0E) {
            const int slot = p.who;
            if (who != 0x7E && who != 0x7F) figure = look(0x323B);
            else if (slot >= 5) { if (who != 0x7F || slot < 13) return false; figure = 0; }      // enemies' names
            else figure = look(0xE80A + (who == 0x7E ? slot : look(0x3226 + slot)));
        }
        if (figure >= 0x10) figure = 0;
        int to = filled_in; set(to++, 0x15); set(to++, 0x82);
        std::string called; for (auto from = nth({0x71, 0x6AF6, 0x6C28}, figure).at; ; ++from) { const int c = look(0x71, from); if (!c) break; called += char(c); }
        if (const auto* other = story::other_words(game, called); other && other->size() < 60) called = *other;
        for (const char c : called) set(to++, std::uint8_t(c));
        set(to++, 0x14); set(to, 0);
        insert(p, filled_in); return true;
    }
};

template <bool (*work)(Screen&)> bool on_screen(Machine m) {
    if (!m.bus.vdc.enabled || m.cpu.mpr[1] != 0xF8 || m.cpu.mpr[2] != 0x68 || m.cpu.mpr[7] != 0x87) return false;
    m.bus.sync_now(m.cpu);
    if (m.bus.vdc.vram_dma_pending) { m.spend(300); return true; }              // a block is being copied: once more afterwards
    if (!picture_memory_ready(m)) return false;
    Screen s(m);
    if (!work(s) || !s.fine() || !s.finish_work(m.bus)) return false;
    if (s.background_changed) {
        const auto pc = m.cpu.pc; pce::push(m.bus, m.cpu, 0); pce::push(m.bus, m.cpu, 0);
        if (!directions::look_behind_everybody(m)) m.go_back();
        m.cpu.pc = pc;
    }
    if (s.looked()) { m.put(0x20F7, 2); m.video(0, 2); }
    m.cpu.p &= std::uint8_t(~pce::T);
    m.spend(40);
    if (s.forget_caller) { pce::pop(m.bus, m.cpu); pce::pop(m.bus, m.cpu); }
    if (s.then) { pce::push(m.bus, m.cpu, std::uint8_t((s.then - 1) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(s.then - 1)); }
    if (s.next) { m.cpu.a = std::uint8_t(s.with.a); m.cpu.x = std::uint8_t(s.with.x); m.cpu.y = std::uint8_t(s.with.y); m.cpu.pc = std::uint16_t(s.next); }
    else { if (s.x_after >= 0) m.cpu.x = std::uint8_t(s.x_after); m.go_back(); }
    return true;
}

} // namespace ed::menu
