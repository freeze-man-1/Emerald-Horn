// Runs the ORIGINAL script engine and text routine beside the C++.
//   verify_story SNAPSHOT script [cases] [seed]     random commands, all of memory compared
//   verify_story SNAPSHOT text DISC.iso [every]     the game's lines of text, area by area
#include "../src/port/story_memory.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <set>
using namespace ed;

struct Original {
    pce::Bus bus; std::vector<std::uint8_t> clean;
    std::uint8_t* ram() { return bus.bytes->data(); }
    std::span<std::uint8_t> view() { return {ram(), bus.bytes->size()}; }
    std::uint8_t& work(int a) { return ram()[memory::work(a)]; }
    explicit Original(const char* path) : clean(0x200000) {
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); std::exit(2); }
        for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
        bus.kind[0xF8] = pce::BankKind::ram;
        reset();
    }
    void reset() { std::copy(clean.begin(), clean.end(), ram()); }
};

int script(Original& game, long cases, unsigned seed) {
    std::mt19937 g(seed); const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    std::vector<int> commands;
    for (int c : {0x03,0x04,0x05,0x0E,0x51,0x14,0x21,0x22,0x23,0x33,0x34,0x44,0x4A,0x40,0x27,0x29,0x5F,0x67,0x81,0x82,0xA0,0xA2,0xB0,0xB1,0xB2,0xB3,0xB4,0xB8,0xB9}) commands.push_back(c);
    for (int c = 0xA4; c < 0xB0; ++c) commands.push_back(c);
    for (int c = 0xC0; c < 0xF2; ++c) commands.push_back(c);
    std::map<int, std::array<long, 3>> tally; long wrong = 0; std::map<std::uint32_t, long> surprises;
    // Zero page temporaries, multiplication registers and patched instructions.
    const auto scratch = [](std::uint32_t at) {
        static const std::set<std::uint32_t> known = [] { std::set<std::uint32_t> s;
            for (int a : {0x2000,0x2001,0x2002,0x2003,0x2004,0x2005,0x2023,0x203D,0x203E,0x2F29,0x2F2A,0x2F2B,0x2024,0x22BB,0x3D26,0x2095,0x2096,0x209B,0x209C,0x209D,0x209E}) s.insert(memory::work(a));
            for (int a = 0x20EC; a < 0x2100; ++a) s.insert(memory::work(a));
            s.insert(memory::in_code(0x68, 0x48B7)); s.insert(memory::in_code(0x68, 0x48B8)); return s; }();
        return known.count(at) || (at >= memory::work_ram + 0x180 && at < memory::work_ram + 0x200);
    };
    for (long n = 0; n < cases; ++n) for (const int command : commands) {
        game.reset(); auto* ram = game.ram(); auto& t = tally[command];
        const int thread = below(24), bank = 0x73, other = 0x74 + below(4);
        const std::uint16_t at = std::uint16_t(0x8000 + below(0x3F00));
        const auto script_byte = [&](int offset) -> std::uint8_t& { return ram[(std::uint32_t(bank) << 13) + offset]; };
        for (int i = 0; i < 16; ++i) script_byte(at - 0x8000 + i) = std::uint8_t(one_in(2) ? g() : below(12));
        script_byte(at - 0x8000) = std::uint8_t(command);
        const auto operand = [&](int i) -> std::uint8_t& { return script_byte(at - 0x8000 + i); };
        game.work(0x2093) = std::uint8_t(at); game.work(0x2094) = std::uint8_t(at >> 8); game.work(0x2097) = std::uint8_t(thread);
        const int depth = 8 + 2 * below(40); game.work(0x2092) = std::uint8_t(depth);
        for (int i = 0; i < depth; ++i) game.work(0x2100 + i) = std::uint8_t(i & 1 ? (one_in(3) ? g() : 0) : (one_in(3) ? g() : below(5)));
        if (one_in(4)) for (int i = 0; i < 2; ++i) game.work(0x2100 + depth - 4 + i) = game.work(0x2100 + depth - 2 + i);
        for (int a : {0x2068, 0x206A}) { game.work(a) = std::uint8_t(below(12)); game.work(a + 1) = std::uint8_t(one_in(4)); }
        game.work(0x206C) = std::uint8_t(below(12)); game.work(0x206D) = std::uint8_t(below(12));
        for (int a : {0x2099, 0x209A, 0x2249, 0x224A, 0x224B, 0x3471, 0x3472, 0x3473}) game.work(a) = std::uint8_t(g());
        game.work(0x20A1) = 0; game.work(0x2B08 + thread) = 0; game.work(0x2AE2 + thread) = std::uint8_t(2 + below(6)); game.work(0x2ABC + thread) = std::uint8_t(bank);
        game.work(0x2F49) = std::uint8_t(bank); game.work(0x20A4) = std::uint8_t(below(20)); game.work(0x2FEF) = std::uint8_t(below(24)); game.work(0x327A) = std::uint8_t(below(29));
        for (int i = 0; i < 40; ++i) ram[memory::stats(0xED54 + i)] = std::uint8_t(below(24));
        for (int i = 0; i < 38; ++i) game.work(0x298C + i) = std::uint8_t(below(32));
        ram[memory::stats(0xEDB9)] = std::uint8_t(below(9));
        if (command == 0x22 || command == 0x23) { operand(1) = std::uint8_t(below(13) | (one_in(2) ? 0x80 : 0)); operand(2) = std::uint8_t(below(13)); }
        if (command == 0x33 || command == 0x34) { operand(1) = std::uint8_t(below(4) | (one_in(2) ? 0x80 : 0)); operand(2) = std::uint8_t(one_in(4) ? 0xFF : one_in(4) ? 0x80 : below(40)); }
        if (command == 0x44 || command == 0x4A) { operand(1) = std::uint8_t(below(9) | (one_in(2) ? 0x80 : 0)); operand(2) = std::uint8_t(one_in(4) ? 0xFF : one_in(4) ? 0x80 : below(40)); }
        if (command == 0x40) operand(1) = std::uint8_t(one_in(4) ? 0xFF : below(40));
        if (command == 0x29) operand(2) = std::uint8_t(below(6));
        if (command >= 0xD0 && command < 0xE0) operand(1) = std::uint8_t(below(command & 8 ? 0x31 : 0x73));
        if (command == 0xB1) operand(2) &= 0x7F;
        if (command == 0xB0) {                                   // what a call would have left behind
            const std::uint8_t frame[] = {std::uint8_t(g()), std::uint8_t(0x80 | below(0x3F)), std::uint8_t(bank + below(3)), std::uint8_t(below(29)), std::uint8_t(below(20)), 0};
            std::copy(frame, frame + 6, &game.work(0x2100 + depth - 6));
        }
        if (command == 0xA0 || command == 0xA2) {                // a table of scripts, sometimes without the right one
            const int table = below(0x7000), id = 1 + below(60), entries = below(12), right = one_in(4) ? -1 : int(below(entries + 1));
            const auto far = [&](int offset) -> std::uint8_t& { return ram[(std::uint32_t(bank) << 13) + 0x4000 + offset % 0x9000]; };
            for (int i = 0; i <= entries; ++i) { const int e = table + 3 * i; far(e) = std::uint8_t(i == right ? id : 61 + below(100)); far(e + 1) = std::uint8_t(g()); far(e + 2) = std::uint8_t(below(0x80)); }
            far(table + 3 * (entries + 1)) = 0; const int offset = 0x4000 + table;
            operand(1) = std::uint8_t(id);
            if (command == 0xA0) { operand(2) = std::uint8_t(offset); operand(3) = std::uint8_t(offset >> 8); }
            else {
                const int who = below(20); operand(2) = std::uint8_t(one_in(3) ? 0x80 : who); game.work(0x2099) = std::uint8_t(who);
                game.work(0x20A7) = std::uint8_t(other + 8); game.work(0x20A5) = 0x40; game.work(0x20A6) = 0x81;
                const auto cast = (std::uint32_t(other + 8) << 13) + 0x140 + who * 2; ram[cast] = std::uint8_t(offset); ram[cast + 1] = std::uint8_t(offset >> 8);
            }
        }
        const std::array<std::uint8_t, 8> map{0xFF, 0xF8, 0x68, 0x6E, std::uint8_t(bank), std::uint8_t(bank + 1), std::uint8_t(bank + 2), 0x87};
        MappedMemory ours(game.view(), map, true);
        if (!story::step(ours)) { ++t[1]; continue; }
        ++t[0];
        std::vector<std::uint8_t> expected(ram, ram + 0x200000); std::set<std::uint32_t> promised;
        for (const auto& [place, value] : ours.kept) { expected[place] = value; promised.insert(place); }
        pce::Cpu s{}; s.mpr = map; s.sp = 0xFB; s.p = pce::I; s.pc = story::next_command; s.x = std::uint8_t(thread);
        bool back = false;
        try { for (int i = 0; i < 20000 && !back; ++i) { if (pce::interpret_step(game.bus, s, ~0ULL) != pce::Exit::executed) break; back = s.pc == story::next_command; } } catch (const pce::Fault&) {}
        std::string problem; char text[90];
        if (!back) { std::snprintf(text, sizeof text, "original ended at %02X:%04X", s.mpr[s.pc >> 13], s.pc); problem = text; }
        else for (std::uint32_t p = 0xD0000; p < 0x1F2000; ++p) {
            if (p == 0x10E000) p = 0x1F0000;
            if (ram[p] == expected[p] || (scratch(p) && !promised.count(p))) continue;
            ++surprises[p]; if (problem.empty()) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", p >> 13, p & 0x1FFF, ram[p], expected[p]); problem = text; }
        }
        if (problem.empty() && (s.mpr[4] != ours.map[4] || s.mpr[5] != ours.map[5])) problem = "shows another part of the area data";
        if (problem.empty()) continue;
        ++wrong; if (t[2]++ < 2) std::printf("MISMATCH command %02X (%02X %02X %02X): %s\n", command, operand(1), operand(2), operand(3), problem.c_str());
    }
    long total = 0; for (const auto& [c, t] : tally) { total += t[0]; if (t[2] || !t[0]) std::printf("command %02X: %ld compared, %ld left to the original, %ld mismatches\n", c, t[0], t[1], t[2]); }
    for (const auto& [p, count] : surprises) if (count > 3) std::printf("  %02X:%04X (%ld)\n", p >> 13, p & 0x1FFF, count);
    std::printf("%zu commands, %ld comparisons, %ld mismatches\n", tally.size(), total, wrong);
    return wrong != 0;
}

