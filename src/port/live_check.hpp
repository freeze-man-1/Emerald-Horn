// Checks rewritten live routines during a game that the original plays (mode
// `verify`): at the start of a routine the whole machine is copied twice, one copy
// runs the C++ and the other the original until it gets to the same place, and
// memory, stack, registers, picture memory and colours are compared.
// The environment variable ED_CHECK names the routines, by parts of their names
// with commas between ("all" for all). ED_CHECK_EVERY=n checks every n-th run.
#pragma once
#include "live_routine.hpp"
#include "pce/checkpoint.hpp"
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace ed {

class LiveCheck {
public:
    explicit LiveCheck(std::string names) { names_.push_back(std::move(names)); }
    LiveCheck() {
        if (const char* names = std::getenv("ED_CHECK")) { std::istringstream in(names); for (std::string n; std::getline(in, n, ',');) names_.push_back(n); }
        if (const char* every = std::getenv("ED_CHECK_EVERY")) every_ = std::max(1, std::atoi(every));
        if (const char* first = std::getenv("ED_CHECK_FIRST")) first_ = std::max(1, std::atoi(first));      // so many calls of each at the start
    }
    bool on() const { return !names_.empty(); }
    bool wants(const LiveRoutine& r, std::uint64_t frame) {
        if (names_.empty() || (frame == frame_ && this_frame_ > 12)) return false;           // not too many at once
        auto& t = tally_[&r];
        if (!t.known) { const std::string name = r.name; t.known = true; t.chosen = std::any_of(names_.begin(), names_.end(), [&](const auto& n) { return n == "all" || name.find(n) != std::string::npos; }); }
        if (!t.chosen) return false;
        if (++t.seen > first_ && t.seen % every_) return false;
        if (frame != frame_) { frame_ = frame; this_frame_ = 0; }
        ++this_frame_; return true;
    }
    void operator()(const LiveRoutine& r, pce::Bus& bus, pce::Cpu& cpu) {
        bus.sync_now(cpu); auto& t = tally_[&r]; const auto state = pce::encode_checkpoint(bus, cpu);
        auto original = pce::decode_checkpoint(state, bus), ours = pce::decode_checkpoint(state, bus);
        for (auto* m : {original.get(), ours.get()}) { m->bus.irq.mask = 7; m->cpu.irq_sampled = 0; m->bus.quiet_until = 0; }
        const auto start = cpu.ticks; auto& a = original->cpu; auto& b = ours->cpu;
        if (!r.run({ours->bus, b})) { ++t.left; return; }
        long steps = 0;
        do { if (pce::step(original->bus, a, ~0ULL, pce::ExecutionPolicy::hybrid) != pce::Exit::executed) break; } while ((a.pc != b.pc || a.sp != b.sp) && ++steps < 200000);
        ++t.compared; t.time_original += a.ticks - start; t.time_ours += b.ticks - start;
        if (a.pc != b.pc || a.sp != b.sp) { ++t.wrong["goes elsewhere"]; return; }
        for (auto* m : {original.get(), ours.get()}) { m->cpu.ticks = std::max(a.ticks, b.ticks) + 3000; m->bus.sync_now(m->cpu); }
        const auto differ = [&](bool yes, const std::string& what) { if (yes) ++t.wrong[what]; };
        const auto& x = *original->bus.bytes; const auto& y = *ours->bus.bytes; char text[16];
        for (std::uint32_t at = 0; at < 0x200000; ++at) if (x[at] != y[at] && !scratch(at, r.name) && !(at > 0x1F0100u && at <= (0x1F0100u | a.sp))) {
            std::snprintf(text, sizeof text, "%02X:%04X", at >> 13, at & 0x1FFF); ++t.wrong[text]; }
        const auto& v = original->bus.vdc; const auto& w = ours->bus.vdc; int cells = 0;
        for (int i = 0; i < 32768; ++i) cells += (*v.vram)[std::size_t(i)] != (*w.vram)[std::size_t(i)];
        differ(cells, "picture"); differ(v.selected != w.selected, "port");
        for (std::size_t i = 0; i < v.reg.size(); ++i) differ(v.reg[i] != w.reg[i], "video" + std::to_string(i));
        for (int i = 0; i < 8; ++i) differ(a.mpr[std::size_t(i)] != b.mpr[std::size_t(i)], "bank" + std::to_string(i));
        differ(a.a != b.a, "a"); differ(a.x != b.x, "x"); differ(a.y != b.y, "y");
        differ((a.p ^ b.p) & pce::C && std::strcmp(r.name, "look behind one") != 0, "carry"); differ((a.p ^ b.p) & pce::Z, "zero"); differ((a.p ^ b.p) & pce::N, "sign"); differ((a.p ^ b.p) & pce::I, "interrupts off");
    }
    long wrong() const { long n = 0; for (const auto& [r, t] : tally_) n += !t.wrong.empty(); return n; }
    std::string report() const {
        std::ostringstream out;
        for (const auto& [r, t] : tally_) if (t.seen || t.compared || t.left) {
            out << "\ncheck " << r->name << ": " << t.compared << " compared, " << t.left << " left to the original, time " << (t.compared ? t.time_original / t.compared / 3 : 0) << "/" << (t.compared ? t.time_ours / t.compared / 3 : 0) << (t.wrong.empty() ? "" : ", DIFFERENT:");
            int n = 0; for (const auto& [what, count] : t.wrong) if (++n < 25) out << ' ' << what << 'x' << count;
        }
        return out.str();
    }
private:
    // Written before every use: the last call to another bank, and the search for free colours or pages.
    static bool scratch(std::uint32_t at, const std::string& name) {
        if (name == "film: sprites" && at >> 13 == 0xF8) { const int a = at & 0x1FFF; if (a < 8 || a == 0x10 || a == 0x11 || a == 0x8F || a == 0x217 || a == 0x218 || a == 0x21D) return true; }
        // The unpacker's memory of the last 256 bytes, and where it was.
        if (name == "tile heights" && ((at >= 0x10E000 && at < 0x10E100) || (at >= 0x1F0031 && at <= 0x1F0035) || at == 0xD07A0 || at == 0xD07EF || at == 0xD1588 || at == 0xD1591 || at == 0xD1535 || at == 0xD151D || at == 0xD1553)) return true;
        const auto bank = at >> 13, offset = at & 0x1FFF;
        // These are the original routines' temporary pointers, counts and self-modified operands.
        // The C++ equivalents compare the persistent figure state and VRAM instead.
        if (name == "figure outline" && bank == 0xF8 && (offset == 0x0000 || offset == 0x0001 || offset == 0x0007 || offset == 0x0010 || offset == 0x0011 || offset == 0x006F)) return true;
        if (name == "look behind one") {
            if (bank == 0x68 && (offset == 0x19C8 || offset == 0x19E1 || offset == 0x19EF)) return true;
            if (bank == 0x6B && (offset == 0x0243 || offset == 0x0254 || offset == 0x033C)) return true;
            if (bank == 0xF8 && (offset == 0x0002 || offset == 0x0003 || (offset >= 0x0010 && offset <= 0x0013) || offset == 0x003A || offset == 0x003B || offset == 0x005E || offset == 0x0060 || offset == 0x0062 || offset == 0x0064 || offset == 0x0EA6 || offset == 0x0EA7)) return true;
        }
        return at == 0xD08B7 || at == 0xD08B8 || at == 0x1F003D || at == 0x1F003E || at == 0xD17E6 || at == 0xD17E7 || (at >= 0x1F0E61 && at <= 0x1F0E63);
    }
    struct Tally { bool known = false, chosen = false; long seen = 0, compared = 0, left = 0; std::uint64_t time_original = 0, time_ours = 0; std::map<std::string, long> wrong; };
    std::vector<std::string> names_; int every_ = 1000, first_ = 15, this_frame_ = 0; std::uint64_t frame_ = 0; std::unordered_map<const LiveRoutine*, Tally> tally_;
};

} // namespace ed
