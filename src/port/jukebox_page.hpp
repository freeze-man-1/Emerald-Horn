// The jukebox's page in the menu, and what goes on outside of it: the music that
// may play on while walking, and noting where the game plays which song.
#pragma once
#include "../rules/song_notes.hpp"
#include "jukebox.hpp"
#include "pce/desktop_menu.hpp"
#include "../window/menu_window.hpp"
#include "settings.hpp"
#include <functional>

namespace ed {

class JukeboxPage {
public:
    using Items = std::vector<pce::DesktopMenuItem>; using Key = pce::DesktopMenuKey;
    Jukebox box; SongNotes notes;
    std::function<void(const char* setting, long value)> choose;     // remembers a choice
    int naming = -1;                                                 // the song that is getting its name from the keyboard

    // ---- the page: what is playing and how it goes on, then all songs
    void open(const pce::Bus& bus, Items& items, std::size_t& selected) {
        box.look(bus, bus.cd.provider); for (auto& s : box.songs) if (s.kind == Jukebox::chip_music || s.kind == Jukebox::jingle) s.name = (s.kind == Jukebox::jingle ? "Jingle " : "Chip music ") + std::to_string(notes.number(s.key));
        items.clear(); naming = -1;
        const auto row = [&](const char* id, const char* section, const char* label, std::vector<std::string> choices = {}) {
            pce::DesktopMenuItem item; item.kind = choices.empty() ? pce::DesktopMenuItem::Kind::action : pce::DesktopMenuItem::Kind::setting;
            item.id = id; item.section = section; item.label = label; item.max = std::int64_t(choices.size()) - 1; item.choices = std::move(choices); items.push_back(std::move(item));
        };
        if (box.songs.empty()) { row("page_back", "Nothing to play", "Back"); selected = 0; return; }
        const char *now = "This song", *on = "What plays";
        row("jukebox.pause", now, ""); row("jukebox.skip", now, "Song", {"", "", ""}); row("jukebox.mark", now, "Favourite", {"Off", "On"}); row("jukebox.name", now, "Give it a name...");
        row("jukebox.after", on, "After a song", {"Stop", "Next song", "Repeat this song", "Repeat all", "Shuffle"}); row("jukebox.favourites", on, "Play", {"All songs", "Favourites"}); row("jukebox.along", on, "Play while walking", {"Off", "On"});
        first_ = items.size(); static constexpr const char* sections[]{"Music on the disc", "Sound chip, in this place", "Short pieces", "Sounds", "Voiced scenes"};
        for (const auto& s : box.songs) row("song", sections[s.kind], "");
        shown_ = box.playing(); selected = first_ + std::size_t(shown_ >= 0 ? shown_ : 0); refresh(items, selected);
    }
    // Before every drawing. `typed`: the name so far.
    void refresh(Items& items, std::size_t& selected, const std::string* typed = nullptr) {
        if (box.songs.empty() || items.size() != first_ + box.songs.size()) return;
        const auto extra = extras(); const int now = box.playing(); tune();
        if (now != shown_) { if (now >= 0 && shown_ >= 0 && selected == first_ + std::size_t(shown_) && naming < 0) selected = first_ + std::size_t(now); shown_ = now; }     // the bar goes along with the music
        const auto note = now < 0 ? SongNotes::Note{} : notes.of(box.songs[std::size_t(now)].key);
        items[0].label = now < 0 ? "Play" : box.paused() ? "Go on" : "Pause"; items[0].help = "The same as Enter on the song itself";
        items[1].value = 1; items[1].choices[1] = now < 0 ? "None" : title(box.songs[std::size_t(now)]); items[1].help = "Left, right: the one before, the next one";
        items[2].value = note.favourite; items[2].help = now < 0 ? "Play a song first" : "Also: Right and Left on a song in the list";
        items[3].help = now < 0 ? "Play a song first" : "With the keyboard. Also: F2 on a song in the list";
        items[4].value = extra.after_song; items[4].help = extra.after_song == unsigned(AfterSong::shuffle) ? "Every song comes once before any comes again" : extra.after_song == unsigned(AfterSong::next) ? "Up to the end of the list" : "What happens when a song has ended";
        items[5].value = extra.only_favourites; items[5].help = extra.only_favourites && !any_favourite() ? "None is marked yet, so all are played" : "What comes up by itself. You can choose any song in the list";
        items[6].value = extra.jukebox_along; items[6].help = "Instead of the game's music. Battles and films keep their own";
        for (std::size_t i = 0; i < box.songs.size(); ++i) {
            const auto& s = box.songs[i]; auto& item = items[first_ + i]; const auto mine = notes.of(s.key);
            item.label = title(s) + '\t' + (int(i) == now ? "\xE2\x96\xB6 " : "") + (mine.favourite ? "\xE2\x98\x85 " : "") + Jukebox::clock(s.seconds());
            item.help.clear(); if (s.kind != Jukebox::voiced) for (const auto& place : notes.places(s.key)) item.help += (item.help.empty() ? window::say("Heard in") + ": " : ", ") + window::say(place);
            if (s.kind == Jukebox::voiced) item.help = s.track == 1 ? "A spoken warning, for those who play the disc in a CD player" : "The sound of a film, with voices. It may tell what is still to come";
            else if (item.help.empty()) item.help = s.by_itself && !s.fade_in ? "Where you hear it in the game will be noted here" : "";
        }
        if (naming >= 0 && typed) { items[selected].label = window::say("Name") + ": " + *typed + "_"; items[selected].help = "Empty: no name of your own"; }
    }
    // False: not a key for this page.
    bool press(Key key, Items& items, std::size_t selected) {
        if (box.songs.empty() || selected >= items.size()) return false;
        const auto& id = items[selected].id; const int by = key == Key::left ? -1 : key == Key::right ? 1 : 0, now = box.playing();
        if (key == Key::rename) { naming = selected >= first_ ? int(selected - first_) : now; return true; }
        if (!by && key != Key::confirm) return false;
        if (id == "song") {
            const int which = int(selected - first_);
            if (by) notes.mark(box.songs[std::size_t(which)].key, by > 0); else if (which == now) box.pause(!box.paused()); else box.play(which);
        } else if (id == "jukebox.pause") { if (!by) { if (now >= 0) box.pause(!box.paused()); else { tune(); box.skip(1); } } }
        else if (id == "jukebox.skip") { tune(); box.skip(by ? by : 1); }
        else if (id == "jukebox.mark") { if (now >= 0) notes.mark(box.songs[std::size_t(now)].key, by ? by > 0 : !notes.of(box.songs[std::size_t(now)].key).favourite); }
        else if (id == "jukebox.name") { if (!by) naming = now; }
        else if (id == "jukebox.after" || id == "jukebox.favourites" || id == "jukebox.along") {
            const auto& item = items[selected]; const long value = by ? std::clamp<long>(long(item.value) + by, 0, long(item.max)) : long((item.value + 1) % (item.max + 1));
            choose(id == "jukebox.after" ? "after_song" : id == "jukebox.favourites" ? "only_favourites" : "jukebox_along", value);
        } else return false;
        return true;
    }
    std::string name_so_far() const { return naming < 0 ? "" : notes.of(box.songs[std::size_t(naming)].key).name; }
    void named(const std::optional<std::string>& name) { if (naming >= 0 && name) notes.rename(box.songs[std::size_t(naming)].key, *name); naming = -1; }

