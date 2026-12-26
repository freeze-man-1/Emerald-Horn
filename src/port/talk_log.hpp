// Listens to the game for the conversation log (../rules/conversation.hpp) and
// keeps it in conversation-log.txt beside the player's other files.
//
// When a text of the story begins, all of it is told once more, at once and to
// nobody: with the same storyteller, but on a desk whose changes are thrown away.
// So names, numbers and texts inside texts are in it, the player's language too,
// and a line that is skipped is there as well. The game's memory is only read.
#pragma once
#include "../rules/conversation.hpp"
#include "glue_routines.hpp"
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

namespace ed {

class TalkLog : public talk::Listener {
public:
    static constexpr const char* file_name = "conversation-log.txt";
    using Ram = std::span<const std::uint8_t>;
    talk::Log log;
    std::function<bool()> wanted = [] { return false; };
    std::function<std::string(Ram)> place_name;                      // empty in films, which lie where the names are
    bool story_text = false;                                         // the text just unpacked for a window belongs to the story, not to a menu

    TalkLog() { talk::listener = this; }
    ~TalkLog() { keep(); if (talk::listener == this) talk::listener = nullptr; }
    TalkLog(const TalkLog&) = delete;
    void load(const std::filesystem::path& path) { path_ = path; std::ifstream file(path); if (file) log.read(file); kept_ = log.changes; }
    // Written to a second file first, so that a crash can't leave half of it.
    void keep() {
        since_ = 0; if (path_.empty() || kept_ == log.changes) return;
        auto fresh = path_; fresh += ".new"; bool good; { std::ofstream file(fresh, std::ios::trunc); log.write(file); good = bool(file.flush()); }
        std::error_code problem; if (good) std::filesystem::rename(fresh, path_, problem);
        kept_ = log.changes;
    }
    // Once for every picture: in the file some seconds after somebody spoke.
    void watch(Ram ram) {
        ram_ = ram; if (++since_ > 600) keep();
        if (since_ % 16 == 0 && playing_ && wanted()) look_where(ram);
    }

    void text_begins(pce::Bus& bus, const pce::Cpu& cpu) override {
        const std::span<std::uint8_t> ram{bus.bytes->data(), bus.bytes->size()};
        if (!story_text || (ram[glue::place::text_at] | ram[glue::place::text_at + 1] << 8) != kernel_buffer || (!language::is_japanese() && ram[memory::only_measuring])) return;      // measured first, told later
        story_text = false; playing_ = true; if (!wanted()) return;
        auto reader = cpu; letters::Desk desk(bus); Hearing world({bus, reader}, desk); auto telling = world.load(); glue::Storyteller teller(world, telling);
        for (int steps = 0; steps < 3000; ++steps) {
            const auto told = teller.step(); telling.keys = 0;
            if (told == glue::Told::unable) break;
            if (told == glue::Told::over && !world.leave(telling)) break;
        }
        say(world.finish(), ram);
    }
    void subtitle(const std::string& bytes, bool) override {
        if (!wanted() || ram_.empty()) return;
        auto text = bytes; if (translation::now) if (const auto* other = translation::now->find(translation::readable(bytes, [](std::uint8_t) { return std::string(); }))) text = *other;
        talk::LineMaker maker; if (text.starts_with(translation::own_letters)) text.erase(0, 2);
        for (const char l : text) if (const auto c = std::uint8_t(l); c == '\r') maker.letter(0); else if (c >= 0x20) maker.letter(sign(c, translation::now != nullptr));
        maker.colour(0); auto line = maker.finish(); line.kind = talk::Line::subtitle; say(std::move(line), ram_);
    }
    void answer(int number) override { if (wanted()) log.answer(number); }
    void player_walks() override { walked_ = playing_ = true; }
    void happened(const char* what, bool new_game = false) override { if (wanted()) log.happened(what); const int number = ram_.empty() ? 0 : where(ram_); next(); if (new_game) no_place_ = number; }
    // After loading a saved state.
    void next() { talk::next_subtitle.text.clear(); ram_ = {}; place_.clear(); story_text = walked_ = false; playing_ = true; no_place_ = -1; }

private:
    static constexpr int kernel_buffer = 0x3123;                     // where texts for windows are put together
    std::filesystem::path path_; int kept_ = 0, since_ = 0; bool walked_ = false; Ram ram_; std::string place_;
    int no_place_ = -1;                                              // the number that a new game finds there means nothing yet
    static int where(Ram ram) { return ram[memory::work(0x348D)]; }
    bool playing_ = false;                                           // not yet: the title's film tells itself again and again

