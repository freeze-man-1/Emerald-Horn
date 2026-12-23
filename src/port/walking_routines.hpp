// Connects the walking rules to the original's memory.
#pragma once
#include "../rules/casino.hpp"
#include "../rules/walking.hpp"
#include "rewritten_routines.hpp"

namespace ed {
namespace memory {

inline constexpr std::uint32_t
    leader_x = work(0x2068), leader_y = work(0x206A), camera_x = work(0x2046), camera_y = work(0x2048),
    camera_first_x = work(0x2F53), camera_last_x = work(0x2F51), camera_first_y = work(0x2F57), camera_last_y = work(0x2F55),
    own_tile_x = work(0x204C), own_tile_y = work(0x204E),
    current_task = work(0x202C), modes = work(0x2081), switches = work(0x2086),
    trail_head = work(0x2FF4), trail_x = stats(0xE318), trail_y = stats(0xE328), facing = work(0x2FEB),
    leader_speed = work(0x322E), pixels_moved = work(0x2FEA),
    people_count = work(0x2FE8), people = stats(0xE300), met = stats(0xEB84), asked_way = stats(0xEB83),
    last_way = in_code(0x6D, 0x69F4), turning_side = in_code(0x6D, 0x6A56), bump_order = in_code(0x6D, 0x6CE0),
    encounter_steps = in_code(0x6E, 0x7C93), encounter_kind = work(0x35A9), encounter_rank = work(0x35A8);

inline int word(std::span<const std::uint8_t> ram, std::uint32_t at) { return ram[at] | ram[at + 1] << 8; }

// What the game keeps about everybody who can walk.
struct TaskColumns { std::uint32_t x = work(0x2752), x_high = work(0x2778), y = work(0x279E), y_high = work(0x27C4), width = work(0x27EA), height = work(0x2810),
    places_behind = work(0x28CE), way = work(0x28F4), pixels_left = work(0x291A), speed = work(0x2940), rest = work(0x2966), sprite = work(0x298C); };
inline constexpr TaskColumns task;
inline constexpr int task_count = 0x26, sprite_count = 0x40;

} // namespace memory

// The map around the screen, and the people on it.
class MapGround : public Ground {
public:
    explicit MapGround(std::span<const std::uint8_t> ram) : ram(ram) {}
    // Places are counted from the camera and wrap like the original's bytes.
    bool wall(int x, int y) const override { return ground(x, y) & ram[memory::work(0x206E)]; }
    std::optional<int> person(int x, int y) const override {
        const int world_x = in_world(x, memory::camera_x), world_y = in_world(y, memory::camera_y);
        for (int i = ram[memory::people_count] - 1; i >= 0; --i) {
            const int who = ram[memory::people + i];
            if (who == ram[memory::current_task]) continue;
            const auto dx = std::uint16_t(world_x - (ram[memory::task.x + who] | ram[memory::task.x_high + who] << 8));
            const auto dy = std::uint16_t(world_y - (ram[memory::task.y + who] | ram[memory::task.y_high + who] << 8));
            if (dx < ram[memory::task.width + who] && dy < ram[memory::task.height + who]) return who;
        }
        return std::nullopt;
    }
private:
    std::span<const std::uint8_t> ram;
    static bool close_by(int at) { const auto place = std::int8_t(at); return place >= -8 && place < 40; }
    int in_world(int at, std::uint32_t camera) const { return std::uint16_t(memory::word(ram, camera) + std::int8_t(at)); }
    int ground(int x, int y) const {
        if (!close_by(x) || !close_by(y)) return ram[memory::work(0x2F5A)];
        // Sixteen squares of 16 x 16 tiles are kept in memory.
        const int wx = in_world(x, memory::camera_x), wy = in_world(y, memory::camera_y);
        const auto code = [&](int address) { return ram[memory::in_code(0x68, std::uint32_t(address))]; };
        const int square = (wy >> 4 & 3) * 4 + (wx >> 4 & 3), row = wy & 15;
        const int low = ((wx & 15) | code(0x4E4E + row)) + code(0x4E6E + square);
        const int high = code(0x4E5E + row) + code(0x4E7E + square) + (low >> 8);
        return ram[std::uint32_t(ram[memory::work(0x2042)]) << 13 | std::uint32_t((high << 8 | (low & 0xFF)) & 0x1FFF)];
    }
};

namespace routines {

// A sprite's tile, counted from the camera.
struct ScreenPlace { int x, y; };
inline std::optional<ScreenPlace> screen_place(Ram ram, int who) {
    if (who >= memory::task_count) return std::nullopt;
    const int sprite = ram[memory::task.sprite + who];
    if (sprite >= memory::sprite_count / 2) return std::nullopt;
    const auto tile = [&](std::uint32_t low, std::uint32_t scroll) {
        return std::int16_t((ram[low + sprite] | ram[low + 0x20 + sprite] << 8) + ram[scroll]) >> 3; };
    return ScreenPlace{tile(memory::work(0x2D01), memory::work(0x2025)), tile(memory::work(0x2D41), memory::work(0x2026))};
}

inline std::optional<Effects> leader_step(Ram ram, Registers in, const Tuning&) {
    const int who = ram[memory::current_task];
    const auto place = screen_place(ram, who);
    if (!place || in.a > 7) return std::nullopt;
    Effects out;
    out.writes.push_back({memory::asked_way, in.a});
    if (!(ram[memory::switches] & 1)) { out.carry = false; out.a = in.a; return out; }     // walls are off
    Walker me{std::uint8_t(place->x), std::uint8_t(place->y), ram[memory::task.width + who], ram[memory::task.height + who]};
    if (!me.width || !me.height || me.width > 8 || me.height > 8) return std::nullopt;
    Meetings met; std::copy_n(ram.begin() + memory::met, met.who.size(), met.who.begin());
    Turning turning{ram[memory::last_way], ram[memory::turning_side]};
    if (turning.side > 1 || turning.last_way > 7) return std::nullopt;
    const MapGround ground(ram);
    const auto step = StepFinder(ground, me, met).find(in.a, turning);
    for (std::size_t i = 0; i < met.who.size(); ++i) if (met.who[i] != ram[memory::met + i]) out.writes.push_back({std::uint32_t(memory::met + i), met.who[i]});
    out.writes.push_back({memory::last_way, turning.last_way});
    out.writes.push_back({memory::turning_side, turning.side});
    // Someone standing still in the way is asked to react.
    for (const int other : step.bumped) if (!ram[memory::task.pixels_left + other]) out.writes.push_back({std::uint32_t(memory::task.way + other), std::uint8_t(ram[memory::bump_order] | in.a)});
    out.carry = !step.way;
    if (step.way) out.a = std::uint8_t(*step.way);
    return out;
}

inline std::optional<Effects> advance_frame(Ram ram, Registers in, const Tuning& tuning) {
    if (in.x >= memory::task_count) return std::nullopt;
    Motion m{ram[memory::task.speed + in.x], ram[memory::task.rest + in.x], ram[memory::task.pixels_left + in.x]};
    const int pixels = advance(m, ram[memory::task.way + in.x] & 1, ram[memory::modes] & 1, ram[memory::in_code(0x6D, 0x6458)], tuning.walking);
    Effects out;
    out.writes = {{memory::task.rest + in.x, m.rest}, {memory::task.pixels_left + in.x, m.pixels_left}, {memory::pixels_moved, std::uint8_t(pixels)}};
    out.a = std::uint8_t(pixels); out.zero = !pixels;
    return out;
}

inline std::optional<Effects> take_step(Ram ram, Registers in, const Tuning&) {
    if (in.x >= memory::task_count) return std::nullopt;
    const auto go = ways[ram[memory::task.way + in.x] & 7];
    const int x = (ram[memory::task.x + in.x] | ram[memory::task.x_high + in.x] << 8) + go.x, y = (ram[memory::task.y + in.x] | ram[memory::task.y_high + in.x] << 8) + go.y;
    Effects out; out.y = ram[memory::task.way + in.x] & 7;
    out.writes = {{memory::task.x + in.x, std::uint8_t(x)}, {memory::task.x_high + in.x, std::uint8_t(x >> 8)}, {memory::task.y + in.x, std::uint8_t(y)}, {memory::task.y_high + in.x, std::uint8_t(y >> 8)}};
    return out;
}

inline Trail read_trail(Ram ram) {
    Trail t; t.head = ram[memory::trail_head] & 15;
    for (int i = 0; i < 16; ++i) { t.x[i] = ram[memory::trail_x + i]; t.y[i] = ram[memory::trail_y + i]; }
    return t;
}
inline Effects write_trail(Ram ram, const Trail& t) {
    Effects out; out.writes.push_back({memory::trail_head, t.head});
    for (int i = 0; i < 16; ++i) {
        if (ram[memory::trail_x + i] != t.x[i]) out.writes.push_back({std::uint32_t(memory::trail_x + i), t.x[i]});
        if (ram[memory::trail_y + i] != t.y[i]) out.writes.push_back({std::uint32_t(memory::trail_y + i), t.y[i]});
    }
    return out;
}

inline std::optional<Effects> leave_footprint(Ram ram, Registers in, const Tuning&) {
    if (in.x >= memory::task_count) return std::nullopt;
    auto t = read_trail(ram); t.add(ram[memory::task.x + in.x], ram[memory::task.y + in.x]);
    auto out = write_trail(ram, t); out.y = t.head;
    return out;
}

inline std::optional<Effects> line_up_party(Ram ram, Registers, const Tuning&) {
    if (ram[memory::facing] > 7) return std::nullopt;
    auto t = read_trail(ram); t.line_up(ram[memory::leader_x], ram[memory::leader_y], ram[memory::facing]);
    return write_trail(ram, t);
}

inline std::optional<Effects> follow_leader(Ram ram, Registers in, const Tuning&) {
    const int who = ram[memory::current_task];
    const auto place = screen_place(ram, who);
    if (!place || in.x != who) return std::nullopt;
    const int x = std::uint16_t(memory::word(ram, memory::camera_x) + place->x), y = std::uint16_t(memory::word(ram, memory::camera_y) + place->y);
    const auto step = follow(read_trail(ram), ram[memory::task.places_behind + who], x, y, ram[memory::leader_speed]);
    Effects out; out.carry = step.way.has_value(); out.x = std::uint8_t(who);
    out.writes = {{memory::own_tile_x, std::uint8_t(x)}, {memory::own_tile_x + 1, std::uint8_t(x >> 8)}, {memory::own_tile_y, std::uint8_t(y)}, {memory::own_tile_y + 1, std::uint8_t(y >> 8)}};
    if (step.speed) out.writes.push_back({memory::task.speed + who, *step.speed});
    if (step.way) { out.a = std::uint8_t(*step.way); out.writes.push_back({memory::task.way + who, *out.a}); }
    return out;
}

inline std::optional<Effects> check_encounter(Ram ram, Registers, const Tuning& tuning) {
    Effects out; out.carry = false;
    if (!(ram[memory::switches] & 8)) return out;                                // the debug menu's ENCNT
    Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    auto steps = ram[memory::encounter_steps];
    out.carry = encounter(steps, ram[memory::encounter_kind], ram[memory::stats(0xE99D)], ram[memory::encounter_rank], random, tuning.walking);
    out.writes = {{memory::encounter_steps, steps}, {memory::random_low, random.low}, {memory::random_high, random.high}};
    return out;
}

inline std::optional<Effects> place_camera(Ram ram, Registers, const Tuning&) {
    const auto start = [&](std::uint32_t leader, std::uint32_t first, std::uint32_t last) {
        return camera_start(std::int16_t(memory::word(ram, leader)), std::int16_t(memory::word(ram, first)), std::int16_t(memory::word(ram, last))); };
    const int x = start(memory::leader_x, memory::camera_first_x, memory::camera_last_x), y = start(memory::leader_y, memory::camera_first_y, memory::camera_last_y);
    Effects out;
    out.writes = {{memory::camera_x, std::uint8_t(x)}, {memory::camera_x + 1, std::uint8_t(x >> 8)}, {memory::camera_y, std::uint8_t(y)}, {memory::camera_y + 1, std::uint8_t(y >> 8)}};
    return out;
}

inline std::optional<Effects> slot_machine(Ram ram, Registers, const Tuning&) {
    Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    const auto prize = spin(random);
    Effects out; out.x = prize;
    out.writes = {{memory::work(0x2CFA), prize}, {memory::random_low, random.low}, {memory::random_high, random.high}};
    return out;
}

} // namespace routines

inline constexpr Routine walking_table[] = {
    {"leader step",    0x6D, 0x69EC, {0x8D,0x83,0xEB,0x0F,0x86,0x49,0x48,0xC9}, routines::leader_step},
    {"walk a frame",   0x6D, 0x6432, {0xBD,0x40,0x29,0xB3,0x01,0xF4,0x28,0xF0}, routines::advance_frame},
    {"take step",      0x6D, 0x65C1, {0xBD,0xF4,0x28,0x29,0x07,0xA8,0xB9,0xE7}, routines::take_step},
    {"footprint",      0x6D, 0x6909, {0xAD,0xF4,0x2F,0x1A,0x29,0x0F,0x8D,0xF4}, routines::leave_footprint},
    {"follow leader",  0x6D, 0x6600, {0x20,0xB0,0x65,0xAD,0xF4,0x2F,0x38,0xFD}, routines::follow_leader},
    {"line up",        0x6D, 0x63D5, {0xA2,0x0F,0x8E,0xF4,0x2F,0xA5,0x68,0x9D}, routines::line_up_party},
    {"place camera",   0x6D, 0x6314, {0xA5,0x68,0x38,0xE9,0x0F,0x85,0x46,0xAA}, routines::place_camera},
    {"encounter check",0x6E, 0x7C94, {0x3F,0x86,0x15,0xEE,0x93,0x7C,0x20,0x94}, routines::check_encounter},
    {"slot machine",   0x69, 0x629A, {0x20,0x1E,0x3B,0x2C,0xBA,0xE0,0x85,0x10}, routines::slot_machine},
};

} // namespace ed
