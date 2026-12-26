// The jukebox of the in-game menu. It has a disc reader, a sound chip and a music
// player of its own and only reads the game's memory. The game stands still
// meanwhile and doesn't notice, so its own music goes on where it was.
//
// It can also go on while the player walks about. Then too the game knows nothing:
// its own disc music runs on unheard, and only what comes out of the loudspeakers
// is another music. Battles, films and music of the sound chip are heard as always.
#pragma once
#include "../rules/playlist.hpp"
#include "music_routines.hpp"
#include "own_music.hpp"
#include "pce/audio.hpp"
#include "pce/cdda_pcm.hpp"
#include "pce/sector.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace ed {

class Jukebox {
    struct Source;
public:
    static constexpr std::uint64_t rate_of_disc = 44100;             // all lengths are in these
    enum Kind { disc_music, chip_music, jingle, noise, voiced };             // in the order of the list
    struct Song {
        Kind kind = disc_music; std::string name, key;               // the key says which song it is in the player's files
        int track = 0, number = -1;                                  // on the disc, or in the sound chip's list
        std::uint32_t start = 0;                                     // where on the disc, in sectors
        std::uint64_t intro = 0, loop = 0, fade_from = 0, length = 0;  // loop 0: it ends by itself
        std::uint64_t fade_in = 0;                                   // begins in the middle of a track, so softly
        std::shared_ptr<const Source> from;                          // the memory that a chip song needs
        bool by_itself = false;                                      // long enough to come up without being chosen
        unsigned seconds() const { return unsigned((length + rate_of_disc / 2) / rate_of_disc); }
    };
    std::vector<Song> songs;

    // How it goes on. The volumes are in percent.
    AfterSong after = AfterSong::next; Playlist::Pool pool; unsigned music_volume = 100, chip_volume = 100;

    // What can be played now: all music on the disc, and the sounds that the area
    // the party is in has brought along. A song that is playing plays on.
    void look(const pce::Bus& bus, std::shared_ptr<pce::SectorProvider> disc) {
        const std::optional<Song> now = playing_ < 0 ? std::nullopt : std::optional(song_);
        songs.clear(); disc_ = std::move(disc); order_.forget();
        if (disc_) {
            const auto& toc = disc_->toc();
            for (unsigned i = 0; i < toc.track_count; ++i) {
                const std::uint32_t start = toc.tracks[i].index1_lba, end = i + 1 < toc.track_count ? toc.tracks[i + 1].index1_lba : toc.leadout_lba;
                bool audio = false; try { audio = end > start && disc_->audio_playable(start); } catch (const pce::Fault&) {}
                if (!audio) continue;
                Song s; s.name = "Track " + std::to_string(i + 1); s.by_itself = !is_voiced(int(i) + 1, toc.track_count); if (!s.by_itself) s.kind = voiced; s.key = track_key(int(i) + 1); s.track = int(i) + 1; s.start = start;
                const auto own = OwnMusic::now() ? OwnMusic::now()->length(s.track) : 0;     // a mod's
                s.length = s.loop = own ? own : std::uint64_t(end - start) * 588; s.fade_from = s.length; songs.push_back(s);
                if (s.kind == voiced && s.track == last_track && toc.track_count == last_track && !own && s.length > spoken_end + 60 * rate_of_disc) {      // the end: a few words, then music
                    s.kind = disc_music; s.by_itself = true; s.name = "Ending theme"; s.key = "ending theme"; s.start += std::uint32_t(spoken_end / 588);
                    s.length = s.loop = s.fade_from = s.length - spoken_end; s.fade_in = 2 * rate_of_disc; songs.push_back(std::move(s));
                }
            }
        }
        for (auto& s : chip_songs(bus)) songs.push_back(std::move(s));
        std::stable_sort(songs.begin(), songs.end(), [](const Song& a, const Song& b) { return a.kind < b.kind; });
        playing_ = -1; if (!now) return;
        const auto same = std::find_if(songs.begin(), songs.end(), [&](const Song& s) { return s.key == now->key; });
        playing_ = int(same - songs.begin()); if (same == songs.end()) songs.push_back(*now);         // of another place
        order_.started(playing_);
    }

    int playing() const { return playing_; }                         // index into songs, or -1
    bool paused() const { return paused_; }
    bool sounding() const { return playing_ >= 0 && !paused_; }
    void play(int which) { if (which < 0 || which >= int(songs.size())) { stop(); return; } begin(which); }
    void stop() { playing_ = -1; paused_ = false; wait_ = 0; }
    void pause(bool on) { paused_ = on && playing_ >= 0; }
    void skip(int by) { if (const auto to = order_.skip(playing_, by, pool, after)) begin(*to); }