    static char32_t sign(int code, bool own) {
        if (code >= 0x80) return own ? letters::own_letter(code) : 0;
        if (code == '*') return U'*';
        return unicode_of({LetterName::normal, std::uint16_t(code), false});      // the fonts have gaps of several widths in place of some signs
    }
    void say(talk::Line line, Ram ram) {
        if (!playing_ || line.empty()) return;
        look_where(ram); log.say(std::move(line), place_, std::exchange(walked_, false));
    }
    void look_where(Ram ram) {
        if (where(ram) == no_place_) return;
        no_place_ = -1; if (auto name = place_name ? place_name(ram) : std::string(); !name.empty()) place_ = std::move(name);
    }

    // Writes down instead of drawing.
    class Hearing : public glue::MessageDesk {
    public:
        Hearing(Machine m, letters::Desk& desk) : MessageDesk(m, desk), d(desk), maker_(!language::is_japanese()) {}
        talk::Line finish() { japanese_so_far(); return maker_.finish(); }
        // At the end of a text inside another one: back to that.
        bool leave(glue::Telling& t) {
            if (!t.inside) return false;
            const auto top = [&] { return recall(--t.pile); }; t.speed = top(); t.style = top(); const int low = top(); t.from = std::uint16_t(low | top() << 8); --t.inside; return true;
        }
        bool letter(std::uint8_t code, const glue::Telling& t) override { if (t.font() != glue::Telling::none) maker_.letter(sign(code, t.style & glue::Telling::own_letters)); return true; }
        // Marks above a letter follow it, so whole pieces are read at once.
        bool japanese_letter(std::uint8_t first, std::uint8_t second, const glue::Telling& t) override {
            if (t.font() == glue::Telling::none) return true;
            if (t.bold() != katakana_) { katakana_ = t.bold(); heard_ += katakana_ ? '\x0E' : '\x0F'; }
            heard_ += char(first); if (!one_byte(first)) heard_ += char(second); return true;
        }
        int width(std::uint8_t, const glue::Telling&) override { return 1; }
        bool fits(int) const override { return true; }
        bool at_any_place() const override { return true; }          // no line is ever full
        bool only_measuring() const override { return false; }
        bool waits_for_keys() const override { return true; }
        bool own_speed() const override { return false; }
        bool new_line() override { line_ends(); return true; }
        bool empty_window() override { line_ends(); return true; }
        void move_pen(int columns, int lines) override { if (lines) line_ends(); else if (columns) gap(); }
        void pen_column(int) override { gap(); }
        void pen_line(int) override { line_ends(); }
        void colour(int number) override { japanese_so_far(); if (number < 0) std::swap(colour_, before_); else before_ = std::exchange(colour_, number); maker_.colour(colour_); }
        void sleep(int) override {}
        void window(int, int, int, int, bool) override { line_ends(); }
        void close_window() override { line_ends(); }
        void mark_choice() override { japanese_so_far(); maker_.answer_begins(); }
    private:
        letters::Desk& d; talk::LineMaker maker_; int colour_ = 1, before_ = 1; std::string heard_; bool katakana_ = false;
        void line_ends() { japanese_so_far(); maker_.line_ends(); }
        void gap() { japanese_so_far(); maker_.letter(0); }
        void japanese_so_far() {
            if (heard_.empty()) return;
            const auto text = story::japanese(heard_); heard_ = katakana_ ? "\x0E" : "";
            for (std::size_t at = 0; at < text.size();) maker_.letter(translation::next_letter(text, at));
        }
    };
};

} // namespace ed
