// The films: the opening and the scenes told in pictures. Each is a program of
// its own on the disc, but all of them carry the same player. A film is a script
// for that player, about forty commands that load pictures, place and move
// figures, fade colours, scroll and wait. Figures can have small scripts of
// their own that make them blink, talk or walk.
//
// The player runs many small tasks side by side: the script, the scrolling,
// every figure, every figure's animation and every fade. Each frame it asks each
// task once, those with the lowest priority number first.
#pragma once
#include "random.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ed {

inline constexpr int film_tasks = 32, film_slots = 16;

struct FilmTask {
    std::uint8_t next = film_tasks + 1, priority = 0;                               // next in line; priority 0: free
    std::uint16_t routine = 0;                                                      // the original's code for it, and where that is
    std::uint8_t bank = 0, rest = 0, first = 0;                                                // rest: frames to sleep; 255: until woken
    std::array<std::uint8_t, 27> own{};                                             // what each kind of task keeps, see below; `first`, too
    int word(int low, int high) const { return own[low] | own[high] << 8; }
    void word(int low, int high, int value) { own[low] = std::uint8_t(value); own[high] = std::uint8_t(value >> 8); }
};

// Places in FilmTask::own, by kind of task. Positions and speeds have a fraction
// in 1/256 pixels; "sign" continues a speed below zero.
namespace script_task { enum { place, place_high, start, start_high, loops }; }
namespace figure_task { enum { steps, steps_high, speed_x, speed_x_pixels, speed_y, speed_y_pixels, x, x_pixels, x_high, y, y_pixels, y_high,
    visible, picture, picture_high, block = 20, look, shift_x, shift_y, with_background, sign_x, sign_y }; }
namespace animation_task { enum { on, loops, pictures, slot, start, start_high, place, place_high, outer_loops }; }
namespace fade_task { enum { palettes = 2, colours = 6, colours_high, step, frames_per_step = 14 }; }
namespace mouth_task { enum { cells, place, column, row, frames, flag = 12, script, script_high }; }      // cells: the pictures' list, its low byte in `first`
namespace twinkle_task { enum { second, frames }; }
namespace loading_task { enum { at_once, pieces, pieces_high, place, place_high, figure = 8, depth, number = 11, bank = 12 }; }
namespace scroll_task { enum { on, frames, frames_high, speed_x_pixels, sign_x, speed_y_pixels, sign_y, x, x_high, y, y_high, x_part, y_part, speed_x, speed_y }; }

// Memory for pictures in the graphics chip, in blocks of 512 bytes. The first 16
// hold the background's layout. Kept in order, zeros after the last one.
struct FilmPictures {
    static constexpr int most = 48, full = 0x80;
    std::uint8_t lowest = 0x10;
    std::array<std::uint8_t, most> start{}, end{};
    std::optional<std::uint8_t> take(std::uint8_t blocks);                          // the first gap that is large enough
    bool give_back(std::uint8_t block);
};

struct Film {
    std::array<FilmTask, film_tasks> tasks;
    std::uint8_t first = film_tasks + 1;                                            // of the tasks, in line; one past the last is the end
    std::uint8_t current = 0;                                                       // the task whose turn it is
    std::array<std::uint8_t, film_slots> figures{}, animations{};                   // their tasks; 0: none
    std::uint8_t figure_count = 0, animation_count = 0, both_count = 0;
    std::uint8_t fades = 0, colours_changed = 0, pictures_loading = 0;
    FilmPictures memory;
    std::uint8_t scroll = 0, scrolled = 0;                                          // the scrolling's task; whether it moved this frame
    std::uint16_t scroll_x = 0, scroll_y = 0, shown_x = 0, shown_y = 0, moved_x = 0, moved_y = 0;
    std::uint8_t width = 32, height = 240, new_size = 0;                            // of the picture: tiles, lines; what changed
    std::uint8_t script_state = 0, script_result = 0, next_program = 0;
    std::uint8_t screen = 0;                                                        // what the console shows, one bit each
    Random random;
    std::uint8_t slot = 0, pictures = 0, look = 0, block = 0, with_background = 0;  // of the figure last worked on

    int start_task(int routine, int priority);                                      // its number, or -1
    bool stop_task(int number);
    FilmTask& figure(int in_slot) { return tasks[figures[in_slot] % film_tasks]; }
};

// The commands, by number. Odd numbers don't exist. Operands are single bytes.
struct FilmCommand { const char* name; int operands; };
const FilmCommand* film_command(int number);                                        // nullptr: no such command
const FilmCommand* animation_command(int number);

// Reads what the script refers to by address, and collects what it changes there.
struct FilmMemory {
    std::function<std::optional<std::uint8_t>(int address)> read;                   // nothing: not in reach
    std::vector<std::pair<std::uint16_t, std::uint8_t>> changed;
    std::optional<int> word(int at) const { const auto low = read(at), high = read(at + 1); return low && high ? std::optional(*low | *high << 8) : std::nullopt; }
};

