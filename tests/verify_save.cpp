// Packs, reads and moves the menu cursor with the ORIGINAL code beside the C++.
#include "../src/port/save_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <string>
using namespace ed;

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_save SNAPSHOT [cases] [seed] [file for sample saves]"); return 2; }
    std::vector<std::uint8_t> clean(0x200000); std::ifstream f(argv[1], std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); return 2; }
    pce::Bus bus; for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram;
    auto* ram = bus.bytes->data(); const std::span<const std::uint8_t> view{ram, bus.bytes->size()};
    const long cases = argc > 2 ? std::atol(argv[2]) : 2000; std::mt19937 g(argc > 3 ? std::atoi(argv[3]) : 1994);
    std::ofstream samples; if (argc > 4) samples.open(argv[4], std::ios::binary);
    const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    const auto scratch = [](std::uint32_t at) {
        const auto bank = at >> 13, a = at & 0x1FFF;
        if (bank == 0xF8) return (a >= 0x100 && a < 0x200) || a < 0x12 || (a >= 0x31 && a <= 0x35) || a == 0x81 || a == 0xFC || a == 0xFD || a == 0x73 || a == 0x74;
        if (bank == 0x6B) return a == 0x1370 || a == 0x1420 || a == 0x151F || a == 0x1520 || a == 0x154B;
        return bank == 0x6D && (a == 0x16DF || a == 0x16E9);
    };
    std::map<std::string, std::array<long, 3>> tally; long wrong = 0, damaged = 0, found = 0;
    for (const auto& routine : save_table) if (!code_matches(routine, clean)) { std::printf("%s: this isn't the original's code\n", routine.name); return 2; }
    for (long n = 0; n < cases; ++n) for (const auto& routine : save_table) {
        std::copy(clean.begin(), clean.end(), ram); const std::string name = routine.name; Registers in{0xFE, 0, 0};
        SaveGame s; memory::each_saved_place(s, [&](auto&, auto... at) { ((ram[at] = std::uint8_t(one_in(3) ? 0 : g())), ...); });
        std::array<std::uint8_t, 5> order{0, 1, 2, 3, 4}; std::shuffle(order.begin(), order.end(), g); std::copy(order.begin(), order.end(), ram + memory::work(0x3226));
        if (one_in(2)) in = {0x34, 0x90, 0};
        if (name == "unpack save") {
            auto bytes = pack_save(memory::read_game(view));
            if (one_in(4)) { bytes[below(save_size)] ^= std::uint8_t(1 << below(8)); ++damaged; } else if (one_in(20)) for (auto& b : bytes) b = std::uint8_t(g());
            std::copy(bytes.begin(), bytes.end(), ram + *routines::save_buffer(in));
            memory::each_saved_place(s, [&](auto&, auto... at) { ((ram[at] = std::uint8_t(g())), ...); });
            ram[memory::save_part] = 0xFF;
        }
        if (name == "menu cursor") {
            const int menu = below(0x26), count = 1 + below(14), start = below(20); ram[memory::work(0x202C)] = std::uint8_t(menu); ram[memory::work(0x3251)] = std::uint8_t(start);
            const auto list = memory::stats(0xEC54) + start; ram[list] = std::uint8_t(count);
            const int columns = 1 + below(4); for (int i = 0; i < count; ++i) { ram[list + 1 + i * 2] = std::uint8_t(one_in(12) ? below(64) : 2 + i % columns * 11); ram[list + 2 + i * 2] = std::uint8_t(one_in(12) ? below(64) : 1 + i / columns * 2); }
            ram[memory::work(0x2752) + menu] = std::uint8_t(below(count)); ram[memory::work(0x27C4) + menu] = std::uint8_t(below(2)); in.a = std::uint8_t(below(12));
        }
        auto& t = tally[name]; const auto want = routine.run(view, in, {});
        if (!want) { ++t[1]; continue; }
        std::vector<std::uint8_t> expected(ram, ram + 0x200000); for (const auto& w : want->writes) expected[w.address] = w.value;
        pce::Cpu c{}; c.mpr = {0xFF, 0xF8, 0x68, routine.bank, 0x73, 0x74, 0x75, 0x87}; c.a = in.a; c.x = in.x; c.sp = 0xEF; c.p = pce::I; c.pc = routine.address;
        pce::push(bus, c, 0x12); pce::push(bus, c, 0x33); bool back = false; const int target = want->go_on ? want->go_on : 0x1234;
        try { for (int i = 0; i < 900000 && !back; ++i) { if (pce::interpret_step(bus, c, ~0ULL) != pce::Exit::executed) break; back = c.pc == target || (want->go_on && (c.pc == 0x771A || c.pc == 0x7710)); } } catch (const pce::Fault&) {}
        ++t[0]; std::string problem; char text[96];
        if (!back) problem = "original did not return"; else if (c.pc != target) problem = "went elsewhere";
        else if (want->carry && *want->carry != bool(c.p & pce::C)) problem = "carry"; else if (want->x && *want->x != c.x) problem = "x";
        else { for (std::uint32_t at = 0; at < 0x200000; ++at) if (ram[at] != expected[at] && !scratch(at)) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], expected[at]); problem = text; break; }
            for (const auto& w : want->writes) if (problem.empty() && ram[w.address] != expected[w.address] && (name != "unpack save") && !(want->go_on == 0x7710)) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", w.address >> 13, w.address & 0x1FFF, ram[w.address], w.value); problem = text; } }
        if (want->go_on == 0x771A) ++found;
        if (!problem.empty()) { ++t[2]; if (wrong++ < 12) std::printf("MISMATCH %s case %ld: %s\n", name.c_str(), n, problem.c_str()); }
        if (name == "pack save" && samples) samples.write(reinterpret_cast<char*>(ram + *routines::save_buffer(in)), save_size);
    }
    long all = 0; for (const auto& [name, t] : tally) { std::printf("%-12s %8ld compared, %ld left to the original, %ld mismatches\n", name.c_str(), t[0], t[1], t[2]); all += t[0]; }
    std::printf("%ld damaged saves, %ld cursor moves found an option\n%ld comparisons, %ld mismatches\n", damaged, found, all, wrong);
    return wrong != 0;
}
