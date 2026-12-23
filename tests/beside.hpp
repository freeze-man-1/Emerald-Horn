// For development: runs the ORIGINAL code beside a rewritten routine on states
// from the running game. Every call is tried on two copies of the console, then
// memory, picture memory, colours and registers are compared. Switched on with
// ED_BESIDE=file; the file gets, for each routine, how many calls were compared
// and which places differed how often.
#pragma once
#include "../src/port/live_routine.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <fstream>
#include <string>
#include <string_view>

namespace ed {
// Working space of the replaced code, which is always filled before it is used.
// Bank 6C and 6B: operands of the drawing code; letters have their own test.
inline bool working_space(std::uint32_t at) {
    static const std::set<int> work{0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x0E,0x0F,0x1A,0x1B,0x25,0x26,0x8F,0x217,0x218,0x219,0x21A,0x10,0x11,0x12,0x13,0x23,0x24,0x2A,0x2B,0x31,0x32,0x33,0x35,0x40,0x3A,0x3B,0x3D,0x3E,0x41,0x42,0x43,0x44,0x6F,0x70,0x75,0x76,0x7E,0x7F,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF,0x21D,0x2BB,0xE61,0xE62,0xE63,0x1D26,0x1D27},
        main{0x7A0,0x8B7,0x8B8,0x11E7,0x151D,0x1535,0x1553,0x1588,0x1591,0x19C8,0x19E1,0x19EF},
        font{0x1A5E,0x1A5F,0x1A72,0x1A78,0x1A7E}, paint{0x160,0x191,0x1C3,0x1F7,0x206,0x236,0x27E,0x421,0x422,0x7F4,0x80B,0x87E,0x891,0x97F,0x980,0xD8F,0xD9A,0xDA3,0xDC2,0xDD6,0xEEF,0xF18,0x10C7,0x11CA,0x1871,0x18D2,0x1917},
        text{0x1EC,0x339,0x370,0x379,0x37E,0x3E9,0x3FC,0x400,0x412,0x417,0x41B,0x426,0x42B,0x430,0x434,0x439,0x1E21,0x1E29,0x1E2A,0x1E3C,0x1E7E};
    const int bank = int(at >> 13), a = int(at & 0x1FFF);
    if (at >= 0x200000) return false;
    if (bank == 0xF8) return work.count(a) || (a >= 0xEA5 && a < 0xF40) || (a >= 0x1022 && a < 0x10A2) || (a >= 0x10D9 && a < 0x1119) || (a >= 0x1490 && a < 0x1590);
    static const std::set<int> signs{0x3B0,0x4D3,0xC97,0xC9D,0xCA9,0xCBC,0xCBD,0xCE2,0xD08,0xD4E,0xD69,0xD6A,0xD6B};
    if (bank == 0x69) return signs.count(a) || (a >= 0xD6C && a < 0xD8C);
    if (bank == 0x87) return a < 0x100;                          // the window of the unpacker
    if (bank == 0x6E) return a == 0x1E79 || a == 0x708 || a == 0x709 || a == 0x73B || a == 0x73C;
    if (bank == 0x71) return text.count(a) || (a >= 0x43E && a < 0x459) || (a >= 0x1E80 && a < 0x1E9B);
    return bank == 0x68 ? main.count(a) : bank == 0x6B ? font.count(a) : bank == 0x6C && paint.count(a);
}

class Beside {
public:
    explicit Beside(const char* file, bool every_call = true) : every_call_(every_call), file_(file) {}
    long wrong() const { long n = 0; for (const auto& [name, t] : tally_) n += t.wrong; return n; }
    static Beside* instance() { static const char* file = std::getenv("ED_BESIDE"); static Beside* one = file ? (std::atexit([] { instance()->write(); }), new Beside(file, false)) : nullptr; return one; }
    void check(const LiveRoutine& r, Machine live) {
        auto& t = tally_[r.name]; if (!every_call_ && ++since_ % 200 == 0) write(); if (std::string_view(r.name) == "games: frame over") return; if ((++t.calls > 300 && t.calls % 40 && !every_call_) || t.lost > 5 || t.faults > 200) return;
        copy(live.bus, theirs_); copy(live.bus, ours_);
        pce::Cpu a = live.cpu, b = live.cpu; a.p |= pce::I; b.p |= pce::I;
        try { if (!r.run(Machine{ours_, b})) { if (++t.left < 4) dump(live, std::string(r.name) + "-left" + std::to_string(t.left)); return; } } catch (const std::exception& e) { ++t.faults; t.fault = e.what(); return; }
        // It may have sent the original on an errand, to come back later.
        try { for (int n = 0; std::string_view(r.name) == "message" && n < 40 && std::uint8_t(a.sp - b.sp) - 1u < 16u; ++n) {
            for (long i = 0; i < 1000000 && std::uint8_t(a.sp - b.sp) - 1u < 100u; ++i) if (pce::interpret_step(ours_, b, ~0ULL) != pce::Exit::executed) throw std::runtime_error("errand stopped");
            if (b.pc == r.address && !r.run(Machine{ours_, b})) { ++t.partial; return; }
        } } catch (const std::exception& e) { ++t.faults; t.fault = e.what(); return; }
        if (b.pc == a.pc && b.sp == a.sp) { ++t.partial; return; }      // did a part and leaves the rest to the original: no end to compare at
        int differ = -1, hits = 0; std::map<std::uint32_t, int> places; const auto began = a.cycles;
        try {
            for (long i = 0; i < 3000000 && hits < 6; ++i) {
                if (i && a.pc == b.pc && a.sp == b.sp && a.mpr == b.mpr) {
                    ++hits; std::map<std::uint32_t, int> now; compare(now);
                    if (differ < 0 || int(now.size()) < differ) { differ = int(now.size()); places = now; t.cycles += a.cycles - began - t.last; t.last = 0; }
                    if (!differ) break;
                    if (hits == 1) i = std::max(i, 3000000L - 60000);
                }
                if (pce::interpret_step(theirs_, a, ~0ULL) != pce::Exit::executed) throw std::runtime_error("stopped");
            }
        } catch (const std::exception& e) { if (!hits) { ++t.faults; t.fault = e.what(); return; } }
        if (!hits) { ++t.lost; return; }
        ++t.compared; t.registers += a.a != b.a || a.x != b.x || a.y != b.y;      // for information: hardly anybody looks at them
        if (differ && t.dumped++ < 4) dump(live, r.name + std::to_string(t.dumped));
        if (differ) ++t.wrong;
        for (const auto& [at, v] : places) { auto& p = t.places[at]; ++p.count; p.example = v; }
    }
    void write() const {
        std::FILE* f = file_ == "-" ? stdout : std::fopen(file_.c_str(), "w"); if (!f) return;
        for (const auto& [name, t] : tally_) {
            std::fprintf(f, "%-22s calls %ld compared %ld wrong %ld left %ld partial %ld lost %ld faults %ld %s other registers %ld cycles %ld\n   ", name.c_str(), t.calls, t.compared, t.wrong, t.left, t.partial, t.lost, t.faults, t.fault.c_str(), t.registers, t.compared ? long(t.cycles / t.compared) : 0);
            int n = 0; for (const auto& [at, p] : t.places) if (++n <= 40) std::fprintf(f, " %02x:%04x(%d: %x)", at >> 13, at & 0x1FFF, p.count, p.example);
            std::fprintf(f, "\n");
        }
        if (f != stdout) std::fclose(f);
    }
private:
    struct Place { int count = 0, example = 0; };
    struct Tally { long calls = 0, compared = 0, left = 0, partial = 0, lost = 0, faults = 0, wrong = 0, registers = 0, dumped = 0; std::uint64_t cycles = 0, last = 0; std::string fault; std::map<std::uint32_t, Place> places; };
    std::map<std::string, Tally> tally_; bool every_call_; std::string file_; pce::Bus theirs_, ours_; long since_ = 0;
    // The state before, to look at it at leisure: memory, picture memory, registers.
    void dump(Machine live, const std::string& name) const {
        if (every_call_ && !std::getenv("ED_BESIDE")) return;
        std::ofstream f(file_ + "." + name + ".state", std::ios::binary); const auto* v = live.bus.vdc.vram.get();
        f.write(reinterpret_cast<const char*>(live.bus.bytes->data()), 0x200000); f.write(reinterpret_cast<const char*>(v->data()), 65536);
        f.write(reinterpret_cast<const char*>(live.bus.vdc.reg.data()), 40); f.write(reinterpret_cast<const char*>(live.cpu.mpr.data()), 8);
        const std::uint8_t c[8]{live.cpu.a, live.cpu.x, live.cpu.y, live.cpu.sp, live.cpu.p, std::uint8_t(live.cpu.pc), std::uint8_t(live.cpu.pc >> 8), live.bus.vdc.selected}; f.write(reinterpret_cast<const char*>(c), 8);
    }
    static void copy(const pce::Bus& from, pce::Bus& to) {
        if (!to.vdc.enabled) { to.enable_vdc(); to.vce.enabled = true; }
        to.kind = from.kind; for (int b = 0xF9; b < 0xFC; ++b) if (to.kind[b] == pce::BankKind::ram) to.kind[b] = pce::BankKind{};
        *to.bytes = *from.bytes; *to.vdc.vram = *from.vdc.vram; to.vdc.reg = from.vdc.reg; to.vdc.selected = from.vdc.selected; to.vdc.read_buffer = from.vdc.read_buffer;
        to.vce.palette = from.vce.palette; to.vce.address = from.vce.address; to.vce.control = from.vce.control;
    }
    void compare(std::map<std::uint32_t, int>& out) const {
        const auto *a = theirs_.bytes->data(), *b = ours_.bytes->data();
        for (std::uint32_t at = 0; at < 0x200000; at += 256) if (std::memcmp(a + at, b + at, 256)) for (std::uint32_t i = at; i < at + 256; ++i)
            if (a[i] != b[i] && !working_space(i) && !(i >= 0x1F0100 && i < 0x1F0200)) out[i] = a[i] << 8 | b[i];       // not what is left below the stack
        for (int i = 0; i < 32768 && out.size() < 60; ++i) if ((*theirs_.vdc.vram)[i] != (*ours_.vdc.vram)[i]) out[0x200000 | std::uint32_t(i)] = 1;
        for (int i = 0; i < 512; ++i) if (theirs_.vce.palette[i] != ours_.vce.palette[i]) out[0x300000 | std::uint32_t(i)] = 1;
        if (theirs_.vdc.selected != ours_.vdc.selected) out[0x400000] = theirs_.vdc.selected << 8 | ours_.vdc.selected;
        for (int i = 3; i < 20; ++i) if (theirs_.vdc.reg[i] != ours_.vdc.reg[i]) out[0x400010 | std::uint32_t(i)] = theirs_.vdc.reg[i] << 8 | ours_.vdc.reg[i];
    }
};
} // namespace ed