// The pieces of the original's code that films call, apart from a few that only
// one film has. `routine` is the task to start, `data` belongs to the piece.
enum class FilmCall { unknown, show_colours, keep_colours, colours_changed, all_black, all_white, forget_pictures, picture_memory_from, stop_scrolling,
    figure_picture, figure_palette, figure_visible, figure_rest, freeze, go_on, talk, be_quiet, start_mouth, start_speech, start_twinkle };
struct FilmCallee { FilmCall call = FilmCall::unknown; int routine = 0, data = 0; int flag = 0; };

// Where this film keeps the code of its tasks and its lists of pictures.
struct FilmPlaces { int figure = 0, animation = 0, picture_lists = 0; std::array<std::uint16_t, 9> fades{}; std::function<FilmCallee(int address)> callee; };

struct Palettes { static constexpr int count = 32, size = 16; std::array<std::uint16_t, count * size> shown{}, wanted{}; };

enum class FilmStep { next, rest, over, not_mine };                                 // go on with the next command; until next frame; task ended; left to the original
class FilmPlayer {
public:
    FilmPlayer(Film& film, FilmMemory& memory, const FilmPlaces& places, Palettes& painted) : film(film), memory(memory), places(places), painted(painted) {}
    // One command at `place`, which moves on. When resting, the task remembers where.
    FilmStep script(std::uint16_t& place);
    FilmStep animation(std::uint16_t& place);
private:
    Film& film; FilmMemory& memory; const FilmPlaces& places; Palettes& painted;
    bool call(int address, int a, int x, int y);
    bool stop_animation(int slot);
    bool stop_figure(int slot);
    std::optional<int> find_picture(int list, int number) const;
    bool show_picture(int slot, int list, int number);
    void set_speed(FilmTask& figure, int x, int y, int steps);
    void put_figure(FilmTask& figure, int x, int y);
    int byte(int at) const { return memory.read(at).value_or(0); }
};

// One frame of the scrolling, of a figure's way.
// Four films have a later version of the scrolling that can also shake.
void scroll_background(Film&, FilmTask& scroll, bool later_version, bool shaking = false);
void show_scroll(Film&, bool later_version);
void move_figure(const Film&, FilmTask& figure);

// A talking mouth, or anything else that is redrawn over and over: a script of
// picture numbers and frames. Nothing: it has ended.
struct MouthPicture { std::uint8_t number; };
std::optional<MouthPicture> next_mouth(FilmTask& mouth, const std::function<std::uint8_t(int address)>& read, bool simple, bool careful);

// Colours: three bits each of green, red and blue. A fade changes the chosen
// palettes a little in each step, from what they are meant to look like.
enum class Fade { to_black, from_black, to_white, from_white, across };
std::uint16_t dimmed(std::uint16_t colour, int brightness, int added);              // 7, 0: as it is
std::uint16_t nudged(std::uint16_t from, std::uint16_t to);                         // each part one closer
void fade_step(Palettes&, Fade, std::uint8_t step, std::uint32_t which);
std::optional<std::uint8_t> next_fade_step(Fade, std::uint8_t step);                // nothing: that was the last

// Pictures are packed like the game's text (text.hpp). Its state is open here,
// because the original unpacks a few tiles in each frame.
struct PictureUnpacker {
    std::uint8_t here = 0xEF, from = 0, copying = 0, flags = 0, flags_left = 0, spare = 0; bool have_spare = false;
    template <class Source, class FilmWindow> std::uint8_t next(Source&& source, FilmWindow&& window) {
        if (!copying) {
            if (!flags_left) { flags = source(); flags_left = 8; }
            const bool plain = flags & 0x80; flags = std::uint8_t(flags << 1); --flags_left;
            if (plain) return window(here++) = source();
            from = source();
            if (!have_spare) spare = source();
            copying = std::uint8_t((have_spare ? spare & 15 : spare >> 4) + 2); have_spare = !have_spare;
        }
        --copying;
        const std::uint8_t byte = window(from++);
        return window(here++) = byte;
    }
};
// A picture starts with how it is stored and how many pieces it has: tiles of 32
// bytes, or figure parts of 128. Those with few colours leave the rest out.
struct FilmPicture { bool figure = false; int depth = 0, pieces = 0; std::vector<std::uint8_t> bytes; };
FilmPicture unpack_picture(const std::function<std::uint8_t()>& source);

// Figures are put together from the graphics chip's sprites. Six bytes describe
// one, counted from the figure's place.
struct Sprite { std::uint16_t y, x, tile, look; };
struct FigurePlace { std::uint16_t x, y, tile; std::uint8_t look; bool own_palettes; };
std::optional<Sprite> place_sprite(std::span<const std::uint8_t, 6> part, const FigurePlace&, int screen_width);

} // namespace ed
