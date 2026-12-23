// The music player: turns songs into settings of the console's sound chip.
//
// A song is up to six tracks, one per channel of the chip. A track is a list of
// bytes, read a little further every time a note ends:
//
//   $00-$CF  a note. High half: 0 rest, 1-12 the keys C to B. The length follows
//            in a byte of its own, in ticks, or, once a time base is set, is the
//            low half plus one, times the base.
//   $D0-$FF  a command, see `Command`.
//
// Two groups of tracks can play at once, music and sound effects. While a track
// of an effect plays, the music's track of the same channel goes on unheard.
#pragma once
#include <array>
#include <cstdint>

namespace ed::music {

inline constexpr int channels = 6;                   // each plays any wave; the last two can also play noise

enum Command : std::uint8_t {
    time_base = 0xD0,       // n: lengths are in the notes, in steps of n ticks. 0: every note has its own length byte
    octave = 0xD1,          // $D1-$D7: octaves 1 to 7
    octave_up = 0xD8, octave_down = 0xD9,
    tie = 0xDA,             // the next note goes on from this one without being struck again
    tempo = 0xDB,           // beats a minute, 35-255. Music only
    volume = 0xDC,          // 0-31
    pan = 0xDD,             // high half left, low half right
    gate = 0xDE,            // how many eighths of its length a note sounds: 1-8
    volume_step = 0xDF,     // louder or softer by n
    jump_mark = 0xE1,       // go to the mark; most songs repeat for ever with it
    set_mark = 0xE2,
    repeat = 0xE3,          // n times, up to the matching repeat_end
    repeat_end = 0xE4,
    wave = 0xE5,            // 0-44 the player's own, from 45 on the game's
    envelope = 0xE6,        // 0-15 the player's own, from 16 on the game's
    vibrato = 0xE7,         // a curve of pitch changes, one per tick, over and over
    vibrato_delay = 0xE8,   // it starts n ticks into the note; 0 switches it off
    bend_octave = 0xE9,     // pitch changes were meant for octave n and are doubled or halved in others. 0: used as they are
    bend = 0xEA,            // a curve that is followed once, then stays
    bend_delay = 0xEB,
    detune = 0xEC,
    sweep = 0xED,           // the pitch keeps moving by n every tick ...
    sweep_time = 0xEE,      // ... for n ticks; 0: as long as the note lasts
    jump = 0xEF,            // address
    call = 0xF0,            // address
    call_end = 0xF1,
    transpose = 0xF2,       // half tones
    transpose_step = 0xF3,
    transpose_all = 0xF4,   // every track of the song
    volume_slide = 0xF5,    // n/128 a tick
    pan_right_slide = 0xF6,
    pan_left_slide = 0xF7,
    play_mode = 0xF8,       // 0 notes, 1 drums (each key is one of the game's drum sounds), 2 noise on the last two channels
    fade_out = 0xFE,        // all tracks, 30 steps, n/128 a tick
    track_end = 0xFF,
};                          // $E0 and $F9-$FD do nothing

// Envelopes: how loud a note is over time, as three-byte steps: ticks (0: for ever),
// then the change per tick in 1/256. $FC sets the level instead (0-$7C00), $FF
// stays at the last one, and $FB, first, says how it fades once its gate closes.
//
// Drums, a tick at a time: $00-$AF noise (low five bits), $Bx yy a pitch, $Cx n an
// envelope, $Dx n pan, $Ex n a wave, $F0 the end.

enum Status : std::uint8_t { idle = 0, playing = 1, ending = 2, held = 0xFF };   // of a track
enum Note : std::uint8_t { resting = 0, sounding = 1, struck = 2, tied = 3, let_go = 0x81 };
enum PlayMode : std::uint8_t { notes = 0, drums = 1 };
inline constexpr std::uint8_t no_noise = 0x80, wave_sent = 0x80, no_song = 0x80;

struct Track {
    std::uint8_t status = idle;
    // Reading the song.
    std::uint16_t position = 0, mark = 0;
    std::uint8_t wait = 0, time_base = 0;            // ticks until the next note
    std::uint8_t mode = notes, depth = 0;
    std::array<std::uint8_t, 12> nest{};             // open repeats (address, times left) and calls (address)
    // The note.
    std::uint8_t note = resting, octave = 0, transpose = 0;
    std::uint16_t key = 0;                           // its pitch, as the chip's wave length
    std::uint8_t cut = 0, release_in = 0;            // eighths taken off the end; ticks until then
    std::uint16_t drum = 0;                          // where the drum sound is read
    // Loudness.
    std::uint8_t volume = 0;                         // 0 full, down to -31
    std::uint16_t envelope = 0, level = 0, level_change = 0, release = 0;
    std::uint8_t envelope_at = 0, envelope_ticks = 0;
    // Pitch changes while it sounds.
    std::uint16_t vibrato = 0, bend = 0, swept = 0;
    std::uint8_t vibrato_at = 0, vibrato_delay = 0, vibrato_wait = 0, bend_at = 0, bend_delay = 0, bend_wait = 0;
    std::uint8_t bend_octave = 0, detune = 0, sweep = 0, sweep_time = 0, sweep_left = 0;
    // Slides, with their fractions.
    std::uint8_t volume_slide = 0, volume_part = 0, right_slide = 0, right_part = 0, left_slide = 0, left_part = 0;
    // What the chip is told.
    std::uint16_t pitch = 0;
    std::uint8_t loudness = 0, pan = 0, wave = 0, noise = 0;
};

struct TrackGroup {
    std::array<Track, channels> tracks{};
    std::uint8_t fade_speed = 0, fade_part = 0, fade = 0;
    bool paused = false;
};

enum Groups : std::uint8_t { only_music = 0, only_effects = 1 };                  // more: both

struct State {
    TrackGroup music, effects;
    std::uint8_t groups = only_music;
    // Where the game keeps its songs and what they use. Each is a list of addresses, waves are 32 levels (0-31) each.
    std::uint16_t songs = 0, waves = 0, envelopes = 0, vibratos = 0, bends = 0, drums = 0;
    std::uint8_t bank = 0, bank2 = 0;                // of memory, holding all of it
    std::uint8_t request = no_song, request_wave = 0;
    std::uint8_t timer = 0; bool timer_sent = false; // how long a tick is
    std::uint8_t divider = 0, beat = 0;              // the music moves every divider + 1 ticks
    std::uint8_t chosen_channel = 0;                 // last one picked outside of a tick
    bool off = false, by_picture = false, busy = false;   // by_picture: a tick for every picture instead of the timer
};

// Where the songs are read from.
struct Memory {
    virtual ~Memory() = default;
    virtual std::uint8_t read(std::uint16_t at) const = 0;
    std::uint16_t word(int at) const { return std::uint16_t(read(std::uint16_t(at)) | read(std::uint16_t(at + 1)) << 8); }
};

// The player's own tables, in the same memory.
struct Tables {
    std::uint16_t keys;                              // wave lengths, 12 keys an octave
    std::uint16_t tempos;                            // timer length for each tempo
    std::uint16_t envelopes, waves;
    std::uint16_t dividers, first_tempos;            // for each clock setting
};

// The sound chip and the timer that asks for ticks. Everything after `channel`
// is about the channel picked with it.
enum class Control : std::uint8_t { channel, main_volume, pitch_low, pitch_high, loudness, pan, wave, noise, wobble_speed, wobble };
struct Chip {
    virtual ~Chip() = default;
    virtual void set(Control what, std::uint8_t value) = 0;
    virtual void timer_length(std::uint8_t steps) = 0;
    virtual void timer_running(bool on) = 0;
};

class Player {
public:
    Player(State& state, const Memory& memory, Chip& chip, const Tables& tables) : s(state), memory(memory), chip(chip), own(tables) {}

