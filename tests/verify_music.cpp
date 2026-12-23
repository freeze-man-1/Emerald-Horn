// Runs the ORIGINAL sound driver of the System Card beside the C++ music player
// and compares its work memory, everything it writes to the sound chip and the
// timer, and the registers, after every tick and every function call.
//
//   verify_music CARD.pce [thousands of random ticks] [ticks per song] [SNAPSHOT...]
//
// Random songs need only the card. With memory snapshots of the running game,
// every song in them is played too.
#include "../src/port/music_routines.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>
using namespace ed;

namespace {
using Log = std::vector<std::pair<int, int>>;                                // address and value of every write to the chip and the timer

struct LoggedChip : music_port::RealChip {
    Log& log;
    LoggedChip(Machine m, Log& log) : RealChip(m), log(log) {}
    void set(music::Control what, std::uint8_t value) override { log.emplace_back(0x0800 + int(what), value); RealChip::set(what, value); }
    void timer_length(std::uint8_t steps) override { log.emplace_back(0x0C00, steps); RealChip::timer_length(steps); }
    void timer_running(bool on) override { log.emplace_back(0x0C01, on); RealChip::timer_running(on); }
};

struct Side {
    std::unique_ptr<pce::Bus> bus = std::make_unique<pce::Bus>(); pce::Cpu cpu; Log log; bool ours;
    Side(const std::vector<std::uint8_t>& card, bool ours) : ours(ours) {
        bus->configure_system_card(pce::SystemCardProfile::super, card); bus->enable_interrupts(); bus->enable_psg();
        bus->power_on_cpu(cpu); cpu.mpr = {0xFF, 0xF8, 0x80, 0x81, 0x82, 0x83, 0x84, 0}; cpu.clock_divisor = 1;
        bus->write(cpu, 0x1402, 7);                                          // only we say when a tick comes
    }
    std::uint8_t& ram(int at) { return (*bus->bytes)[(0xF8u << 13) | std::uint32_t(at & 0x1FFF)]; }
    // Everything the original writes to $0800-$0C01, seen by looking at the instruction.
    void note_writes() {
        const auto code = [&](int i) { return int(bus->read(cpu, std::uint16_t(cpu.pc + i))); }; const int op = code(0);
        if (op == 0x8D || op == 0x8E || op == 0x8C || op == 0x9C) {
            const int to = code(1) | code(2) << 8;
            if (to >= 0x0800 && to < 0x1000) log.emplace_back(to, op == 0x8D ? cpu.a : op == 0x8E ? cpu.x : op == 0x8C ? cpu.y : 0);
        } else if (op == 0xD3 && code(4) == 8) for (int i = 0; i < (code(5) | code(6) << 8); ++i) log.emplace_back(code(3) | code(4) << 8, bus->read(cpu, std::uint16_t((code(1) | code(2) << 8) + i)));
    }
    bool run() {
        for (long n = 0; n < 400000; ++n) {
            if (cpu.pc == 0x4000) return true;
            if (ours) { LoggedChip chip({*bus, cpu}, log); if (!music_port::run_music({*bus, cpu}, chip) && !music_port::run_music_function({*bus, cpu}, chip)) return false; }
            else { note_writes(); pce::interpret_step(*bus, cpu, ~std::uint64_t{0}); }
        }
        return false;
    }
    bool function(int number, int low, int high) { ram(0x20FF) = std::uint8_t(number); ram(0x20F8) = std::uint8_t(low); ram(0x20F9) = std::uint8_t(high); return enter(music_port::functions_entry, false); }
    bool tick() { return enter(music_port::timer_entry, true); }
    bool enter(std::uint16_t entry, bool interrupt) {
        cpu.sp = 0xF0; cpu.p = pce::I; const int back = interrupt ? 0x4000 : 0x3FFF;
        pce::push(*bus, cpu, std::uint8_t(back >> 8)); pce::push(*bus, cpu, std::uint8_t(back)); if (interrupt) pce::push(*bus, cpu, 0x21);
        cpu.pc = entry; log.clear(); return run();
    }
};

struct Pair {
    Side original, ours; std::mt19937 g; long ticks = 0, calls = 0, chip_writes = 0, sounding = 0, wrong = 0; std::uint64_t time_original = 0, time_ours = 0; std::string what;
    Pair(const std::vector<std::uint8_t>& card, unsigned seed) : original(card, false), ours(card, true), g(seed) {}
    unsigned below(unsigned n) { return unsigned(g() % n); }
    void load(int bank, const std::uint8_t* from, std::size_t size) { for (auto* s : {&original, &ours}) s->bus->load(std::uint32_t(bank) << 13, from, size); }
    void compare(bool back) {
        std::string bad = back ? "" : " did not return"; char t[60]; auto &a = original, &b = ours;
        if (a.cpu.a != b.cpu.a || a.cpu.x != b.cpu.x || a.cpu.y != b.cpu.y || a.cpu.sp != b.cpu.sp || ((a.cpu.p ^ b.cpu.p) & (pce::N | pce::Z | pce::I | pce::T))) { std::snprintf(t, sizeof t, " registers A=%02X/%02X X=%02X/%02X", a.cpu.a, b.cpu.a, a.cpu.x, b.cpu.x); bad += t; }
        if (a.cpu.mpr != b.cpu.mpr) bad += " banks";
        for (int at = 0x20E6; at < 0x2616 && bad.size() < 200; ++at) {
            if (at == 0x20E8) at = 0x22D0;
            if (at == 0x22E0 || (at >= 0x22E3 && at <= 0x22EA)) continue;                 // a loop counter; a piece of code that is never run
            if (a.ram(at) != b.ram(at)) { std::snprintf(t, sizeof t, " %04X=%02X/%02X", at, a.ram(at), b.ram(at)); bad += t; }
        }
        if (a.log != b.log) {
            std::size_t i = 0; while (i < a.log.size() && i < b.log.size() && a.log[i] == b.log[i]) ++i;
            std::snprintf(t, sizeof t, " chip write %zu of %zu/%zu", i, a.log.size(), b.log.size()); bad += t;
        }
        for (std::size_t i = 0; i < 6; ++i) {                                              // and what the chip made of it
            const auto &x = a.bus->psg.channels[i], &y = b.bus->psg.channels[i];
            if (x.frequency != y.frequency || x.control != y.control || x.balance != y.balance || x.noise != y.noise || x.waveform != y.waveform) bad += " chip state";
        }
        chip_writes += long(a.log.size()); if (!bad.empty() && ++wrong <= 5) std::printf("MISMATCH %s:%s\n", what.c_str(), bad.c_str());
    }
    void tick() {
        const auto x = original.cpu.ticks, y = ours.cpu.ticks; const bool a = original.tick(), b = ours.tick(); ++ticks; compare(a && b);
        time_original += original.cpu.ticks - x; time_ours += ours.cpu.ticks - y;
        for (int i = 0; i < 6; ++i) sounding += original.bus->psg.channels[std::size_t(i)].control > 0x80;
    }
    void call(int number, int low = 0, int high = 0) {
        const auto name = what; what += " function " + std::to_string(number); const int x = int(below(256)), y = int(below(256));
        for (auto* s : {&original, &ours}) { s->cpu.x = std::uint8_t(x); s->cpu.y = std::uint8_t(y); }
        const bool a = original.function(number, low, high), b = ours.function(number, low, high); ++calls; compare(a && b); what = name;
    }
    void call_word(int number, int value) { call(number, value & 0xFF, value >> 8); }
    bool silent() { int any = 0; for (int i = 0; i < 6; ++i) any |= original.ram(0x247C + i) | original.ram(0x2607 + i); return !any; }
    // Something the game could ask for at any time.
    void interfere(int songs) {
        switch (below(12)) {
        case 0: call(10, int(below(256))); break;
        case 1: call(11, int(below(unsigned(songs))), int(below(45))); break;
        case 2: call(12); call(13); break;
        case 3: call(14, int(below(256))); break;
        case 4: call(15, int(below(256))); break;
        case 5: call(17, int(below(64))); break;
        case 6: call(18, int(below(4))); break;
        case 7: call(19, int(below(256))); break;
        case 8: call(20, int(below(256))); break;
        case 9: if (below(4)) break; call(16); call(18, 2); break;
        case 10: if (below(4)) break; call(1); call(0, int(below(2))); call(18, 2); break;
        case 11: call(21 + int(below(200))); break;
        }
    }
};

// ---- Random songs ----

struct Songs {
    std::mt19937& g; std::vector<std::uint8_t> memory = std::vector<std::uint8_t>(0x4000);
    int at = 0x8000, songs = 0, waves = 0, envelopes = 0, vibratos = 0, bends = 0, drums = 0; static constexpr int count = 20;
    unsigned below(unsigned n) { return unsigned(g() % n); }
    bool one_in(unsigned n) { return !below(n); }
    void put(int v) { if (at < 0xC000) memory[std::size_t(at - 0x8000)] = std::uint8_t(v); ++at; }
    void put_word(int v) { put(v); put(v >> 8); }
    void set_word(int where, int v) { memory[std::size_t(where - 0x8000)] = std::uint8_t(v); memory[std::size_t(where - 0x7FFF)] = std::uint8_t(v >> 8); }
    template <class Make> int list(int n, Make make) { const int start = at; at += n * 2; for (int i = 0; i < n; ++i) { set_word(start + i * 2, at); make(); } return start; }

