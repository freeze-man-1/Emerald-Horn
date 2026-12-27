// Scene directions: what the story scripts have people do, and how everybody
// moves. Tasks take turns, one for each person and each running script. People
// walk eight pixels at a time, the camera follows the leader, scenery hides
// whoever stands behind it, and colours fade.
#pragma once
#include "random.hpp"
#include "walking.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ed {

// A number the game keeps in two separate bytes. Scripts use the halves for
// something else.
struct Halves {
    std::uint8_t low = 0, high = 0;
    operator int() const { return low | high << 8; }
    Halves& operator=(int v) { low = std::uint8_t(v); high = std::uint8_t(v >> 8); return *this; }
    int signed_value() const { return std::int16_t(int(*this)); }
};

inline constexpr std::uint8_t no_one = 0xFF, waiting = 0xFF;             // Task::figure and Task::way
namespace way_order {                                                    // Task::way, besides the way itself
inline constexpr std::uint8_t scripted = 0x40;                           // even through walls
inline constexpr std::uint8_t spoken_to = 0x08, touched = 0x10, pushed = 0x20, react = 0x38;
}

// ---------------------------------------------------------------- tasks

struct Entry { std::uint8_t bank = 0; std::uint16_t address = 0; };      // where a task's code is

// Something that gets a turn every frame: a person, a script, a fade. The first
// group belongs to the task switch, the rest to whoever the task is for.
struct Task {
    std::uint8_t priority = 0;                                           // 0 = free; low ones come first
    std::uint8_t sleep = 0, asked_by = 0, answer = 0;
    Entry next;

    std::uint8_t note = 0;
    Halves x, y;                                                         // in map tiles
    std::uint8_t width = 0, height = 0, home_x = 0, home_y = 0;
    std::uint8_t cover = 0;                                              // which outline is checked against the scenery
    std::uint8_t look = 0, pose = 0;                                     // the picture: whose, and which way and foot
    std::uint8_t stride = 0, stride_so_far = 0;                          // pixels between two pictures
    std::uint8_t habit = 0;                                              // or the place in the party's line
    std::uint8_t way = 0, pixels_left = 0, speed = 0, rest = 0, figure = 0;
    std::uint8_t patience = 0, patience_so_far = 0, timer = 0;           // patience: also the way first faced, in the upper bits
    std::uint8_t phase = 0;
    Halves go_back;                                                      // where the code returns to after waiting
};
inline constexpr int most_tasks = 0x26;

// What a script remembers in its own task while someone walks for it.
struct Errand {
    std::uint8_t &who, &way, &steps, &old_speed, &length;                // length of the command
    explicit Errand(Task& t) : who(t.note), way(t.x.low), steps(t.x.high), old_speed(t.y.low), length(t.y.high) {}
};
struct Pause {
    std::uint8_t &frames, &times;
    explicit Pause(Task& t) : frames(t.note), times(t.x.low) {}
};
struct ColourFade {                                                            // four sets of eight palettes, a bit for each
    std::array<std::uint8_t, 4> palettes; std::uint8_t &level, &step, &frames, &to_white, &goal;
    explicit ColourFade(Task& t) : palettes{t.note, t.x.low, t.x.high, t.y.low}, level(t.y.high), step(t.width), frames(t.height), to_white(t.home_x), goal(t.cover) {}
    bool advance();                                                      // false: that was the last step
};
std::uint16_t faded(std::uint16_t colour, std::span<const std::uint8_t> row);      // `row`: what each of 8 strengths becomes

// ---------------------------------------------------------------- packed pictures

// Tiles, shapes and portraits are stored as single bytes and as copies of what
// was within the last 256 bytes. High and low halves of the tiles may use a
// memory of their own.
class PictureReader {
public:
    explicit PictureReader(std::function<std::uint8_t()> byte) : byte(std::move(byte)) {}
    std::uint8_t next(int memory = 0);
private:
    struct Recent { std::array<std::uint8_t, 256> bytes{}; std::uint8_t end = 0xEF, from = 0; int copying = 0; };
    std::function<std::uint8_t()> byte;
    std::array<Recent, 2> recent;
    std::uint8_t bits = 0, pair = 0; int bits_left = 0; bool half = false;
    bool bit();
    int four_bits();
};
// Eight colours: the highest bits of all of them, then the rest of each.
std::array<std::uint16_t, 8> read_colours(const std::function<std::uint8_t()>& byte);

// ---------------------------------------------------------------- figures

namespace figure_flag { inline constexpr std::uint8_t absent = 0x01, scrolls = 0x02, masked = 0x04, among_scenery = 0x08, hidden = 0x10; }

