// Runs the ORIGINAL walking code beside the C++ on random maps, crowds and
// parties, and compares the whole memory after every call.
#include "../src/port/walking_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <string>
using namespace ed;

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_walking SNAPSHOT [cases] [seed]"); return 2; }
    std::vector<std::uint8_t> clean(0x200000); std::ifstream f(argv[1], std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); return 2; }
    pce::Bus bus; for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram;
    auto* ram = bus.bytes->data(); const std::span<const std::uint8_t> view{ram, bus.bytes->size()};
    const long cases = argc > 2 ? std::atol(argv[2]) : 20000; std::mt19937 g(argc > 3 ? std::atoi(argv[3]) : 1994);
    const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    const auto word = [&](std::uint32_t at, int v) { ram[at] = std::uint8_t(v); ram[at + 1] = std::uint8_t(v >> 8); };
    // Working space of the replaced code, which nothing else reads afterwards.
    const auto scratch = [&](std::uint32_t at, const std::string& name) {
        const auto w = at >> 13; const auto a = at & 0x1FFF;
        if (w == 0xF8 && a >= 0x100 && a < 0x200) return true;                   // stack
        if (w == 0xF8) return a < 0x10 || a == 0x3C || (a >= 0x4A && a <= 0x67) || (a >= 0x89 && a <= 0x8B);
        if (w == 0x6D && name == "leader step") return a == 0x2F1 || a == 0x308 || a == 0xA02 || a == 0xA64 || (a >= 0xADE && a <= 0xAE2) || a == 0xBBC || a == 0xC2F || a == 0xC33 || (a >= 0xCC2 && a <= 0xCD2) || a == 0xCF9;
        if (w == 0x6D && name == "follow leader") return a == 0x637;
        if (w == 0x68) return a == 0xE25 || (a >= 0xE1A && a <= 0xE27);
        if (w == 0x6D && name == "walk a frame") return false;
        return false;
    };
    std::map<std::string, std::array<long, 3>> tally; std::map<std::string, long> results; long wrong = 0;
    // The slot machine is only in memory while it is being played.
    const auto absent = [&](const Routine& r) { return std::string(r.name) == "slot machine" && !code_matches(r, clean); };
    for (const auto& routine : walking_table) if (!absent(routine) && !code_matches(routine, clean)) { std::printf("%s: this isn't the original's code\n", routine.name); return 2; }
    for (long n = 0; n < cases; ++n) for (const auto& routine : walking_table) {
        if (absent(routine)) continue;
        std::copy(clean.begin(), clean.end(), ram); const std::string name = routine.name;
        // A map with walls of all sizes around the camera.
        const auto bank = std::uint32_t(ram[memory::work(0x2042)]) << 13; const unsigned full = below(4);
        const int thick = 1 + below(5);
        for (int row = 0; row < 64; ++row) for (int column = 0; column < 64; ++column) {
            if (row % thick && one_in(12) == false) { }
            ram[bank | ((0x1000 + row * 64 + column) & 0x1FFF)] = std::uint8_t((g() & 0xF7) | (below(8) < full + 1 ? 8 : 0));
        }
        if (thick > 1) for (int i = 0x1000; i < 0x2000; ++i) if (i % thick) ram[bank | i] = std::uint8_t((ram[bank | i] & 0xF7) | (ram[bank | (i - 1)] & 8));
        if (one_in(3)) for (int i = 0x1040; i < 0x2000; ++i) if (!one_in(4)) ram[bank | i] = ram[bank | (i - 16)];
        word(memory::camera_x, one_in(10) ? g() : below(200)); word(memory::camera_y, one_in(10) ? g() : below(200));
        ram[memory::work(0x2025)] = one_in(3) ? below(8) : 0; ram[memory::work(0x2026)] = one_in(3) ? below(8) : 0;
        const int who = below(memory::task_count), sprite = below(0x20); ram[memory::current_task] = std::uint8_t(who); ram[memory::task.sprite + who] = std::uint8_t(sprite);
        const int px = one_in(8) ? int(g()) : int(below(32)) * 8, py = one_in(8) ? int(g()) : int(below(28)) * 8;
        ram[memory::work(0x2D01) + sprite] = std::uint8_t(px); ram[memory::work(0x2D21) + sprite] = std::uint8_t(px >> 8); ram[memory::work(0x2D41) + sprite] = std::uint8_t(py); ram[memory::work(0x2D61) + sprite] = std::uint8_t(py >> 8);
        const int tx = memory::word(view, memory::camera_x) + (std::int16_t(px + ram[memory::work(0x2025)]) >> 3), ty = memory::word(view, memory::camera_y) + (std::int16_t(py + ram[memory::work(0x2026)]) >> 3);
        const int crowd = below(12); ram[memory::people_count] = std::uint8_t(crowd);
        for (int i = 0; i < crowd; ++i) {
            const int other = i == 0 ? who : int(below(memory::task_count)); ram[memory::people + i] = std::uint8_t(other);
            const int x = tx + int(below(9)) - 4, y = ty + int(below(9)) - 4;
            ram[memory::task.x + other] = std::uint8_t(x); ram[memory::task.x_high + other] = std::uint8_t(x >> 8); ram[memory::task.y + other] = std::uint8_t(y); ram[memory::task.y_high + other] = std::uint8_t(y >> 8);
            ram[memory::task.width + other] = std::uint8_t(1 + below(4)); ram[memory::task.height + other] = std::uint8_t(1 + below(3)); ram[memory::task.pixels_left + other] = std::uint8_t(one_in(2) ? 0 : below(9));
        }
        ram[memory::task.width + who] = std::uint8_t(1 + below(4)); ram[memory::task.height + who] = std::uint8_t(1 + below(4));
        for (int i = 0; i < 16; ++i) { ram[memory::met + i] = std::uint8_t(below(memory::task_count)); ram[memory::trail_x + i] = std::uint8_t(tx + int(below(7)) - 3); ram[memory::trail_y + i] = std::uint8_t(ty + int(below(7)) - 3); if (one_in(20)) ram[memory::trail_x + i] = std::uint8_t(g()); }
        ram[memory::trail_head] = std::uint8_t(below(16)); ram[memory::task.places_behind + who] = std::uint8_t(below(20)); ram[memory::leader_speed] = std::uint8_t(one_in(4) ? g() : 0x20 << below(2)); ram[memory::facing] = std::uint8_t(below(8));
        ram[memory::last_way] = std::uint8_t(below(8)); ram[memory::turning_side] = std::uint8_t(below(2)); ram[memory::work(0x206E)] = 8;
        ram[memory::modes] = std::uint8_t((ram[memory::modes] & 0xFC) | (one_in(6) ? 2 : 0) | below(2)); ram[memory::switches] = std::uint8_t((ram[memory::switches] & 0xF6) | (one_in(20) ? 0 : 1) | (one_in(20) ? 0 : 8));
        ram[memory::task.speed + who] = std::uint8_t(one_in(3) ? g() : 0x10 << below(4)); ram[memory::task.rest + who] = std::uint8_t(one_in(4) ? g() : below(16)); ram[memory::task.pixels_left + who] = std::uint8_t(below(9)); ram[memory::task.way + who] = std::uint8_t(below(8));
        if (one_in(3)) { const auto unit = std::uint8_t(1 + below(64)); for (int a : {0x458, 0x45D, 0x462, 0x467, 0x46C, 0x471, 0x476, 0x47B, 0x482}) ram[memory::in_code(0x6D, a)] = unit; }
        word(memory::leader_x, one_in(10) ? below(4000) : below(300)); word(memory::leader_y, one_in(10) ? below(4000) : below(300));
        for (auto a : {memory::camera_first_x, memory::camera_last_x, memory::camera_first_y, memory::camera_last_y}) word(a, one_in(20) ? below(4000) : below(280));
        ram[memory::encounter_steps] = std::uint8_t(g()); ram[memory::encounter_kind] = std::uint8_t(below(4)); ram[memory::encounter_rank] = std::uint8_t(below(30)); ram[memory::stats(0xE99D)] = std::uint8_t(1 + below(99));
        for (auto a : {memory::random_low, memory::random_high, memory::random_entropy}) ram[a] = std::uint8_t(g());

        const Registers in{std::uint8_t(below(8)), std::uint8_t(who), std::uint8_t(g())};
        auto& t = tally[name]; const auto want = routine.run(view, in, {});
        if (!want) { ++t[1]; continue; }
        std::vector<std::uint8_t> expected(ram, ram + 0x200000); for (const auto& w : want->writes) expected[w.address] = w.value;
        pce::Cpu s{}; s.mpr = {0xFF, 0xF8, 0x68, routine.bank, 0x73, 0x74, 0x75, 0x87}; s.a = in.a; s.x = in.x; s.y = in.y; s.sp = 0xEF; s.p = pce::I; s.pc = routine.address;
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33); bool back = false;
        try { for (int i = 0; i < 200000 && !back; ++i) { if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) break; back = s.pc == 0x1234; } } catch (const pce::Fault&) {}
        ++t[0]; std::string problem; char text[96];
        if (!back) problem = "original did not return";
        else if (want->carry && *want->carry != bool(s.p & pce::C)) problem = "carry";
        else if (want->a && *want->a != s.a) { std::snprintf(text, sizeof text, "a is %02X, C++ says %02X", s.a, *want->a); problem = text; }
        else if (want->x && *want->x != s.x) problem = "x"; else if (want->y && *want->y != s.y) problem = "y"; else if (want->zero && *want->zero != bool(s.p & pce::Z)) problem = "zero";
        else for (std::uint32_t at = 0; at < 0x200000; ++at) if (ram[at] != expected[at] && !scratch(at, name)) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], expected[at]); problem = text; break; }
        if (name == "leader step") ++results[*want->carry ? "blocked" : *want->a == in.a ? "went as asked" : "went another way"];
        if (name == "encounter check") ++results[*want->carry ? "battle" : "no battle"];
        if (!problem.empty()) { ++t[2]; if (wrong++ < 12) std::printf("MISMATCH %s case %ld (way %d): %s\n", name.c_str(), n, in.a, problem.c_str()); }
    }
    long all = 0; for (const auto& [name, t] : tally) { std::printf("%-16s %9ld compared, %6ld left to the original, %ld mismatches\n", name.c_str(), t[0], t[1], t[2]); all += t[0]; }
    for (const auto& [what, count] : results) std::printf("  %s: %ld\n", what.c_str(), count);
    std::printf("%ld comparisons, %ld mismatches\n", all, wrong);
    return wrong != 0;
}
