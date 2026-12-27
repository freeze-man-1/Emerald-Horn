// Runs the ORIGINAL stage directions beside the C++ on random scenes made from
// memory snapshots, and compares all memory, the graphics memory, the stack and
// where the code goes on.
//   verify_directions CARD.ram cases seed SNAPSHOT...
//   verify_directions CARD.ram play FRAMES seed SNAPSHOT...    whole frames of the game with and without the C++
#include "../src/port/direction_routines.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
using namespace ed;
using namespace ed::stage_memory; namespace stage_memory = ed::stage_memory;

namespace {
constexpr std::uint32_t low = 0x68u << 13, high = 0x88u << 13, ram_end = 0xF9u << 13;
struct Memory { std::vector<std::uint8_t> area, ram; std::array<std::uint16_t, 32768> vram; };

// No disc and no sound here: those calls of the card return at once. What they
// were asked for is noted, to be compared.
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

struct Test {
    std::unique_ptr<pce::Bus> bus = std::make_unique<pce::Bus>(); std::uint8_t* ram = bus->bytes->data(); std::mt19937 g;
    std::vector<std::vector<std::uint8_t>> scenes; const std::vector<std::uint8_t>* scene = nullptr;
    std::span<std::uint8_t> view() { return {ram, bus->bytes->size()}; }
    unsigned below(unsigned n) { return unsigned(g() % n); } bool one_in(unsigned n) { return !below(n); }
    std::uint8_t& w(int at) { return ram[work(std::uint32_t(at))]; } std::uint8_t& e(int at) { return ram[stats(std::uint32_t(at))]; }
    void word(int at, int v) { w(at) = std::uint8_t(v); w(at + 1) = std::uint8_t(v >> 8); }
    int word(int at) { return w(at) | w(at + 1) << 8; }
    Memory save() { Memory m; m.area.assign(ram + low, ram + high); m.ram.assign(ram + work(0x2000), ram + ram_end); m.vram = *bus->vdc.vram; return m; }
    void load(const Memory& m) { std::copy(m.area.begin(), m.area.end(), ram + low); std::copy(m.ram.begin(), m.ram.end(), ram + work(0x2000)); *bus->vdc.vram = m.vram; }

