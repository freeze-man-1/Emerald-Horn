// Music from the mods folders in place of the disc's: music/03.wav plays instead
// of track 3. Ordinary WAV files, 44100 Hz, 16 bit, one or two channels.
#pragma once
#include "pce/cdda_pcm.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

namespace ed {

class OwnMusic {
public:
    // Adds the files of one folder; a later folder wins. Returns an error message or "".
    std::string add(const std::filesystem::path& folder) {
        std::error_code none;
        for (const auto& entry : std::filesystem::directory_iterator(folder / "music", none)) {
            const auto name = entry.path().filename().string(); int track = 0;
            if (name.size() < 5 || !std::equal(name.end() - 4, name.end(), ".wav", [](char a, char b) { return std::tolower(a) == b; })) continue;
            for (const char c : name.substr(0, name.size() - 4)) { if (c < '0' || c > '9' || track > 99) return "music/" + name + ": the name has to be a track number, like 03.wav"; track = track * 10 + c - '0'; }
            Song song{entry.path(), 0, 0, 0};
            if (!measure(song)) return "music/" + name + " isn't a 44100 Hz, 16 bit WAV file";
            songs_[track] = song;
        }
        return {};
    }
    bool any() const { return !songs_.empty(); }
    // For the jukebox: how long the file for a track is, in 1/44100 s (0: there is none), and a sector's worth of it.
    std::uint32_t length(int track) const { const auto found = songs_.find(track); return found == songs_.end() ? 0 : found->second.length; }
    bool read(int track, std::uint32_t frame, pce::AudioSector& out) {
        const auto found = songs_.find(track); if (found == songs_.end()) return false;
        const auto& song = found->second; auto& file = open_[track]; if (!file.is_open()) file.open(song.file, std::ios::binary);
        frame %= song.length;                                        // a song shorter than the disc's starts again
        for (std::uint32_t done = 0; done < frames;) {
            const auto now = std::min(frames - done, song.length - frame); std::array<unsigned char, frames * 4> raw{};
            file.clear(); file.seekg(std::streamoff(song.start) + std::streamoff(frame) * 2 * song.channels); file.read(reinterpret_cast<char*>(raw.data()), std::streamsize(now * 2 * song.channels));
            for (std::uint32_t i = 0; i < now; ++i) for (unsigned side = 0; side < 2; ++side) {
                const auto at = (i * song.channels + (song.channels == 2 ? side : 0)) * 2; out[(done + i) * 2 + side] = std::int16_t(raw[at] | raw[at + 1] << 8);
            }
            done += now; frame = 0;
        }
        return true;
    }
    static OwnMusic* now() { return current; }
    // From now on the player asks here first.
    void play_for(const pce::CdToc& disc) { disc_ = disc; current = this; pce::host_sound.music_sector = [](std::uint32_t place, pce::AudioSector& out) { return current->sector(place, out); }; }

private:
    static constexpr std::uint32_t frames = 588;                     // in one sector
    struct Song { std::filesystem::path file; std::uint32_t start, length; unsigned channels; };   // start in bytes, length in frames

    static bool measure(Song& song) {
        std::ifstream in(song.file, std::ios::binary); char head[12];
        if (!in.read(head, 12) || std::memcmp(head, "RIFF", 4) || std::memcmp(head + 8, "WAVE", 4)) return false;
        for (unsigned char chunk[8]; in.read(reinterpret_cast<char*>(chunk), 8);) {
            const std::uint32_t size = chunk[4] | chunk[5] << 8 | chunk[6] << 16 | std::uint32_t(chunk[7]) << 24; const auto at = in.tellg();
            if (!std::memcmp(chunk, "fmt ", 4)) {
                unsigned char f[16]; if (size < 16 || !in.read(reinterpret_cast<char*>(f), 16)) return false;
                const unsigned kind = f[0] | f[1] << 8, rate = f[4] | f[5] << 8 | f[6] << 16, bits = f[14] | f[15] << 8; song.channels = f[2] | f[3] << 8;
                if ((kind != 1 && kind != 0xFFFE) || rate != 44100 || bits != 16 || song.channels < 1 || song.channels > 2) return false;
            } else if (!std::memcmp(chunk, "data", 4)) { song.start = std::uint32_t(at); song.length = song.channels ? size / (2 * song.channels) : 0; return song.length > 0; }
            in.seekg(at + std::streamoff(size + (size & 1)));
        }
        return false;
    }
    bool sector(std::uint32_t place, pce::AudioSector& out) {
        int track = 0; for (unsigned i = 0; i < disc_.track_count; ++i) if (disc_.tracks[i].index1_lba <= place) track = int(i) + 1;
        return length(track) && read(track, std::uint32_t(std::uint64_t(place - disc_.tracks[std::size_t(track - 1)].index1_lba) * frames % length(track)), out);
    }
    static inline OwnMusic* current = nullptr;
    std::map<int, Song> songs_; pce::CdToc disc_; std::map<int, std::ifstream> open_;     // the game and the jukebox may play different ones
};

} // namespace ed
