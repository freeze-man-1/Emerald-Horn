// Compares the free System Card with a real one: the tables, and the routines
// the toolkit has no replacement for. Usage: verify_card CARD.pce [cases]
#include "../src/port/system_card.hpp"
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <random>
#include <vector>
using namespace ed;

struct Side {
    std::unique_ptr<pce::Bus> bus = std::make_unique<pce::Bus>(); pce::Cpu cpu;
    explicit Side(const std::vector<std::uint8_t>& rom, bool ours) {
        bus->configure_system_card(pce::SystemCardProfile::super, rom); bus->enable_cd_transport(); bus->enable_video(); bus->enable_interrupts(); bus->enable_psg(); bus->enable_adpcm();
        bus->power_on_cpu(cpu); if (ours) bus->card_routine = card::run;
        cpu.mpr = {0xFF, 0xF8, 0x80, 0x81, 0x82, 0x83, 0x84, 0}; cpu.clock_divisor = 3; cpu.sp = 0xF0; cpu.p = pce::I;
    }
    std::uint8_t& ram(int at) { return (*bus->bytes)[(0xF8u << 13) | std::uint32_t(at & 0x1FFF)]; }
    void word(int at, int value) { ram(at) = std::uint8_t(value); ram(at + 1) = std::uint8_t(value >> 8); }
    // Calls the routine and runs until it returns.
    bool call(std::uint16_t entry) {
        cpu.sp = 0xF0; cpu.p = pce::I; pce::push(*bus, cpu, 0x3F); pce::push(*bus, cpu, 0xFF); cpu.pc = entry;
        for (long n = 0; n < 3000000; ++n) {
            if (cpu.pc == 0x4000) return true;
            if (bus->card_routine && bus->card_routine(*bus, cpu)) continue;
            pce::interpret_step(*bus, cpu, ~std::uint64_t{0});
        }
        return false;
    }
};

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_card CARD.pce [cases]"); return 2; }
    std::vector<std::uint8_t> real(card::size); std::ifstream f(argv[1], std::ios::binary); if (!f.read(reinterpret_cast<char*>(real.data()), std::streamsize(real.size()))) { std::puts("cannot read the card"); return 2; }
    const auto ours = card::build(); const long cases = argc > 2 ? std::atol(argv[2]) : 200; long wrong = 0; std::mt19937 g(1994);
    // Tables that have to be the same. Tuning may be one step off, instruments are our own.
    const auto same = [&](const char* name, std::uint32_t at, int count, int slack = 0) {
        int bad = 0;
        for (int i = 0; i < count; ++i)
            bad += std::abs(int(real[at + std::uint32_t(i)]) - int(ours[at + std::uint32_t(i)])) > slack;
        if (bad) std::printf("table %s: %d of %d differ\n", name, bad, count); wrong += bad;
    };
    same("interrupts", 0x1FF8, 4); same("banks", 0x1FF4, 2); same("version", 0x1EDB, 2); same("pads", 0x51D, 5); same("colour reader", 0x5F0, 3);
    same("channel offsets", 0x4000 + 0x4F7, 6); same("channel offsets 2", 0x4000 + 0xF06, 6); same("channel data", 0x4000 + 0x84E, 12); same("effect data", 0x4000 + 0x124B, 12);
    same("wave loader", 0x4000 + 0xC7, 14); same("clocks", 0x4000 + 0xD5, 3); for (std::uint32_t at = 0x5714; at < 0x57C4; at += 2) wrong += std::abs((real[at] | real[at + 1] << 8) - (ours[at] | ours[at + 1] << 8)) > 1; same("tempo", 0x4000 + 0x17C4, 221, 1);

    const auto compare = [&](const char* name, std::uint16_t entry, long times, std::function<void(Side&, Side&)> prepare, std::function<bool(Side&, Side&)> extra) {
        long bad = 0, most = 0;
        for (long n = 0; n < times; ++n) {
            Side a(real, false), b(ours, true); prepare(a, b);
            const auto before = a.cpu.ticks; const bool back = a.call(entry) && b.call(entry);
            std::string what = back ? "" : "did not return"; most = std::max(most, std::labs(long(a.cpu.ticks - before) - long(b.cpu.ticks - before)));
            if (a.cpu.a != b.cpu.a && entry != 0xE0C3) { char t[30]; std::snprintf(t, sizeof t, " A=%02X/%02X", a.cpu.a, b.cpu.a); what += t; }
            if ((a.cpu.p ^ b.cpu.p) & (entry == 0xE0DE ? pce::C : 0)) what += " carry";
            if (a.cpu.mpr != b.cpu.mpr) what += " banks";
            if (a.cpu.sp != b.cpu.sp) what += " stack";
            for (int at = 0x2000; at < 0x4000 && what.size() < 60; ++at) {
                if (at >= 0x2100 && at < 0x2200) continue;                                 // what is left behind on the stack
                if (at >= 0x20EC && at <= 0x20F7 && at != 0x20F3) continue;                 // the card's own scratch
                if (at >= 0x228E && at <= 0x2290) continue;
                if (at >= 0x22B5 && at <= 0x22BC) continue;
                if (a.ram(at) != b.ram(at)) { char t[40]; std::snprintf(t, sizeof t, " %04X=%02X/%02X", at, a.ram(at), b.ram(at)); what += t; }
            }
            if (!extra(a, b)) what += " device";
            if (!what.empty()) { if (bad++ < 3) std::printf("MISMATCH %s:%s\n", name, what.c_str()); }
        }
        std::printf("%-16s %5ld compared, %ld mismatches (time differs by at most %ld ticks)\n", name, times, bad, most); wrong += bad;
    };
    const auto both = [](Side& a, Side& b, auto act) { act(a); act(b); };
    const auto nothing = [](Side&, Side&) { return true; };
    const auto same_backup = [](Side& a, Side& b) { return std::equal(a.bus->bytes->begin() + (0xF7 << 13), a.bus->bytes->begin() + (0xF7 << 13) + 0x800, b.bus->bytes->begin() + (0xF7 << 13)); };
    const auto same_voice = [](Side& a, Side& b) {
        a.bus->sync(a.cpu); b.bus->sync(b.cpu); const auto &v = a.bus->adpcm, &w = b.bus->adpcm;
        const auto near_by = [](std::uint32_t x, std::uint32_t y) { return std::uint16_t(x - y + 2) <= 4; };   // it may be playing already
        return v.ram == w.ram && v.write_address == w.write_address && near_by(v.read_address, w.read_address) && near_by(v.length, w.length) && v.control == w.control && v.sample_rate == w.sample_rate;
    };
    const auto fill = [&](Side& a, Side& b) { for (std::uint32_t at = 0x80u << 13; at < 0x88u << 13; at += 4) { const auto v = g(); for (std::uint32_t i = 0; i < 4; ++i) (*a.bus->bytes)[at + i] = (*b.bus->bytes)[at + i] = std::uint8_t(v >> 8 * i); } };

    compare("multiply", 0xE0C3, cases * 10, [&](Side& a, Side& b) { const int x = int(g() & 0xFFFF), y = int(g() & 0xFFFF); both(a, b, [&](Side& s) { s.word(0x20F8, x); s.word(0x20FA, y); }); }, nothing);
    compare("memory check", 0xE0DE, 1, [](Side&, Side&) {}, nothing);
    compare("format backup", 0xE048, 4, [&](Side& a, Side& b) {
        const bool right = g() % 2; both(a, b, [&](Side& s) { const char* t = right ? "!BM FORMAT!" : "!BM FORMAT?"; for (int i = 0; i < 11; ++i) s.ram(0x3000 + i) = std::uint8_t(t[i]); s.word(0x20F8, 0x3000); });
    }, same_backup);
    for (const int from : {0, 2, 6, 9}) compare(from ? "voice, by bank" : "voice, memory", 0xE039, cases, [&](Side& a, Side& b) {
        fill(a, b); const int length = 1 + int(g() % (g() % 4 ? 300 : 9000)), at = from ? 0x80 + int(g() % 5) : 0x4000 + int(g() % 0x4000), to = g() % 5 ? int(g() & 0xFFFF) : 0xFFFF;
        both(a, b, [&](Side& s) { s.word(0x20F8, length); s.word(0x20FA, at); s.word(0x20FC, to); s.word(0x20FE, from << 8); });
    }, same_voice);
    compare("voice, play", 0xE03C, cases, [&](Side& a, Side& b) {
        const int length = int(g() & 0xFFFF), at = int(g() & 0xFFFF), mode = int(g() % 3 ? g() & 0x80 : g() & 0xFF), rate = int(g() % 20);
        both(a, b, [&](Side& s) { s.word(0x20F8, length); s.word(0x20FA, at); s.ram(0x20FE) = std::uint8_t(mode); s.ram(0x20FF) = std::uint8_t(rate); s.ram(0x22AA) = 14; });
        const int before = int(g() % 4);                                                             // nothing, one that is over, half over, or still going on
        both(a, b, [&](Side& s) { auto& v = s.bus->adpcm; v.end_irq = before == 1; v.half_irq = before == 2; v.playing = before == 3; v.control = before == 3 ? 0x60 : 0; if (before == 3) { v.length = 0x9000; v.sample_rate = 8; } });
    }, same_voice);
    std::printf(wrong ? "%ld differences\n" : "no differences\n", wrong);
    return wrong != 0;
}
