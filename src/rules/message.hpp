// Telling a message: letter after letter, with the codes that change the pen,
// the colour or the speed, that wait for a key or that put in a name or a number.
//
// Codes in a message (below 0x20):
//   00 the end                      0C empty the window        13 n  name of character n (7E, 7F: who acts)
//   01 the pen is at a choice of a menu
//   02 n, 03 n  pen to column, line 0D new line                14    the colour before
//   04-06 normal, small, narrow     0E, 0F  bold, not bold     15 n  colour n
//   07 the font before              10 n  speed                1A    the next text of a list, 1D n  text n of it
//   08-0B pen right, left, down, up 11 n  wait n frames        1B, 1C  the next number, without or with room for all its digits
//   12 wait for a key               17 17 letters of another language follow   17, 1F nothing             1E n  number n
//   16 l t w h  opens a window for text at column l, line t      18 l t w h  opens a window       19  closes the last one
#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace ed::glue {

enum class Told {
    more,                                                        // go on at once
    pause,                                                       // that's all for this frame
    errand,                                                      // the window is being opened or closed; go on after that
    over,                                                        // the text, or the text inside it, has ended
    unable                                                       // something for the original; forget what this step did
};

// Everything the game remembers about the message it is telling.
struct Telling {
    enum Font : std::uint8_t { normal, small, narrow, none };
    static constexpr std::uint8_t own_letters = 0x40;            // this text has letters of its own from 80 on, no groups: see translation.hpp
    std::uint16_t from = 0;                                      // the next byte
    std::uint8_t style = 0, old_style = 0;                       // font in bits 0 and 1, own letters in bit 6, bold in bit 7
    std::uint8_t speed = 0, time = 0;                            // eighths of a letter per frame (0: all at once), and what is saved up
    std::uint8_t keys = 0, letters = 0;                          // waiting for a key; letters told so far
    std::uint8_t inside = 0, pile = 0;                           // depth of texts inside texts; height of the pile where the way back is remembered
    std::uint8_t next_text = 0, next_number = 0;
    std::uint8_t group = 0; std::uint16_t after_group = 0; std::array<std::uint8_t, 24> spelled{};   // a letter group being told, and what follows it
    bool in_group() const { return group; }
    Font font() const { return Font(style & 3); }
    bool bold() const { return style & 0x80; }
};

class MessageWorld {
public:
    virtual ~MessageWorld() = default;
    virtual std::uint8_t text(std::uint16_t at) const = 0;
    virtual std::array<std::uint8_t, 4> group(std::uint8_t code) const = 0;     // zeros at the end if it is shorter
    virtual std::string own_group(std::uint8_t code) const = 0;  // for texts with letters of their own; empty if it is a letter
    virtual std::uint16_t spelled_place() const = 0;             // where `Telling::spelled` is, as an address in the text
    // Things put into a message are first written down somewhere.
    virtual std::uint16_t write_down(const std::string&) = 0;
    virtual void remember(std::uint8_t place, std::uint8_t) = 0; // in a pile of bytes
    virtual std::uint8_t recall(std::uint8_t place) const = 0;
    virtual bool name(int who, std::string&) const = 0;          // false: it isn't simply a name
    struct Number { std::uint32_t value; std::uint8_t digits; };
    virtual Number number(int which) const = 0;
    virtual std::uint16_t listed_text(int which) const = 0;

    virtual bool letter(std::uint8_t code, const Telling&) = 0;  // draws it and moves the pen
    virtual int width(std::uint8_t code, const Telling&) = 0;    // in dots; negative if unknown
    virtual bool new_line() = 0;
    virtual bool empty_window() = 0;
    virtual void move_pen(int columns, int lines) = 0;
    virtual void pen_column(int) = 0;
    virtual void pen_line(int) = 0;
    virtual bool fits(int dots) const = 0;                       // on this line
    virtual void colour(int number) = 0;                         // -1: the one before
    virtual void sleep(int frames) = 0;
    virtual void window(int left, int top, int width, int height, bool for_text) = 0;
    virtual void close_window() = 0;
    virtual void mark_choice() = 0;                              // for the menu's cursor

    virtual bool only_measuring() const = 0;                     // captions are told twice, first only to see how wide they are
    virtual bool at_any_place() const = 0;                       // no window, so no line to be full
    // The Japanese version: letters of one or two bytes, no groups, and lines that end where they are full.
    virtual bool japanese() const { return false; }
    static constexpr bool one_byte(std::uint8_t c) { return (c >= 0x20 && c < 0x80) || (c >= 0xA0 && c < 0xE0); }
    virtual bool japanese_letter(std::uint8_t /*first*/, std::uint8_t /*second*/, const Telling&) { return false; }
    virtual bool waits_for_keys() const { return true; }

    virtual bool own_speed() const = 0;                          // the message's codes for speed and pauses count
};

std::string digits_of(std::uint32_t value, int digits, char instead_of_zeros);

class Storyteller {
public:
    Storyteller(MessageWorld& world, Telling& telling) : w(world), t(telling) {}
    Told step();                                                 // one letter or one code
private:
    MessageWorld& w; Telling& t;
    std::uint8_t next();
    Told step_in_japanese();
    std::uint8_t next_letter();
    std::uint8_t spell(std::uint8_t code);
    std::uint8_t peek();
    int rest_of_word(int first);
    void go_inside(std::uint16_t text);
    void go_back_out();                                          // to the text around the one that has ended
    Told code(std::uint8_t);
    Told tell(std::uint8_t);
};

} // namespace ed::glue
