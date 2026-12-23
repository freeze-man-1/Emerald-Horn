#include "music.hpp"

namespace ed::music {
namespace {

using u8 = std::uint8_t; using u16 = std::uint16_t;
constexpr u8 softest = 0xE1;                         // -31
constexpr u16 loudest = 0x7C00;
constexpr int own_waves = 45, wave_size = 32, fade_steps = 30, slowest_tempo = 35;

int whole(u8 value) { return std::int8_t(value); }   // as a signed number

// Slides count in 1/128. Adds one tick's worth and says whether a whole step is due.
int steps_due(u8 slide, u8& part) {
    const int sum = part + (slide & 0x80 ? u8(-slide) : slide);
    part = u8(sum & 0x7F); return sum >> 7;
}

// Where an octave starts in the list of keys, in bytes. Octave 0 isn't meant to
// be used: the original then picks up a byte that isn't part of its table.
int octave_start(int octave) { return octave ? (octave - 1) * 24 : 40; }

// A pitch change as octave `bend_octave` would have it, for the octave being played.
u16 scaled(const Track& t, u8 change) {
    unsigned value = u16(whole(change));
    if (!t.bend_octave) return u16(value);
    const int octaves = whole(u8(t.bend_octave - t.octave));
    if (octaves >= 0) return u16(octaves < 16 ? value << octaves : 0);
    value = -octaves < 16 ? value >> -octaves : 0;
    return u16(value > 0xFF ? value | 0xFF00 : value);
}

// One tick towards louder or softer. It can't go through the ends.
void change_level(Track& t, u16 change) {
    t.level = u16(t.level + change);
    if (t.level & 0x8000) t.level = change & 0x8000 ? 0 : loudest;
}

} // namespace

// ---- Reading the song ----

bool Player::begin_song(TrackGroup& g) {
    if (s.request & no_song) return false;
    const auto song = memory.word(s.songs + s.request * 2);
    const u8 header = memory.read(song);             // a bit for each channel, bit 7: an effect, bit 6: start with the wave asked for
    if (bool(header & 0x80) == is_music(g)) return false;
    auto track = song + 1;
    for (int i = 0; i < channels; ++i) {
        if (!(header >> i & 1)) continue;
        auto& t = g.tracks[std::size_t(i)];
        t.status = playing; t.wait = 1; t.note = resting; t.octave = 4;
        t.cut = t.volume = t.transpose = t.time_base = t.mode = t.depth = 0;
        t.vibrato_delay = t.bend_delay = t.bend_octave = t.detune = t.sweep = t.sweep_time = 0;
        t.volume_slide = t.right_slide = t.left_slide = 0;
        t.envelope = envelope_address(0); t.release = u16(0x8400 | (t.release & 0xFF));
        t.position = t.mark = memory.word(track); track += 2;
        if (i >= 4) t.noise = no_noise;
        t.wave = header & 0x40 ? s.request_wave : wave_sent;
    }
    g.fade_speed = g.fade = 0; g.paused = false; s.request |= no_song;
    if (is_music(g)) s.beat = u8((s.beat & 0x30) | s.divider);
    return true;
}

void Player::read_song(TrackGroup& g, Track& t, int channel) {
    if (--t.wait) return;
    auto at = t.position;
    const std::size_t room = is_music(g) ? 12 : 9;   // four repeats inside each other, or three
    const auto next = [&] { return memory.read(at++); };
    const auto push = [&](int value) { if (t.depth < room) t.nest[t.depth] = u8(value); t.depth = u8((t.depth + 1) & 15); };
    const auto pop = [&] { t.depth = u8((t.depth - 1) & 15); return t.depth < room ? t.nest[t.depth] : u8(0); };
    const auto set_volume = [&](u8 v) { t.volume = v < 0x80 ? u8(0) : v < softest ? softest : v; };

    for (int guard = 0; guard < 0x4000; ++guard) {   // a song that only jumps about would never come back
        const u8 code = next();
        if (code < time_base) { t.position = at; return read_note(t, channel, code); }
        switch (code) {
        case time_base: t.time_base = next() & 15; break;
        case octave: case octave + 1: case octave + 2: case octave + 3: case octave + 4: case octave + 5: case octave + 6: t.octave = code & 7; break;
        case octave_up: ++t.octave; break;
        case octave_down: --t.octave; break;
        case tie: t.note = tied; break;
        case tempo: if (is_music(g)) set_tempo(next()); break;               // in an effect the number would be taken for a note
        case volume: t.volume = u8((next() & 31) - 31); t.volume_slide = 0; break;
        case pan: t.pan = next(); t.right_slide = t.left_slide = 0; break;
        case gate: t.cut = u8(7 - ((next() - 1) & 7)); break;
        case volume_step: set_volume(u8(t.volume + next())); break;
        case jump_mark: at = t.mark; break;
        case set_mark: t.mark = at; break;
        case repeat: { const u8 times = next(); push(at); push(at >> 8); push(times ? times : 2); break; }
        case repeat_end:
            if (const u8 left = u8(pop() - 1)) { const auto back = pop(); at = u16(pop() | back << 8); t.depth = u8(t.depth + 2); push(left); }
            else { t.depth = u8((t.depth - 2) & 15); }
            break;
        case wave: t.wave = next(); break;
        case envelope:
            t.envelope = envelope_address(next()); t.release = 0;
            if (memory.read(t.envelope) == 0xFB) { t.release = memory.word(t.envelope + 1); t.envelope = u16(t.envelope + 3); }
            t.envelope_ticks = 0; t.level_change = 0; t.level &= 0xFF; break;
        case vibrato: t.vibrato = memory.word(s.vibratos + u8(next() * 2)); t.vibrato_at = 0; break;
        case vibrato_delay: t.vibrato_delay = next(); break;
        case bend_octave: t.bend_octave = next() & 7; break;
        case bend: t.bend = memory.word(s.bends + u8(next() * 2)); t.bend_at = 0; break;
        case bend_delay: t.bend_delay = next(); break;
        case detune: t.detune = next(); break;
        case sweep: t.sweep = next(); break;
        case sweep_time: t.sweep_time = next(); break;
        case jump: at = memory.word(at); break;
        case call: push(at); push(at >> 8); at = memory.word(at); break;
        case call_end: { const auto high = pop(); at = u16((pop() | high << 8) + 2); break; }
        case transpose: t.transpose = u8(next() * 2); break;
        case transpose_step: t.transpose = u8(t.transpose + next() * 2); break;
        case transpose_all: { const u8 by = u8(next() * 2); for (auto& other : g.tracks) if (other.status) other.transpose = by; break; }
        case volume_slide: t.volume_slide = next(); t.volume_part = 0; break;
        case pan_right_slide: t.right_slide = next(); t.right_part = 0; break;
        case pan_left_slide: t.left_slide = next(); t.left_part = 0; break;
        case play_mode: { const u8 mode = next(); t.mode = mode & 15; if (mode == drums) t.release = 0; break; }
        case Command::fade_out: fade_out(g, next()); break;
        case track_end: t.status = ending; return;
        default: break;
        }
    }
    t.status = ending;
}

void Player::read_note(Track& t, int channel, u8 code) {
    t.wait = t.time_base ? u8(((code & 15) + 1) * t.time_base) : memory.read(t.position++);
    t.release_in = memory.read(t.position) == tie ? t.wait : u8(t.wait - t.cut * (t.wait >> 3));
    const int key = (code >> 4) * 2 - 2;
    if (key < 0) { t.note = resting; return; }
    if (t.mode == drums) t.drum = memory.word(s.drums + key);
    else if (t.mode && channel >= 4) t.noise = u8(key + t.transpose) >> 1;
    else {
        t.key = memory.word(own.keys + u8(key + octave_start(t.octave) + t.transpose));
        if (channel >= 4) t.noise = no_noise;
    }
    if (t.note == tied) { t.note = sounding; return; }
    t.note = struck; t.vibrato_at = t.bend_at = 0; t.swept = 0;
    t.vibrato_wait = t.vibrato_delay; t.bend_wait = t.bend_delay; t.sweep_left = t.sweep_time;
}

// ---- What happens while a note sounds ----

void Player::slide(Track& t) {
    if (t.volume_slide) {
        const int steps = steps_due(t.volume_slide, t.volume_part);
        if (t.volume_slide < 0x80) { t.volume = u8(t.volume + steps); if (t.volume && t.volume < 0x80) t.volume = t.volume_slide = 0; }
        else { t.volume = u8(t.volume - steps); if (t.volume && t.volume < softest) { t.volume = softest; t.volume_slide = 0; } }
    }
    if (t.right_slide) {
        int right = t.pan & 15; const int steps = steps_due(t.right_slide, t.right_part);
        if (t.right_slide < 0x80) { right += steps; if (right > 15) { right = 15; t.right_slide = 0; } }
        else { right -= steps; if (!right) t.right_slide = 0; }
        t.pan = u8((t.pan & 0xF0) | u8(right));      // below nothing, this spoils the left side too, as in the original
    }
    if (t.left_slide) {
        int left = t.pan >> 4; const int steps = steps_due(t.left_slide, t.left_part);
        if (t.left_slide < 0x80) { left += steps; if (left > 15) { left = 15; t.left_slide = 0; } }
        else { left -= steps; if (!left) t.left_slide = 0; }
        t.pan = u8((t.pan & 15) | left << 4);
    }
}

void Player::play_drum(Track& t, int channel) {
    if (t.mode != drums || t.note == resting) return;
    const auto next = [&] { return memory.read(t.drum++); }; const bool can_hiss = channel >= 4;
    for (int guard = 0; guard < 0x4000; ++guard) {
        const u8 code = next();
        if (code < 0xB0) { if (can_hiss) t.noise = code & 31; return; }
        switch (code >> 4) {
        case 0xB: t.pitch = u16((code & 15) << 8 | next()); if (can_hiss) t.noise = no_noise; return;
        case 0xC: t.envelope = envelope_address(next()); break;
        case 0xD: t.pan = next(); break;
        case 0xE: t.wave = next(); break;
        default: t.note = resting; --t.drum; return;
        }
    }
}

void Player::next_envelope_step(Track& t) {
    auto y = t.envelope_at;                          // an envelope is at most 256 bytes
    const auto next = [&] { return memory.read(u16(t.envelope + y++)); };
    const auto step = [&](u8 ticks) { t.envelope_ticks = ticks ? ticks : 0xFF; const u8 low = next(); t.level_change = u16(low | next() << 8); t.envelope_at = y; };
    u8 code = next();
    for (int guard = 0; code == 0xFB && guard < 256; ++guard) { y = u8(y + 2); code = next(); }
    if (code < 0xFB) return step(code);
    if (code != 0xFC) { t.envelope_ticks = 0xFF; t.level_change = 0; return; }
    const u8 low = next(); t.level = u16(low | next() << 8);
    const auto here = y; code = next();
    if (code < 0xFB) return step(code);
    t.envelope_ticks = 0; t.envelope_at = here;
}

void Player::shape_loudness(Track& t) {
    if (t.note == resting) { t.loudness = 0; return; }
    if (t.note & 0x80) change_level(t, t.release);
    else if (t.note == struck) { t.note = sounding; t.envelope_at = 0; next_envelope_step(t); }
    else {
        if (!--t.release_in) t.note |= 0x80;         // still sounds as before for this tick
        if (!t.envelope_ticks) next_envelope_step(t);
        else { change_level(t, t.level_change); if (t.envelope_ticks != 0xFF) --t.envelope_ticks; }
    }
    const u8 sum = u8((t.level >> 10) + t.volume);
    t.loudness = sum < 0x80 ? sum : 0;
}

void Player::shape_pitch(Track& t) {
    if (t.mode) return;
    t.pitch = t.key;
    if (t.sweep) {
        const bool over = t.sweep_time && !--t.sweep_left;
        if (over) t.sweep_left = 1; else t.swept = u16(t.swept + scaled(t, t.sweep));
        t.pitch = u16(t.pitch + t.swept);
    }
    if (t.detune) t.pitch = u16(t.pitch + scaled(t, t.detune));
    // Both curves end with $80. One stays at its last value, the other starts again.
    constexpr u8 curve_end = 0x80;
    if (t.bend_delay && !--t.bend_wait) {
        t.bend_wait = 1; u8 y = t.bend_at, change = memory.read(u16(t.bend + y));
        if (change != curve_end || y) {
            if (change == curve_end) change = memory.read(u16(t.bend + --y));
            t.pitch = u16(t.pitch + scaled(t, change));
            t.bend_at = y == 0xFF ? y : u8(y + 1);
        }
    }
    if (t.vibrato_delay && !--t.vibrato_wait) {
        t.vibrato_wait = 1; u8 change = memory.read(u16(t.vibrato + t.vibrato_at));
        if (change == curve_end && t.vibrato_at) { t.vibrato_at = 0; change = memory.read(t.vibrato); }
        if (change != curve_end) { t.pitch = u16(t.pitch + scaled(t, change)); ++t.vibrato_at; }
    }
}

void Player::fade_out(TrackGroup& g, int speed) {
    if (!(speed & 0x7F)) return;
    g.fade_speed = u8(speed & 0x80 ? -speed : speed); g.fade_part = g.fade = 0;
}

void Player::fade(TrackGroup& g) {
    if (!g.fade_speed) return;
    g.fade = u8(g.fade + steps_due(g.fade_speed, g.fade_part));
    if (g.fade >= fade_steps) for (auto& t : g.tracks) if (t.status) t.status = ending;
}

// ---- Telling the chip ----

void Player::mute(int channel) { s.chosen_channel = u8(channel); chip.set(Control::channel, u8(channel)); chip.set(Control::loudness, 0); }

void Player::send_wave(int number) {
    const int from = number < own_waves ? own.waves + number * wave_size : s.waves + (number - own_waves) * wave_size;
    chip.set(Control::loudness, 0x40); chip.set(Control::loudness, 0);       // the wave is written from its start
    for (int i = 0; i < wave_size; ++i) chip.set(Control::wave, memory.read(u16(from + i)));
}

void Player::send(TrackGroup& g, int channel) {
    const auto i = std::size_t(channel); auto& t = g.tracks[i];
    if (t.status == idle || t.status > 0x80) return;
    chip.set(Control::channel, u8(channel));
    if (t.status != playing) {
        chip.set(Control::loudness, 0); t.status = idle;
        if (!is_music(g) && has_music() && s.music.tracks[i].status) s.music.tracks[i].wave &= u8(~wave_sent);   // the music is heard again
        return;
    }
    if (is_music(g) && has_effects() && s.effects.tracks[i].status == playing) return;
    if (!(t.wave & wave_sent)) { send_wave(t.wave); t.wave |= wave_sent; }
    if (channel >= 4 && !(t.noise & no_noise)) chip.set(Control::noise, u8(t.noise | 0x80));
    else { chip.set(Control::noise, 0); chip.set(Control::pitch_low, u8(t.pitch)); chip.set(Control::pitch_high, u8(t.pitch >> 8)); }
    chip.set(Control::pan, t.pan);
    const int left = whole(u8(t.loudness - g.fade));
    chip.set(Control::loudness, u8(left > 0 ? left | 0x80 : 0));
}

// ---- One tick ----

u8 Player::busy(const TrackGroup& g) {
    u8 bits = 0;
    for (std::size_t i = 0; i < channels; ++i) if (g.tracks[i].status) bits |= u8(1 << i);
    return bits;
}

void Player::play_group(TrackGroup& g) {
    begin_song(g);
    if (!g.paused && (!is_music(g) || (s.beat++ & 15) >= s.divider)) {
        if (is_music(g)) s.beat &= 0x30;
        for (int i = channels; i-- > 0;) {
            auto& t = g.tracks[std::size_t(i)];
            if (!t.status) continue;
            read_song(g, t, i); slide(t); play_drum(t, i); shape_loudness(t); shape_pitch(t);
        }
        fade(g);
        for (int i = channels; i-- > 0;) send(g, i);
    }
    if (!busy(g)) g.paused = true;
}

void Player::tick() {
    if (has_effects()) play_group(s.effects);
    if (has_music()) play_group(s.music);
    if (!s.by_picture && !s.timer_sent) { chip.timer_length(s.timer); s.timer_sent = true; }
    chip.set(Control::channel, s.chosen_channel);    // in case the game was busy with it
}

// ---- What the game can ask for ----

void Player::set_tempo(int beats) { s.timer = memory.read(u16(own.tempos + (beats < slowest_tempo ? slowest_tempo : beats))); s.timer_sent = false; }

void Player::reset(int clock) {
    if (clock > 5) clock = 2;
    for (int i = channels; i-- > 0;) { chip.set(Control::channel, u8(i)); send_wave(0); }
    chip.set(Control::main_volume, 0xFF); chip.set(Control::wobble_speed, 1); chip.set(Control::wobble, 0);
    State fresh; fresh.groups = u8(clock);
    if (clock == only_music) fresh.effects = s.effects;                      // left as it was
    if (clock == only_effects) fresh.music = s.music;
    fresh.off = true; fresh.by_picture = s.by_picture; fresh.music.paused = fresh.effects.paused = true;
    s = fresh;
    s.divider = memory.read(u16(own.dividers + clock)); set_tempo(memory.read(u16(own.first_tempos + clock)));
}

void Player::turn_on(bool by_picture) { if (!s.off) turn_off(); s.off = true; s.by_picture = by_picture; if (!by_picture) chip.timer_running(true); }   // play() then starts it
void Player::turn_off() { if (!s.off) stop_all(); if (!s.by_picture) chip.timer_running(false); }

void Player::stop_all() {
    s.off = s.music.paused = s.effects.paused = true; s.beat = 0;
    for (int i = channels; i-- > 0;) {
        if (has_music()) s.music.tracks[std::size_t(i)].status = idle;
        if (has_effects()) s.effects.tracks[std::size_t(i)].status = idle;
        mute(i);
    }
}

void Player::stop_music(int which) {
    if (!has_music()) return;
    const bool pause = which & 0x80; if (pause) s.music.paused = true;
    for (int i = 0; i < channels; ++i) {
        auto& t = s.music.tracks[std::size_t(i)];
        if (!t.status || !(pause || which >> i & 1)) continue;
        if (!pause) t.status = idle;
        mute_music(i);
    }
}

void Player::stop_effects(int which) {
    if (!has_effects()) return;
    const bool pause = which & 0x80; if (pause) s.effects.paused = true;
    for (int i = 0; i < channels; ++i) {
        auto& t = s.effects.tracks[std::size_t(i)]; auto& below = s.music.tracks[std::size_t(i)];
        if (!t.status || !(pause || which >> i & 1)) continue;
        t.status = pause ? held : idle;
        if (has_music() && below.status) { below.wave &= u8(~wave_sent); if (!s.music.paused) continue; }   // the music takes the channel
        mute(i);
    }
}

void Player::hold_music(int which) {
    if (!has_music()) return;
    for (int i = 0; i < channels; ++i)
        if (auto& t = s.music.tracks[std::size_t(i)]; t.status && which >> i & 1) { t.status = held; mute_music(i); }
}

void Player::resume(int groups) {
    if (has_music() && groups != only_effects) { for (auto& t : s.music.tracks) if (t.status) t.status = playing; s.music.paused = false; }
    if (has_effects() && groups != only_music) { for (auto& t : s.effects.tracks) if (t.status) { t.status = playing; t.wave &= u8(~wave_sent); } s.effects.paused = false; }
    s.off = false;
}

void Player::fade_music(int speed) { if (has_music()) fade_out(s.music, speed); }

} // namespace ed::music
