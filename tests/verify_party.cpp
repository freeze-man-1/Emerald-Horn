// Runs the ORIGINAL routines for levels, money, equipment, bags, storage and
// party changes beside the C++ on random parties. After every call the whole
// memory is compared, so a side effect nobody expected can't go unnoticed.
#include "../src/port/party_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
using namespace ed;

struct Original {
    pce::Bus bus; std::vector<std::uint8_t> clean;
    std::uint8_t* ram() { return bus.bytes->data(); }
    std::span<const std::uint8_t> view() { return {ram(), bus.bytes->size()}; }
    explicit Original(const char* path) : clean(0x200000) {
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); std::exit(2); }
        for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
        bus.kind[0xF8] = pce::BankKind::ram;
        std::copy(clean.begin(), clean.end(), ram());
    }
    bool call(const Routine& routine, Registers in, pce::Cpu& s) {
        s = {}; s.mpr = {0xFF,0xF8,0x68,0x6F,0x75,0x76,0x77,0x87}; if (routine.address >= 0x6000) s.mpr[3] = routine.bank;
        s.a = in.a; s.x = in.x; s.y = in.y; s.sp = 0xEF; s.p = pce::I; s.pc = routine.address;
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);
        try {
            for (int i = 0; i < 300000; ++i) {
                if (s.pc == 0x1234 || (routine.exit && s.pc == routine.exit)) return true;
                if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) return false;
            }
        } catch (const pce::Fault&) {}
        return false;
    }
};