    // Below the list: the time, and a bar.
    std::string line() const {
        const auto* s = box.current(); if (!s) return "Nothing is playing";
        const auto time = Jukebox::clock(std::min(box.seconds(), s->seconds())) + " / " + Jukebox::clock(s->seconds()); return (box.paused() ? window::say("Paused") + "  " : "") + time + "   " + window::say(title(*s));
    }
    std::optional<float> progress() const { const auto* s = box.current(); return s && s->seconds() ? float(box.seconds()) / float(s->seconds()) : 0.0f; }

    // ---- outside of the menu
    // Once for every picture of the game. `place`: where the game's own music is heard now.
    template <class Place> void watch(const pce::Bus& bus, bool fighting, bool film, bool begun, Place place) {
        const auto work = [&](int at) { return (*bus.bytes)[std::size_t(0xF8) << 13 | std::size_t(at & 0x1FFF)]; };
        bool chip = false; if (work(0x22DF) != music::only_effects) for (int i = 0; i < music::channels; ++i) chip |= work(0x247C + i) == music::playing;
        const bool along = extras().jukebox_along && box.playing() >= 0;
        // Short pieces, for a thing that was found, are heard. A song that goes round is the place's own music.
        if (chip && along && chip_known_ != music_port::chip_song) { chip_known_ = music_port::chip_song; short_piece_ = chip_known_ >= 0 && Jukebox::ends_by_itself(bus, chip_known_); }
        if (!chip) { chip_known_ = -2; short_piece_ = false; }
        gain_ = std::clamp(gain_ + (along && box.sounding() && begun && !fighting && !film && !short_piece_ ? 4 : -4), 0, 100);
        if (!along && !gain_ && box.playing() >= 0) box.stop();       // the menu is closed
        // Which song it is, once it has been the same for three seconds, in the same place.
        int now = 0; if (chip) now = music_port::chip_song >= 0 ? -1 - music_port::chip_song : 0;
        else if (bus.cd.audio.state == 0 && bus.cd.provider) { const auto& toc = bus.cd.provider->toc(); for (unsigned i = 0; i < toc.track_count; ++i) if (toc.tracks[i].index1_lba <= bus.cd.audio.current_lba) now = int(i) + 1; }
        const int where = fighting ? -1 : film ? -2 : work(0x348D); if (now != game_song_ || where != game_place_) { game_song_ = now; game_place_ = where; since_ = 0; return; }
        if (now && ++since_ == 180) notes.heard(now > 0 ? Jukebox::track_key(now) : Jukebox::chip_key(bus, -1 - now), !begun ? "The beginning" : fighting ? "Battles" : film ? "Films" : place());
    }
    void aside() { gain_ = std::max(0, gain_ - 4); game_song_ = 0; since_ = 0; }       // the film theater has the sound, and nothing is noted
    // Between two instructions of the game: how much of its own music comes out. Noises share the
    // chip with the music, a channel at a time, so only the channels that have music now are left out.
    void hush_the_game(const pce::Bus& bus) {
        auto& out = pce::host_sound; out.hushed_channels = 0; if (!gain_) return;
        out.music_percent = out.music_percent * unsigned(100 - gain_) / 100; out.hushed_percent = unsigned(gain_);
        const auto* work = &(*bus.bytes)[std::size_t(0xF8) << 13]; const int groups = work[0x02DF]; if (groups == music::only_effects) return;
        for (unsigned i = 0; i < music::channels; ++i) if (work[0x047C + i] == music::playing && !(groups != music::only_music && work[0x0607 + i] == music::playing)) out.hushed_channels |= 1U << i;
    }
    bool goes_along() const { return gain_ > 0; }
    // The game's sound, with the jukebox's in place of the disc's.
    void mix(std::vector<std::int16_t>& sound, unsigned rate) {
        if (!gain_) return;
        tune(); box.next(own_, sound.size() / 2, rate);
        for (std::size_t i = 0; i < own_.size() && i < sound.size(); ++i) sound[i] = std::int16_t(std::clamp(sound[i] + own_[i] * gain_ / 100, -32768, 32767));
    }
    void leave() { if (!extras().jukebox_along) box.stop(); naming = -1; }
    void tune() {                                                    // the player's choices reach the box
        const auto extra = extras(); box.after = AfterSong(extra.after_song); box.music_volume = extra.music_volume; box.chip_volume = extra.effects_volume;
        const bool marked = extra.only_favourites && any_favourite(); box.pool.clear();
        for (std::size_t i = 0; i < box.songs.size(); ++i) if (marked ? notes.of(box.songs[i].key).favourite : box.songs[i].by_itself) box.pool.push_back(int(i));
    }
private:
    std::size_t first_ = 0; int shown_ = -1, gain_ = 0, game_song_ = 0, game_place_ = -3, since_ = 0, chip_known_ = -2; bool short_piece_ = false; std::vector<std::int16_t> own_;
    bool any_favourite() const { return std::any_of(box.songs.begin(), box.songs.end(), [&](const auto& s) { return notes.of(s.key).favourite; }); }
    std::string title(const Jukebox::Song& s) const { const auto name = notes.of(s.key).name; return name.empty() ? s.name : s.track ? std::to_string(s.track) + "  " + name : name; }
};

} // namespace ed
