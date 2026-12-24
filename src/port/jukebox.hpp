// The jukebox of the in-game menu. It has a disc reader, a sound chip and a music
// player of its own and only reads the game's memory. The game stands still
// meanwhile and doesn't notice, so its own music goes on where it was.
#pragma once
#include "../rules/music.hpp"
#include "music_routines.hpp"
#include "pce/audio.hpp"
#include "pce/cdda_pcm.hpp"
#include "pce/sector.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace ed {

class Jukebox {
public:
    struct Song { std::string name; int track = 0, number = -1; std::uint32_t start = 0, length = 0; };   // from the disc (in sectors), or from the sound chip's list

    // What can be played now: all music on the disc, and the sounds that the area
    // the party is in has brought along.
    void look(const pce::Bus& bus, std::shared_ptr<pce::SectorProvider> disc) {
        stop(); songs.clear(); disc_ = std::move(disc);
        if (disc_) {
            const auto& toc = disc_->toc();
            for (unsigned i = 0; i < toc.track_count; ++i) {
                const std::uint32_t start = toc.tracks[i].index1_lba, end = i + 1 < toc.track_count ? toc.tracks[i + 1].index1_lba : toc.leadout_lba;
                bool audio = false; try { audio = end > start && disc_->audio_playable(start); } catch (const pce::Fault&) {}
                if (audio) songs.push_back({"Track " + std::to_string(i + 1), int(i) + 1, -1, start, end - start});
            }
        }
        memory_.copy(bus.bytes->begin(), bus.bytes->end()); game_ = music_port::load(Work{memory_.bytes});
        memory_.first = game_.bank; memory_.second = game_.bank2;
        std::set<std::uint16_t> seen; int first = 0xC000;
        for (const int other : {game_.waves, game_.envelopes, game_.vibratos, game_.bends, game_.drums}) if (other > game_.songs) first = std::min(first, other);   // the list ends where something else begins
        for (int n = 0; game_.songs >= 0x8000 && n < 128 && game_.songs + 2 * n < first; ++n) {
            const auto at = memory_.word(game_.songs + 2 * n); if (at < 0x8000 || at >= 0xC000) break;
            first = at > game_.songs ? std::min<int>(first, at) : first;
            const int header = memory_.read(at); bool good = header & 0x3F;
            for (int i = 0, t = at + 1; i < 6; ++i) if (header >> i & 1) { const int to = memory_.word(t); good &= to >= 0x8000 && to < 0xC000; t += 2; }
            if (!good || !seen.insert(at).second || !heard(n)) continue;
            songs.push_back({(header & 0x80 ? "Sound " : "Chip music ") + std::to_string(n), 0, n});
        }
        std::stable_partition(songs.begin(), songs.end(), [](const Song& s) { return s.track || s.name[0] == 'C'; });       // music before noises
    }
    std::vector<Song> songs;
    int playing() const { return playing_; }                 // index into songs, or -1

    void play(int which) {
        stop(); if (which < 0 || which >= int(songs.size())) return;
        playing_ = which; at_ = 0; quiet_ = 0; loaded_ = false;
        if (songs[std::size_t(which)].track) return;
        chip_ = {}; chip_.enabled = chip_.synthesis_enabled = true; next_tick_ = 0;
        begin(songs[std::size_t(which)].number); chip_.write(1, 0xFF);
    }
    void stop() { playing_ = -1; }