// Working space inside the original's routines that no other code reads: patched
// operands, loop counters and zero page temporaries.
bool scratch(std::uint32_t at) {
    using memory::in_code; using memory::work;
    static const std::set<std::uint32_t> known = {
        // far calls, multiplication and random numbers
        in_code(0x68, 0x48B7), in_code(0x68, 0x48B8), work(0x203D), work(0x203E), work(0x2F29), work(0x2F2A), work(0x2F2B), work(0x2023),
        work(0x2000), work(0x2001), work(0x2002), work(0x2003), work(0x2004), work(0x2005), work(0x2006), work(0x2007),
        // pointers set up again before each use
        work(0x2010), work(0x2011), work(0x201E), work(0x201F), work(0x208F), work(0x2090), work(0x20F8), work(0x20F9),
        // instructions that patch themselves
        in_code(0x70, 0x60A2), in_code(0x70, 0x6421), in_code(0x70, 0x6AF3), in_code(0x70, 0x6AF9), in_code(0x70, 0x6CC1),
        in_code(0x6B, 0x676C), in_code(0x6B, 0x67A5), in_code(0x6B, 0x67C5), in_code(0x6B, 0x67C8), in_code(0x6B, 0x6802),
        in_code(0x6B, 0x6835), in_code(0x6B, 0x682F), in_code(0x6B, 0x6847), in_code(0x6B, 0x6883),
        in_code(0x6A, 0x68D7), in_code(0x6A, 0x68E9), in_code(0x6A, 0x690B), in_code(0x6A, 0x6926), in_code(0x6A, 0x692A), in_code(0x6A, 0x695F),
        in_code(0x6A, 0x699E), in_code(0x6A, 0x699F), in_code(0x6A, 0x69A2), in_code(0x6A, 0x69A3),
        in_code(0x6E, 0x762B), in_code(0x6E, 0x78F4), in_code(0x6C, 0x7C25), in_code(0x6C, 0x7C27), in_code(0x6C, 0x7C43), in_code(0x6C, 0x7C4B), in_code(0x6C, 0x7DA6),
        // the overlap test's own rectangle
        in_code(0x68, 0x5340), in_code(0x68, 0x5350), in_code(0x68, 0x5356), in_code(0x68, 0x5366),
    };
    return (at >= work(0x2100) && at < work(0x2200)) || known.count(at);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_party SNAPSHOT [cases] [seed]"); return 2; }
    Original game(argv[1]); auto* ram = game.ram();
    const long cases = argc > 2 ? std::atol(argv[2]) : 2000;
    std::mt19937 g(argc > 3 ? std::atoi(argv[3]) : 1994);
    const auto below = [&](unsigned n) { return unsigned(g() % n); };
    const auto one_in = [&](unsigned n) { return below(n) == 0; };
    const auto stat = [&] { return std::uint16_t(one_in(10) ? g() : one_in(4) ? below(12) : below(999)); };
    const auto tables = memory::read_tables(game.view());
    const auto put = [&](std::uint32_t at, std::uint8_t v) { ram[at] = v; };
    const auto item = [&] { return std::uint8_t(below(item_count)); };
    std::vector<std::uint8_t> wearables[4];
    for (int i = 1; i < item_count; ++i) for (int w = 0; w < 4; ++w) if (tables.items[i].kind >> w & 1) { wearables[w].push_back(std::uint8_t(i)); break; }

    std::map<std::string, std::array<long, 3>> tally; std::map<std::string, std::map<std::uint32_t, long>> surprises; long wrong = 0;
    for (long n = 0; n < cases; ++n) for (const auto& routine : party_table) {
        std::copy(game.clean.begin(), game.clean.end(), ram);
        Party p; std::shuffle(p.order.begin(), p.order.end(), g);
        const int crowd = below(5) + 1; const bool stuffed = one_in(3);
        for (int i = 0; i < party_slots; ++i) {
            auto& m = p.members[i];
            p.roster[i] = std::uint8_t(i < 2 ? i + 1 : 3 + below(23)); if (i >= crowd) p.roster[i] = 0;
            m.type = p.roster[i] ? tables.records[p.roster[i] - 1].type : 0;
            if (m.type && one_in(8)) { m.type |= sitting_out; p.roster[i] |= roster_sitting_out; }
            m.status = std::uint8_t(one_in(5) ? 0x80 : 0); m.level = std::uint8_t(1 + below(top_level)); m.boosts = std::uint8_t(one_in(2) ? g() & 0x3F : 0);
            m.exp = one_in(6) ? g() & 0xFFFFFF : one_in(3) ? below(300) : below(600000);
            m.stats = {stat(), stat(), stat(), stat(), std::uint16_t(1 + below(one_in(10) ? 65535 : 999)), std::uint8_t(g())}; m.hp = std::uint16_t(one_in(6) ? 0 : below(m.stats.max_hp + 1));
            m.before_battle = {stat(), stat(), stat(), stat(), stat(), std::uint8_t(g())};
            for (auto& a : m.actions) a = std::uint8_t(below(0x17));
            for (int w = 0; w < 4; ++w) m.equipment[w] = one_in(3) ? 0 : wearables[w][below(unsigned(wearables[w].size()))];
            const int things = one_in(3) ? 8 : below(9); for (int b = 0; b < things; ++b) m.bag[b] = std::uint8_t(1 + below(item_count - 1));
        }
        p.gold = one_in(5) ? 0xFFFFFF - below(3000) : below(one_in(2) ? 5000 : 0xFFFFFF);
        for (int i = 0; i < storage_size; ++i) p.storage[i] = stuffed || i < int(below(64)) ? std::uint8_t(1 + below(item_count - 1)) : 0;
        p.rewards = {stat(), stat()};
        memory::write_party(p, put);
        ram[memory::current_slot] = std::uint8_t(below(party_slots)); ram[memory::current_place] = std::uint8_t(below(party_slots));
        const std::uint32_t price = one_in(4) ? p.gold + below(3) - 1 : one_in(4) ? below(0xFFFFFF) : below(30000);
        for (int i = 0; i < 3; ++i) ram[memory::price + i] = std::uint8_t(price >> 8 * i);
        memory::write_item_info(tables.items[below(item_count)], put);
        ram[memory::gift] = item(); ram[memory::whose] = p.members[below(party_slots)].type; ram[memory::position] = std::uint8_t(below(40));
        for (auto a : {memory::random_low, memory::random_high, memory::random_entropy}) ram[a] = std::uint8_t(g());
        for (int a = 0x347A; a <= 0x348C; ++a) ram[memory::work(a)] = std::uint8_t(g());
        for (int i = 5; i < combatant_count; ++i) { ram[memory::stats(0xE80A + i)] = std::uint8_t(one_in(3) ? 0 : 0x20 + below(99)); ram[memory::stats(0xE817 + i)] = std::uint8_t(below(19)); ram[memory::stats(0xE824 + i)] = std::uint8_t(below(9)); ram[memory::stats(0xE983 + i)] = std::uint8_t(1 + below(3)); ram[memory::stats(0xE990 + i)] = std::uint8_t(1 + below(3)); }
        const std::string name = routine.name;
        if (name.starts_with("enemy ")) ram[memory::current_slot] = std::uint8_t(5 + below(8));
        if (name.starts_with("level up")) ram[memory::current_slot] = std::uint8_t(below(2));

        Registers in{std::uint8_t(g()), std::uint8_t(g()), std::uint8_t(g())};
        if (!one_in(4)) in = {std::uint8_t(below(one_in(2) ? 5 : 26)), std::uint8_t(below(5)), std::uint8_t(below(5))};
        if (name.find("item") != std::string::npos || name.find("equip") != std::string::npos || name.find("store") != std::string::npos || name.find("outside") != std::string::npos || name == "find item") in.a = item();
        if (name == "equip from bag" || name == "unequip" || name == "store belongings") in.a = std::uint8_t(below(one_in(2) ? 5 : 8));
        if (name == "find item" && one_in(2)) in.a = p.members[ram[memory::current_slot]].bag[below(8)];
        if (name == "replace item") { in.y = one_in(3) ? 0 : item(); if (!one_in(3)) in.a = one_in(2) ? p.members[below(5)].equipment[below(4)] : p.storage[below(64)]; }
        if (name == "boost of item" && one_in(2)) in.a = std::uint8_t(0x5C + below(8));
        if ((name == "find in order" || name == "find member") && !one_in(4)) in.a = p.members[below(5)].type;
        if (name == "leave party" || name == "slot of record") in.a = p.roster[below(5)];
        if (name.starts_with("take") || name == "remove item") { in.a = std::uint8_t(below(40)); in.x = std::uint8_t(below(64)); in.y = in.a; }

        auto& t = tally[name];
        const auto want = routine.run(game.view(), in, {});
        if (!want) { ++t[1]; continue; }
        ++t[0];
        std::vector<std::uint8_t> before(ram, ram + 0x200000);
        pce::Cpu cpu; const bool returned = game.call(routine, in, cpu);
        std::string problem;
        if (!returned) { char s[60]; std::snprintf(s, sizeof s, "did not return, at %02X:%04X", cpu.mpr[cpu.pc >> 13], cpu.pc); problem = s; }
        std::set<std::uint32_t> promised;
        for (const auto& w : want->writes) { before[w.address] = w.value; promised.insert(w.address); }
        if (want->carry && *want->carry != bool(cpu.p & pce::C)) problem = "carry";
        if (want->zero && *want->zero != bool(cpu.p & pce::Z)) problem = "zero flag";
        const auto reg = [&](const char* n, std::optional<std::uint8_t> w, int got) { if (w && *w != got && problem.empty()) { char s[60]; std::snprintf(s, sizeof s, "%s is %02X, C++ says %02X", n, got, *w); problem = s; } };
        reg("A", want->a, cpu.a); reg("X", want->x, cpu.x); reg("Y", want->y, cpu.y);
        if (returned) for (std::uint32_t at = 0xD0000; at < 0x200000; ++at) {
            if (at == 0x10E000) at = 0x1F0000;
            if (at == 0x1F2000) break;
            if (ram[at] == before[at] || (scratch(at) && !promised.count(at))) continue;
            ++surprises[name][at];
            if (problem.empty()) { char s[80]; std::snprintf(s, sizeof s, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], before[at]); problem = s; }
        }
        if (problem.empty()) continue;
        ++wrong; if (t[2]++ < (argc > 4 ? std::atoi(argv[4]) : 2)) std::printf("MISMATCH %s (A=%02X X=%02X Y=%02X, slot %d, place %d): %s\n", routine.name, in.a, in.x, in.y, int(game.view()[memory::current_slot]), ram[memory::current_place], problem.c_str());
    }
    for (const auto& [name, where] : surprises) { std::printf("  %s also changes:", name.c_str()); int k = 0; for (const auto& [at, count] : where) if (k++ < 14) std::printf(" %02X:%04X(%ld)", at >> 13, at & 0x1FFF, count); std::puts(""); }
    long total = 0; for (const auto& [name, t] : tally) { total += t[0]; if (t[2] || !t[0] || argc > 5) std::printf("%-26s %7ld compared %7ld not applicable %6ld mismatches\n", name.c_str(), t[0], t[1], t[2]); }
    std::printf("%zu routines, %ld comparisons, %ld mismatches\n", tally.size(), total, wrong);
    return wrong != 0;
}