    // One step of everything. Call it on every timer tick.
    void tick();

    // What the game can ask for.
    void reset(int clock);                           // 0 music, 1 effects, more: both, with other clocks
    void turn_on(bool by_picture);
    void turn_off();
    void play(int song, int first_wave) { s.request = std::uint8_t(song); s.request_wave = std::uint8_t(first_wave); s.off = false; }
    void set_tempo(int beats);
    std::uint8_t busy_music() const { return has_music() ? busy(s.music) : no_song; }        // a bit for each channel
    std::uint8_t busy_effects() const { return has_effects() ? busy(s.effects) : no_song; }
    void stop_music(int which);                      // a bit for each channel, bit 7: pause all
    void stop_effects(int which);
    void stop_all();
    void hold_music(int which);                      // silent until resume()
    void resume(int groups);                         // 0 music, 1 effects, more: both
    void fade_music(int speed);

    bool has_music() const { return s.groups != only_effects; }
    bool has_effects() const { return s.groups != only_music; }

private:
    State& s; const Memory& memory; Chip& chip; const Tables& own;

    bool is_music(const TrackGroup& g) const { return &g == &s.music; }
    static std::uint8_t busy(const TrackGroup& g);
    bool begin_song(TrackGroup& g);
    void play_group(TrackGroup& g);
    void read_song(TrackGroup& g, Track& t, int channel);
    void read_note(Track& t, int channel, std::uint8_t code);
    void slide(Track& t);
    void play_drum(Track& t, int channel);
    void shape_loudness(Track& t);
    void shape_pitch(Track& t);
    void next_envelope_step(Track& t);
    void fade_out(TrackGroup& g, int speed);
    void fade(TrackGroup& g);
    void send(TrackGroup& g, int channel);
    void send_wave(int number);
    void mute(int channel);
    void mute_music(int channel) { if (!has_effects() || s.effects.tracks[std::size_t(channel)].status != playing) mute(channel); }
    std::uint16_t envelope_address(int number) const { return number < 16 ? memory.word(own.envelopes + number * 2) : memory.word(s.envelopes + ((number - 16) * 2 & 0xFF)); }
};

} // namespace ed::music
