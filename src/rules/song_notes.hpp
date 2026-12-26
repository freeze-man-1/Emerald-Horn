// What the player has written about the songs, and where they were heard. Two small
// text files in mods/: song-names.txt is the player's own (names and favourites, may be
// edited by hand), songs-heard.txt fills itself while playing.
#pragma once
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace ed {

class SongNotes {
public:
    static constexpr const char *names_file = "song-names.txt", *heard_file = "songs-heard.txt";
    static constexpr std::size_t longest = 60;                        // bytes of a name
    struct Note { std::string name; bool favourite = false; };

    void load(const std::filesystem::path& folder) {
        folder_ = folder; notes_.clear(); heard_.clear(); numbers_.clear();
        each_line(folder / names_file, [&](std::string key, std::string value) {
            Note note; if (key[0] == '*') { note.favourite = true; key = trimmed(key.substr(1)); }
            note.name = tidy(value); if (!key.empty()) notes_[simple(key)] = note; });
        each_line(folder / heard_file, [&](const std::string& key, std::string value) {
            for (std::size_t at = 0; at <= value.size();) { const auto end = std::min(value.find(';', at), value.size()); const auto place = trimmed(value.substr(at, end - at)); at = end + 1;
                if (place.starts_with("no. ")) numbers_[key] = std::atoi(place.c_str() + 4); else add(key, place); } });
    }
    Note of(const std::string& key) const { const auto found = notes_.find(key); return found == notes_.end() ? Note{} : found->second; }
    bool rename(const std::string& key, const std::string& name) { notes_[key].name = tidy(name); return save_names(); }
    bool mark(const std::string& key, bool favourite) { notes_[key].favourite = favourite; return save_names(); }

    // The sound chip's songs have other numbers in every place. Here they get lasting ones, in the order they are met.
    int number(const std::string& key) {
        if (const auto found = numbers_.find(key); found != numbers_.end()) return found->second;
        int most = 0; for (const auto& [other, n] : numbers_) most = std::max(most, n);
        numbers_[key] = most + 1; save_heard(); return most + 1;
    }
    // The first time a song is heard somewhere it is written down.
    void heard(const std::string& key, std::string place) { std::replace(place.begin(), place.end(), ';', ','); if (add(key, trimmed(place))) save_heard(); }
    std::vector<std::string> places(const std::string& key) const { const auto found = heard_.find(key); return found == heard_.end() ? std::vector<std::string>{} : found->second; }

    // One line, no blanks around it, cut between letters.
    static std::string tidy(std::string text) {
        for (auto& c : text) if (static_cast<unsigned char>(c) < 32) c = ' ';
        if (text.size() > longest) { text.resize(longest + 1); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back(); if (!text.empty()) text.pop_back(); }
        return trimmed(text);
    }
private:
    std::filesystem::path folder_; std::map<std::string, Note> notes_; std::map<std::string, std::vector<std::string>> heard_; std::map<std::string, int> numbers_;

    static std::string trimmed(const std::string& s) { const auto from = s.find_first_not_of(" \t\r"); return from == std::string::npos ? "" : s.substr(from, s.find_last_not_of(" \t\r") - from + 1); }
    // "Track 5" is meant as "track 05".
    static std::string simple(std::string key) {
        for (auto& c : key) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (key.size() == 7 && key.starts_with("track ")) key.insert(6, "0");
        return key;
    }
    template <class Do> static void each_line(const std::filesystem::path& path, Do todo) {
        std::ifstream in(path); bool first = true;
        for (std::string line; std::getline(in, line); first = false) {
            if (first && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);                   // as Windows' editor may begin a file
            line = trimmed(line); if (line.empty() || line[0] == '#') continue;
            const auto equals = std::min(line.find('='), line.size()); const auto key = trimmed(line.substr(0, equals));
            if (!key.empty()) todo(key, equals < line.size() ? trimmed(line.substr(equals + 1)) : std::string());
        }
    }
    bool add(const std::string& key, const std::string& place) {
        if (place.empty()) return false;
        auto& all = heard_[key]; if (all.size() >= 40 || std::find(all.begin(), all.end(), place) != all.end()) return false;
        all.push_back(place); return true;
    }
    template <class Write> bool write(const char* name, Write lines) const {
        if (folder_.empty()) return false;
        const auto path = folder_ / name; auto fresh = path; fresh += ".new";
        { std::ofstream out(fresh, std::ios::trunc); lines(out); if (!out.flush()) return false; }
        std::error_code problem; std::filesystem::rename(fresh, path, problem); return !problem;
    }
    bool save_names() const {
        return write(names_file, [&](std::ostream& out) {
            out << "# Your names for the songs of the jukebox (F1). A * in front marks a favourite.\n# track 05 = My name for it\n";
            for (const auto& [key, note] : notes_) if (note.favourite || !note.name.empty()) out << (note.favourite ? "* " : "") << key << " = " << note.name << '\n';
        });
    }
    bool save_heard() const {
        return write(heard_file, [&](std::ostream& out) {
            out << "# Where you have heard the songs, for the jukebox (F1). Delete this file to forget it.\n# The sound chip's songs have no names of their own: \"no.\" is their number in the list.\n";
            std::map<std::string, std::string> lines; for (const auto& [key, n] : numbers_) lines[key] = "no. " + std::to_string(n);
            for (const auto& [key, places] : heard_) for (const auto& place : places) { auto& line = lines[key]; line += (line.empty() ? "" : "; ") + place; }
            for (const auto& [key, line] : lines) out << key << " = " << line << '\n';
        });
    }
};

} // namespace ed