struct Figure {
    std::uint8_t layer = 0;                                              // 0 = free; low ones are in front
    std::uint8_t picture = 0, flags = 0, set = 0, spare = 0;
    Halves x, y;                                                         // in pixels on the screen
    std::uint8_t first_piece = no_one, covered = 0;                      // its outline; covered: nothing of it can be seen
    Halves cover_x, cover_y;                                             // where that was checked
};
inline constexpr int most_figures = 32, standing_layers = 0x80;          // 0x80-0x8F: sorted by how far down they stand

// A set of pictures in the graphics memory, shared by everybody who looks alike.
struct FigureSet { std::uint8_t users = 0, number = 0, palette = 0; Halves tiles; };

// People can stand behind trees and houses, which are part of the background.
// An invisible sprite in the shape of the scenery cuts them off there: the mask.
// It follows the figure's outline in pieces of one or more blocks of 16 x 16.
struct CoverPiece {
    std::uint8_t next = no_one, shape = 0, empty = 0;                    // empty: no scenery in front of this piece
    std::int8_t dx = 0, dy = 0;
    Halves mask;                                                         // where its graphics are, in units of 32
};
struct CoverPart { std::int8_t dx, dy; std::uint8_t shape; };            // as listed in the game's data

// The console shows 64 sprites. Places are counted from 32 and 64 pixels beyond the corner.
struct FigurePiece { std::uint16_t y = 0, x = 0, tiles = 0, look = 0; };
struct PicturePart { int dx, dy; std::uint8_t tiles, colours, look; };   // look: size and mirroring, as the console wants it
inline constexpr int most_figure_pieces = 64;
inline constexpr std::uint8_t last_piece = 0x7F;
struct PieceShape { int width, height; bool lower_half; };               // in blocks; lower_half: the first eight lines stay free
inline constexpr PieceShape piece_shapes[7] = {{1, 1, false}, {2, 1, false}, {1, 2, false}, {2, 2, false}, {1, 4, false}, {2, 4, false}, {1, 2, true}};

// Room in the graphics memory or among the palettes, in order.
struct Shelf {
    struct Space { std::uint8_t from, end; };
    std::vector<Space> spaces; int count = 0, last = 0, in_use = 0;      // `count` places for entries; `last` is where the room ends
    std::optional<int> take(int size, int first, bool even = false);
    std::optional<int> give_back(int from);                              // its size
};

// Sheets of eight mask blocks each.
struct MaskSheet { std::uint8_t at = 0, used = 0; };

// ---------------------------------------------------------------- the stage

struct Camera {
    int x = 0, y = 0;                                                    // in tiles
    std::uint8_t fine_x = 0, fine_y = 0;                                 // and pixels
    int first_x = 0, last_x = 0, first_y = 0, last_y = 0;
    int scroll_x = 0; std::uint8_t scroll_y = 0;                         // how far the picture has moved in all
    bool crossed = false;                                                // the last move up or left reached a new tile
};

// The next person to come on, as the script has set them up.
struct Newcomer { std::uint8_t layer, size, look, cover, speed, habit, patience, facing, stride; Halves x, y; };

// What the game's data says about people.
class SceneBook {
public:
    virtual ~SceneBook() = default;
    virtual std::uint8_t picture(std::uint8_t pose) const = 0;           // bit 7: leave it as it is
    virtual std::uint8_t cover(std::uint8_t number) const = 0;           // bit 7: none
    virtual std::vector<CoverPart> cover_parts(int cover) const = 0;
    virtual std::optional<std::vector<PicturePart>> parts(const Figure&) const = 0;          // of the picture it shows. None: no such picture
};

// The background as people see it. A tile's height says how far the thing on it
// rises above the ground: someone standing further down is in front of it.
struct Scenery {
    enum Kind { tile, beyond_the_screen, window } kind = tile;
    std::uint8_t look = 0;                                               // height, 0x40 nothing solid, 0x80 all solid
    std::array<std::uint8_t, 8> solid{};                                 // which pixels
};
class Backdrop {
public:
    virtual ~Backdrop() = default;
    virtual Scenery at(std::uint8_t x, std::uint8_t y) const = 0;        // in tiles on the screen
    virtual void draw_mask(int place, const std::array<std::uint16_t, 16>& rows) = 0;
};

