// Runs the ORIGINAL menu code beside the C++ from states taken from the running
// game, changed at random, until each goes back to waiting. Compares all memory,
// picture memory, the stack and where it goes on.
#include "../src/port/menu_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
using namespace ed;

namespace {
bool read_file(const std::string& name, std::uint8_t* to, std::size_t size) { std::ifstream f(name, std::ios::binary); return bool(f.read(reinterpret_cast<char*>(to), std::streamsize(size))); }

// Working space of the replaced code, which is always filled before it is used.
bool scratch(std::uint32_t at, int depth, int sp) {
    const auto bank = at >> 13; const int a = int(at & 0x1FFF);
    if (bank == 0xF8) return a < 0x20 || (a >= 0x20 && a <= 0x24) || a == 0x2BB || a == 0x2A || a == 0x2B || (a >= 0x37 && a <= 0x3E) || (a >= 0x5E && a <= 0x65) || a == 0x6F || a == 0x70 || a == 0x71 || a == 0x72 || a == 0x75 || a == 0x76 || (a >= 0x7C && a <= 0x7F) || a == 0xAC || a == 0x8F || a == 0x90 || (a >= 0xF7 && a <= 0xFF)
        || (a >= 0x100 && a <= 0x100 + sp) || (a >= 0xB58 && a <= 0xB81) || (a >= 0xE61 && a <= 0xE63) || (a >= 0xEA5 && a < 0xF26) || (a >= 0xF29 && a < 0xF40) || (a >= 0x10D9 && a < 0x1119) || (a >= 0x1123 && a < 0x1200) || (a >= 0x1490 && a < 0x1590) || a == 0x1D26 || a == 0x1D27;
    if (bank == 0x87) return (a >= 0xB94 + depth && a < 0xBD4) || (a >= 0x78E && a < 0x7A8);
    static const std::map<int, std::set<int>> code{
        {0x68, {0x8B7, 0x8B8, 0x19C8, 0x19E1, 0x19EF, 0xAED, 0x115A, 0x11E7, 0x127A, 0x1281, 0x17E6, 0x17E7, 0x17CE, 0xA82, 0xA83}}, {0x69, {0x838}}, {0x6A, {0x99E, 0x99F, 0x9A2, 0x9A3, 0x1006, 0x0EF6, 0xF16, 0xF18, 0xF35, 0xF84, 0xF89, 0xEDC, 0x12A6, 0x12AB, 0x12D1, 0x12CB, 0x1297, 0x139C}}, {0x6B, {0x243, 0x248, 0x254, 0x259, 0x1A5E, 0x1A5F, 0x1A72, 0x1A78, 0x1A7E}},
        {0x6C, {0x160, 0x169, 0x191, 0x1C3, 0x1F7, 0x206, 0x236, 0x27E, 0x421, 0x422, 0x7F4, 0x80B, 0x87E, 0x891, 0x97F, 0x980, 0xD8F, 0xD9A, 0xDA3, 0xDC2, 0xDD6, 0xEEF, 0xF18, 0x10C7, 0x11CA, 0x1871, 0x18D2, 0x1917}},
        {0x6D, {0x16DF, 0x16E9, 0x186D}}, {0x70, {0xA2}}, {0x71, {0x1ECB, 0x1E21, 0x1E29, 0x1E2A, 0x1E3C, 0x1E7E, 0x37E, 0x339, 0x379, 0x370, 0x3FC, 0x3E9, 0x400, 0x412, 0x417, 0x41B, 0x426, 0x42B, 0x430, 0x434, 0x439, 0x1EC}}};
    if (bank == 0x68 && a >= 0x1E89 && a < 0x1EB0) return true;
    if (bank == 0x71 && ((a >= 0x1E80 && a < 0x1E9B) || (a >= 0x43E && a < 0x459))) return true;
    const auto it = code.find(int(bank)); return it != code.end() && it->second.count(a);
}
void prepare(pce::Bus& bus) {
    for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram; bus.enable_vdc();
}
struct State { std::uint32_t index; pce::Cpu cpu{}; std::vector<std::uint16_t> video; std::vector<std::pair<std::uint32_t, std::array<std::uint8_t, 256>>> pages; };
State load(const std::filesystem::path& path) {
    State s; std::ifstream f(path, std::ios::binary); const auto get = [&](void* p, std::size_t n) { return bool(f.read(static_cast<char*>(p), std::streamsize(n))); };
    get(&s.index, 4); get(&s.cpu.pc, 2); get(&s.cpu.a, 1); get(&s.cpu.x, 1); get(&s.cpu.y, 1); get(&s.cpu.sp, 1); get(&s.cpu.p, 1); get(s.cpu.mpr.data(), 8);
    s.video.resize(32768); get(s.video.data(), 65536);
    std::uint32_t at; std::array<std::uint8_t, 256> bytes; while (get(&at, 4) && get(bytes.data(), 256)) s.pages.emplace_back(at, bytes);
    return s;
}
}

