// Runs the ORIGINAL picture of a fight beside the C++: two games from the same
// memory snapshot, with the same buttons pressed. In one of them the C++ does
// what it can. After every frame all memory, the stack, the graphics memory
// and every task's place have to be the same.
//   verify_fight CARD.ram FRAMES ROUNDS SEED SNAPSHOT...
#include "../src/port/fight_routines.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
using namespace ed;
using namespace ed::stage_memory;

namespace {
constexpr std::uint32_t low = 0x68u << 13, high = 0x88u << 13, ram_end = 0xF9u << 13;
struct Calls { std::string all; };
bool stand_in(pce::Bus& bus, pce::Cpu& s, Calls* calls = nullptr) {
    auto* ram = bus.bytes->data();
    if (s.pc == 0x419B && s.mpr[2] == 0x68) { ++ram[work(0x2241)]; return false; }                                                // waiting for the next picture
    if (s.pc < 0x3B00 || s.pc >= 0x3B30 || s.mpr[1] != 0xF8) return false;
    const auto stack = [&](int i) { return ram[work(std::uint32_t(0x2100 | std::uint8_t(s.sp + i)))]; };
    const int back = stack(1) | stack(2) << 8; const bool card = s.pc == 0x3B1E; const int call = card ? bus.read(s, std::uint16_t(back + 2)) : 0;
    if (card && (call >= 0xBA || call == 0x36)) return false;                                                                      // arithmetic runs for real
    if (calls) { char text[80]; if (s.pc != 0x3B0C && s.pc != 0x3B24) for (std::uint32_t i = 0; i < 8; ++i) ram[work(0x20F8 + i)] = 0; std::snprintf(text, sizeof text, "%04X.%02X a%02X x%02X %02X%02X%02X%02X%02X%02X%02X%02X ", s.pc, call, s.pc == 0x3B0C ? 0 : s.a, s.pc == 0x3B18 ? s.x : 0, ram[work(0x20F8)], ram[work(0x20F9)], ram[work(0x20FA)], ram[work(0x20FB)], ram[work(0x20FC)], ram[work(0x20FD)], ram[work(0x20FE)], ram[work(0x20FF)]); calls->all += text; }
    s.a = 0; s.p &= std::uint8_t(~pce::C); s.sp = std::uint8_t(s.sp + 2); s.pc = std::uint16_t(back + (card ? 4 : 1));
    return true;
}
bool scratch(std::uint32_t at) {
    static const std::set<std::uint32_t> known = [] {
        std::set<std::uint32_t> s;
        const auto span = [&](int bank, int from, int to) { for (int a = from; a <= to; ++a) s.insert(in_code(std::uint32_t(bank), std::uint32_t(a))); };
        const auto all = [&](int from, int to) { for (int a = from; a <= to; ++a) s.insert(work(std::uint32_t(a))); };
        all(0x2000, 0x2024); all(0x202A, 0x202B); all(0x202E, 0x203E); all(0x204A, 0x2053); all(0x205E, 0x2067); all(0x206F, 0x2070); all(0x2089, 0x208B); all(0x2095, 0x2096); all(0x209B, 0x209E); all(0x20A2, 0x20A3); all(0x20EC, 0x20FF); all(0x2100, 0x21FF);
        all(0x2BE9, 0x2BEB); all(0x2E61, 0x2E63); all(0x2EA5, 0x2F4B); all(0x3490, 0x358F); all(0x2F27, 0x2F2F); all(0x2FED, 0x2FED); all(0x3D26, 0x3D26); all(0x22BB, 0x22BB); all(0x2B81, 0x2B81);
        all(0x2040, 0x2040); all(0x2043, 0x2044); all(0x20F7, 0x20F7);
        for (int a : {0x48C8, 0x48DF, 0x48E5, 0x46EE, 0x46EF, 0x47A0, 0x47C7, 0x47EF, 0x4798, 0x4A07, 0x4A0D, 0x4A11, 0x4A16, 0x530C, 0x5317, 0x5321, 0x5327, 0x532E, 0x5628, 0x565D, 0x5666, 0x5D4C, 0x5D54, 0x5D58, 0x5D73, 0x5D7B, 0x5D7F, 0x5D8D, 0x5D8F, 0x5DB0, 0x5DB7}) span(0x68, a, a);
        for (int a : {0x657C, 0x657F, 0x6583, 0x659F, 0x65A2, 0x65A6, 0x65B4, 0x65B6, 0x65CC}) span(0x6B, a, a);
        for (int a = 0xE000; a < 0xE200; ++a) s.insert(stats(std::uint32_t(a)));                                                         // the unpacker's window
        span(0x68, 0x48B7, 0x48B8); span(0x68, 0x4E25, 0x4E25); span(0x68, 0x57CE, 0x57CF); span(0x68, 0x57E6, 0x57E7); span(0x68, 0x59C8, 0x59C8); span(0x68, 0x59E1, 0x59E1); span(0x68, 0x59EF, 0x59EF); span(0x68, 0x5E38, 0x5E38);
        for (int a : {0x5553, 0x5588, 0x5591, 0x5694, 0x56E0, 0x56EE, 0x551D, 0x5535}) span(0x68, a, a);
        for (int a : {0x613B, 0x6243, 0x6248, 0x6254, 0x6259, 0x633A, 0x633C, 0x6518, 0x651A, 0x676C}) span(0x6B, a, a);
        for (int a : {0x6025, 0x602E, 0x6036, 0x603F, 0x606E, 0x6077, 0x607F, 0x6088, 0x62F1, 0x6308, 0x6587, 0x6637, 0x6964, 0x69A3, 0x69AC, 0x69C5, 0x69C7, 0x69CC, 0x7257, 0x7259, 0x721C, 0x735B, 0x7362, 0x73A4, 0x73AB}) span(0x6D, a, a);
        for (int a : {0x6708, 0x6709, 0x673B, 0x673C}) span(0x6E, a, a);
        for (int a : {0x622C, 0x622D, 0x65EB, 0x65F0, 0x6B21, 0x6B28, 0x6B86, 0x6B93, 0x6BA7, 0x6D55, 0x6D68, 0x6D75, 0x6D85, 0x6D87}) span(0x69, a, a);
        // The arrow's digits, the panel, and what the original keeps inside its battle code for a moment.
        for (int a : {0x71F6, 0x71FB, 0x7218, 0x721D, 0x7249, 0x724E, 0x7258, 0x726F, 0x7270}) span(0x6B, a, a);
        for (int a : {0x600C, 0x6020, 0x6022, 0x6024, 0x6ECD, 0x6EDE, 0x6F42, 0x6F46, 0x6F7B, 0x6F7E, 0x6F81, 0x6F97, 0x7156}) span(0x70, a, a);
        for (int a : {0x6160}) span(0x6C, a, a);
        for (int a : {0x5340, 0x5350, 0x5356, 0x5366}) span(0x68, a, a);
        for (int a : {0x6C66, 0x6C82, 0x6C87}) span(0x6F, a, a);
        return s;
    }();
    return known.count(at);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 6) { std::puts("usage: verify_fight CARD.ram FRAMES ROUNDS SEED SNAPSHOT..."); return 2; }
    const auto read = [](const char* path) { std::vector<std::uint8_t> v(0x200000); std::ifstream f(path, std::ios::binary); if (!f.read(reinterpret_cast<char*>(v.data()), 0x200000)) { std::printf("cannot read %s\n", path); std::exit(2); } return v; };
    const auto card = read(argv[1]); const long frames = std::atol(argv[2]); const int rounds = std::atoi(argv[3]), seed = std::atoi(argv[4]);
    std::map<std::string, std::pair<long, long>> used; std::map<std::string, long> ended; long played = 0, wrong = 0;
    { const auto first = read(argv[5]); for (const auto& r : fight::live_table) if (!code_matches(r, first.data())) std::printf("%s: other code in this snapshot\n", r.name); }
    for (int file = 5; file < argc; ++file) for (int round = 0; round < rounds; ++round) {
        const auto scene = read(argv[file]); const auto both = std::make_unique<std::array<pce::Bus, 2>>(); std::array<pce::Cpu, 2> cpu; std::mt19937 g(unsigned(seed * 1000 + round)); const auto below = [&](unsigned n) { return unsigned(g() % n); };
        for (int i = 0; i < 2; ++i) {
            auto& bus = (*both)[i]; auto* ram = bus.bytes->data(); std::copy(scene.begin(), scene.end(), ram); std::copy(card.begin(), card.begin() + 0x40000, ram);
            for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
            for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
            bus.kind[0xF8] = pce::BankKind::ram; bus.kind[0xFF] = pce::BankKind::io; bus.vdc.enabled = bus.vdc.dma_enabled = bus.vce.enabled = true; bus.enable_adpcm();
            cpu[i].mpr = {0xFF, 0xF8, 0x68, 0x6A, 0x73, 0x74, 0x75, 0x87}; cpu[i].p = pce::I;
            std::mt19937 paint(7); for (auto& word : *bus.vdc.vram) word = std::uint16_t(paint());
            const std::span<const std::uint8_t> view{ram, bus.bytes->size()}; const int tiles = memory::word(view, work(0x2054));
            for (int y = 0; y < 32; ++y) for (int x = 0; x < 64; ++x) (*bus.vdc.vram)[std::size_t(background_cell(view, x, y))] = std::uint16_t(paint() % 4 ? tiles + paint() % 0x180 : paint());
        }
        // Now and then: other actions, health, conditions and things to use.
        const auto shuffle = [&](bool all) {
            for (int who = 0; who < 13; ++who) {
                const int hp = int(below(6) ? 200 + below(2000) : below(60)); const auto condition = std::uint8_t(below(5) ? 0 : 4 << below(5)); const auto turns = std::uint8_t(1 + below(3)), habits = std::uint8_t(below(64));
                std::array<std::uint8_t, 4> actions; for (auto& a : actions) a = std::uint8_t(who < 5 ? 1 + below(0x16) : 0x1F + below(26));
                std::array<std::uint8_t, 8> bag; for (auto& b : bag) { constexpr std::uint8_t things[] = {0, 0x43, 0x44, 0x46, 0x47, 0x4B, 0x4E, 0x57, 0x58, 0x5A, 0x5B, 0x64, 0x63}; b = things[below(13)]; }
                for (auto& bus : *both) {
                    auto* ram = bus.bytes->data(); const auto put = [&](std::uint32_t column, int v) { ram[stats(column) + who] = std::uint8_t(v); };
                    if (!ram[stats(0xE80A) + who] || ram[stats(0xE95C) + who] & 0x80) continue;
                    put(0xE87F, hp); put(0xE88C, hp >> 8); put(0xEABB, 0x20); put(0xEAC8, 8); put(0xE95C, condition); put(0xE969, turns); if (all && who >= 5) put(0xE928, habits);
                    if (all) for (int k = 0; k < 4; ++k) put(0xE8C0 + 13 * k, actions[std::size_t(k)]);
                    if (all && who < 5) for (int k = 0; k < 8; ++k) ram[stats(0xEA05) + who * 8 + k] = bag[std::size_t(k)];
                }
            }
        };
        if (round) shuffle(true);
        const bool on_their_own = round % 3 == 2; for (auto& bus : *both) bus.bytes->data()[work(0x35B7)] = on_their_own;
        std::string end = "the clock"; std::uint8_t pad = 0; bool differ = false; long frame = 0; std::string last;
        for (; frame < frames && end == "the clock" && !differ; ++frame) {
            const auto before = pad; if (!below(8)) { constexpr std::uint8_t ways[] = {0, 0, 0x10, 0x20, 0x40, 0x80, 0x30, 0x90, 0xC0, 0x60, 1, 1, 2, 4, 1, 0x41}; pad = ways[below(16)]; }
            const auto stir = std::uint8_t(g()); if (round && frame % 700 == 699) shuffle(false);
            last.clear();
            // Someone is hit, thrown back, fades ... without any reason.
            if (std::getenv("STIR") && frame % 23 == 5) {
                const auto who = below(13); const auto order = std::uint8_t(8 + below(7)), way = std::uint8_t(below(8)), times = std::uint8_t(1 + below(2)), calm = std::uint8_t(1 + below(5));
                for (auto& bus : *both) { auto* ram = bus.bytes->data(); const int task = ram[stats(0xEB4A) + who]; if (!ram[stats(0xE80A) + who] || task >= most_tasks || !(ram[work(0x2752) + task] & 0x80)) continue;
                    ram[work(0x2752) + task] = order; ram[work(0x2940) + task] = way; ++ram[work(0x35E2)]; if (order == 13) { ram[work(0x2882) + task] = times; ram[work(0x28CE) + task] = calm; } }
            }
            for (int i = 0; i < 2 && end == "the clock"; ++i) {
                auto& bus = (*both)[i]; auto& s = cpu[i]; auto* ram = bus.bytes->data();
                ram[work(0x2228)] = pad; ram[work(0x222D)] = ram[work(0x2634)] = std::uint8_t(pad & ~before); ++ram[work(0x2241)]; ++ram[work(0x2639)]; ram[work(0x224B)] = stir;
                for (const auto& [bank, address] : {std::pair{0x68, 0x5446}, {0x6B, 0x6053}, {0x68, 0x4CCF}}) {
                    s.mpr[3] = std::uint8_t(bank == 0x68 ? 0x6A : bank); s.sp = 0xF0; s.pc = std::uint16_t(address); pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);
                    long steps = 0;
                    try {
                        for (; steps < 900000 && s.pc != 0x1234; ++steps) {
                            if (stand_in(bus, s)) continue;
                            bool ours = false;
                            if (i && s.pc >> 14 == 1) for (const auto& r : fight::live_table) if (r.address == s.pc && r.bank == s.mpr[s.pc >> 13] && code_matches(r, ram)) {
                                if (r.run({bus, s})) { ++used[r.name].first; ours = true; last += r.name; last += ", "; break; }
                                ++used[r.name].second;
                            }
                            if (!ours && pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) { end = "the original stopping"; break; }
                        }
                    } catch (const pce::Fault&) { char text[60]; std::snprintf(text, sizeof text, "a missing device at %02X:%04X", s.mpr[s.pc >> 13], s.pc); end = text; break; }
                    if (steps >= 900000) { char text[60]; std::snprintf(text, sizeof text, "waiting for a device at %02X:%04X", s.mpr[s.pc >> 13], s.pc); end = text; break; }
                }
            }
            if (end != "the clock") break;
            const auto* a = (*both)[0].bytes->data(); const auto* b = (*both)[1].bytes->data(); int shown = 0; static const int show = std::getenv("SHOW") ? std::atoi(std::getenv("SHOW")) : 6;
            for (std::uint32_t at = low; at < ram_end; ++at) { if (at == high) at = work(0x2000); if (a[at] != b[at] && !scratch(at)) { differ = true; if (shown++ < 6) std::printf("%s round %d differs in frame %ld: %02X:%04X is %02X, C++ says %02X\n", argv[file], round, frame, at >> 13, at & 0x1FFF, a[at], b[at]); } }
            for (int i = 0; i < 32768; ++i) if ((*(*both)[0].vdc.vram)[i] != (*(*both)[1].vdc.vram)[i]) { differ = true; if (shown++ < show) std::printf("%s round %d differs in frame %ld: picture %04X is %04X, C++ says %04X\n", argv[file], round, frame, i, (*(*both)[0].vdc.vram)[i], (*(*both)[1].vdc.vram)[i]); }
            if (differ) std::printf("  after %s\n", last.c_str());
        }
        played += frame; wrong += differ; ++ended[differ ? "a difference" : end];
    }
    for (const auto& r : fight::live_table) std::printf("  %-20s %ld (left to the original %ld)\n", r.name, used[r.name].first, used[r.name].second);
    for (const auto& [why, count] : ended) std::printf("  %ld rounds ended by %s\n", count, why.c_str());
    std::printf("%ld frames, %ld rounds differ\n", played, wrong);
    return wrong != 0;
}