    explicit Songs(std::mt19937& g) : g(g) {
        waves = at; for (int i = 0; i < 83 * 32 / 4; ++i) put(int(below(32)));
        const auto steps = [&](int from) { for (int n = int(below(6)) + from; n-- > 0;) { if (one_in(5)) { put(0xFC); put(int(below(256))); put(int(below(125))); } if (one_in(12)) { put(0xFB); put(int(below(256))); put(int(below(256))); } put(one_in(6) ? 0 : int(below(one_in(4) ? 0xFB : 20))); put(int(below(256))); put(one_in(3) ? int(below(256)) : one_in(2) ? 0xFF - int(below(8)) : int(below(8))); } put(0xFD + int(below(3))); };
        envelopes = list(32, [&] { if (!one_in(3)) { put(0xFB); put(int(below(256))); put(one_in(8) ? 2 : 0xE0 + int(below(32))); } if (!one_in(4)) { put(0xFC); put(int(below(256))); put(int(below(125))); } steps(0); });
        const auto curve = [&] { for (int n = one_in(20) ? 300 : int(below(12)); n-- > 0;) put(one_in(3) ? int(below(256)) : int(below(16)) - 8); put(0x80); };
        vibratos = list(10, curve); bends = list(10, curve);
        drums = list(15, [&] { for (int n = int(below(12)) + 1; n-- > 0;) switch (below(6)) { case 0: put(0xC0 + int(below(16))); put(int(below(48))); break; case 1: put(0xD0 + int(below(16))); put(int(below(256))); break; case 2: put(0xE0); put(int(below(66))); break; case 3: put(int(below(0xB0))); break; default: put(0xB0 + int(below(16))); put(int(below(256))); } put(0xF0); });
        const int phrases = list(4, [&] { part(8, 0, false); put(0xF1); }); this->phrases = phrases;
        songs = at; at += count * 2;
        for (int i = 0; i < count; ++i) {
            set_word(songs + i * 2, at); const int channels = one_in(8) ? int(below(64)) : 0x3F; effect = one_in(3); put(channels | (effect ? 0x80 : 0) | (one_in(4) ? 0x40 : 0));
            int entry = at; at += 2 * __builtin_popcount(unsigned(channels));
            for (int c = 0; c < 6; ++c) if (channels >> c & 1) {
                set_word(entry, at); entry += 2;
                if (one_in(2)) { put(0xD0); put(int(below(16))); }
                put(0xE7); put(int(below(10))); put(0xEA); put(int(below(10))); put(0xE5); put(int(below(66))); put(0xE6); put(int(below(48))); if (one_in(4)) { put(0xF8); put(int(below(3))); }
                put(0xDC); put(int(below(12)) + 20); put(0xDD); put(int(below(256)));
                part(4, 0, true); const int back = at; if (one_in(3)) put(0xE2); part(6, 0, true); put(0x10 + int(below(0xC0))); put(4);
                if (one_in(3)) put(0xFF); else if (one_in(3)) { put(0xEF); put_word(back); } else put(0xE1);
            }
        }
    }
    int phrases = 0; bool effect = false;
    // Notes and commands. The octave stays within the eight that exist, and the dips to 0.
    void part(int length, int inside, bool may_call) {
        for (int n = int(below(unsigned(length))) + 2; n-- > 0;) {
            if (!one_in(3)) {                                                             // the second byte is a length, or with a time base another note
                const bool long_one = one_in(60); put(int(below(0xD0))); put(long_one ? 0 : int(below(24)) + 1); if (long_one || one_in(8)) put(0xDA); continue;
            }
            const int code = 0xD0 + int(below(0x30));
            switch (code) {
            case 0xD8: put(0xD6); put(0xD8); put(0x40); put(9); put(0xD8); break;
            case 0xD9: put(0xD1 + int(below(2))); put(0xD9); put(0x40); put(9); put(0xD8); break;
            case 0xE3: if (inside < 2) { put(0xE3); put(int(below(5))); part(4, inside + 1, may_call); put(0x20); put(3); put(0xE4); } break;
            case 0xF0: if (may_call && inside < 2 && phrases) { put(0xF0); const int entry = phrases + 2 * int(below(4)); put(memory[std::size_t(entry - 0x8000)]); put(memory[std::size_t(entry - 0x7FFF)]); } break;
            case 0xE1: case 0xE4: case 0xEF: case 0xF1: case 0xFF: break;                 // only where they make sense
            case 0xDB: if (may_call) { put(code); put(effect ? 0x10 + int(below(0xC0)) : int(below(256))); if (effect) put(5); } break;   // to an effect the tempo is a note
            case 0xEE: put(code); put(int(below(8))); break;
            case 0xE2: if (one_in(3)) put(code); break;
            case 0xE5: put(code); put(int(below(one_in(9) ? 256 : 66))); break;
            case 0xE6: put(code); put(int(below(48))); break;
            case 0xE7: case 0xEA: put(code); put(int(below(10))); put(code + 1); put(int(below(5))); break;
            case 0xEC: case 0xED: put(code); put(int(below(40)) - 20); break;
            case 0xF2: case 0xF3: case 0xF4: put(code); put(int(below(one_in(8) ? 256 : 5)) - 2); break;
            case 0xF8: put(code); put(one_in(9) ? int(below(16)) : int(below(3))); break;
            case 0xFE: if (one_in(4)) { put(code); put(int(below(256))); } break;
            case 0xD1: case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: case 0xD7: case 0xDA: case 0xE0: case 0xF9: case 0xFA: case 0xFB: case 0xFC: case 0xFD: put(code); break;
            default: put(code); put(int(below(256)));
            }
        }
    }
};
}

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_music CARD.pce [thousands of random ticks] [ticks per song] [SNAPSHOT...]"); return 2; }
    const auto read = [](const char* name, std::size_t size) { std::vector<std::uint8_t> d(size); std::ifstream f(name, std::ios::binary); if (!f.read(reinterpret_cast<char*>(d.data()), std::streamsize(size))) d.clear(); return d; };
    const auto card = read(argv[1], 0x40000); if (card.empty()) { std::puts("cannot read the card"); return 2; }
    const long random_ticks = (argc > 2 ? std::atol(argv[2]) : 20) * 1000, per_song = argc > 3 ? std::atol(argv[3]) : 1500; long wrong = 0;
    const auto report = [&](const std::string& name, const Pair& p) {
        std::printf("%-24s %7ld ticks, %6ld calls, %8ld chip writes, %.1f channels heard, %ld mismatches (cycles a tick: %llu, ours %llu)\n", name.c_str(), p.ticks, p.calls, p.chip_writes, double(p.sounding) / double(std::max(1L, p.ticks)), p.wrong,
            (unsigned long long)(p.time_original / std::uint64_t(std::max(1L, p.ticks))), (unsigned long long)(p.time_ours / std::uint64_t(std::max(1L, p.ticks)))); wrong += p.wrong;
    };
    const auto set_up = [](Pair& p, int clock, int bank, int songs, int waves, int envelopes, int vibratos, int bends, int drums) {
        p.call(2, clock); p.call(3, bank, bank + 1); p.call_word(4, songs); p.call_word(5, waves); p.call_word(6, envelopes); p.call_word(7, vibratos); p.call_word(8, bends); p.call_word(9, drums); p.call(10, 76); p.call(0, 0);
    };

    Pair random(card, 1994);
    while (random.ticks < random_ticks && random.wrong < 20) {
        Songs songs(random.g); if (songs.at > 0xC000) continue;                // too long for its two banks
        random.load(0x76, songs.memory.data(), songs.memory.size());
        const int clock = random.below(5) ? 2 : int(random.below(8)); set_up(random, clock, 0x76, songs.songs, songs.waves, songs.envelopes, songs.vibratos, songs.bends, songs.drums);
        // Whatever an earlier song left in tracks that aren't playing.
        if (random.below(3) == 0) for (int at = 0x22EE; at < 0x2616; ++at) if ((at < 0x247C || at > 0x2481) && (at < 0x2607 || at > 0x260C) && (at < 0x2488 || at > 0x248A) && at < 0x2613) random.original.ram(at) = random.ours.ram(at) = std::uint8_t(random.g());
        for (int n = 0; n < 6; ++n) {
            const int song = int(random.below(Songs::count)); random.what = "random song " + std::to_string(song); random.call(11, song, int(random.below(45)));
            for (int t = 100 + int(random.below(500)); t-- > 0;) { random.tick(); if (random.below(60) == 0) random.interfere(Songs::count); if (random.silent() && random.below(10) == 0) random.call(11, int(random.below(Songs::count))); }
        }
    }
    report("random songs", random);

    // The game's own songs, the way it starts them, alone and with effects on top.
    for (int i = 4; i < argc; ++i) {
        const auto game = read(argv[i], 0x200000); if (game.empty()) { std::printf("cannot read %s\n", argv[i]); return 2; }
        const std::uint32_t work = 0xF8u << 13; const auto word = [&](std::uint32_t at) { return game[at] | game[at + 1] << 8; }; const int bank = game[work + 0x2EB], list = word(work + 0x2D0);
        if (bank < 0x68 || bank > 0x86 || list < 0x8000) { std::printf("%s: no songs loaded\n", argv[i]); continue; }
        const auto place = [&](int logical) { return (std::uint32_t(logical < 0xA000 ? bank : game[work + 0x2EC]) << 13) + std::uint32_t(logical & 0x1FFF); };
        int end = 0xC000, length = 0;                                                      // another list or the first song follows
        for (const std::uint32_t other : {0x2D2u, 0x2D5u, 0x2D7u, 0x2D9u, 0x2DBu}) if (const int at = word(work + other); at > list) end = std::min(end, at);
        for (; length < 128 && list + length * 2 < end; ++length) { const int song = word(place(list + length * 2)); if (song < 0x8000 || song >= 0xC000) break; if (song > list) end = std::min(end, song); }
        Pair p(card, 7); p.load(0x68, &game[0x68u << 13], 0x20 * 0x2000);
        std::vector<int> effects; for (int n = 0; n < length; ++n) if (game[place(word(place(list + n * 2)))] & 0x80) effects.push_back(n);
        for (int n = 0; n < length && p.wrong < 20; ++n) for (const bool busy : {false, true}) {
            p.what = std::string(argv[i]) + " song " + std::to_string(n) + (busy ? " with effects" : "");
            set_up(p, 2, bank, list, word(work + 0x2D2), word(work + 0x2D5), word(work + 0x2D7), word(work + 0x2D9), word(work + 0x2DB)); p.call(11, n, 0);
            const bool effect = game[place(word(place(list + n * 2)))] & 0x80;
            for (long t = 0; t < (effect ? std::min(per_song, 400L) : per_song); ++t) { p.tick(); if (busy && !effects.empty() && p.below(50) == 0) p.call(11, effects[p.below(unsigned(effects.size()))]); if (busy && p.below(400) == 0) p.interfere(length); }
        }
        const std::string path = argv[i]; report(path.substr(path.rfind('/') + 1) + ", " + std::to_string(length) + " songs", p);
    }
    std::printf(wrong ? "%ld differences\n" : "no differences\n", wrong); return wrong != 0;
}
