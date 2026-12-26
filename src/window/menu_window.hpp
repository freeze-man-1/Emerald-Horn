// The window of the launcher and of the in-game menu (F1), which look like the
// game's own menu: its lettering and the party at the left, a window with the
// pages, a window with their lines, and one for explanations. What stands in it
// is up to the caller; this only draws it and says what is under the pointer.
#pragma once
#include "canvas.hpp"
#include "disc_art.hpp"
#include <functional>
#include <optional>

namespace ed::window {

struct Line {
    enum Kind { action, choice, on_off, amount, note };              // amount: a choice shown with a bar
    Kind kind = action;
    std::string heading, label, value;                               // a heading that differs from the line above gets a line of its own
    int at = 0, last = 0;                                            // which of the values it is, counted from 0
    int original = -1; std::string original_name;                    // which value is the original game's; -1: it has none
    bool later = false, changed = false, off = false;                // later: from the next start; off: can't be chosen now
};
struct Member { std::string name, level, hp; };
struct Side { Picture picture; std::vector<std::string> lines; bool big = false; };      // big: takes most of the room (the map)

// A text to read, longer than the page (the conversation log). It is laid out in
// rows that fit; `up` says how many of them are below the last one shown.
struct Reading {
    struct Piece {
        enum Kind { spoken, told, subtitle, place, event, answer, chosen } kind = told;
        std::string name, text;                                      // the text is the game's: it isn't looked up in other languages
    };
    std::vector<Piece> pieces; int up = 0;
    int page = 1, most_up = 0;                                       // found out while drawing: rows shown, and how far up it goes
    struct Row { std::size_t piece; bool first, last; std::string text; float in; };
    std::vector<Row> rows; int laid_out_for[2] = {};                 // kept, as measuring hundreds of lines takes a while. Clear it when `pieces` change
};

struct Page {
    std::vector<std::string> tabs; int tab = 0;
    std::vector<Line> lines; int selected = 0;
    std::string title, help, keys;                                   // title: of a page behind a tab; keys: which keys do what
    std::string note;                                                // what has just happened: stands in the place of the help
    std::vector<Member> party; std::string party_note;
    std::optional<Side> side;
    Reading* reading = nullptr;                                      // instead of the lines
    std::optional<float> progress;                                   // 0 to 1: a bar under the lines
    std::string progress_note;                                       // beside it
    // Behind it all: a picture that is laid out again and again, or one that fills the window.
    const Picture* pattern = nullptr; const std::uint8_t* scene = nullptr; int scene_width = 0, scene_height = 0;
};

// How everything that is written here reads in the player's language.
inline std::string (*in_other_words)(const std::string&) = nullptr;
std::string say(const std::string&);
// With the environment variable ED_WORDS, everything that comes by is written into that file: how words.inc was collected.

class MenuWindow {
public:
    explicit MenuWindow(Letters& letters) : letters(letters) {}
    Art art;
    void draw(Canvas&, const Page&);
    Area room_for_picture(int width, int height, const Page&) const; // where a big picture goes
    int lines_beside_picture(int width, int height, const Page&) const;

    // Only the chosen line with its help and keys, for a window where the game is to be seen.
    // The canvas is as large as this says for such a window.
    Area strip(int width, int height, bool at_the_top) const;
    void draw_strip(Canvas&, const Page&, int width, int height);
    void draw_label(Canvas&, const std::string& text, int width, int height);      // a small box as large as the canvas
    Area label(const std::string& text, int width, int height);

    // What is at this place of the last drawing.
    struct Spot { int tab = -1, line = -1, step = 0; };              // step: -1 or 1 on the arrows of a value
    Spot at(int x, int y) const;
    void frame(Canvas&, Area, int dot, Colour inside) const;         // the edge of the game's windows
private:
    struct Layout { float unit = 1; int dot = 1; Area logo, party, tabs, list, help; };
    Layout lay_out(int width, int height, const Page&) const;
    void draw_reading(Canvas&, const Layout&, Reading&, Area);
    void draw_line(Canvas&, const Layout&, const Line&, Area, bool selected, int index);
    Letters& letters;
    struct Place { Area area; Spot spot; };
    std::vector<Place> places_;
    float scroll_ = 0;
};

} // namespace ed::window