int main(int argc, char** argv) {
    if (argc < 4) { std::puts("usage: verify_menu SNAPSHOT SYSTEM_CARD STATES [variants] [seed] [only]"); return 2; }
    std::vector<std::uint8_t> clean(0x200000);
    if (!read_file(argv[1], clean.data(), clean.size())) return 2;
    const auto base = clean; if (!read_file(argv[2], clean.data(), 0x40000)) return 2;
    pce::Bus original, ours; prepare(original); prepare(ours); auto* ram = original.bytes->data(); auto* mine = ours.bytes->data();
    const int variants = argc > 4 ? std::atoi(argv[4]) : 20; std::mt19937 g(argc > 5 ? std::atoi(argv[5]) : 1994); const std::string only = argc > 6 ? argv[6] : "";
    const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    struct Tally { long compared = 0, left = 0, wrong = 0, stuck = 0; }; std::map<std::string, Tally> tally; long wrong = 0;
    std::vector<std::filesystem::path> files; for (const auto& f : std::filesystem::directory_iterator(argv[3])) files.push_back(f.path()); std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        const auto state = load(file); const auto& r = menu::live_table[state.index]; if (!only.empty() && std::string(r.name).find(only) == std::string::npos) continue;
        for (int n = 0; n < variants; ++n) {
            std::copy(clean.begin(), clean.end(), ram); for (const auto& [at, bytes] : state.pages) if (at >= 0x40000) std::copy(bytes.begin(), bytes.end(), ram + at);
            std::copy(state.video.begin(), state.video.end(), original.vdc.vram->begin());
            const auto set = [&](std::uint32_t at, unsigned v) { ram[at] = std::uint8_t(v); }; const auto work = [](int at) { return memory::work(std::uint32_t(at)); }; const auto stats = [](int at) { return memory::stats(std::uint32_t(at)); };
            // Not run here: sounds (only noted), and showing a picture while a window opens.
            for (int i = 0; const int b : {0x8D, 0xFF, 0x5F, 0x60}) set(memory::in_code(0x68, 0x4ACD + i++), unsigned(b));
            set(memory::in_code(0x68, 0x4A6A), 0x60); set(memory::in_code(0x68, 0x4194), 0x60); set(memory::in_code(0x68, 0x5FFF), 0);
            const int me = ram[work(0x202C)];
            if (n) {
                const auto item = [&] { return below(4) ? below(item_count) : 0; };
                if (one_in(2)) { for (int i = 4; i > 0; --i) std::swap(ram[work(0x3226 + i)], ram[work(0x3226) + below(unsigned(i + 1))]); }
                if (one_in(2)) for (int i = 0; i < 5; ++i) set(stats(0xE80A + i), one_in(4) ? 0u : one_in(6) ? 0x80 | (1 + below(12)) : i < 2 && one_in(2) ? i + 1 : 1 + below(14));
                if (one_in(2)) for (int i = 0; i < 13; ++i) if (i < 5) { set(stats(0xE99D + i), 1 + below(130)); for (int t : {0xE88C, 0xEAC8, 0xE83E, 0xE858, 0xE872, 0xE8A6}) set(stats(t + i), below(4)); for (int t : {0xE87F, 0xEABB, 0xE831, 0xE84B, 0xE865, 0xE899, 0xE8B3}) set(stats(t + i), g()); }
                if (one_in(2)) { for (int i = 0; i < 40; ++i) set(stats(0xEA05 + i), item()); for (int k = 0; k < 4; ++k) for (int i = 0; i < 5; ++i) set(stats(0xE9D1 + 13 * k + i), item()); }
                if (one_in(2)) for (int i = 0; i < 0x80; ++i) set(stats(0xECF4 + i), g());
                if (one_in(3)) for (int i = 0; i < 3; ++i) set(stats(0xE7AE + i), g());
                if (one_in(2)) set(work(0x2088), g()); 
                if (one_in(2)) set(work(0x2634), one_in(3) ? 0 : one_in(2) ? 1u << below(8) : g());
                if (one_in(4)) set(work(0x2228), g());
                if (one_in(3)) set(work(0x3223), below(5)); if (one_in(4)) set(work(0x20AE), below(5));
                if (one_in(2)) set(work(0x2A24 + me), one_in(3) ? 0 : one_in(4) ? 0x80 | (1 + below(4)) : one_in(8) ? 0xFF : one_in(5) && std::string(r.name) == "item list: cursor" ? 0x40 | below(4) : 1 + below(8));
                if (one_in(3)) { const int menu = ram[work(0x2091)]; if (menu < 38) { set(work(0x2752 + menu), below(8)); set(work(0x2778 + menu), g()); } }
                const std::string name = r.name;
                if (name.starts_with("item list")) { if (one_in(2)) set(memory::in_code(0x6A, 0x6A27), one_in(2) ? 0xFF : 1u << below(5)); if (one_in(3)) set(memory::in_code(0x6A, 0x6A28), below(5)); if (one_in(3)) set(work(0x3250), below(24)); if (one_in(3)) for (int i = 0; i < 24; ++i) set(stats(0xEBD4 + i), item()); if (one_in(3)) set(memory::in_code(0x6A, 0x6A2B), one_in(3) ? 0x80 : one_in(3) ? 0x40 | below(5) : below(5)); set(memory::in_code(0x6A, 0x6A2A), std::max(0, ram[work(0x3250)] - ram[memory::in_code(0x6A, 0x6A26)])); }
                if (name.starts_with("item details") && one_in(2)) { set(memory::in_code(0x69, 0x7C49), item()); if (one_in(3)) set(memory::in_code(0x69, 0x7C4B), ram[memory::in_code(0x69, 0x7C49)]); }
                if (name.starts_with("text at") || name == "item name" || name == "person") {}
            }
            if (std::string(r.name) == "equip: which" && ram[work(0x2A24 + me)] - 1u < 8) {      // the list lets nobody put on what can't be worn
                const int number = ram[stats(0xEA05) + ram[work(0x3226 + ram[work(0x3223)])] * 8 + ram[work(0x2A24 + me)] - 1]; if (!(memory::read_item({ram, 0x200000}, number).kind & 0x0F)) continue;
            }
            std::copy_n(ram, 0x200000, mine); *ours.vdc.vram = *original.vdc.vram; ours.vdc.selected = original.vdc.selected = 2;
            auto a = state.cpu, b = state.cpu; a.p |= pce::I; b.p |= pce::I; if (n && (std::string(r.name) == "item name")) a.a = b.a = std::uint8_t(below(item_count));
            const std::uint8_t sp = std::uint8_t(a.sp + 2); const int back = int(ram[work(0x2100 + ((a.sp + 1) & 0xFF))] | ram[work(0x2100 + ((a.sp + 2) & 0xFF))] << 8) + 1; 
            auto& t = tally[r.name];
            if (!r.run(Machine{ours, b})) { ++t.left; continue; }
            const auto finish = [&](pce::Bus& bus, pce::Cpu& s) {
                try { for (long i = 0; i < 12000000; ++i) { if (s.pc == back && s.sp == sp && (*bus.bytes)[memory::in_code(0x68, 0x506C)] == 0x9C) return true; if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) return false; } } catch (const pce::Fault&) {}
                return false;
            };
            const bool a_back = finish(original, a), b_back = finish(ours, b);
            if (!a_back) { ++t.stuck; if (b_back && t.stuck < 3) std::printf("%s variant %d of %s: the original doesn't come back (%04X)\n", r.name, n, file.filename().c_str(), a.pc); continue; }
            ++t.compared; std::string problem = b_back ? "" : "ours doesn't come back"; char line[120];
            const int depth = ram[work(0x208C)];
            for (std::uint32_t at = 0x40000; at < 0x200000 && problem.empty(); ++at) if (ram[at] != mine[at] && !scratch(at, depth, sp)) { std::snprintf(line, sizeof line, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], mine[at]); problem = line; }
            for (int at = 0; at < 32768 && problem.empty(); ++at) if ((*original.vdc.vram)[at] != (*ours.vdc.vram)[at]) { std::snprintf(line, sizeof line, "picture %04X is %04X, C++ says %04X", at, (*original.vdc.vram)[at], (*ours.vdc.vram)[at]); problem = line; }
            if (!problem.empty()) { ++t.wrong; if (wrong++ < 40 && t.wrong < 4) std::printf("MISMATCH %s variant %d of %s: %s\n", r.name, n, file.filename().c_str(), problem.c_str()); }
        }
    }
    long total = 0; for (const auto& [name, t] : tally) { std::printf("%-28s %6ld compared, %5ld left to the original, %ld wrong%s\n", name.c_str(), t.compared, t.left, t.wrong, t.stuck ? (", " + std::to_string(t.stuck) + " never end").c_str() : ""); total += t.compared; }
    std::printf("%ld cases, %ld mismatches\n", total, wrong); return wrong != 0;
}
