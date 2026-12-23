// Runs the ORIGINAL code for letters, line breaks and windows beside the C++ on
// random windows, texts and screens, and compares main memory and picture memory.
#include "../src/port/letter_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
using namespace ed;

namespace {
bool read_file(const char* name, std::vector<std::uint8_t>& to, std::size_t size) { std::ifstream f(name, std::ios::binary); return bool(f.read(reinterpret_cast<char*>(to.data()), std::streamsize(size))); }

// Working space of the replaced code, which is always filled before it is used.
bool scratch(std::uint32_t at) {
    const auto bank = at >> 13; const int a = int(at & 0x1FFF);
    if (bank == 0xF8) return a < 3 || (a >= 0x20 && a <= 0x24) || a == 0x2BB || (a >= 0x3A && a <= 0x3E) || a == 0x6F || a == 0x70 || a == 0x75 || a == 0x76 || (a >= 0xF8 && a <= 0xFF && a != 0xF9) || (a >= 0x100 && a < 0x200)
        || (a >= 0xE61 && a <= 0xE63) || (a >= 0xEA5 && a < 0xF26) || (a >= 0xF29 && a < 0xF40) || (a >= 0x10D9 && a < 0x1119) || (a >= 0x1490 && a < 0x1590) || a == 0x1D26 || a == 0x1D27;
    static const std::set<int> main{0x8B7, 0x8B8, 0x19C8, 0x19E1, 0x19EF}, font{0x1A5E, 0x1A5F, 0x1A72, 0x1A78, 0x1A7E}, word{0x3FC, 0x3E9, 0x400}, caption{0x838},
        paint{0x160, 0x191, 0x1C3, 0x1F7, 0x206, 0x236, 0x27E, 0x421, 0x422, 0x7F4, 0x80B, 0x87E, 0x891, 0x97F, 0x980, 0xD8F, 0xD9A, 0xDA3, 0xDC2, 0xDD6, 0xEEF, 0xF18, 0x10C7, 0x11CA, 0x1871, 0x18D2, 0x1917};
    return bank == 0x68 ? main.count(a) : bank == 0x69 ? caption.count(a) : bank == 0x6B ? font.count(a) : bank == 0x6C ? paint.count(a) : bank == 0x71 && word.count(a);
}
void prepare(pce::Bus& bus) {
    for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram; bus.enable_vdc();
}
}

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: verify_letters SNAPSHOT SYSTEM_CARD [cases] [seed]"); return 2; }
    std::vector<std::uint8_t> clean(0x200000), card(0x40000);
    if (!read_file(argv[1], clean, clean.size()) || !read_file(argv[2], card, card.size())) { std::puts("cannot read the files"); return 2; }
    std::copy(card.begin(), card.end(), clean.begin());
    pce::Bus original, ours; prepare(original); prepare(ours);
    auto* ram = original.bytes->data(); auto& video = *original.vdc.vram; const std::span<const std::uint8_t> view{ram, 0x200000};
    const long cases = argc > 3 ? std::atol(argv[3]) : 2000; std::mt19937 g(argc > 4 ? std::atoi(argv[4]) : 1994);
    const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    const auto set = [&](std::uint32_t at, unsigned v) { ram[at] = std::uint8_t(v); };
    struct Tally { long compared = 0, left = 0, wrong = 0; std::uint64_t cycles = 0; }; std::map<std::string, Tally> tally; std::map<std::string, long> seen; long wrong = 0;
    for (const auto& r : letter_table) if (!code_matches(r, clean.data())) { std::printf("%s: this isn't the original's code\n", r.name); return 2; }
    for (const auto& r : letter_rules) if (!code_matches(r, clean)) { std::printf("%s: this isn't the original's code\n", r.name); return 2; }

    const auto scene = [&](bool dialogue) {
        std::copy(clean.begin(), clean.end(), ram);
        // Pages in use, by windows, figures and text, with gaps between.
        const auto clear = [&](int at, int n) { std::fill_n(ram + memory::work(at), n, 0); };
        clear(0x2DA1, 0xC4); clear(0x2FF5, 0xC2); std::vector<int> pages; const bool full = one_in(3); int blocks = 0, used = 0, text_tiles = 0; const int crowded = below(4) ? 3 : 1;
        for (int page = 0x10; page < 0x70 && blocks < 90;) {
            if (one_in(crowded) && crowded > 1) { page += 1 + below(3); continue; }
            const bool text = one_in(3) && pages.size() < 60; const int size = text ? 1 : 1 + below(4);
            if (page + size > 0x80) break;
            set(memory::work(0x2DA1 + blocks), page); set(memory::work(0x2E01 + blocks), page + size); ++blocks; used += size; if (text) pages.push_back(page);
            page += size;
        }
        set(memory::work(0x2E64), used); std::shuffle(pages.begin(), pages.end(), g); std::vector<int> tiles;
        for (std::size_t i = 0; i < pages.size(); ++i) {
            unsigned bits = full || one_in(2) ? 0xFFFF : g() & 0xFFFF; if (!bits) bits = 1;
            set(memory::work(0x2FF5 + i), pages[i]); set(memory::work(0x3035 + i), bits); set(memory::work(0x3075 + i), bits >> 8);
            for (int b = 0; b < 16; ++b) if (bits >> b & 1) tiles.push_back(pages[i] << 4 | b);
        }
        text_tiles = int(tiles.size()); set(memory::work(0x30B5), text_tiles); set(memory::work(0x30B6), text_tiles >> 8);
        std::shuffle(tiles.begin(), tiles.end(), g);
        for (auto& w : video) w = std::uint16_t(g());
        for (int at : {0x220C, 0x220D, 0x2210, 0x2211}) set(memory::work(at), g());
        // A window, with text in some of its tiles and frame or picture in others.
        const int width = dialogue ? 19 : one_in(3) ? 30 : 3 + below(30), height = dialogue ? 11 : one_in(5) ? 3 : one_in(4) ? 9 : 3 + below(26);
        set(memory::window_width, width); set(memory::window_height, height); set(memory::window_left, below(33)); set(memory::window_top, below(30));
        const int first = g() & 0xFFFF, papers = below(3); set(memory::frame_first, first); set(memory::frame_first + 1, first >> 8); set(memory::frame_pictures, below(0x7F));
        const int paper = below(16) << 4; set(memory::in_code(0x6C, 0x6195), paper); set(memory::in_code(0x6C, 0x61C1), below(16) << 4);
        for (int i = 0; i < 0x800; ++i) video[i] = std::uint16_t(below(3) && !tiles.empty() ? tiles[one_in(5) ? below(unsigned(tiles.size())) : i % tiles.size()] | below(16) << 12 : papers == 0 ? first + 1 + below(9) : (g() & 0x7FF) | (papers == 1 ? paper << 8 : below(16) << 12));
        for (int at : {0x6210, 0x621D, 0x622A}) set(memory::in_code(0x6C, at), one_in(2) ? 0 : 3);
        set(memory::text_modes, (g() & 0xF5) | (one_in(3) ? 8 : 0) | (one_in(2) ? 2 : 0)); set(memory::pool_modes, g()); set(memory::kana_modes, one_in(5) ? g() : 0); set(memory::window_modes, g());
        set(memory::line_start, 1 + below(2)); set(memory::first_line, 1 + below(2));
        set(memory::pen_x, one_in(4) ? ram[memory::line_start] : below(unsigned(width * 2))); set(memory::pen_y, one_in(3) ? 2 : one_in(2) ? std::max(0, height * 2 - 6 + int(below(7))) : below(unsigned(height * 2)));
        set(memory::pen_rest, below(4)); set(memory::centred, dialogue && one_in(2) ? below(40) : 0); set(memory::only_measuring, one_in(12)); set(memory::narrow_font, below(2));
        set(memory::screen_x, below(64)); set(memory::screen_y, below(60));
        for (std::size_t i = 0; i < std::size(memory::last_pen); ++i) set(memory::last_pen[i], ram[memory::pen_now[i]]);
        if (one_in(3)) set(memory::last_pen[below(6)], g());
        set(memory::letter, one_in(10) ? '0' + below(10) : 0x20 + below(0x5F)); set(memory::text_style, below(4) | (one_in(3) ? 0x80 : 0)); set(memory::menu_number, below(0x40));
        set(memory::keep_frame, one_in(15)); set(memory::keep_no_background, one_in(15)); set(memory::background_page, 0);
        if (blocks && !one_in(4)) for (int tries = 0; tries < 20; ++tries) { const int page = ram[memory::work(0x2DA1) + below(unsigned(blocks))]; if (std::find(pages.begin(), pages.end(), page) == pages.end()) { set(memory::background_page, page); break; } }
    };
    const auto start = [](std::uint8_t bank, std::uint16_t address) { pce::Cpu s{}; s.mpr = {0xFF, 0xF8, 0x68, bank, 0x73, 0x74, 0x75, 0x87}; s.sp = 0xDF; s.p = pce::I; s.pc = address; return s; };
    const auto run = [&](pce::Cpu& s, std::initializer_list<int> ends) {
        try { for (int i = 0; i < 4000000; ++i) { if (pce::interpret_step(original, s, ~0ULL) != pce::Exit::executed) return false; for (const int end : ends) if (s.pc == end) return true; } } catch (const pce::Fault&) {}
        return false;
    };
    const auto differs = [&](const std::uint8_t* expected, const std::array<std::uint16_t, 32768>& picture) {
        char text[96]; 
        for (std::uint32_t at = 0; at < 0x200000; ++at) if (ram[at] != expected[at] && !scratch(at)) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], expected[at]); return std::string(text); }
        for (int at = 0; at < 32768; ++at) if (video[at] != picture[at]) { std::snprintf(text, sizeof text, "picture %04X is %04X, C++ says %04X", at, video[at], picture[at]); return std::string(text); }
        return std::string();
    };
    for (long n = 0; n < cases; ++n) {
        for (const auto& r : letter_table) {
            const std::string name = r.name; scene(name == "letter" && one_in(3));
            if (name == "window frame") set(memory::keep_frame, 0);
            if (name == "keep background") set(memory::keep_no_background, 0);
            std::copy_n(ram, 0x200000, ours.bytes->data()); *ours.vdc.vram = video; ours.vdc.selected = original.vdc.selected = 5;
            auto a = start(r.bank, r.address), b = a; a.x = b.x = a.y = b.y = 0;
            for (auto [bus, cpu] : {std::pair{&original, &a}, std::pair{&ours, &b}}) { pce::push(*bus, *cpu, 0x12); pce::push(*bus, *cpu, 0x33); }
            auto& t = tally[name]; const int code = ram[memory::letter];
            const bool small = name.starts_with("small"), scrolls = !small && name == "letter" && ram[memory::pen_y] + 4 > ram[memory::window_height] * 2 - 1;
            const bool narrow = ram[memory::narrow_font], bold = ram[memory::text_modes] & 8, clear = ram[memory::window_modes] & 0x20; 
            if (!r.run(Machine{ours, b})) { ++t.left; continue; }
            const auto cycles = a.cycles; const bool back = run(a, {0x1234}); ++t.compared; t.cycles += a.cycles - cycles;
            auto problem = !back ? "original did not return" : b.pc != 0x1234 || b.sp != a.sp ? "return" : original.vdc.selected != ours.vdc.selected ? "port" : differs(ours.bytes->data(), *ours.vdc.vram);
            if (name == "letter") { ++seen[narrow ? "narrow font" : bold ? "bold font" : "normal font"]; if (clear) ++seen["see-through"]; if (scrolls) ++seen["letter that scrolls the text"]; }
            // What a renderer would be told about the letters.
            text_notes.clear();
            if (!problem.empty()) { ++t.wrong; if (wrong++ < 12) std::printf("MISMATCH %s case %ld (letter %02X, window %dx%d): %s\n", name.c_str(), n, code, view[memory::window_width], view[memory::window_height], problem.c_str()); }
        }
        for (const auto& r : letter_rules) {
            const std::string name = r.name; scene(false);
            const Registers in{std::uint8_t(name == "letter width" ? below(0x80) : below(140)), 0, 0};
            auto& t = tally[name]; const auto want = r.run(view, in, {});
            if (!want) { ++t.left; continue; }
            std::vector<std::uint8_t> expected(ram, ram + 0x200000); for (const auto& w : want->writes) expected[w.address] = w.value;
            auto a = start(r.bank, r.address); a.a = in.a; pce::push(original, a, 0x12); pce::push(original, a, 0x33);
            const bool back = run(a, {0x1234, want->go_on ? 0x6403 : 0x1234, want->go_on ? 0x6411 : 0x1234}); ++t.compared;
            std::string problem = !back ? "original did not return" : want->go_on && want->go_on != a.pc ? "the other way" : want->a && *want->a != a.a ? "width" : differs(expected.data(), video);
            if (want->go_on) ++seen[want->go_on == 0x6403 ? "word goes to the next line" : "word fits"];
            if (!problem.empty()) { ++t.wrong; if (wrong++ < 12) std::printf("MISMATCH %s case %ld: %s\n", name.c_str(), n, problem.c_str()); }
        }
    }
    // Whole messages through the original's own text loop, once all original and
    // once with every new routine put in the way the game does it.
    long steps = 0;
    for (long n = 0; n < cases; ++n) {
        scene(one_in(2)); set(memory::only_measuring, 0); set(memory::keep_frame, 0); set(memory::window_modes, ram[memory::window_modes] & 0xF7);
        set(memory::text_style, 0); set(memory::kana_modes, 0); for (int at : {0x2B57, 0x2B56, 0x2B5C, 0x2B7F, 0x2B80}) set(memory::work(at), 0);
        set(memory::in_code(0x68, 0x5E89), 0); set(memory::work(0x2B81), 0); set(memory::work(0x207C), 0x23); set(memory::work(0x207D), 0x31);
        if (ram[memory::window_width] > 30) set(memory::window_width, 30);
        // As in the game: no other text is on the screen yet, and every tile is shown once.
        set(memory::frame_first, 0xF0 + below(6)); set(memory::frame_first + 1, below(16) << 4);
        { const letters::Desk desk(original); for (int i = 0; i < 0x800; ++i) if (desk.pool.owns(video[i] & 0xFFF)) video[i] = desk.frame().part(FramePart::inside); }
        std::string text;
        for (int length = 1 + int(below(200)); length > 0; --length) switch (below(24)) {
            case 0: text += '\r'; break;
            case 1: text += char(4 + below(3)); break;
            case 2: text += char(0x0E + below(2)); break;
            case 3: text += '\x15'; text += char(1 + below(7)); break;
            case 4: text += "?!-"[below(3)]; break;
            case 5: case 6: case 7: text += char(0x80 + below(0x50)); break;
            case 8: case 9: case 10: case 11: text += ' '; break;
            default: text += char('a' + below(26));
        }
        for (std::size_t i = 0; i <= text.size(); ++i) set(memory::work(0x3123 + std::uint32_t(i)), i < text.size() ? std::uint8_t(text[i]) : 0);
        std::copy_n(ram, 0x200000, ours.bytes->data()); *ours.vdc.vram = video; ours.vdc.selected = original.vdc.selected = 5;
        text_notes.clear();
        auto a = start(0x71, 0x6000), b = a; for (auto [bus, cpu] : {std::pair{&original, &a}, std::pair{&ours, &b}}) { pce::push(*bus, *cpu, 0x12); pce::push(*bus, *cpu, 0x33); }
        const bool back = run(a, {0x1234}); bool too = false; const std::span<const std::uint8_t> game{ours.bytes->data(), 0x200000};
        try {
            for (int i = 0; back && i < 4000000 && !too; ++i, too = b.pc == 0x1234) {
                bool done = false;
                for (const auto& r : letter_table) if (r.address == b.pc && b.mpr[3] == r.bank && code_matches(r, game.data()) && r.run(Machine{ours, b})) { done = true; ++steps; break; }
                if (!done) for (const auto& r : letter_rules) if (r.address == b.pc && b.mpr[3] == r.bank && code_matches(r, game)) if (const auto e = r.run(game, {b.a, b.x, b.y}, {})) {
                    for (const auto& w : e->writes) (*ours.bytes)[w.address] = w.value;
                    if (e->a) { b.a = *e->a; b.nz(b.a); }
                    if (e->go_on) b.pc = e->go_on; else { const int low = pce::pop(ours, b), high = pce::pop(ours, b); b.pc = std::uint16_t((low | high << 8) + 1); }
                    done = true; ++steps; break;
                }
                if (!done && pce::interpret_step(ours, b, ~0ULL) != pce::Exit::executed) break;
            }
        } catch (const pce::Fault& f) { std::printf("fault %s\n", f.what()); }
        // A renderer that draws the letters it is told about gets the same dots.
        const letters::Desk desk(ours);
        for (int tile = 0x100; tile < 0x700; ++tile) if (const auto* note = text_notes.find(tile, desk.tile(tile)); note && !note->mixed) {
            Tile redrawn{}; if (!note->pieces.front().see_through) std::fill_n(redrawn.begin(), 8, 0x00FF);
            for (const auto& piece : note->pieces) {
                const auto shape = piece.letter.font == LetterName::small ? letters::small_letter(desk, piece.letter.code) : letters::text_letter(desk, piece.letter.code, piece.letter.font == LetterName::narrow, piece.letter.bold);
                for (int row = 0; row < shape.height; ++row) for (int dot = 0; dot < 8; ++dot) {
                    const int x = piece.x + dot, y = piece.y + row; if (x < 0 || x > 7 || y < 0 || y > 7) continue;
                    const bool on = shape.rows[row] >> (7 - dot) & 1; if (!on && dot >= shape.width) continue;
                    const int colour = on ? 1 + 2 * piece.number : piece.see_through ? 0 : 1;
                    for (int bit = 0; bit < 4; ++bit) { const int mask = 1 << (7 - x + (bit & 1) * 8); auto& w = redrawn[y + (bit > 1 ? 8 : 0)]; w = std::uint16_t(colour >> bit & 1 ? w | mask : w & ~mask); }
                }
            }
            ++seen["tiles redrawn from the notes"]; if (redrawn != desk.tile(tile)) { ++seen["tiles redrawn from the notes, but different"]; ++wrong; }
        }
        auto& t = tally["whole message"];
        if (!back) { ++t.left; continue; }                       // the original ran out of tiles
        const auto problem = !too ? "didn't come back" : differs(ours.bytes->data(), *ours.vdc.vram); ++t.compared; t.cycles += a.cycles;
        if (!problem.empty()) { ++t.wrong; if (wrong++ < 12) std::printf("MISMATCH whole message case %ld (%zu letters): %s\n", n, text.size(), problem.c_str()); }
    }
    seen["new routines used inside whole messages"] = steps;
    long all = 0; for (const auto& [name, t] : tally) { std::printf("%-16s %8ld compared, %6ld left to the original, %ld mismatches, about %llu cycles\n", name.c_str(), t.compared, t.left, t.wrong, static_cast<unsigned long long>(t.compared ? t.cycles / std::uint64_t(t.compared) : 0)); all += t.compared; }
    for (const auto& [what, count] : seen) std::printf("  %s: %ld\n", what.c_str(), count);
    std::printf("%ld comparisons, %ld mismatches\n", all, wrong);
    return wrong != 0;
}