    // The next `count` moments (left, right) of the song, at `rate` a second.
    void next(std::vector<std::int16_t>& out, std::size_t count, unsigned rate) {
        out.clear(); if (playing_ < 0) return;
        const auto& song = songs[std::size_t(playing_)];
        for (std::size_t i = 0; i < count && playing_ >= 0; ++i, ++at_) {
            std::array<std::int32_t, 2> sound{};
            if (song.track) {
                const auto moment = at_ * 44100 / rate; const auto sector = std::uint32_t(moment / 588 % song.length);     // round and round
                if (!loaded_ || sector != sector_) read(song.start + sector), sector_ = sector, loaded_ = true;
                for (std::size_t side = 0; side < 2; ++side) sound[side] = data_[std::size_t(moment % 588) * 2 + side] * std::int32_t(pce::host_sound.music_percent) / 100;
            } else {
                const auto now = at_ * master / rate;
                while (next_tick_ <= now) {
                    chip_.advance_to(next_tick_); player([](music::Player& p) { p.tick(); }); next_tick_ += (std::uint64_t(state_.timer & 0x7F) + 1) * 3072;
                    const bool over = std::none_of(state_.music.tracks.begin(), state_.music.tracks.end(), [](const auto& t) { return t.status == music::playing; }) &&
                                      std::none_of(state_.effects.tracks.begin(), state_.effects.tracks.end(), [](const auto& t) { return t.status == music::playing; });
                    if (over) ++quiet_;
                }
                chip_.advance_to(now); const auto both = chip_.sample_pcm();
                for (std::size_t side = 0; side < 2; ++side) sound[side] = both[side] * std::int32_t(pce::host_sound.chip_percent) / 100;
                if (quiet_ > 60) playing_ = -1;                     // a sound effect has ended
            }
            for (const auto s : sound) out.push_back(std::int16_t(std::clamp(s, -32768, 32767)));
        }
        seconds_ = unsigned(at_ / rate);
    }
    // For beside the list.
    std::vector<std::string> lines(int chosen) const {
        std::vector<std::string> out; const auto time = [](std::uint32_t seconds) { char t[16]; std::snprintf(t, sizeof t, "%u:%02u", unsigned(seconds / 60), unsigned(seconds % 60)); return std::string(t); };
        if (chosen >= 0 && chosen < int(songs.size()) && songs[std::size_t(chosen)].track) out.push_back("Length " + time(songs[std::size_t(chosen)].length / 75));
        if (playing_ >= 0) { out.push_back(""); out.push_back("Now playing:"); out.push_back(songs[std::size_t(playing_)].name); out.push_back(time(songs[std::size_t(playing_)].track ? seconds_ % std::max(1u, songs[std::size_t(playing_)].length / 75) : seconds_)); }
        return out;
    }

private:
    static constexpr std::uint64_t master = 21477270;                // the console's clock
    struct SongMemory : music::Memory {
        std::vector<std::uint8_t> bytes; int first = 0, second = 0;
        // The songs are somewhere in the console's memory; the player's own tables are in the card.
        template <class At> void copy(At from, At to) { bytes.assign(from, to); }
        std::uint8_t read(std::uint16_t at) const override {
            const int bank = at < 0x4000 ? 0xF8 : at < 0x8000 ? 0xFF : at < 0xA000 ? first : at < 0xC000 ? second : music_port::driver_bank + (at >= 0xE000 ? -2 : 0);
            return bytes[std::size_t(bank) << 13 | (at & 0x1FFF)];
        }
    };
    struct Work {                                                     // the game's, as it stands
        const std::vector<std::uint8_t>& bytes;
        int get(int at) const { return bytes[std::size_t(0xF8) << 13 | std::size_t(at & 0x1FFF)]; }
        int word(int at) const { return get(at) | get(at + 1) << 8; }
    };
    struct OwnChip : music::Chip {
        pce::Psg& chip; explicit OwnChip(pce::Psg& c) : chip(c) {}
        void set(music::Control what, std::uint8_t value) override { chip.write(unsigned(what), value); }
        void timer_length(std::uint8_t) override {}
        void timer_running(bool) override {}
    };
    void begin(int number) {
        state_ = {}; for (auto to : {&music::State::songs, &music::State::waves, &music::State::envelopes, &music::State::vibratos, &music::State::bends, &music::State::drums}) state_.*to = game_.*to;
        state_.groups = 2; state_.bank = game_.bank; state_.bank2 = game_.bank2; state_.timer = game_.timer ? game_.timer : 0x3F;
        state_.divider = game_.divider;
        player([&](music::Player& p) { p.play(number, 0); });
    }
    // Some entries of the list are empty, or not songs at all: silent for two seconds.
    bool heard(int number) {
        struct Ear : music::Chip {
            bool loud = false;
            void set(music::Control what, std::uint8_t value) override { loud |= what == music::Control::loudness && value & 0x80 && value & 0x1F; }
            void timer_length(std::uint8_t) override {}
            void timer_running(bool) override {}
        } ear;
        begin(number); music::Player p(state_, memory_, ear, music_port::tables);
        for (int i = 0; i < 240 && !ear.loud; ++i) p.tick();
        return ear.loud;
    }
    template <class Do> void player(Do todo) { OwnChip chip(chip_); music::Player p(state_, memory_, chip, music_port::tables); todo(p); }
    void read(std::uint32_t place) {
        data_ = {};
        if (pce::host_sound.music_sector && pce::host_sound.music_sector(place, data_)) return;
        try { if (disc_->audio_playable(place)) data_ = disc_->read_audio(place); } catch (const pce::Fault&) { data_ = {}; playing_ = -1; }
    }

    std::shared_ptr<pce::SectorProvider> disc_; pce::AudioSector data_{};
    SongMemory memory_; music::State game_, state_; pce::Psg chip_;
    int playing_ = -1, quiet_ = 0; bool loaded_ = false; std::uint32_t sector_ = 0; unsigned seconds_ = 0;
    std::uint64_t at_ = 0, next_tick_ = 0;
};

} // namespace ed
