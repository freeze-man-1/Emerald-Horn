// Runs the ORIGINAL machine code and the C++ rules on the same random inputs
// and requires identical results. Needs a private memory snapshot of a battle.
#include "../src/port/rewritten_routines.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
using namespace ed;

struct Original {
    pce::Bus bus; std::vector<std::uint8_t> clean;
    std::uint8_t* ram() { return bus.bytes->data(); }
    memory::View view() { return {{ram(), bus.bytes->size()}}; }
    explicit Original(const char* path) : clean(0x200000) {
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); std::exit(2); }
        for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
        bus.kind[0xF8] = pce::BankKind::ram;
        std::copy(clean.begin(), clean.end(), ram());
    }
    bool call(const Routine& routine, Registers in, pce::Cpu& s) {   // false if it never returns
        s = {}; s.mpr = {0xFF,0xF8,0x68,routine.bank,0x75,0x76,0x77,0x87};
        s.a = in.a; s.x = in.x; s.y = in.y; s.sp = 0xEF; s.p = pce::I; s.pc = routine.address;
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);   // return to $1234
        for (int i = 0; i < 100000; ++i) {
            if (s.pc == 0x1234) return true;
            if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) return false;
        }
        return false;
    }
};

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_battle SNAPSHOT [cases]"); return 2; }
    Original game(argv[1]); auto* ram = game.ram();
    const long cases = argc > 2 ? std::atol(argv[2]) : 100000;
    std::mt19937 g(1994);
    auto below = [&](unsigned n) { return unsigned(g() % n); };
    auto put = [&](std::uint16_t table, int who, unsigned v) { ram[memory::stats(std::uint16_t(table + who))] = std::uint8_t(v); };
    auto put2 = [&](std::uint16_t lo, std::uint16_t hi, int who, unsigned v) { put(lo, who, v & 255); put(hi, who, v >> 8); };
    // Mix of realistic, tiny and extreme values.
    auto stat = [&]() -> unsigned { switch (below(6)) { case 0: return below(12); case 1: return g() & 0xFFFF;
        case 2: { static const unsigned e[] = {0,1,2,9,10,11,232,233,255,256,257,32767,32768,65535}; return e[below(14)]; } default: return below(1200); } };
    std::map<std::string, long> seen; long wrong = 0;
    for (long n = 0; n < cases; ++n) {
        std::array<std::uint8_t, party_slots> order{0,1,2,3,4}; std::shuffle(order.begin(), order.end(), g);
        const unsigned empty = below(9), down = below(9);
        for (int who = 0; who < combatant_count; ++who) {
            put(memory::type, who, below(8) < empty ? 0 : below(12) ? 1 + below(255) : 0x7F);
            put(memory::status, who, (below(8) < down ? 0x80 : 0) | below(128));
            put2(0xE84B,0xE858,who,stat()); put2(0xE865,0xE872,who,stat()); put2(0xE899,0xE8A6,who,stat()); put2(0xE87F,0xE88C,who,below(5) ? stat() : 0);
            put(memory::action_points, who, g()); put(memory::weapon_range, who, g());
            put(memory::initiative, who, below(3) ? below(256) : 0);
            put(memory::width, who, 1 + below(5)); put(memory::height, who, 1 + below(5));
            put(memory::x, who, below(field_width)); put(memory::y, who, below(field_height));
        }
        for (int i = 0; i < party_slots; ++i) ram[memory::marching_order + i] = order[i];
        ram[memory::party_turn] = std::uint8_t(below(party_slots)); ram[memory::points_left] = std::uint8_t(g()); ram[memory::outcome] = 0;
        ram[memory::attacker] = std::uint8_t(below(combatant_count)); ram[memory::target] = std::uint8_t(below(combatant_count));
        for (auto a : {memory::random_low, memory::random_high, memory::random_entropy, memory::critical_charge}) ram[a] = std::uint8_t(g());

        for (const auto& routine : rewritten) {
            Registers in{std::uint8_t(g()), std::uint8_t(g()), std::uint8_t(g())};
            if (!std::strcmp(routine.name, "step check")) { in.a = std::uint8_t(below(9)); in.y = std::uint8_t(below(combatant_count)); }
            if (!std::strcmp(routine.name, "spend points") && below(2)) in.a = std::uint8_t(below(12));
            const auto want = routine.run(game.view(), in, {});
            if (!want) { ++seen[std::string(routine.name) + " (skipped: nobody standing)"]; continue; }
            // Everything the original changed in the stat tables must be expected.
            std::vector<std::uint8_t> before(ram + memory::stats(0xE80A), ram + memory::stats(0xEB64));
            pce::Cpu cpu; const bool returned = game.call(routine, in, cpu);
            bool same = returned && (!want->carry || *want->carry == bool(cpu.p & pce::C)) &&
                (!want->a || *want->a == cpu.a) && (!want->x || *want->x == cpu.x) && (!want->y || *want->y == cpu.y);
            for (const auto& w : want->writes) {
                same &= ram[w.address] == w.value;
                if (w.address >= memory::stats(0xE80A) && w.address < memory::stats(0xEB64)) before[w.address - memory::stats(0xE80A)] = w.value;
            }
            same &= std::equal(before.begin(), before.end(), ram + memory::stats(0xE80A));
            if (!std::strcmp(routine.name, "battle over check")) {
                ++seen["  outcome " + std::to_string(ram[memory::outcome])];
                same &= want->writes.empty() == (ram[memory::outcome] == 0);
            }
            if (!std::strcmp(routine.name, "step check")) ++seen[!*want->carry ? "  step clear" : *want->y == 0xFF ? "  step off the field" : "  step into someone"];
            ++seen[routine.name];
            if (!same && wrong++ < 10) std::printf("MISMATCH %s, case %ld%s\n", routine.name, n, returned ? "" : " (did not return)");
            if (!returned) std::copy(game.clean.begin(), game.clean.end(), ram);
        }
    }
    for (const auto& [name, count] : seen) std::printf("%-48s %ld\n", name.c_str(), count);
    std::printf("%ld cases, %ld mismatches\n", cases, wrong);
    return wrong != 0;
}