    // The next `count` moments (left, right), at `rate` a second. Nothing comes while it is still.
    // When a song ends, the one after it begins in the middle of this.
    void next(std::vector<std::int16_t>& out, std::size_t count, unsigned rate) {
        out.clear(); if (!sounding()) return;
        rate_ = rate;
        for (std::size_t i = 0; i < count && playing_ >= 0; ++i) {
            if (wait_) { --wait_; out.push_back(0); out.push_back(0); continue; }
            auto moment = at_ * rate_of_disc / rate; const bool again = after == AfterSong::repeat_one && song_.loop;
            if (again && moment >= song_.fade_from) {                 // round and round, as in the game
                if (song_.track) { at_ = 0; moment = 0; } else { at_ -= song_.loop * rate / rate_of_disc; moment = at_ * rate_of_disc / rate; }
            }
            if (moment >= song_.length || over_) {
                const bool goes_on = song_.by_itself || after == AfterSong::repeat_one || std::binary_search(pool.begin(), pool.end(), playing_);     // a noise is only itself
                const auto to = goes_on ? order_.after(playing_, pool, after) : std::nullopt;
                if (!to) { stop(); break; }
                begin(*to); wait_ = rate / 2; --i; continue;
            }
            auto sound = song_.track ? disc_sound(moment) : chip_sound(rate);
            if (!again && moment > song_.fade_from) for (auto& s : sound) s = std::int32_t(s * std::int64_t(song_.length - moment) / std::int64_t(song_.length - song_.fade_from));
            if (moment < song_.fade_in) for (auto& s : sound) s = std::int32_t(s * std::int64_t(moment) / std::int64_t(song_.fade_in));
            for (const auto s : sound) out.push_back(std::int16_t(std::clamp(s / 3, -32768, 32767)));     // as loud as in the game, which leaves room for three sounds
            ++at_;
        }
    }
    unsigned seconds() const { return unsigned(at_ / rate_); }
    const Song* current() const { return playing_ < 0 ? nullptr : &song_; }

    // The first track is a spoken warning. From the 16th on they are the sound of films, voices
    // and music in one: the game plays them nowhere else, and all of them have subtitles.
    static constexpr int last_track = 31, first_voiced = 16; static constexpr std::uint64_t spoken_end = 43 * rate_of_disc;
    static constexpr bool is_voiced(int track, unsigned tracks) { return track == 1 || (tracks == last_track && track >= first_voiced); }
    static std::string track_key(int track) { char t[24]; std::snprintf(t, sizeof t, "track %02d", track); return t; }
    static std::string clock(unsigned seconds) { char t[16]; std::snprintf(t, sizeof t, "%u:%02u", seconds / 60, seconds % 60); return t; }

