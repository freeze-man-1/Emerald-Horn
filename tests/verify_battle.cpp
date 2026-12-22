// Runs the ORIGINAL machine code and the C++ rules on the same random inputs
// and requires identical results. Needs a private memory snapshot of a battle.
#include "../src/port/battle_memory.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
using namespace ed;

struct Original {
    pce::Bus bus; std::vector<std::uint8_t> clean;
    memory::View view() { return {std::span(bus.bytes->data(), bus.bytes->size())}; }
    explicit Original(const char* path) {
        clean.resize(0x200000);
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); std::exit(2); }
        for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
        bus.kind[0xF8] = pce::BankKind::ram;
        restore();
    }
    void restore() { std::copy(clean.begin(), clean.end(), bus.bytes->begin()); }
    bool call(std::uint16_t pc, bool& carry) {   // returns when the routine does
        pce::Cpu s; s.mpr = {0xFF,0xF8,0x68,0x6B,0x75,0x76,0x77,0x87};
        s.sp = 0xEF; s.p = pce::I; s.pc = pc;
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);   // return to $1234
        for (int i = 0; i < 100000; ++i) {
            if (s.pc == 0x1234) { carry = s.p & pce::C; return true; }
            if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) return false;
        }
        return false;
    }
};

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_battle SNAPSHOT [cases]"); return 2; }
    Original game(argv[1]); auto v = game.view();
    const long cases = argc > 2 ? std::atol(argv[2]) : 100000;
    std::mt19937 g(1994);
    auto r8 = [&] { return std::uint8_t(g()); };
    auto put = [&](std::uint16_t lo, std::uint16_t hi, int who, unsigned x) {
        v.ram[memory::stats(lo + who)] = x & 255; v.ram[memory::stats(hi + who)] = x >> 8; };
    // Mix of realistic, tiny and extreme values.
    auto stat = [&]() -> unsigned { switch (g() % 6) { case 0: return g() % 12; case 1: return g() & 0xFFFF;
        case 2: { static const unsigned e[] = {0,1,2,9,10,11,255,256,257,32767,32768,65535}; return e[g() % 12]; } default: return g() % 1200; } };
    long wrong = 0, crits = 0, capped = 0, hits = 0, kills = 0, small = 0;
    auto fail = [&](const char* what, long n) { if (wrong++ < 10) std::printf("MISMATCH %s case %ld\n", what, n); };
    for (long n = 0; n < cases; ++n) {
        const int a = g() % combatant_count, d = g() % combatant_count; bool carry = false;
        put(0xE84B,0xE858,a,stat()); put(0xE865,0xE872,d,stat()); put(0xE899,0xE8A6,a,stat()); put(0xE899,0xE8A6,d,stat());
        const unsigned hp = stat(); put(0xE87F,0xE88C,d,hp);
        v.ram[memory::work(0x20AE)] = a; v.ram[memory::work(0x20AF)] = d;
        for (int i : {0x2249, 0x224A, 0x224B}) v.ram[memory::work(i)] = r8();
        v.critical_charge() = r8();
        const auto who = v.read_attacker(); const auto def = v.read_defender();

        auto random = v.read_random();
        const bool hit = attack_hits(who, def, random);
        if (!game.call(memory::hit_check, carry)) { fail("hit check did not return", n); game.restore(); continue; }
        auto after = v.read_random();
        if (hit != carry || random.low != after.low || random.high != after.high) fail("hit check", n);
        hits += hit;

        random = v.read_random(); auto charge = v.critical_charge();
        const auto result = physical_hit(who, def, charge, random);
        if (!game.call(memory::physical_damage, carry)) { fail("damage did not return", n); game.restore(); continue; }
        after = v.read_random();
        if (!(result == v.read_hit()) || charge != v.critical_charge() || random.low != after.low || random.high != after.high) {
            fail("damage", n);
            if (wrong < 5) std::printf("  atk %u def %u: C++ %u/%d original %u/%d\n", who.attack, def.defense, result.damage, result.critical, v.read_hit().damage, v.read_hit().critical);
        }
        crits += result.critical; capped += result.damage == max_damage; small += result.damage < 17;

        const auto left = subtract_hp(hp, result.damage);
        if (!game.call(memory::take_damage, carry)) { fail("take damage did not return", n); game.restore(); continue; }
        if (left != v.hp(d)) fail("take damage", n);
        kills += !left;
    }
    std::printf("%ld cases, %ld mismatches (hits %ld, criticals %ld, capped %ld, tiny %ld, HP to zero %ld)\n", cases, wrong, hits, crits, capped, small, kills);
    return wrong != 0;
}