// Codes that no line of text has, apart from the numbers after other codes.
bool odd_codes(const std::string& line) {
    for (std::size_t i = 0; i < line.size(); ++i) switch (line[i]) {
        case 2: case 3: case 0x10: case 0x11: case 0x13: case 0x15: case 0x1D: case 0x1E: ++i; break;
        case 4: case 5: case 8: case 9: case 11: return true;
    }
    return false;
}

int text(Original& game, const char* disc, int every) {
    std::ifstream f(disc, std::ios::binary); std::vector<std::uint8_t> iso((std::istreambuf_iterator<char>(f)), {});
    long areas = 0, lines = 0, wrong = 0, n = 0, letters = 0, too_long = 0;
    for (std::size_t offset = 0; offset + 0x20000 < iso.size(); offset += 2048) {
        if (offset % 0x40000 != 0x1000 || offset >= 0x1800000 || offset == 0x13C1000) continue;     // areas in use, see tools/disc.py
        const auto* h = &iso[offset];
        if (h[0] != 0x4C || h[3] != 0x4C || h[6] != 0x4C || h[2] >> 5 != 3 || h[5] >> 5 != 3) continue;
        const int scripts = h[9] * 0x2000 + (h[10] | h[11] << 8), table = h[12] * 0x2000 + (h[13] | h[14] << 8);
        if (scripts <= 15 || table <= scripts || table >= 0x18000) continue;
        ++areas; game.reset();
        std::copy(h, h + 0x1A000, game.ram() + (std::uint32_t(0x73) << 13)); game.work(0x203F) = 0x73;      // as if we had walked in
        const story::AreaText ours(game.view());
        const int base = h[12] * 0x2000; int first = 0x10000, last_start = -1;
        for (int group = 0; table - base + group * 2 < first && group < 128; ++group) {
            const int start = h[table + group * 2] | h[table + group * 2 + 1] << 8;
            if (!start) continue;
            first = std::min(first, start); if (start == last_start || group == 1) continue; last_start = start;
            int end = 0x10000; for (int k = 0; table - base + k * 2 < first; ++k) { const int v = h[table + k * 2] | h[table + k * 2 + 1] << 8; if (v > start) end = std::min(end, v); }
            // Count the strings that end inside this group.
            int from = start, count = 0; { Unpacker u([&] { return h[base + from++]; }); while (from <= std::min(end, start + 0x6000) && count < 200) if (!u.next()) ++count; }
            int blank = 0;
            for (int number = 0; number < count - 1; ++number) {
                if (n++ % every) continue;
                const auto line = ours.prepare(group, number);
                // The last group's length isn't stored: what follows it isn't text.
                if (end == 0x10000 && (line.empty() ? ++blank > 8 : odd_codes(line) || line.size() > 230)) break;
                if (line.size() > 240) { ++too_long; continue; }
                pce::Cpu s{}; s.mpr = {0xFF, 0xF8, 0x68, 0x6E, 0x73, 0x74, 0x75, 0x87}; s.sp = 0xF0; s.p = pce::I; s.pc = story::prepare_checked; s.a = std::uint8_t(number);
                game.work(0x20AB) = std::uint8_t(group); game.work(0x207E) = 0x23; game.work(0x207F) = 0x31;
                pce::push(game.bus, s, 0x12); pce::push(game.bus, s, 0x33); bool back = false;
                try { for (long i = 0; i < 40000000 && !back; ++i) { if (pce::interpret_step(game.bus, s, ~0ULL) != pce::Exit::executed) break; back = s.pc == 0x1234; } } catch (const pce::Fault&) {}
                ++lines; letters += long(line.size());
                const int end_at = game.work(0x207E) | game.work(0x207F) << 8;
                if (back && end_at == 0x3123 + int(line.size()) && !std::memcmp(&game.work(0x3123), line.data(), line.size()) && !game.work(end_at)) continue;
                if (wrong++ < 8) { std::printf("MISMATCH area %zX group %02X line %d (%s)\n  C++ : %s\n", offset, group, number, back ? "returned" : "stuck", ours.plain(line).c_str());
                    std::string theirs; for (int a = 0x3123; a < 0x3223 && game.work(a); ++a) theirs += char(game.work(a)); std::printf("  game: %s\n", ours.plain(theirs).c_str()); }
            }
        }
    }
    std::printf("%ld areas, %ld lines, %ld characters, %ld mismatches, %ld longer than the message buffer\n", areas, lines, letters, wrong, too_long);
    return wrong != 0;
}

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: verify_story SNAPSHOT script [cases] [seed] | text DISC.iso [every]"); return 2; }
    Original game(argv[1]);
    if (std::string(argv[2]) == "text") return text(game, argv[3], argc > 4 ? std::atoi(argv[4]) : 1);
    return script(game, argc > 3 ? std::atol(argv[3]) : 200, argc > 4 ? unsigned(std::atoi(argv[4])) : 1994);
}
