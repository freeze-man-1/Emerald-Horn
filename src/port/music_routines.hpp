// Connects the music player to the original's sound driver: its work memory, the
// sound chip, the timer interrupt that asks for ticks, and the driver's functions.
//
// The driver is part of the System Card. The timer interrupt goes through its
// first bank ($E6CC), the functions through $E0D8.
#pragma once
#include "../rules/music.hpp"
#include "live_routine.hpp"

namespace ed::music_port {

inline constexpr std::uint16_t timer_entry = 0xE6CC, functions_entry = 0xE0D8, timer_wait = 0xFE04;    // the last is a place of ours, see run_music
inline constexpr std::uint8_t driver_bank = 2;                                                        // of the card, seen at $C000
inline constexpr music::Tables tables{.keys = 0xD71A, .tempos = 0xD7A1, .envelopes = 0xD8A1, .waves = 0xD9A6, .dividers = 0xC0CF, .first_tempos = 0xC0D5};

struct SongMemory : music::Memory {
    Machine m;
    explicit SongMemory(Machine m) : m(m) {}
    std::uint8_t read(std::uint16_t at) const override { return m.bus.read(m.cpu, at); }
};
struct RealChip : music::Chip {
    Machine m;
    explicit RealChip(Machine m) : m(m) {}
    void set(music::Control what, std::uint8_t value) override { m.put(0x0800 + int(what), value); }
    void timer_length(std::uint8_t steps) override { m.put(0x0C00, steps); }
    void timer_running(bool on) override { m.put(0x0C01, on); }
};

// Goes through every value of a track with its address. Each address belongs to
// the first of six channels.
template <class Track, class Byte, class Word> void each_value(Track& t, int channel, bool effects, Byte byte, Word word) {
    const int early = channel + (effects ? 0x19D : 0), late = channel + (effects ? 0x18B : 0);   // the effects have a shorter nest
    const auto b = [&](int at, auto& value) { byte(at, value); }; const auto w = [&](int low, int high, auto& value) { word(low, high, value); };
    w(early + 0x22EE, early + 0x22F4, t.position); b(early + 0x22FA, t.octave); w(early + 0x2300, early + 0x2306, t.key); b(early + 0x230C, t.wait);
    b(early + 0x2312, t.volume); b(early + 0x2318, t.cut); b(early + 0x231E, t.release_in); w(early + 0x2324, early + 0x232A, t.mark); b(early + 0x2330, t.transpose);
    b(early + 0x2336, t.time_base); w(early + 0x233C, early + 0x2342, t.envelope); b(early + 0x2348, t.envelope_at); w(early + 0x234E, early + 0x2354, t.level);
    w(early + 0x235A, early + 0x2360, t.level_change); w(early + 0x2366, early + 0x236C, t.release); b(early + 0x2372, t.envelope_ticks);
    w(early + 0x2378, early + 0x237E, t.vibrato); b(early + 0x2384, t.vibrato_at); b(early + 0x238A, t.vibrato_delay); b(early + 0x2390, t.vibrato_wait); b(early + 0x2396, t.bend_octave);
    w(early + 0x239C, early + 0x23A2, t.bend); b(early + 0x23A8, t.bend_at); b(early + 0x23AE, t.bend_delay); b(early + 0x23B4, t.bend_wait); b(early + 0x23BA, t.detune);
    b(early + 0x23C0, t.volume_slide); b(early + 0x23C6, t.volume_part); b(early + 0x23CC, t.right_slide); b(early + 0x23D2, t.right_part); b(early + 0x23D8, t.left_slide); b(early + 0x23DE, t.left_part);
    b(early + 0x23E4, t.sweep); w(early + 0x23EA, early + 0x23F0, t.swept); b(early + 0x23F6, t.sweep_time); b(early + 0x23FC, t.sweep_left); w(early + 0x2402, early + 0x2408, t.drum);
    const int room = effects ? 9 : 12;
    for (int i = 0; i < room; ++i) b((effects ? 0x25AB : 0x240E) + channel * room + i, t.nest[std::size_t(i)]);
    w(late + 0x245C, late + 0x2462, t.pitch); b(late + 0x2468, t.loudness); b(late + 0x246E, t.pan); b(late + 0x2474, t.wave);
    if (channel >= 4) b(late + 0x2476, t.noise);
    b(late + 0x247C, t.status); b(late + 0x2482, t.note);
}
inline int chip_song = -1;                                             // the last music asked for, only for the jukebox's notes
constexpr int nesting = 0x2456, fades = 0x2488, effects_offset = 0x18B;

template <class From> music::State load(From m) {                      // anything with get and word
    music::State s;
    for (const bool effects : {false, true}) {
        auto& g = effects ? s.effects : s.music; const int offset = effects ? effects_offset : 0;
        for (int i = 0; i < music::channels; ++i) {
            auto& t = g.tracks[std::size_t(i)];
            each_value(t, i, effects, [&](int at, std::uint8_t& v) { v = m.get(at); }, [&](int low, int high, std::uint16_t& v) { v = std::uint16_t(m.get(low) | m.get(high) << 8); });
            const int both = m.get(nesting + offset + i); t.mode = std::uint8_t(both >> 4); t.depth = both & 15;
        }
        g.fade_speed = m.get(fades + offset); g.fade_part = m.get(fades + offset + 1); g.fade = m.get(fades + offset + 2);
    }
    const auto word = [&](int at) { return std::uint16_t(m.word(at)); };
    s.songs = word(0x22D0); s.waves = word(0x22D2); s.envelopes = word(0x22D5); s.vibratos = word(0x22D7); s.bends = word(0x22D9); s.drums = word(0x22DB);
    const int timer = m.get(0x22D4), beat = m.get(0x22DE), power = m.get(0x20E7);
    s.timer = timer & 0x7F; s.timer_sent = timer & 0x80; s.divider = m.get(0x22DD);
    s.beat = beat & 0x3F; s.music.paused = beat & 0x80; s.effects.paused = beat & 0x40; s.groups = m.get(0x22DF);
    s.request = m.get(0x22E1); s.request_wave = m.get(0x22E2); s.bank = m.get(0x22EB); s.bank2 = m.get(0x22EC); s.chosen_channel = m.get(0x22ED);
    s.off = power & 0x80; s.by_picture = power & 1; s.busy = m.get(0x20E6);
    return s;
}

inline void store(Machine m, const music::State& s) {
    for (const bool effects : {false, true}) {
        const auto& g = effects ? s.effects : s.music; const int offset = effects ? effects_offset : 0;
        for (int i = 0; i < music::channels; ++i) {
            const auto& t = g.tracks[std::size_t(i)];
            each_value(t, i, effects, [&](int at, std::uint8_t v) { m.put(at, v); }, [&](int low, int high, std::uint16_t v) { m.put(low, v); m.put(high, v >> 8); });
            m.put(nesting + offset + i, t.mode << 4 | t.depth);
        }
        m.put(fades + offset, g.fade_speed); m.put(fades + offset + 1, g.fade_part); m.put(fades + offset + 2, g.fade);
    }
    m.word(0x22D0, s.songs); m.word(0x22D2, s.waves); m.word(0x22D5, s.envelopes); m.word(0x22D7, s.vibratos); m.word(0x22D9, s.bends); m.word(0x22DB, s.drums);
    m.put(0x22D4, s.timer | (s.timer_sent ? 0x80 : 0)); m.put(0x22DD, s.divider); m.put(0x22DE, s.beat | (s.music.paused ? 0x80 : 0) | (s.effects.paused ? 0x40 : 0)); m.put(0x22DF, s.groups);
    m.put(0x22E1, s.request); m.put(0x22E2, s.request_wave); m.put(0x22EB, s.bank); m.put(0x22EC, s.bank2); m.put(0x22ED, s.chosen_channel);
    m.put(0x20E7, (s.off ? 0x80 : 0) | (s.by_picture ? 1 : 0)); m.put(0x20E6, s.busy);
}

// One step of everything that plays: what the original's $E6E8 does.
inline void play_tick(Machine m, music::Chip& chip) {
    const auto map = m.cpu.mpr;
    auto s = load(m); m.cpu.mpr[4] = s.bank; m.cpu.mpr[5] = s.bank2; m.cpu.mpr[6] = driver_bank;
    const SongMemory songs(m); music::Player(s, songs, chip, tables).tick();
    store(m, s); m.cpu.mpr = map;
}

// The timer interrupt. The tick itself takes no time, so afterwards the console
// waits about as long as the original's would have taken, in small steps: a
// split screen depends on interrupts that come at the right line.
inline bool run_music(Machine m, music::Chip& chip) {
    auto& cpu = m.cpu; const auto leave = [&] { cpu.y = pce::pop(m.bus, cpu); cpu.x = pce::pop(m.bus, cpu); cpu.a = pce::pop(m.bus, cpu); cpu.p = pce::pop(m.bus, cpu); const int low = pce::pop(m.bus, cpu); cpu.pc = std::uint16_t(low | pce::pop(m.bus, cpu) << 8); };
    if (cpu.pc == timer_wait) {
        if (cpu.x--) { m.spend(30); return true; }
        m.put(0x20E6, 0); leave(); m.spend(25); return true;
    }
    if (cpu.pc != timer_entry) return false;
    if (m.get(0x20F5) & 4) { cpu.pc = std::uint16_t(m.word(0x2204)); m.spend(15); return true; }   // the game has a handler of its own
    pce::push(m.bus, cpu, cpu.a); pce::push(m.bus, cpu, cpu.x); pce::push(m.bus, cpu, cpu.y);
    m.put(0x1403, cpu.a);                                                    // seen
    if (m.get(0x20E6)) { leave(); m.spend(45); return true; }                // still busy with the last one
    const auto power = m.get(0x20E7); int steps = 0;
    if (!power) {
        steps = 18; for (int i = 0; i < music::channels; ++i) steps += (m.get(0x247C + i) == music::playing ? 18 : 0) + (m.get(0x2607 + i) == music::playing ? 28 : 0);
        play_tick(m, chip);
    }
    m.put(0x20E6, 1); m.flag(pce::I, false); cpu.x = std::uint8_t(std::min(steps, 255)); cpu.pc = timer_wait; m.spend(40);
    return true;
}
inline bool run_music(Machine m) { RealChip chip(m); return run_music(m, chip); }

// Not one of the game's variables: nothing of the game depends on it.
inline void note_song(Machine m, const music::State& s, int number) {
    const auto look = [&](int at) { return (*m.bus.bytes)[std::size_t(at & 0x2000 ? s.bank2 : s.bank) << 13 | std::size_t(at & 0x1FFF)]; };
    const int at = s.songs + number * 2; if (!(look(look(at) | look(at + 1) << 8) & 0x80)) chip_song = number;       // and not a noise
}
// The driver's functions: number in $FF, parameters in $F8 and $F9.
inline bool run_music_function(Machine m, music::Chip& chip) {
    auto& cpu = m.cpu; if (cpu.pc != functions_entry) return false;
    const int number = m.get(0x20FF), low = m.get(0x20F8), high = m.get(0x20F9), address = low | high << 8; int result = high;
    const auto left_over = [&] { return std::int8_t(low) >> 6; };            // of the channel bits, after looking at six
    if (number > 20) result = number;
    else {
        const auto map = cpu.mpr; auto s = load(m); cpu.mpr[6] = driver_bank;
        const SongMemory memory(m); music::Player player(s, memory, chip, tables);
        switch (number) {
        case 0: player.turn_on(low & 1); result = 1; break;
        case 1: player.turn_off(); result = s.by_picture; break;
        case 2: player.reset(low); result = driver_bank; break;
        case 3: s.bank = std::uint8_t(low); s.bank2 = std::uint8_t(high); break;
        case 4: s.songs = std::uint16_t(address); break;
        case 5: s.waves = std::uint16_t(address); break;
        case 6: s.envelopes = std::uint16_t(address); break;
        case 7: s.vibratos = std::uint16_t(address); break;
        case 8: s.bends = std::uint16_t(address); break;
        case 9: s.drums = std::uint16_t(address); break;
        case 10: player.set_tempo(low); result = driver_bank; break;
        case 11: player.play(low, high); result = s.by_picture; note_song(m, s, low); break;
        case 12: result = player.busy_music(); break;
        case 13: result = player.busy_effects(); break;
        case 14: player.stop_music(low); result = player.has_music() ? left_over() : low; break;
        case 15: player.stop_effects(low); result = player.has_effects() ? left_over() : low; break;
        case 16: player.stop_all(); result = 0xC0; break;
        case 17: player.hold_music(low); result = player.has_music() ? low >> 6 : low; break;
        case 18: player.resume(low); result = s.by_picture; break;
        case 19: player.fade_music(low); result = player.has_music() && low & 0x7F && low & 0x80 ? -low : low; break;
        case 20: s.divider = low & 7; result = s.divider; break;
        }
        store(m, s); cpu.mpr = map;
    }
    cpu.a = std::uint8_t(result); cpu.nz(cpu.x); m.spend(number == 2 ? 6000 : 400); m.go_back();
    return true;
}
inline bool run_music_function(Machine m) { RealChip chip(m); return run_music_function(m, chip); }

} // namespace ed::music_port