    // The key of a song in the game's list as it is now, for noting where it is heard.
    static std::string chip_key(const pce::Bus& bus, int number) { const Source source(*bus.bytes); return listen(source, number).key; }
    static bool ends_by_itself(const pce::Bus& bus, int number) { const Source source(*bus.bytes); return !listen(source, number, true).loop; }

private:
    static constexpr std::uint64_t master = 21477270;                // the console's clock
    // A copy of what the player reads: the songs are somewhere in the console's memory, the player's own tables in the card.
    struct Source : music::Memory {
        std::vector<std::uint8_t> bytes; music::State game;
        struct Work {                                                 // the game's, as it stands
            const std::uint8_t* memory;
            int get(int at) const { return memory[at & 0x1FFF]; }
            int word(int at) const { return get(at) | get(at + 1) << 8; }
        };
        template <class All> explicit Source(const All& all) : bytes(8 << 13) {
            game = music_port::load(Work{&all[std::size_t(0xF8) << 13]});
            const int banks[]{0xF8, 0xF8, 0xFF, 0xFF, game.bank, game.bank2, music_port::driver_bank, music_port::driver_bank - 2};
            for (int i = 0; i < 8; ++i) std::copy_n(all.begin() + (std::ptrdiff_t(banks[i]) << 13), 0x2000, bytes.begin() + (i << 13));
        }
        std::uint8_t read(std::uint16_t at) const override { return bytes[at]; }
    };
    struct OwnChip : music::Chip {
        pce::Psg& chip; explicit OwnChip(pce::Psg& c) : chip(c) {}
        void set(music::Control what, std::uint8_t value) override { chip.write(unsigned(what), value); }
        void timer_length(std::uint8_t) override {}
        void timer_running(bool) override {}
    };
    // Hears without making a sound: whether there is anything, and what makes this song different from others.
    struct Ear : music::Chip {
        bool loud = false; std::uint32_t mark = 2166136261U;
        void set(music::Control what, std::uint8_t value) override { loud |= what == music::Control::loudness && value & 0x80 && value & 0x1F; for (const auto b : {std::uint8_t(what), value}) mark = (mark ^ b) * 16777619U; }
        void timer_length(std::uint8_t steps) override { mark = (mark ^ steps) * 16777619U; }
        void timer_running(bool) override {}
    };
    static music::State fresh(const Source& from) {
        music::State s; for (auto to : {&music::State::songs, &music::State::waves, &music::State::envelopes, &music::State::vibratos, &music::State::bends, &music::State::drums}) s.*to = from.game.*to;
        s.groups = 2; s.bank = from.game.bank; s.bank2 = from.game.bank2; s.timer = 0x3F; return s;
    }
    static std::uint64_t tick_length(const music::State& s) { return (std::uint64_t(s.timer & 0x7F) + 1) * 3072; }
    static bool silent(const music::State& s) {
        for (const auto* g : {&s.music, &s.effects}) for (const auto& t : g->tracks) if (t.status == music::playing) return false;
        return true;
    }
    // Everything that decides which notes come next. When it is the same again, the song is at the same place again.
    static std::uint64_t place_in(const music::State& s) {
        std::uint64_t sum = 14695981039346656037ULL; const auto add = [&](unsigned v) { sum = (sum ^ v) * 1099511628211ULL; };
        add(s.timer); add(s.beat); add(s.divider);
        for (const auto* g : {&s.music, &s.effects}) for (const auto& t : g->tracks) {
            add(t.status); if (t.status != music::playing) continue;
            for (const unsigned v : {unsigned(t.position), unsigned(t.mark), unsigned(t.wait), unsigned(t.time_base), unsigned(t.octave), unsigned(t.transpose), unsigned(t.mode), unsigned(t.depth)}) add(v);
            for (std::size_t i = 0; i < t.depth && i < t.nest.size(); ++i) add(t.nest[i]);
        }
        return sum;
    }
    struct Heard { bool loud = false; std::string key; std::uint64_t intro = 0, loop = 0, end = 0; };    // in the console's clock
    // Plays a song through without a sound: 20 seconds to know it, then on until it ends or is where it was before.
    static Heard listen(const Source& from, int number, bool measure = false) {
        Heard h; Ear ear; auto s = fresh(from); music::Player p(s, from, ear, music_port::tables); p.play(number, 0);
        std::unordered_map<std::uint64_t, std::uint64_t> seen; std::uint64_t time = 0; bool found = false; constexpr std::uint64_t longest = master * 60 * 12;
        for (int i = 0; time < longest; ++i) {
            p.tick(); time += tick_length(s);
            if (i == 239 && !ear.loud) return h;
            if (i == 1199) { h.key = key_of(ear); if (!measure) break; }
            if (silent(s)) { if (h.key.empty()) h.key = key_of(ear); if (!found) h.end = time; break; }
            if (!measure || found || s.music.fade_speed) { if (found && !h.key.empty()) break; continue; }        // a song that fades isn't measured by its rounds
            const auto [before, first] = seen.try_emplace(place_in(s), time); if (!first) { found = true; h.intro = before->second; h.loop = time - before->second; }
        }
        h.loud = ear.loud; return h;
    }
    static std::string key_of(const Ear& ear) { char t[16]; std::snprintf(t, sizeof t, "chip %08x", unsigned(ear.mark)); return t; }