    std::vector<int> walkers; int script = 0;
    // Everybody somewhere else, looking and walking another way, on other ground.
    void prepare() {
        scene = &scenes[below(unsigned(scenes.size()))];
        std::copy(scene->begin() + low, scene->begin() + high, ram + low); std::copy(scene->begin() + work(0x2000), scene->begin() + ram_end, ram + work(0x2000));
        for (int a : {0x2249, 0x224A, 0x224B, 0x2639}) w(a) = std::uint8_t(g());
        const int cx = 8 + int(below(200)), cy = 8 + int(below(200)); word(0x2046, cx); word(0x2048, cy);
        word(0x2F53, one_in(4) ? cx + int(below(3)) - 1 : 0); word(0x2F57, one_in(4) ? cy + int(below(3)) - 1 : 0); word(0x2F51, one_in(4) ? cx + int(below(3)) - 1 : 0x200); word(0x2F55, one_in(4) ? cy + int(below(3)) - 1 : 0x200);
        const bool still = one_in(2); word(0x220C, int(g() & 0xFFFF) & (still ? ~7 : ~0)); word(0x2210, int(g() & 0x1FF) & (still ? ~7 : ~0)); w(0x2025) = w(0x220C) & 7; w(0x2026) = w(0x2210) & 7;
        // Walls, and heights of scenery.
        const auto map = std::uint32_t(w(0x2042)) << 13; const unsigned full = below(6);
        for (std::uint32_t i = 0; i < 0x1000; ++i) if (one_in(3)) ram[map | 0x1000 | i] = std::uint8_t((ram[map | 0x1000 | i] & 0xF3) | (below(8) < full ? 4 << below(2) : 0));
        const int tiles = std::max(1, word(0x2057));
        if (one_in(2)) for (std::uint32_t i = 0; i < 0x1000; ++i) if (one_in(4)) { const int t = int(below(unsigned(std::min(tiles, 512)))); ram[map | i] = std::uint8_t(t); ram[map | 0x1000 | i] = std::uint8_t((ram[map | 0x1000 | i] & 0xFE) | t >> 8); }
        if (one_in(2)) for (int i = 0; i < 0x200; ++i) if (one_in(3)) e(0xF400 + i * 2) = std::uint8_t(g());
        for (auto& v : *bus->vdc.vram) v = std::uint16_t(g());
        const Surroundings ground(view());
        for (int y = -1; y < 31; ++y) for (int x = -1; x < 63; ++x) {
            const int t = ground.tile(cx + x, cy + y, false) + w(0x2054), l = ground.tile(cx + x, cy + y, true) & 0xF1;
            (*bus->vdc.vram)[std::size_t(stage_memory::background_cell(view(), x, y))] = std::uint16_t((t & 0xFF) | ((l + w(0x2055) + (t >> 8)) & 0xFF) << 8);
        }
        if (one_in(3)) { const int x0 = int(below(20)), y0 = int(below(20)); for (int y = y0; y < y0 + 9; ++y) for (int x = x0; x < x0 + 14; ++x) (*bus->vdc.vram)[std::size_t(stage_memory::background_cell(view(), x, y))] = std::uint16_t(0x100 + below(20)); }
        w(0x2081) = std::uint8_t((one_in(4) ? 0x40 : 0) | below(2)); w(0x2080) = one_in(12) ? 0x10 : one_in(2) ? 4 : 0; w(0x2082) = one_in(12) ? 0x10 : 0; w(0x2083) = one_in(12); w(0x2084) = one_in(12); w(0x20F3) = one_in(6) ? 8 : 0xC8;
        w(0x2086) = std::uint8_t((w(0x2086) & 0xF4) | 9 | (one_in(4) ? 2 : 0)); w(0x2088) = std::uint8_t(below(2)); w(0x20A1) = one_in(3);
        walkers.clear();
        for (int t = 0; t < most_tasks; ++t) if (w(0x266C + t) && w(0x298C + t) < 32 && w(0x2C7F + w(0x298C + t))) walkers.push_back(t);
        for (int t : walkers) {
            const int f = w(0x298C + t), x = (still ? 8 * int(below(34)) - 8 : int(below(290)) - 16) - w(0x2025), y = (still ? 8 * int(below(32)) - 8 : int(below(270)) - 16) - w(0x2026);
            w(0x2D01 + f) = std::uint8_t(x); w(0x2D21 + f) = std::uint8_t(x >> 8); w(0x2D41 + f) = std::uint8_t(y); w(0x2D61 + f) = std::uint8_t(y >> 8);
            const int tx = cx + ((x + w(0x2025)) >> 3), ty = cy + ((y + w(0x2026)) >> 3);
            w(0x2752 + t) = std::uint8_t(tx); w(0x2778 + t) = std::uint8_t(tx >> 8); w(0x279E + t) = std::uint8_t(ty); w(0x27C4 + t) = std::uint8_t(ty >> 8);
            w(0x27EA + t) = std::uint8_t(1 + below(3)); w(0x2810 + t) = std::uint8_t(1 + below(2));
            constexpr std::uint8_t habits[] = {5, 0x86, 7, 0x88, 0x89, 0x8A, 0x8B, 0x8D, 0x8E, 0x92, 0x93, 0x94, 0x90, 0x91, 0x8C, 0x85, 0x87, 0x82, 0x84, 1, 0x80, 3, 0x15, 0xC0, 0x84, 0, 0x55, 0x82, 0x43, 0xC2, 1, 0x84, 0x84, 0x89, 0x8A, 0x4A, 0x8F, 0xCF};
            w(0x28CE + t) = habits[below(38)]; w(0x28F4 + t) = std::uint8_t(one_in(3) ? below(8) : one_in(3) ? 0x40 | below(8) : one_in(6) ? 8 << below(3) : 0xFF);
            w(0x2940 + t) = std::uint8_t(one_in(3) ? g() : 0x10 << below(4)); w(0x2966 + t) = std::uint8_t(below(16)); w(0x291A + t) = std::uint8_t(1 + below(8)); w(0x2A4A + t) = std::uint8_t(below(12)); w(0x28A8 + t) = std::uint8_t(one_in(4) ? 2 + 2 * below(3) : 12);
            w(0x2A70 + t) = std::uint8_t(below(32)); w(0x2882 + t) = std::uint8_t(0x20 * below(6)); w(0x2A96 + t) = std::uint8_t(g() & (one_in(2) ? 0xFF : 0xF0)); w(0x2B2E + t) = std::uint8_t(below(16)); w(0x2ABC + t) = std::uint8_t(one_in(3) ? 0 : one_in(3) ? 1 + below(24) : g());
            w(0x2836 + t) = std::uint8_t(one_in(2) ? cx + below(50) - 9 : below(250)); w(0x2B08 + t) = std::uint8_t(one_in(2) ? cy + below(50) - 9 : below(250));
            constexpr std::uint8_t covers[] = {0, 0, 0x12, 0x1B, 0x24, 0x2D, 0x36, 0x3F, 0x48, 0x51, 0x14, 1, 2};
            w(0x285C + t) = covers[below(13)]; if (one_in(3)) w(0x2CC1 + f) ^= std::uint8_t(4 << below(3) >> below(2));
            w(0x29B2 + t) = 0xC7; w(0x29D8 + t) = 0x6E;
        }
        // The script that is running: a task of its own, first in the list.
        for (script = 0; w(0x266C + script);) ++script;
        w(0x266C + script) = 0x10; w(0x2644 + script) = w(0x266A); w(0x266A) = std::uint8_t(script); w(0x298C + script) = 0xFF;
        const int bank = 0x73, at = 0x8000 + int(below(0x3FF0));
        word(0x2093, at); w(0x2ABC + script) = std::uint8_t(bank); w(0x2097) = std::uint8_t(script); w(0x202C) = std::uint8_t(script); w(0x2092) = std::uint8_t(2 * below(40));
        for (int i = 0; i < 8; ++i) operand(i) = std::uint8_t(one_in(2) ? g() : below(12));
        w(0x20A4) = std::uint8_t(below(48)); if (one_in(2)) for (int i = 0; i < 48; ++i) if (!(e(0xED54 + i) & 0x80) && one_in(3)) w(0x20A4) = std::uint8_t(i);
        word(0x2099, one_in(2) ? int(g()) : int(below(50))); w(0x3283) = std::uint8_t(one_in(2) ? g() : 16 + below(32));
        w(0x2FEB) = std::uint8_t(below(8)); word(0x2068, cx + int(below(32))); word(0x206A, cy + int(below(30))); word(0x204C, cx + int(below(60)) - 14); word(0x204E, cy + int(below(60)) - 14);
        w(0x3230) = std::uint8_t(0x11 * (1 + below(4))); word(0x3231, cx + int(below(32))); word(0x3233, cy + int(below(32))); w(0x3235) = std::uint8_t(0x20 * below(6)); w(0x3236) = std::uint8_t(9 * below(8)); w(0x3237) = 0x10; w(0x3238) = std::uint8_t(g()); w(0x3239) = std::uint8_t(below(16)); w(0x323A) = std::uint8_t(below(8));
        for (int i = 0; i < 16; ++i) { e(0xE318 + i) = std::uint8_t(cx + int(below(32))); e(0xE328 + i) = std::uint8_t(cy + int(below(30))); }
        w(0x2FF4) = std::uint8_t(below(16)); w(0x322D) = std::uint8_t(0x10 << below(3)); w(0x322E) = std::uint8_t(0x20 << below(2));
    }
    // Tiles that the disc would have brought into the sound chip's memory: some of another area.
    void fill_chip() {
        const std::span<const std::uint8_t> other{scenes[scenes.size() > 4 ? 4 : 0]}; auto& chip = bus->adpcm.ram; std::array<int, 257> place{}; int free = 0x400;
        const auto set = [&](int at, int v) { chip[std::size_t(at)] = std::uint8_t(v); chip[std::size_t(at + 1)] = std::uint8_t(v >> 8); };
        for (int i = 0; i < 257; ++i) place[std::size_t(i)] = i * 4;
        const auto put = [&](int number, int like) { if (free > 0xC000) return; place[std::size_t(number)] = free; const auto from = directions::contents(other, like); for (std::uint32_t i = 0; i < 0x2000; ++i) chip[std::size_t(free + 2) + i] = other[from + i]; free += 0x2002; };
        if (w(0x2FDE)) put(w(0x2FDD), 0x7B);
        for (int i = 0; i < 16; ++i) if (!(w(0x2BD8 + i) & 0x80) && w(0x2B88 + i) && place[w(0x2B98 + i)] < 0x400) put(w(0x2B98 + i), i % 2 ? 0x73 : 0x7B);
        for (int i = 0; i < 256; ++i) set(place[std::size_t(i)], place[std::size_t(i + 1)] - place[std::size_t(i)]);
    }
    std::uint8_t& operand(int i) { const int at = word(0x2093) + i; return ram[(std::uint32_t(0x73 + (at >> 13 & 1)) << 13) | std::uint32_t(at & 0x1FFF)]; }
    int people(bool leader = false) {                            // whose turn; the leader is somebody from the crowd in some scenes
        int who = walkers.empty() ? 0 : walkers[below(unsigned(walkers.size()))];
        if (leader && w(0x2FEF) < most_tasks) who = w(0x2FEF);
        w(0x202C) = std::uint8_t(who); return who;
    }
};

// Left-overs nothing reads before they are written again: the processor's page
// of working space, and operands the original writes into its own code.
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
        return s;
    }();
    return known.count(at);
}