class Scene {
public:
    std::array<Task, most_tasks> tasks;
    std::array<std::uint8_t, most_tasks + 2> next_task{};                // the last two are the ends of the list
    std::array<Figure, most_figures> figures;
    std::array<std::uint8_t, most_figures + 2> next_figure{};
    std::uint8_t figure_count = 0;
    std::array<FigureSet, 16> sets;
    std::array<CoverPiece, 96> pieces;
    std::array<std::uint8_t, 48> old_masks{};                            // no longer needed, but still on the screen
    std::array<MaskSheet, 16> sheets; int mask_blocks = 0;
    Shelf tiles, figure_palettes, scenery_palettes;
    Camera camera;
    std::array<std::uint8_t, 48> cast{};                                 // the script's people -> their tasks
    std::array<std::uint8_t, 5> party{};                                 // the leader first
    std::uint8_t newest_set = 0;
    std::array<std::uint8_t, most_tasks + 2> crowd{}; std::uint8_t crowd_size = 0;   // everybody others can bump into
    Newcomer newcomer{};
    int leader_x = 0, leader_y = 0; std::uint8_t facing = 0;
    std::uint8_t now = 0;                                                // whose turn it is
    std::uint8_t walk_speed = 0, leader_speed = 0;                       // of everyone, and of the leader
    bool frozen = false;                                                 // figures are packed away for a picture
    bool showing = false;                                                // the area can be seen
    const SceneBook* book = nullptr;

    // Tasks. None: no room, which stops the original.
    std::optional<int> start_task(int priority, Entry);
    void end_task(int);
    void yield(std::uint16_t address, int frames = 0) { tasks[now].next.address = address; if (frames) tasks[now].sleep = std::uint8_t(frames); }

    // Figures
    std::optional<int> add_figure(int layer);
    bool remove_figure(int);                                             // false: only the original can
    void sort_figures();
    void shift_figures(int dx, int dy);
    std::vector<FigurePiece> sprites(bool masks_in_front) const;               // everybody who can be seen, front to back
    bool drop_pieces(int first);
    bool drop_set(int);                                                  // one user less; the last one takes it along

    // People
    void turn(Task&, int way);
    void turn_politely(Task& t, int way) { if (t.habit != 0x15) turn(t, way); }        // statues stay as they are
    void face(int task, int way);                                        // for good: they will look there again
    void stand(Task&);
    void animate(Task&, int pixels);
    void step_ahead(Task&) const;                                        // the place it is walking to
    void move(Task&, int way, int pixels);
    void put_on_screen(const Task&);
    void place(Task&) const;                                             // where the script wants the newcomer
    std::pair<int, int> tile_of(const Task&) const;                      // from the figure, counted from the camera
    bool dress(Task&);                                                   // gives them a figure
    bool enter(int who, Entry walking);
    bool leave(int who);
    std::optional<int> join_party(Entry walking);
    bool leave_party();                                                  // the one at the end of the line
    bool to_wings(int task);                                             // task and figure disappear
    std::optional<int> person(int who, int self) const;                  // a script's number for somebody -> task
    void leave_crowd(int task);
private:
    std::optional<int> take_mask(int shape);                             // where
    bool give_back_mask(int shape, int place);
public:

    // Hiding behind scenery. `way` 8 = where it stands now, otherwise one tile on.
    bool cover(const Task&, int way, Backdrop&);
    bool outline(Figure&, int number, int x, int y);
    void look_behind(Figure&, Backdrop&);
    bool forget_old_masks();
    bool drop_masks();                                                   // all of them, while the figures are packed away
    bool renew_masks();

    // The camera. Each returns whether another row or column of map comes into view.
    bool scroll_right(int pixels), scroll_left(int pixels), scroll_down(int pixels), scroll_up(int pixels);
    static int too_far(int at, bool ahead);                              // how far to follow somebody at this place on the screen
};

// ---------------------------------------------------------------- people on their own

// The ground wherever it has been unpacked, not only near the screen.
class Land : public Ground {
public:
    virtual bool solid(int x, int y) const = 0;                          // places on the map
};

// Somebody nobody is moving: they stand, stroll, come along or keep watch.
enum class Acted { yes, saw_the_leader, unknown };                       // unknown: left to the original
class Passerby {
public:
    Passerby(Scene& stage, Task& me, const Land& ground, Random& random, std::uint8_t& manner) : s(stage), me(me), ground(ground), random(random), manner(manner) {}
    void arrive();
    Acted act(const Trail&, int goal_x, int goal_y);                     // might choose a way to go. The goal is where the leader is walking to
    std::optional<bool> other_way();                                     // after meeting an obstacle. None: left to the original
    bool free(int way) const;                                            // room for all of me one tile on?
    mutable int asked = -1;                                              // the last way that was tried
    int towards_leader() const;
    bool sees_leader() const;                                            // looks that way, and nothing is in between
private:
    Scene& s; Task& me; const Land& ground; Random& random; std::uint8_t& manner;
    void ahead(int turned, int ways);
    void come_on();
    struct Gap { std::uint8_t across, down, both; bool touching; };
    Gap gap(int goal_x, int goal_y) const;
    bool follow_trail(const Trail&);
    int random_of(int bits) { return random.byte() & bits; }
};

// How far from here to there, for "walk until". Nothing if it is behind.
int steps_to(int way, int x, int y, int goal);

} // namespace ed