    static std::vector<Song> chip_songs(const pce::Bus& bus) {
        const auto from = std::make_shared<const Source>(*bus.bytes); const auto& game = from->game; std::vector<Song> out;
        std::set<std::uint16_t> seen; std::set<std::string> keys; int first = 0xC000;
        for (const int other : {game.waves, game.envelopes, game.vibratos, game.bends, game.drums}) if (other > game.songs) first = std::min(first, other);   // the list ends where something else begins
        for (int n = 0; game.songs >= 0x8000 && n < 128 && game.songs + 2 * n < first; ++n) {
            const auto at = from->word(game.songs + 2 * n); if (at < 0x8000 || at >= 0xC000) break;
            first = at > game.songs ? std::min<int>(first, at) : first;
            const int header = from->read(at); bool good = header & 0x3F;
            for (int i = 0, t = at + 1; i < 6; ++i) if (header >> i & 1) { const int to = from->word(t); good &= to >= 0x8000 && to < 0xC000; t += 2; }
            if (!good || !seen.insert(at).second) continue;
            const auto h = listen(*from, n, true); if (!h.loud || !keys.insert(h.key).second) continue;      // some entries are empty, or not songs at all
            Song s; s.kind = header & 0x80 ? noise : jingle; s.key = h.key; s.number = n; s.from = from;
            const auto moments = [](std::uint64_t clock) { return clock * rate_of_disc / master; };
            // One that goes round is played twice, a short one more often, and then fades.
            if (h.loop) { s.intro = moments(h.intro); s.loop = std::max<std::uint64_t>(1, moments(h.loop)); const auto rounds = std::max<std::uint64_t>(2, (45 * rate_of_disc + s.loop - 1) / s.loop); s.fade_from = s.intro + (header & 0x80 ? 1 : rounds) * s.loop; s.length = s.fade_from + (header & 0x80 ? 1 : 6) * rate_of_disc; }
            else if (h.end) s.length = s.fade_from = moments(h.end) + rate_of_disc / 2;                    // and half a second for its last note
            else { s.fade_from = 180 * rate_of_disc; s.length = s.fade_from + 6 * rate_of_disc; }         // no end found in twelve minutes
            if (s.kind == jingle && s.length > 10 * rate_of_disc) { s.kind = chip_music; s.by_itself = true; }
            s.name = std::string(s.kind == noise ? "Sound " : s.kind == jingle ? "Jingle " : "Chip music ") + std::to_string(n); out.push_back(std::move(s));
        }
        std::stable_sort(out.begin(), out.end(), [](const Song& a, const Song& b) { return a.kind < b.kind; });
        return out;
    }

    void begin(int which) {
        playing_ = which; song_ = songs[std::size_t(which)]; order_.started(which); at_ = 0; wait_ = 0; over_ = paused_ = loaded_ = false; if (song_.track) return;
        chip_ = {}; chip_.enabled = chip_.synthesis_enabled = true; clock_ = next_tick_ = 0;
        state_ = fresh(*song_.from); player([&](music::Player& p) { p.play(song_.number, 0); }); chip_.write(1, 0xFF);
    }
    std::array<std::int32_t, 2> disc_sound(std::uint64_t moment) {
        const auto sector = std::uint32_t(moment / 588); std::array<std::int32_t, 2> sound{};
        if (!loaded_ || sector != sector_) { read(sector); sector_ = sector; loaded_ = true; }
        for (std::size_t side = 0; side < 2; ++side) sound[side] = data_[std::size_t(moment % 588) * 2 + side] * std::int32_t(music_volume) / 100;
        return sound;
    }
    std::array<std::int32_t, 2> chip_sound(unsigned rate) {
        const auto now = clock_++ * master / rate; std::array<std::int32_t, 2> sound{};
        while (next_tick_ <= now) { chip_.advance_to(next_tick_); player([](music::Player& p) { p.tick(); }); next_tick_ += tick_length(state_); }
        chip_.advance_to(now); const auto both = chip_.sample_pcm();
        for (std::size_t side = 0; side < 2; ++side) sound[side] = both[side] * std::int32_t(chip_volume) / 100;
        return sound;
    }
    template <class Do> void player(Do todo) { OwnChip chip(chip_); music::Player p(state_, *song_.from, chip, music_port::tables); todo(p); }
    void read(std::uint32_t sector) {
        data_ = {}; if (OwnMusic::now() && OwnMusic::now()->length(song_.track)) { OwnMusic::now()->read(song_.track, sector * 588, data_); return; }
        try { if (disc_->audio_playable(song_.start + sector)) data_ = disc_->read_audio(song_.start + sector); } catch (const pce::Fault&) { data_ = {}; over_ = true; }
    }

    std::shared_ptr<pce::SectorProvider> disc_; pce::AudioSector data_{}; Playlist order_;
    Song song_; music::State state_; pce::Psg chip_;
    int playing_ = -1; bool paused_ = false, over_ = false, loaded_ = false; std::uint32_t sector_ = 0; unsigned rate_ = 44100, wait_ = 0;
    std::uint64_t at_ = 0, clock_ = 0, next_tick_ = 0;               // how far, in moments of the sound that comes out
};

} // namespace ed