// Two games from the same moment, with the same buttons pressed. In one of them
// the C++ takes over wherever it can.
int play(int argc, char** argv, const std::vector<std::uint8_t>& card, const std::function<std::vector<std::uint8_t>(const char*)>& read) {
    const long frames = std::atol(argv[3]); long wrong = 0, played = 0; std::map<std::string, long> used, ended;
    for (int file = 5; file < argc; ++file) for (int round = 0; round < 40; ++round) {
        const auto scene = read(argv[file]); std::array<pce::Bus, 2> both; std::array<pce::Cpu, 2> cpu; std::mt19937 g(unsigned(std::atoi(argv[4]) * 100 + round)); const auto below = [&](unsigned n) { return unsigned(g() % n); };
        for (int i = 0; i < 2; ++i) {
            auto& bus = both[i]; auto* ram = bus.bytes->data(); std::copy(scene.begin(), scene.end(), ram); std::copy(card.begin(), card.begin() + 0x40000, ram);
            for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
            for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
            bus.kind[0xF8] = pce::BankKind::ram; bus.kind[0xFF] = pce::BankKind::io; bus.vdc.enabled = bus.vdc.dma_enabled = bus.vce.enabled = true;
            cpu[i].mpr = {0xFF, 0xF8, 0x68, 0x6A, 0x73, 0x74, 0x75, 0x87};
            const std::span<const std::uint8_t> view{ram, bus.bytes->size()}; cpu[i].p = pce::I;
            const Surroundings ground(view); const int cx = memory::word(view, memory::camera_x), cy = memory::word(view, memory::camera_y);
            for (int y = -1; y < 31; ++y) for (int x = -1; x < 63; ++x) { const int t = ground.tile(cx + x, cy + y, false) + ram[work(0x2054)], l = ground.tile(cx + x, cy + y, true) & 0xF1; (*bus.vdc.vram)[std::size_t(background_cell(view, x, y))] = std::uint16_t((t & 0xFF) | ((l + ram[work(0x2055)] + (t >> 8)) & 0xFF) << 8); }
        }
        std::string end = "all"; std::uint8_t pad = 0; long frame = 0; bool differ = false;
        for (; frame < frames && end == "all"; ++frame) {
            const auto before = pad; if (!below(12)) { constexpr std::uint8_t ways[] = {0, 0x10, 0x20, 0x40, 0x80, 0x30, 0x90, 0xC0, 0x60, 1}; pad = ways[below(10)]; }
            const auto stir = std::uint8_t(g()), scene_number = std::uint8_t(0x26 + below(0x3A)); const bool ask = frame % 30 == 10;
            for (int i = 0; i < 2 && end == "all"; ++i) {
                auto& bus = both[i]; auto& s = cpu[i]; auto* ram = bus.bytes->data(); const std::span<const std::uint8_t> view{ram, bus.bytes->size()};
                ram[work(0x2228)] = pad; ram[work(0x222D)] = ram[work(0x2634)] = std::uint8_t(pad & ~before); ++ram[work(0x2241)]; ++ram[work(0x2639)]; ram[work(0x224B)] = stir;
                // Now and then one of the area's own scripts is started.
                for (const auto& [bank, address] : {std::pair{0x6E, 0x7963}, {0x68, 0x5446}, {0x6B, 0x6053}, {0x68, 0x4CCF}}) {
                    if (bank == 0x6E) { if (!ask || ram[work(0x2081)] & 1) continue; s.a = scene_number; ram[work(0x202C)] = 0; }
                    s.mpr[3] = std::uint8_t(bank == 0x68 ? 0x6A : bank); s.sp = 0xF0; s.pc = std::uint16_t(address); pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);
                    long steps = 0;
                    try {
                        for (; steps < 400000 && s.pc != 0x1234; ++steps) {
                            if (stand_in(bus, s)) continue;
                            const auto bankhere = s.mpr[s.pc >> 13]; bool ours = false;
                            if (i && s.pc >> 14 == 1) {
                                for (const auto& r : direction_live_table) if (r.address == s.pc && r.bank == bankhere && code_matches(r, ram) && r.run({bus, s})) { ++used[r.name]; ours = true; break; }
                                if (!ours) for (const auto& r : direction_table) if (r.address == s.pc && r.bank == bankhere && code_matches(r, view)) if (const auto e = r.run(view, {s.a, s.x, s.y}, {})) {
                                    for (const auto& w : e->writes) ram[w.address] = w.value;
                                    if (e->a) { s.a = *e->a; s.nz(s.a); } if (e->x) s.x = *e->x; if (e->y) s.y = *e->y; if (e->carry) s.p = std::uint8_t(*e->carry ? s.p | pce::C : s.p & ~pce::C);
                                    s.p &= std::uint8_t(~pce::T); ++used[r.name]; ours = true;
                                    if (const auto next = e->go_on ? e->go_on : r.exit) s.pc = next; else { const int l = pce::pop(bus, s), h = pce::pop(bus, s); s.pc = std::uint16_t((l | h << 8) + 1); }
                                    break;
                                }
                            }
                            if (!ours && pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) { end = "stopped"; break; }
                        }
                    } catch (const pce::Fault&) { char text[60]; std::snprintf(text, sizeof text, "a missing device at %02X:%04X", s.mpr[s.pc >> 13], s.pc); end = text; break; }
                    if (steps >= 400000) { end = "waiting for a device"; break; }
                }
            }
            if (end != "all") break;
            const auto* a = both[0].bytes->data(); const auto* b = both[1].bytes->data();
            for (std::uint32_t at = low; at < ram_end && !differ; ++at) { if (at == high) at = work(0x2000); if (a[at] != b[at] && !scratch(at)) { std::printf("%s round %d differs in frame %ld: %02X:%04X is %02X, C++ says %02X\n", argv[file], round, frame, at >> 13, at & 0x1FFF, a[at], b[at]); differ = true; } }
            for (int i = 0; i < 32768 && !differ; ++i) if ((*both[0].vdc.vram)[i] != (*both[1].vdc.vram)[i]) { std::printf("  differs in frame %ld: picture %04X is %04X, C++ says %04X\n", frame, i, (*both[0].vdc.vram)[i], (*both[1].vdc.vram)[i]); differ = true; }
            if (differ) break;
        }
        played += frame; wrong += differ;
        ++ended[end];
    }
    for (const auto& [name, count] : used) std::printf("  %-16s %ld\n", name.c_str(), count);
    for (const auto& [why, count] : ended) std::printf("  %ld rounds ended by %s\n", count, why == "all" ? "the clock" : why.c_str());
    std::printf("%ld frames, %ld rounds differ\n", played, wrong);
    return wrong != 0;
}

struct Tally { long done = 0, left = 0, wrong = 0; };
} // namespace

