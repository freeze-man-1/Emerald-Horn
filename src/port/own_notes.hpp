// The player's notes on the maps in their file, map-notes.txt beside the other
// settings. What a note is and how the file looks: ../rules/map_notes.hpp.
#pragma once
#include "../rules/map_notes.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ed {

class OwnNotes {
public:
    static constexpr const char* file_name = "map-notes.txt";
    notes::Book book;

    void load(const std::filesystem::path& path) { path_ = path; read(); }
    // Somebody may have changed the file in an editor meanwhile.
    void look_again() { std::error_code none; if (!path_.empty() && std::filesystem::last_write_time(path_, none) != written_) read(); }
    int put(notes::Note n, int instead_of) { const int number = book.put(std::move(n), instead_of); keep(); return number; }
    void remove(int number) { book.remove(number); keep(); }
private:
    void read() { std::error_code none; written_ = std::filesystem::last_write_time(path_, none); std::ifstream file(path_); book.read(file); }
    // Written to a second file first, so that a crash can't leave half of it.
    void keep() {
        if (path_.empty()) return;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); book.write(file); good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem);
        written_ = std::filesystem::last_write_time(path_, problem);
    }
    std::filesystem::path path_; std::filesystem::file_time_type written_{};
};

// A note while its page is open. Choosing ready-made words brings the sign that goes
// with them, as long as the player hasn't chosen one.
class NoteDraft {
public:
    notes::Note note; int number = -1;                               // -1: a new one
    void open(notes::Note n, int which) { note = std::move(n); number = which; sign_chosen_ = which >= 0; own_ = notes::phrase_number(note.words) ? std::string() : note.words; }
    // To choose from: the ready-made words, then none, then the player's own.
    std::vector<std::string> words() const { std::vector<std::string> all; for (const auto& p : notes::phrases) all.push_back(p.words); all.push_back("No words"); if (!own_.empty()) all.push_back(own_); return all; }
    int chosen_words() const { const int none = int(notes::phrases.size()); if (note.words.empty()) return none; const auto n = notes::phrase_number(note.words); return n ? int(*n) : none + 1; }
    void choose_words(int n) { const auto none = notes::phrases.size(), at = std::size_t(n); note.words = at == none ? std::string() : words()[at]; if (at < none && !sign_chosen_) note.sign = notes::phrases[at].sign; }
    void next_words(int by) { const int all = int(words().size()); choose_words((chosen_words() + all + by) % all); }
    const std::string& own_words() const { return own_; }
    // For the side of its page, some letters to a line.
    std::vector<std::string> lines() const {
        std::vector<std::string> out{notes::sign_names[std::size_t(note.sign)]}; std::istringstream text(note.words); out.push_back({});
        for (std::string w; text >> w;) { if (!out.back().empty() && out.back().size() + w.size() > 17) out.push_back({}); out.back() += (out.back().empty() ? "" : " ") + w; } return out;
    }
    void choose_sign(int n) { note.sign = notes::Sign(n); note.other_sign.clear(); sign_chosen_ = true; }
    void write(std::string text) { own_ = notes::phrase_number(text) ? std::string() : text; note.words = std::move(text); }
private:
    std::string own_; bool sign_chosen_ = false;
};

} // namespace ed