int main(int argc, char** argv) {
    if (argc < 5) { std::puts("usage: verify_directions CARD.ram cases seed SNAPSHOT..."); return 2; }
    Test t; auto& bus = *t.bus; auto* ram = t.ram; const long cases = std::atol(argv[2]); t.g.seed(unsigned(std::atoi(argv[3])));
    const char* only = std::getenv("ONLY");
    const auto read = [](const char* path) { std::vector<std::uint8_t> v(0x200000); std::ifstream f(path, std::ios::binary); if (!f.read(reinterpret_cast<char*>(v.data()), 0x200000)) { std::printf("cannot read %s\n", path); std::exit(2); } return v; };
    const auto card = read(argv[1]); std::copy(card.begin(), card.begin() + 0x40000, ram);
    if (std::string(argv[2]) == "play" && argc > 5) return play(argc, argv, card, read);
    for (int i = 4; i < argc; ++i) t.scenes.push_back(read(argv[i]));
    for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram; bus.kind[0xFF] = pce::BankKind::io; bus.vdc.enabled = bus.vdc.dma_enabled = bus.vce.enabled = true;
    bus.enable_adpcm();
    std::map<std::string, Tally> tally; long wrong = 0; std::map<std::uint32_t, long> surprises; std::map<std::string, long> stuck;
    long figure_masked_trials=0, figure_unmasked_trials=0, figure_busy_trials=0, figure_shape6_trials=0, figure_frozen_trials=0;
    long old_mask_active_trials=0, old_mask_busy_trials=0, old_mask_chains=0;

    // Runs the original from the present state until it is where the C++ ended.
    std::uint64_t clock = 0;                                      // the disc drive's never goes back
    const auto original = [&](pce::Cpu& s, const pce::Cpu& goal) {
        s.ticks = clock = std::max(clock, s.ticks); const struct Later { std::uint64_t& clock; pce::Cpu& s; ~Later() { clock = std::max(clock, s.ticks); } } later{clock, s};
        try { for (long i = 0; i < 3000000; ++i) { if (i && s.pc == goal.pc && s.sp == goal.sp) return true; if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) break; } } catch (const pce::Fault& f) { if (only) std::printf("  %s\n", f.what()); }
        return false;
    };
    // Runs on until the command is done or waits.
    const auto finish = [&](pce::Cpu& s, Calls& calls) {
        s.ticks = clock = std::max(clock, s.ticks); const struct Later { std::uint64_t& clock; pce::Cpu& s; ~Later() { clock = std::max(clock, s.ticks); } } later{clock, s};
        try { for (long i = 0; i < 6000000; ++i) {
            if ((s.pc == 0x1234 && (s.sp == 0xEF || s.sp == 0xED)) || ((s.pc == 0x60C3 || s.pc == 0x6148) && s.sp == 0xED)) return true;
            if (stand_in(bus, s, &calls)) continue;
            if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) break;
        } } catch (const pce::Fault& f) { if (only) std::printf("  %s at %02X:%04X\n", f.what(), s.mpr[s.pc >> 13], s.pc); }
        return false;
    };
    const auto compare = [&](const std::string& name, const Memory& ours, const pce::Cpu& s, const pce::Cpu& c, bool back, const std::set<std::uint32_t>& promised) {
        std::string problem; char text[120];
        if (!back) { std::snprintf(text, sizeof text, "original ended at %02X:%04X stack %02X, C++ at %04X stack %02X", s.mpr[s.pc >> 13], s.pc, s.sp, c.pc, c.sp); problem = text; }
        else {
            for (std::uint32_t at = low; at < ram_end; ++at) {
                if (at == high) at = work(0x2000);
                const auto mine = at < high ? ours.area[at - low] : ours.ram[at - work(0x2000)];
                if (ram[at] == mine || (scratch(at) && !promised.count(at))) continue;
                ++surprises[at]; if (problem.empty()) { std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], mine); problem = text; }
            }
            for (int i = 0; i < 32768 && problem.empty(); ++i) if ((*bus.vdc.vram)[i] != ours.vram[i]) { std::snprintf(text, sizeof text, "picture %04X is %04X, C++ says %04X", i, (*bus.vdc.vram)[i], ours.vram[i]); problem = text; }
        }
        auto& mark = tally[name]; ++mark.done;
        if (problem.empty()) return;
        if (std::getenv("DBG")) for (int i = 0x7E00; i < 0x8000; i += 4) if ((*bus.vdc.vram)[i] != ours.vram[i] || (*bus.vdc.vram)[i+1] != ours.vram[i+1]) std::printf("  %d: %04X %04X %04X %04X  C++ %04X %04X %04X %04X\n", (i & 255) / 4, (*bus.vdc.vram)[i], (*bus.vdc.vram)[i+1], (*bus.vdc.vram)[i+2], (*bus.vdc.vram)[i+3], ours.vram[i], ours.vram[i+1], ours.vram[i+2], ours.vram[i+3]);
        ++wrong; if (mark.wrong++ < 3) std::printf("MISMATCH %s: %s\n", name.c_str(), problem.c_str());
    };
    const auto start = [&](std::uint8_t bank, std::uint16_t address) {
        pce::Cpu s{}; s.mpr = {0xFF, 0xF8, 0x68, bank, 0x73, 0x74, 0x75, 0x87}; s.sp = 0xEF; s.p = pce::I; s.pc = address; s.ticks = clock; s.y = 1; s.x = ram[work(0x202C)];
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33); return s;
    };

    for (const auto& r : direction_table) if (!code_matches(r, t.scenes[0])) { std::printf("%s: this isn't the original's code\n", r.name); return 2; }
    for (const auto& r : direction_live_table) if (!code_matches(r, t.scenes[0].data()) && std::string(r.name) != "voice over") { std::printf("%s: this isn't the original's code\n", r.name); return 2; }

    for (long n = 0; n < cases; ++n) for (const auto& r : direction_table) {
        const std::string name = r.name; if (only && name != only) continue;
        t.prepare(); auto s = start(r.bank, r.address); auto& w = *(&t);
        s.a = std::uint8_t(t.g());
        if (name == "face") { w.operand(1) = std::uint8_t(t.one_in(3) ? 0x80 : t.one_in(3) ? 0xFF : t.below(48)); w.operand(2) = std::uint8_t(t.below(8)); const int who = w.operand(1); if ((who < 0x80 || who == 0xFF) && w.e(0xED54 + (who == 0xFF ? w.w(0x20A4) : who)) >= 38) continue; }
        if (name == "leave" || name == "enter" || name == "join party" || name == "leave party") for (int f = 0; f < 32; ++f) if (w.w(0x2D81 + f) > 7) w.w(0x2D81 + f) = 0;
        if (name == "enter" && t.one_in(2)) w.w(0x20A4) = 0;
        if (name == "leave party" || name == "join party") for (int i = 1; i < 5; ++i) { if (!t.one_in(2)) break; w.w(0x2FEF + i) = std::uint8_t(t.walkers.empty() ? 0xFF : t.walkers[t.below(unsigned(t.walkers.size()))]); }
        if (name == "borrow pictures") w.operand(1) = w.w(0x2BD8 + int(t.below(8)));
        if (name == "nudge camera") { w.operand(1) = std::uint8_t(2 * t.below(4)); w.operand(2) = std::uint8_t(1 + t.below(16)); }
        if (name == "start battle") w.w(0x2083) = t.one_in(5);
        if (name == "enter battle") { w.w(0x3225) = std::uint8_t(t.below(13)); for (int a : {0x322F, 0x347A, 0x347B, 0x347C, 0x347D, 0x347E, 0x347F, 0x3480, 0x3481, 0x3482, 0x348C}) w.w(a) = std::uint8_t(t.g()); w.w(0x3231) = std::uint8_t(t.below(20)); w.w(0x3233) = std::uint8_t(t.below(18)); }
        if (name == "release portrait") { for (int i = 0; i < 3; ++i) { w.e(0xEDFD + i) = std::uint8_t(i + 5); w.e(0xEDFA + i) = std::uint8_t(1 + t.below(2)); w.e(0xEE00 + i) = w.w(0x2DA1 + int(t.below(8))); w.e(0xEE03 + i) = 1; } s.a = std::uint8_t(5 + t.below(4)); }
        if (name.find("window") != std::string::npos) w.w(0x3121) = std::uint8_t(t.below(7));
        if (name == "change map") { s.x = std::uint8_t(t.g()); s.a = std::uint8_t(t.below(2)); if (t.one_in(2)) w.w(0x205D) = std::uint8_t(t.below(30)); if (t.one_in(3)) { w.w(0x2F5D) = std::uint8_t(w.word(0x204C) >> 1); w.w(0x2F7D) = std::uint8_t(w.word(0x204E) >> 1); w.w(0x205D) = std::max<std::uint8_t>(w.w(0x205D), 1); }
            for (int i = 0; i < 16; ++i) if (t.one_in(5)) { ram[in_code(0x69, 0x620B + i)] = std::uint8_t(0x80 | t.below(30)); ram[in_code(0x69, 0x621B + i)] = std::uint8_t(t.below(30)); } }
        if (name == "fade colours") { s.x = w.w(0x202C); for (int c : {0x272C, 0x2752, 0x2778, 0x279E}) w.w(c + s.x) = std::uint8_t(t.g()); w.w(0x27C4 + s.x) = std::uint8_t(t.below(8)); w.w(0x2836 + s.x) = std::uint8_t(t.below(2)); }
        if (name.find("item") != std::string::npos || name == "count room") {
            for (int i = 0; i < 5; ++i) w.e(0xE80A + i) = std::uint8_t(t.one_in(4) ? 0 : (1 + t.below(9)) | (t.one_in(4) ? 0x80 : 0));
            for (int i = 0; i < 40; ++i) w.e(0xEA05 + i) = std::uint8_t(t.one_in(6) ? 0 : 1 + t.below(12));
            w.w(0x3280) = std::uint8_t(t.one_in(2) ? 0 : 1 + t.below(9)); w.w(0x327D) = std::uint8_t(t.below(14)); }
        if (name == "hand over") { const int place = int(t.below(40)); w.w(0x3281) = std::uint8_t(place); for (int i = 0; i < 40; ++i) w.e(0xEA05 + i) = std::uint8_t(t.below(item_count)); }
        if (name.find("chest") != std::string::npos) { const int used = int(t.below(65)); for (int i = 0; i < 64; ++i) w.e(0xE7BD + i) = std::uint8_t(i < used ? 1 + t.below(200) : 0); w.w(0x3281) = std::uint8_t(t.below(64)); w.w(0x327D) = std::uint8_t(1 + t.below(200)); }
        if (name == "pay" || name == "earn" || name == "enough money") for (int i = 0; i < 3; ++i) { w.e(0xE7AE + i) = std::uint8_t(t.g()); w.w(0x3471 + i) = std::uint8_t(t.one_in(3) ? w.e(0xE7AE + i) : t.g()); }
        if (name == "music is loaded") w.w(0x2643) = std::uint8_t(w.w(0x2642) + t.below(2));
        if (name == "add figure") { s.a = std::uint8_t(t.one_in(2) ? 0x80 : 1 + t.below(0xF0)); }
        if (name == "remove figure") { s.a = std::uint8_t(t.below(32)); for (int k = 0; k < 40 && !w.w(0x2C7F + s.a); ++k) s.a = std::uint8_t(t.below(32)); if (t.one_in(20)) s.a = 0xFF; }
        if (name == "sort figures") { for (int f = w.w(0x2C7D), l = 0x80 + int(t.below(3)); f < 32; f = w.w(0x2C5D + f)) { if (t.one_in(3)) { w.w(0x2C7F + f) = std::uint8_t(l += int(t.below(3))); w.w(0x2D41 + f) = std::uint8_t(t.below(200)); w.w(0x2D61 + f) = 0; } else w.w(0x2C7F + f) = std::uint8_t(l); } }
        if (name == "old masks") {
            int k = 0;
            for (int f = 0; f < 32 && k < 6; ++f) if (t.one_in(2) && w.w(0x2C7F + f) && !(w.e(0xE338 + f) & 0x80)) {
                w.e(0xE758 + k++) = w.e(0xE338 + f); w.e(0xE338 + f) = 0xFF;
            }
            old_mask_chains += k;
            const bool busy = t.one_in(2);
            if (busy) ++old_mask_busy_trials; else ++old_mask_active_trials;
            w.w(0x2084) = std::uint8_t((w.w(0x2084) & 0xFE) | busy);
        }
        if (name == "end task") { s.x = std::uint8_t(t.people()); if (!w.w(0x266C + s.x)) continue; }
        if (name == "reserve tiles") { s.a = std::uint8_t(1 + t.below(t.one_in(3) ? 32 : 4)); w.w(0x2082) = std::uint8_t(2 * t.below(2)); }
        if (name == "release tiles") s.a = t.one_in(8) ? 0 : w.w(0x2DA1 + int(t.below(8)));
        const auto want = r.run(t.view(), {s.a, s.x, s.y}, {});
        if (!want) { ++tally[name].left; continue; }
        const auto before = t.save(); std::set<std::uint32_t> promised;
        for (const auto& e : want->writes) { ram[e.address] = e.value; promised.insert(e.address); }
        const auto ours = t.save(); t.load(before);
        const auto next = want->go_on ? want->go_on : r.exit; auto goal = s; goal.pc = next ? next : 0x1234; goal.sp = std::uint8_t(next ? s.sp : s.sp + 2);
        if (name == "enter battle" && next) {                    // the last part belongs to both
            Calls none; auto c = goal; t.load(ours); finish(c, none); const auto all = t.save(); t.load(before); const bool back = finish(s, none); compare(name, all, s, c, back, promised); continue;
        }
        const bool back = original(s, goal);
        compare(name, ours, s, goal, back, promised);
        if (back && ((want->a && *want->a != s.a) || (want->x && *want->x != s.x) || (want->carry && *want->carry != bool(s.p & pce::C)))) { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: registers\n", r.name); }
    }

    for (long n = 0; n < cases; ++n) for (const auto& r : direction_live_table) {
        const std::string name = r.name; if (only && name != only) continue;
        t.prepare(); auto& w = t; int me = t.script;
        static const std::set<std::string> scene = {"answers leader", "point at data", "unpack tiles", "load pictures", "load portrait", "portrait opens", "portrait closes", "draw portrait", "next square", "unpack around", "draw everything", "set up map", "set up map again", "list sprites", "look behind", "clear stage", "restore stage",
            "text begins", "text goes on", "text stops", "button awaited", "window drawn", "close window", "text gone", "sound", "menu answer", "script can stop", "speech goes on", "line said"}, later = {"run beside", "stop script", "say", "say and wait", "breathe", "close command", "close portrait", "music", "speak", "speech started"};
        if (const bool alone = scene.count(name); alone || later.count(name)) {
            w.w(0x2B55) = 0xED; w.w(0x3285) = std::uint8_t(t.one_in(3) ? 0 : t.below(40)); w.w(0x3286) = std::uint8_t(t.below(40)); w.w(0x2243) = std::uint8_t(t.g()); w.w(0x2634) = std::uint8_t(t.one_in(3) ? 1 + t.below(3) : 0); w.w(0x222D) = w.w(0x2634);
            if (name != "restore stage" && name != "look behind") w.w(0x2084) &= 0xFE;
            if (name == "look behind") w.w(0x2084) = std::uint8_t((w.w(0x2084) & 0xFE) | t.one_in(2));
            pce::Cpu s = start(r.bank, r.address); if (r.bank == 0x68) s.mpr[3] = 0x6E; const auto pages = [&] { std::vector<int> p; for (int i = 0; i < 96 && w.w(0x2DA1 + i); ++i) p.push_back(w.w(0x2DA1 + i)); return p; }();
            const auto at = [&](int number) { return directions::find_data(t.view(), number); }; const auto page = [&] { return pages[t.below(unsigned(pages.size()))]; };
            const int windows_open = int(t.below(4));
            if (r.bank == 0x6C || name.find("clos") == 0 || name.find("portrait") != std::string::npos || name == "say and wait" || name == "breathe" || name.find("text") == 0) {
                w.w(0x2077) = std::uint8_t(t.below(12)); w.w(0x2078) = std::uint8_t(t.below(10)); w.w(0x2079) = std::uint8_t(4 + t.below(16)); w.w(0x207A) = std::uint8_t(3 + t.below(12)); w.w(0x3121) = std::uint8_t(windows_open); w.w(0x208C) = std::uint8_t(20 + t.below(30)); w.w(0x3251) = std::uint8_t(t.below(20)); w.e(0xEC54 + w.w(0x3251)) = std::uint8_t(t.below(6)); w.w(0x2073) = std::uint8_t(1 + t.below(5)); w.w(0x2074) = std::uint8_t(1 + t.below(3)); w.w(0x311B) = 1; w.w(0x311C) = 1;
                for (int i = 0; i < 60; ++i) w.e(0xEB94 + i) = std::uint8_t(1 + t.below(5));
                for (int i = 0; i < 8; ++i) { const int kept[5] = {int(t.below(12)), int(t.below(10)), 4 + int(t.below(16)), 3 + int(t.below(12)), t.one_in(3) ? 0 : page()}; for (int k = 0; k < 5; ++k) ram[in_code(0x6C, std::uint32_t(0x77C2 + 8 * k + i))] = std::uint8_t(kept[k]); }
                for (int i = 0; i < 3; ++i) { const int kept[5] = {int(t.below(12)), int(t.below(10)), 4 + int(t.below(16)), 3 + int(t.below(12)), t.one_in(3) ? 0 : page()}; for (int k = 0; k < 5; ++k) ram[in_code(0x6E, std::uint32_t(0x7BAE + 3 * k + i))] = std::uint8_t(kept[k]); w.w(0x3476 + i) = std::uint8_t(1 + t.below(10)); }
                w.w(0x3479) = 6; if (name == "portrait opens") w.w(0x207B) = std::uint8_t(page());
            }
            if (name == "answers leader") { me = t.people(); if (t.walkers.empty()) continue; if (t.one_in(2)) w.w(0x2025) = w.w(0x2026) = 0; }
            if (name == "point at data") s.a = w.w(0x2FE1 + 2 * int(t.below(3)));
            if (name == "unpack tiles") { const int number = t.one_in(2) && !w.w(0x2FDE) ? w.w(0x2FDD) : w.w(0x2B98); if (!w.w(0x2B88) || number == w.w(0x2FDD)) { } else continue; const auto f = at(number); w.word(0x2010, f.address()); w.word(0x2012, (0x10 + int(t.below(80))) << 8); s.mpr[4] = f.bank; s.mpr[5] = std::uint8_t(f.bank + 1); w.w(0x2F27) = 0x33; }
            if (name == "load pictures") {
                const int from = int(t.below(9)); if (w.w(0x2BD8 + from) & 0x80) continue; t.fill_chip();
                w.w(0x2B82) = w.w(0x2B98 + from); w.w(0x2B83) = w.w(0x2B88 + from); w.w(0x2B84) = w.w(0x2BA8 + from); w.w(0x2B86) = w.w(0x2BB8 + from); s.a = std::uint8_t(t.one_in(4) ? w.w(0x2BD8 + from) : t.one_in(8) ? 0xFF : 0x40 + t.below(32));
                for (int i = 0; i < 16; ++i) if (w.w(0x2BD8 + i) == s.a && !t.one_in(3)) s.a = 0x7D; }
            if (name.find("portrait") != std::string::npos) {
                for (int i = 0; i < 3; ++i) { w.e(0xEDFD + i) = std::uint8_t(t.one_in(3) ? 0xFF : i + 5); w.e(0xEDFA + i) = 1; w.e(0xEE00 + i) = std::uint8_t(page()); w.e(0xEE03 + i) = std::uint8_t(t.below(16)); }
                w.e(0xEDEA) = std::uint8_t(t.below(3)); t.fill_chip(); w.e(0xEDEB) = w.w(0x2B98); w.e(0xEDEC) = w.w(0x2B88); w.e(0xEDED) = w.w(0x2BA8); s.a = std::uint8_t(5 + t.below(6)); w.w(0x20A4) = std::uint8_t(5 + t.below(3)); w.e(0xEDEF) = w.w(0x2B98); }
            if (name == "next square" || name.find("up map") != std::string::npos || name == "restore stage" || name == "unpack around") for (int i = 0; i < 16; ++i) { ram[in_code(0x69, std::uint32_t(0x620B + i))] = std::uint8_t(t.one_in(4) ? 0x80 | t.below(12) : t.below(30)); ram[in_code(0x69, std::uint32_t(0x621B + i))] = std::uint8_t(t.below(14)); }
            if (name.find("up map") != std::string::npos) { t.fill_chip(); if (t.one_in(3)) { ram[in_code(0x69, 0x6000)] = w.w(0x2FDD); ram[in_code(0x69, 0x6001)] = w.w(0x2FDE); } else if (t.one_in(2)) ram[in_code(0x69, 0x6000)] = 0xFF; w.w(0x2081) = std::uint8_t(t.g() & 0x61); }
            if (name == "clear stage" || name == "restore stage") { w.w(0x205D) = 0; t.fill_chip(); }
            if (name == "restore stage") { auto c = s; c.pc = 0x49B9; const bool cleared = directions::clear_stage({bus, c}); s.ticks = clock = std::max(clock, c.ticks); if (!cleared) { ++tally[name].left; continue; } w.w(0x20F3) = 8; }
            if (name == "list sprites") { w.word(0x2214, 0x7E00 | int(t.below(2)) << 8); w.w(0x2216) = 0; ram[in_code(0x6B, 0x65CA)] = t.one_in(2) ? 0x80 : 0; for (int f = 0; f < 32; ++f) if (w.w(0x2C7F + f)) { w.w(0x2CC1 + f) = std::uint8_t(t.one_in(4) ? t.g() : (w.w(0x2CC1 + f) & 0x3E)); w.e(0xE3D8 + f) = t.one_in(5) ? 0x80 : 0; w.w(0x2CA1 + f) = std::uint8_t(t.below(18));
                    const int x = w.w(0x2D01 + f) | w.w(0x2D21 + f) << 8, y = w.w(0x2D41 + f) | w.w(0x2D61 + f) << 8; w.e(0xE358 + f) = std::uint8_t(x); w.e(0xE378 + f) = std::uint8_t(x >> 8); w.e(0xE398 + f) = std::uint8_t(y); w.e(0xE3B8 + f) = std::uint8_t(y >> 8); }
                for (int i = 0; i < 96; ++i) w.e(0xE6F8 + i) = t.one_in(2) ? 0x40 : 0; bus.write_vdc(0, 0); const int to = w.word(0x2214); bus.write_vdc(2, std::uint8_t(to)); bus.write_vdc(3, std::uint8_t(to >> 8)); bus.write_vdc(0, 2); w.w(0x20F7) = 2; }
            if (name.find("text") == 0 || name == "button awaited" || name == "say and wait" || name == "breathe") {
                if (r.bank == 0x68 || name == "breathe") for (int i = 0; i < 24; ++i) w.w(0x3123 + i) = std::uint8_t(i < 20 ? (t.one_in(6) ? 0x20 : 0x41 + t.below(50)) : 0);
                w.word(0x207C, 0x3123 + int(t.below(20))); w.word(0x2B59, 0x3123 + int(t.below(20))); w.w(0x2B57) = std::uint8_t(t.below(4) * 8); w.w(0x2B58) = std::uint8_t(t.below(24)); w.w(0x2B5B) = 0; w.w(0x2B5C) = 0; w.w(0x2B56) = 0; w.w(0x2B5E) = 1; w.w(0x2B5F) = 0x33; w.e(0xEB94 + w.w(0x208C) - 3) = std::uint8_t(0x23 + t.below(20)); w.e(0xEB94 + w.w(0x208C) - 4) = 0x31; w.w(0x2B60) = 0x12;
                ram[in_code(0x68, 0x515A)] = 0x6E; w.w(0x3121) = std::uint8_t(name == "breathe" ? t.below(2) : 1); if (name == "say and wait") w.operand(1) = std::uint8_t(t.below(12)); if (name == "breathe") w.operand(1) = std::uint8_t(0x41 + t.below(20));
                if (name != "say and wait" && name != "breathe" && name != "text begins") { pce::pop(bus, s); pce::pop(bus, s); s.sp = 0xED; }
                if (name == "text stops") { if (t.one_in(2)) s.p |= pce::C; if (t.one_in(3)) w.w(0x2B56) = 1; w.w(0x2B5C) = 0; s.sp = 0xED; }
                if (name == "text begins") s.a = w.w(0x2B57);
                if (name == "button awaited") { w.w(0x2B5C) = 0; for (int f = 0; f < 32; ++f) if (w.w(0x2C7F + f)) w.w(0x2B5C) = std::uint8_t(f); w.w(0x2B5D) = std::uint8_t(t.g()); w.w(0x322C) = std::uint8_t(t.g()); w.w(0x2082) = t.one_in(2) ? 0x40 : 0; w.w(0x3475) = 0; }
            }
            if (name == "close window" || name == "close command") { if (name == "close window") w.w(0x3121) = std::uint8_t(1 + t.below(3)); w.operand(1) = std::uint8_t(t.below(3)); w.w(0x2082) = std::uint8_t(8 * t.below(2)); }
            if (name == "close portrait") { w.operand(1) = std::uint8_t(t.below(3)); w.w(0x2082) = std::uint8_t(8 * t.below(2)); }
            if (name == "sound") { s.a = std::uint8_t(t.one_in(2) ? t.below(0x40) : 0xF8 + t.below(8)); }
            if (name == "music") { w.operand(1) = std::uint8_t(t.one_in(2) ? 0xFD + t.below(3) : t.below(40)); for (int a : {0x3275, 0x3276, 0x3277, 0x3278}) w.w(a) = std::uint8_t(t.below(40)); if (t.one_in(4)) w.w(0x3285) = w.operand(1); w.w(0x2088) = std::uint8_t(8 * t.below(2)); }
            if (name == "speak") { w.w(0x2088) = std::uint8_t(t.below(2)); w.operand(2) &= 0x7F; w.operand(4) = std::uint8_t(t.below(2)); }
            if (name == "speech goes on" || name == "menu answer" || name == "script can stop") { me = t.script; w.w(0x2A24 + me) = std::uint8_t(t.one_in(3) ? 0 : t.one_in(3) ? 0x80 | t.below(128) : 1 + t.below(9)); w.w(0x2B08 + me) = std::uint8_t(t.below(3)); w.w(0x20A1) = 1; w.w(0x272C + me) = std::uint8_t(t.g()); w.w(0x2752 + me) = std::uint8_t(t.below(2)); w.w(0x2778 + me) = std::uint8_t(w.w(0x2241) - t.below(6)); }
            if (name == "run beside") { if (t.walkers.empty()) continue; constexpr std::uint8_t ids[] = {0x39, 0x29, 0x28, 0x2A, 0x64, 1, 2, 3, 0x3B}; w.operand(1) = ids[t.below(9)]; w.operand(2) = w.w(0x272C + t.walkers[t.below(unsigned(t.walkers.size()))]); }
            if (name == "line said") { me = t.script; w.w(0x29FE + me) = 3; w.w(0x2B08 + 3) = 2; }
            if (name == "stop script") { w.operand(1) = 0x99; w.operand(2) = 0x20; w.w(0x2099) = std::uint8_t(t.one_in(4) ? t.script : t.walkers.empty() ? t.script : t.walkers[0]); w.w(0x2B08 + w.w(0x2099)) = std::uint8_t(t.below(2)); }
            if (!alone) { pce::push(bus, s, 0x60); pce::push(bus, s, 0xC2); if (name == "speech started") { pce::push(bus, s, std::uint8_t(t.g())); pce::push(bus, s, std::uint8_t(t.below(2))); } }
            const auto before = t.save(); const auto registers = bus.vdc.reg; const auto selected = bus.vdc.selected; auto c = s; Calls ours_asked, asked;
            const bool taken = r.run({bus, c}); clock = std::max(clock, c.ticks);
            if (!taken) {
                const auto now = t.save(); if (now.area != before.area || now.vram != before.vram || !std::equal(now.ram.begin() + 0x200, now.ram.end(), before.ram.begin() + 0x200) || c.sp != s.sp || c.pc != s.pc) { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: gave up halfway\n", r.name); }
                t.load(before); ++tally[name].left; continue;
            }
            const auto stopped = c; const bool done_ours = finish(c, ours_asked); const auto ours = t.save(); t.load(before); bus.vdc.reg = registers; bus.vdc.selected = selected;
            const bool back = finish(s, asked);
            if (!back && (!done_ours || name == "run beside")) { ++stuck[name]; continue; }           // endless: that person has no table
            if (!done_ours) { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: C++ goes on at %02X:%04X and never ends (%04X)\n", r.name, stopped.mpr[stopped.pc >> 13], stopped.pc, c.pc); continue; }
            compare(name, ours, s, c, back && s.pc == c.pc && s.sp == c.sp, {});
            if (asked.all != ours_asked.all) { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: card asked for\n  %s\n  C++ %s\n", r.name, asked.all.c_str(), ours_asked.all.c_str()); }
            continue;
        }
        const bool command = r.bank == 0x6E && name.find("goes on") == std::string::npos && name.find("answers") == std::string::npos && name != "voice over", resumed = r.bank == 0x6E && !command;
        if (r.bank == 0x6D) {
            if (name.find("camera") == 0) { w.w(0x2940 + me) = std::uint8_t(t.one_in(4) ? t.g() : 0x18); w.w(0x2966 + me) = std::uint8_t(t.below(16)); w.w(0x28F4 + me) = std::uint8_t(t.below(8)); w.w(0x2A4A + me) = std::uint8_t(1 + t.below(3)); w.w(0x291A + me) = std::uint8_t(1 + t.below(8)); w.w(0x29FE + me) = 0; }
            else { me = t.people(name.find("leader") == 0); if (t.walkers.empty()) continue; }
            if (name.find("step") == 0 || name == "leader goes on") w.w(0x28F4 + me) &= 0x47;
            if (name.find("follower") == 0) { w.w(0x28CE + me) = std::uint8_t(2 * t.below(5)); if (t.one_in(2)) w.w(0x28F4 + me) = 0xFF; }
            if (name == "leader idle" && t.one_in(2)) w.w(0x28F4 + me) = std::uint8_t(t.one_in(2) ? 0xFF : 0x40 | t.below(8));
        }
        if (r.bank == 0x69) { me = t.script; for (int c : {0x272C, 0x2752, 0x2778, 0x279E}) w.w(c + me) = std::uint8_t(t.g()); w.w(0x27C4 + me) = std::uint8_t(t.below(8)); w.w(0x27EA + me) = std::uint8_t(t.one_in(2) ? 1 : 0xFF); w.w(0x285C + me) = std::uint8_t(t.below(8)); w.w(0x2836 + me) = std::uint8_t(t.below(2)); w.w(0x2810 + me) = 4; w.w(0x20AD) = 1; w.w(0x2083) = std::uint8_t(t.g() & 0x81); }
        if (name == "put somebody") {                            // somebody who is there; the original writes anywhere for others
            int who = t.below(48); for (int i = 0; i < 48 && w.e(0xED54 + who) >= 38; ++i) who = (who + 1) % 48;
            w.operand(1) = std::uint8_t(t.one_in(3) || w.e(0xED54 + who) >= 38 ? 0x80 : who);
        }
        if (command && name.find("walk") == 0) { w.operand(1) = std::uint8_t(t.one_in(3) ? 0x80 : t.one_in(3) ? 0xFF : t.below(48)); w.operand(2) = std::uint8_t(t.below(8)); w.operand(3) = std::uint8_t(t.below(t.one_in(2) ? 3 : 200)); w.operand(4) = std::uint8_t(t.below(8) == 0); }
        if (name == "turn camera") { w.operand(1) = std::uint8_t(t.below(8)); w.operand(2) = std::uint8_t(1 + t.below(9)); }
        if (resumed) {
            w.w(0x2A70 + me) = w.w(0x2093); w.w(0x2A96 + me) = w.w(0x2094); w.w(0x2B2E + me) = w.w(0x20A4); w.w(0x29B2 + me) = 0xC2; w.w(0x29D8 + me) = 0x60; w.w(0x2A24 + me) = t.one_in(2);
            if (name == "pause goes on") { w.w(0x272C + me) = std::uint8_t(t.below(20)); w.w(0x2752 + me) = std::uint8_t(1 + t.below(3)); }
            if (name == "walk goes on") { if (t.walkers.empty()) continue; w.w(0x272C + me) = std::uint8_t(t.walkers[t.below(unsigned(t.walkers.size()))]); w.w(0x2752 + me) = std::uint8_t(0x40 | t.below(8)); w.w(0x2778 + me) = std::uint8_t(t.below(3)); w.w(0x279E + me) = std::uint8_t(t.g()); w.w(0x27C4 + me) = std::uint8_t(4 + t.below(2)); }
            if (name == "voice over") { ram[in_code(0x6E, 0x72DB)] = t.one_in(4) ? 0xFF : 0; ram[in_code(0x6E, 0x72DF)] = t.one_in(4); }
        }
        auto s = start(r.bank, r.address); if (command) { pce::push(bus, s, 0x60); pce::push(bus, s, 0xC2); }
        if (name == "step" || name == "step one way") { s.a = std::uint8_t(t.below(8) | (t.one_in(2) ? 0x40 : 0)); pce::push(bus, s, 0x6E); pce::push(bus, s, 0xC7); }
        if (name == "leader walks") s.a = std::uint8_t(t.below(8));
        // The figure routines take the figure index in Y and the cover number
        // in A. Exercise all real cover records, not just figure 1 / cover 0,
        // and vary the original BBS0 $84 busy guard on each trial.
        if (name == "figure outline" || name == "look behind one") {
            // The recovered graveyard scene has two complete figure chains
            // (0 and 1); vary both without inventing an invalid index.
            s.y = std::uint8_t(t.below(2));
            const bool masked = t.one_in(2);
            if (masked) { w.w(0x2CC1 + s.y) |= 0x04; ++figure_masked_trials; }
            else { w.w(0x2CC1 + s.y) &= 0xFB; ++figure_unmasked_trials; }
            bool shape6 = false;
            if (name == "figure outline") s.a = std::uint8_t(t.below(16));
            else if (masked && t.one_in(4)) { w.e(0xE518 + w.e(0xE338 + s.y)) = 6; ++figure_shape6_trials; shape6 = true; }
            const bool busy = shape6 ? false : t.one_in(2); if (busy) ++figure_busy_trials;
            w.w(0x2084) = std::uint8_t((w.w(0x2084) & 0xFE) | busy);
            if (w.w(0x2081) & 0x40) ++figure_frozen_trials;
        }
        const auto before = t.save(); auto c = s;
        const bool taken = r.run({bus, c}); clock = std::max(clock, c.ticks);
            if (!taken) {
            const auto now = t.save();
            if (now.area != before.area || std::memcmp(now.ram.data(), before.ram.data(), 0x100) || !std::equal(now.ram.begin() + 0x200, now.ram.end(), before.ram.begin() + 0x200) || c.sp != s.sp || c.pc != s.pc) { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: gave up halfway\n", r.name); }
            t.load(before); ++tally[name].left; continue;
        }
        const auto ours = t.save(); t.load(before); const auto goal = c;
        const bool back = original(s, goal);
        compare(name, ours, s, goal, back, {});
        if (back && (s.mpr[4] != goal.mpr[4] || s.mpr[5] != goal.mpr[5]) && goal.pc == 0x60C3 && name != "leader arrives" && name != "put somebody") { ++wrong; if (tally[name].wrong++ < 3) std::printf("MISMATCH %s: shows another part of the area\n", r.name); }
    }
    long all = 0; for (const auto& [name, k] : tally) { std::printf("%-16s %8ld compared, %7ld left to the original, %ld mismatches\n", name.c_str(), k.done, k.left, k.wrong); all += k.done; }
    for (const auto& [name, count] : stuck) std::printf("%s: %ld cases need a device\n", name.c_str(), count);
    int shown = 0; for (const auto& [at, count] : surprises) if (count > 1 && ++shown < 40) std::printf("  %02X:%04X (%ld)\n", at >> 13, at & 0x1FFF, count);
    std::printf("figure matrix inputs: masked=%ld unmasked=%ld busy=%ld shape6=%ld frozen=%ld\n", figure_masked_trials, figure_unmasked_trials, figure_busy_trials, figure_shape6_trials, figure_frozen_trials);
    std::printf("old-mask cleanup inputs: chains=%ld active=%ld busy=%ld\n", old_mask_chains, old_mask_active_trials, old_mask_busy_trials);
    std::printf("%ld comparisons, %ld mismatches\n", all, wrong);
    return wrong != 0;
}
