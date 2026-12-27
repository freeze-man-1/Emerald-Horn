// The picture of a fight: fighters walking, trembling and fading, things that
// fly, the arrow over whoever's turn it is, and the player's own turn. The
// rules of the fight are elsewhere (turn_player.hpp).
//
// Every fighter, everything that flies and the arrow have a task of their own.
// As in direction_routines.hpp a task leaves its place where the original
// would, so a saved game fits both.
#pragma once
#include "../rules/battle_figures.hpp"
#include "direction_routines.hpp"
#include "live_routine.hpp"
#include "rewritten_routines.hpp"
#include <array>

namespace ed::fight {
using namespace stage_memory;
using directions::game, directions::keep, directions::wait, directions::my_turn, directions::task_over, directions::to_picture, directions::hand_over;
using Memory = std::span<std::uint8_t>;

inline constexpr std::uint32_t
    effects_running = work(0x35E2), last_effect_shown = work(0x35E3), action = work(0x35BC), points = memory::points_left, frame_count = work(0x2241), buttons = work(0x2228), pressed = work(0x222D),
    pressed_since = work(0x2634), pressed_so_far = work(0x35BB), wanted_way = stats(0xEB83), stepper = work(0x3225),
    pixels_a_frame = in_code(0x70, 0x6D89), step_length = in_code(0x70, 0x6D36), step_pixels = work(0x2FEA), fading_row = in_code(0x70, 0x7006),
    shake_x_low = in_code(0x70, 0x714C), shake_x_high = in_code(0x70, 0x7158), fade_pause = in_code(0x70, 0x71ED);

inline bool hurried(Ram ram) { return !language::is_japanese() && ram[buttons] & 1; }        // button I held: no pauses, fewer pictures
inline bool kept_hurrying(Ram ram) { return !language::is_japanese() && ram[in_code(0x6C, 0x7F3F)] & 1; }
inline std::uint8_t& fighter(Memory ram, std::uint32_t column, int who) { return ram[stats(column) + std::uint32_t(who)]; }
inline std::uint8_t status_of(Ram ram, int who) { return ram[stats(0xE95C) + std::uint32_t(who)]; }

// Someone's or something's task and figure.
struct Actor {
    Memory ram; int task;
    explicit Actor(Memory ram) : ram(ram), task(ram[now]) {}
    Actor(Memory ram, int task) : ram(ram), task(task) {}
    std::uint8_t& at(int column) const { return ram[work(std::uint32_t(column)) + std::uint32_t(task)]; }
    std::uint8_t& of_figure(int column) const { return ram[work(std::uint32_t(column)) + at(0x298C)]; }
    std::uint8_t& picture() const { return of_figure(0x2CA1); }
    std::uint8_t& flags() const { return of_figure(0x2CC1); }
    int x() const { return of_figure(0x2D01) | of_figure(0x2D21) << 8; }
    int y() const { return of_figure(0x2D41) | of_figure(0x2D61) << 8; }
    void x(int v) const { of_figure(0x2D01) = std::uint8_t(v); of_figure(0x2D21) = std::uint8_t(v >> 8); }
    void y(int v) const { of_figure(0x2D41) = std::uint8_t(v); of_figure(0x2D61) = std::uint8_t(v >> 8); }
    void show(bool visible) const { if (visible) flags() &= 0xFE; else flags() |= 1; }
    bool valid() const { return at(0x298C) < most_figures && of_figure(0x2D81) < 16; }
};
inline int place_on_screen(Ram ram, std::uint8_t tile, bool down) { return std::int8_t(tile) * 8 - ram[work(down ? 0x2026 : 0x2025)]; }

// ---------------------------------------------------------------- a fighter

struct Fighter : Actor {
    using Actor::Actor;
    std::uint8_t &who = at(0x272C), &order = at(0x2752), &frames_left = at(0x27C4), &effect_left = at(0x2882),
        &clock = at(0x2778), &pose = at(0x28F4), &poses = at(0x291A),
        &blink = at(0x2810), &hurt = at(0x27EA), &look = at(0x2836),
        &thrown_to = at(0x2940), &swinging = at(0x28A8), &calm = at(0x28CE);
    bool ready() const { return who < combatant_count && valid() && poses < 4; }

    void move_pictures() const {
        if (status_of(ram, who) & (status::asleep | status::frozen) || ++clock < 12) return;
        clock = 0;
        if (++pose >= 4) pose = 0;
        const auto next = [&] { return ram[in_code(0x70, 0x6E2D + poses * 4u + pose)]; };
        if (next() & 0x80) pose = 0;
        picture() = next();
    }
    // Of the invisible, friends can be seen half of the time.
    void appear() const { show(!(status_of(ram, who) & status::invisible) || (who < party_slots && ram[frame_count] & 1)); }

    void recolour(std::uint8_t wanted) const { if (wanted == look) return; look = wanted; recolour_again(); }
    void recolour_again() const {
        const auto kind = Look(look < looks ? look : 0);
        if (const auto row = shade_row(kind)) ram[fading_row] = *row;
        const LookTables tables{ram.subspan(in_code(0x70, 0x6FA6), 64), ram.subspan(in_code(0x70, 0x701B), 257)};
        const auto palette = std::uint32_t(memory::word(ram, work(0x2220)) + (ram[work(0x2C3D) + of_figure(0x2D81)] | 0x10) * 32);
        for (std::uint32_t i = 0; i < 16; ++i) {
            const auto from = stats(palette - 0x3600 + 0xF000 + i * 2), to = work(palette + i * 2);
            const auto colour = fight::recolour(kind, int(i), std::uint16_t(memory::word(ram, from)), ram[frame_count], ram[fading_row], tables);
            ram[to] = std::uint8_t(colour); ram[to + 1] = std::uint8_t(colour >> 8);
        }
        if (ram[picture_modes] & 0x40) ram[colours_changed] = 2;
    }
    void fade(int shade) const { ram[fading_row] = std::uint8_t(shade * 2 + 0x3C); recolour_again(); }
    void usual_colours() const { recolour(status_of(ram, who) & status::frozen ? std::uint8_t(Look::frozen) : 0); }
    // The weak and the frozen are tinted, the weak only half of the time. Whoever has just been hit flashes.
    void blink_colours() const {
        if (ram[fades_running] | ram[memory::outcome] || ++blink & 3) return;
        const bool now_different = blink & 4;
        if (hurt) { if (const auto kind = ram[in_code(0x70, 0x6EF4) + std::uint8_t(hurt * 2 + now_different)]; kind != 0xFE) recolour(kind); else usual_colours(); return; }
        const auto word = [&](std::uint32_t low, std::uint32_t high) { return fighter(ram, low, who) | fighter(ram, high, who) << 8; };
        if (word(0xE87F, 0xE88C) < word(0xEABB, 0xEAC8) >> 2 && now_different) recolour(std::uint8_t(Look::weak)); else usual_colours();
    }
    void live() const { move_pictures(); appear(); blink_colours(); }

    void take_cell(int way) const { const auto go = offsets[way & 7]; auto &cx = fighter(ram, 0xE817, who), &cy = fighter(ram, 0xE824, who); cx = std::uint8_t(cx + go.x); cy = std::uint8_t(cy + go.y); }
    void walk_pixels(int way) const { const auto go = offsets[way & 7]; const int n = ram[pixels_a_frame]; ram[step_pixels] = std::uint8_t(n); if (go.x) x(x() + go.x * n); if (go.y) y(y() + go.y * n); }
    void set_pace(bool fast) const { ram[pixels_a_frame] = fast ? 8 : 2; }
};

inline bool fighter_ready(Machine& m) { return my_turn(m) && m.cpu.mpr[3] == 0x70 && Fighter(game(m)).ready(); }

// Nothing to do any more: waits for the next order.
inline bool stand(Machine& m, unsigned cycles) {
    const Fighter f(game(m)); f.order = waiting;
    Loaded stage(f.ram); auto& figure = stage.figures[f.at(0x298C)];
    if (figure.flags & figure_flag::among_scenery) {
        const int size = f.at(0x279E);
        if (size > 2 || (!stage.frozen && !stage.outline(figure, f.ram[in_code(0x70, 0x6D7D) + size], figure.x, figure.y))) { m.cpu.x = std::uint8_t(f.task); m.cpu.pc = 0x6D10; m.spend(20); return true; }       // no room: let the original stop
        Picture picture(m); stage.look_behind(figure, picture); cycles += 3000;
    }
    return wait(m, stage, 0x6D16, cycles);
}
inline bool rest(Machine& m, int address, unsigned cycles) { Loaded stage(game(m)); return wait(m, stage, address, cycles); }
inline bool effect_over(Machine& m, unsigned cycles) { --game(m)[effects_running]; return stand(m, cycles); }

inline bool fighter_arrives(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.clock = f.blink = f.who;
    return rest(m, 0x6D09, 60);
}
inline bool fighter_stands(Machine m) { return fighter_ready(m) && stand(m, 300); }
inline bool swing_starts(Machine& m) {
    const Fighter f(game(m));
    if (hurried(f.ram)) return rest(m, 0x7227, 60);
    f.swinging = 0x1F; return rest(m, 0x7217, 80);
}
inline bool fighter_frame(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); const auto ram = f.ram;
    if (!(f.order & 0x80) && f.order >= 15) return false;
    f.live();
    const bool fast = hurried(ram);
    switch (f.order) {
    default:
        if (f.order & 0x80) { m.go_back(); m.spend(400); return true; }
        f.take_cell(f.order);
        ram[step_length] = f.frames_left = fast ? 1 : 4; f.set_pace(fast);
        return rest(m, 0x6D3D, 500);
    case 8: case 9:                                              // sparks, while casting
        f.look = f.order == 8 ? 3 : 4; f.effect_left = fast ? 5 : 60;
        return rest(m, 0x70AC, 450);
    case 10:                                                     // defeated: fades away
        f.look = std::uint8_t(Look::fading); f.effect_left = fast ? 0 : 16; ram[fade_pause] = fast ? 0 : 3;
        m.cpu.a = f.who < party_slots ? 0x10 : 0x14;
        { Loaded stage(ram); return hand_over(m, stage, 0x4ACD, 400, 0x71EC); }
    case 11:                                                     // hit
        f.hurt = 2; f.effect_left = fast ? 5 : 60; ram[shake_x_low] = std::uint8_t(f.x()); ram[shake_x_high] = std::uint8_t(f.x() >> 8);
        return rest(m, 0x70E4, 450);
    case 12: {                                                   // appears
        f.look = std::uint8_t(Look::fading); f.effect_left = 0;
        Loaded stage(ram); return wait(m, stage, 0x71BC, 450, 3); }
    case 13: return swing_starts(m);
    case 14:                                                     // thrown back by a cell
        f.hurt = 2; f.take_cell(f.thrown_to); f.effect_left = fast ? 5 : 60; f.frames_left = fast ? 1 : 4; f.set_pace(fast);
        return rest(m, 0x7179, 500);
    }
}
inline bool fighter_walks(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.live(); f.walk_pixels(f.order);
    if (--f.frames_left) return rest(m, 0x6D3D, 500);
    f.set_pace(false); return stand(m, 900);
}
inline bool fighter_sparks(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.recolour_again(); f.move_pictures();
    if (--f.effect_left) return rest(m, 0x70AC, 2500);
    f.usual_colours(); return effect_over(m, 5000);
}
inline bool fighter_shakes(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.blink_colours(); f.move_pictures(); f.appear();
    if (f.effect_left >= 40) f.x((f.ram[shake_x_low] | f.ram[shake_x_high] << 8) + (f.effect_left == 40 ? 0 : f.effect_left & 2 ? -2 : 2));
    if (--f.effect_left) return rest(m, 0x70E4, 600);
    f.hurt = 0; f.usual_colours(); return effect_over(m, 2000);
}
inline bool fades_away(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.fade(f.effect_left);
    if (!(--f.effect_left & 0x80)) { Loaded stage(f.ram); return wait(m, stage, 0x71F1, 3000, f.ram[fade_pause]); }
    f.flags() |= figure_flag::hidden; return effect_over(m, 3500);
}
inline bool fades_in(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.fade(f.effect_left);
    if (++f.effect_left < 17) { Loaded stage(f.ram); return wait(m, stage, 0x71BC, 3000, 3); }
    f.recolour(0); return effect_over(m, 5000);
}
inline bool fighter_swings(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); const auto wave = f.ram.subspan(in_code(0x70, 0x7265), 32);
    f.x(f.x() + swing(wave, std::uint8_t(f.swinging - 12), f.calm)); f.y(f.y() + swing(wave, std::uint8_t(f.swinging - 4), f.calm));
    if (!(--f.swinging & 0x80)) return rest(m, 0x7217, 300);
    if (--f.effect_left) { f.swinging = 0x1F; return rest(m, 0x7217, 330); }
    return rest(m, 0x7227, 330);
}
inline bool swing_over(Machine m) { return fighter_ready(m) && effect_over(m, 300); }
inline bool fighter_thrown(Machine m) {
    if (!fighter_ready(m)) return false;
    const Fighter f(game(m)); f.blink_colours(); f.move_pictures(); f.appear();
    if (f.effect_left && !--f.effect_left) { f.hurt = 0; f.usual_colours(); --f.ram[effects_running]; }
    if (f.frames_left) { f.walk_pixels(f.thrown_to); --f.frames_left; }
    if (f.effect_left | f.frames_left) return rest(m, 0x7179, 600);
    f.set_pace(false); return stand(m, 900);
}

// ---------------------------------------------------------------- magic, arrows and beams

struct Effect : Actor {
    using Actor::Actor;
    std::uint8_t &what = at(0x272C), &from = at(0x2752), &to = at(0x2778), &from_figure = at(0x27EA), &to_figure = at(0x2810), &frames_left = at(0x28F4), &flies = at(0x285C), &size = at(0x2836),
        &start_x = at(0x2882), &start_y = at(0x28A8), &film_low = at(0x2B2E), &film_high = at(0x2B08), &film_at = at(0x2AE2), &picture_left = at(0x2ABC);
    Flight flight() const { return {at(0x291A), at(0x2940), at(0x28CE), frames_left, at(0x2A4A), at(0x2A70), at(0x2A96), backwards()}; }
    std::uint8_t& backwards() const { return at(0x2966); }       // the upper bit of the way is the one across, as in Flight
    bool ready() const { return valid(); }

    // Its pictures: how long, which one; 0 ends, $FF goes back to a place.
    void move_pictures() const {
        if (!picture_left) {
            const auto byte = [&](std::uint8_t at) { return ram[in_code(0x70, std::uint32_t((film_low | film_high << 8) + at))]; };
            auto place = film_at;
            for (int guard = 0; byte(place) == 0xFF && guard < 9; ++guard) place = byte(std::uint8_t(place + 1));
            if (!byte(place)) return;
            picture_left = byte(place); picture() = byte(std::uint8_t(place + 1)); show(true); film_at = std::uint8_t(place + 2);
        }
        --picture_left;
    }
    // Beams go right through: everybody they touch is marked.
    void touch() const {
        int width = size >> 4, height = size & 15;
        const auto tile = [](int at) { return std::uint8_t(std::int16_t(at) >> 3); };
        auto left = std::uint8_t(tile(x() + ram[work(0x2025)]) - 11), top = std::uint8_t(tile(y() + ram[work(0x2026)]) - 2);
        const auto cut = [](std::uint8_t& start, int& length) { if (start & 0x80) { length = std::uint8_t(length + start); start = 0; } };
        if (what == 0xFC) {                                      // grows; the original looks at a wrong figure's picture for that
            width = std::uint8_t(width + 2 * (ram[work(0x2CA1) + size] - 14));
            left = std::uint8_t(left - (width >> 1)); cut(left, width);
        } else { cut(left, width); cut(top, height); }
        for (int who = 0; who < combatant_count; ++who) {
            if (!fighter(ram, 0xE80A, who) || status_of(ram, who) & status::defeated) continue;
            if (within(left, width, fighter(ram, 0xE817, who), fighter(ram, 0xE983, who)) && within(top, height, fighter(ram, 0xE824, who), fighter(ram, 0xE990, who))) fighter(ram, 0xE94F, who) |= marks::touched_by_beam;
        }
    }
    // Do two stretches of cells meet? Places wrap around at 256.
    static bool within(std::uint8_t at, int length, std::uint8_t other, std::uint8_t other_length) {
        const auto distance = std::uint8_t(at - other);
        return distance & 0x80 ? distance + std::uint8_t(length) > 256 : distance < other_length;
    }
};
inline bool effect_ready(Machine& m) { return my_turn(m) && m.cpu.mpr[3] == 0x70 && Effect(game(m)).ready(); }

// The task ends and its pictures are given back.
inline bool effect_ends(Machine& m, unsigned cycles) {
    const auto ram = game(m); Loaded stage(ram); auto& me = stage.me();
    stage.also(effects_running, ram[effects_running] - 1);
    if (!stage.drop_set(stage.figures[me.figure].set) || !stage.remove_figure(me.figure)) { m.cpu.x = ram[now]; m.cpu.pc = 0x7A0E; m.spend(20); return true; }
    return task_over(m, stage, cycles);
}
inline constexpr int next_picture = 0x7A06;
template <bool down> int on_its_way() { return down ? language::either(0x7B01, 0x7AFC) : language::either(0x7AC2, 0x7ABD); }
inline bool effect_stays(Machine m) {                            // on its target
    if (!effect_ready(m)) return false;
    const Effect e(game(m)); e.move_pictures();
    return --e.frames_left ? rest(m, next_picture, 300) : effect_ends(m, 1500);
}
inline std::pair<std::uint8_t, std::uint8_t> middle_of(const Effect& e, int who) {
    const auto place = [&](std::uint32_t at, std::uint32_t length, int own) { return std::uint8_t((std::int8_t(fighter(e.ram, length, who) - own) >> 1) + fighter(e.ram, at, who)); };
    return {place(0xE817, 0xE983, e.size >> 4), place(0xE824, 0xE990, e.size & 15)};
}
template <bool down> bool effect_flies(Machine m) {
    if (!effect_ready(m)) return false;
    const Effect e(game(m)); auto flight = e.flight(); const auto ram = e.ram;
    const auto go = [&](std::uint8_t pixels, bool across) { const int n = Flight::directed(pixels, flight.backwards & (across ? 2 : 1)); if (across) e.x(e.x() + n); else e.y(e.y() + n); };
    unsigned cycles = 0;
    do {
        e.move_pictures(); e.touch(); go(2, !down);
        const auto slope = divide(std::uint8_t(flight.shorter * 2 + flight.turn), flight.longer);
        go(slope.quotient, down); flight.turn = slope.rest;
        go(flight.rise(ram[in_code(0x70, 0x7BB1)]), down); cycles += 1500;
        if (!--flight.moves_left) return effect_ends(m, cycles + 1200);
    } while (hurried(ram) || kept_hurrying(ram));
    return rest(m, on_its_way<down>(), cycles);
}
// The figure is there (its number in A): puts it into place.
inline bool effect_starts(Machine m) {
    if (!my_turn(m) || m.cpu.mpr[3] != 0x70 || m.cpu.a >= most_figures) return false;
    const auto ram = game(m); const Effect e(ram); 
    // Whoever it is meant for may be gone: a second beam still has the target that the first one defeated. They
    // keep their place on the field; their figure's number then means nothing, and beams don't ask for it.
    if (ram[work(0x2D81) + m.cpu.a] > 15 || e.flies > 1) return false;
    const auto* entry = &ram[in_code(0x70, 0x7D53)]; int number = 0;
    while (number < 22 && entry[number * 5] != ram[action]) ++number;
    if (number == 22) return false;                              // nothing to show: the original has never needed that
    entry += number * 5;
    e.at(0x298C) = m.cpu.a;
    ram[work(0x3230)] = entry[1]; e.film_low = entry[2]; e.film_high = entry[3]; e.film_at = e.picture_left = 0;
    e.frames_left = hurried(ram) ? 5 : entry[4];
    ram[in_code(0x70, 0x7BA5)] = std::uint8_t(-(e.frames_left >> 1)); ram[in_code(0x70, 0x7BB1)] = e.frames_left >> 2;
    if (!e.flies) { const auto figure = [&](int column) { return ram[work(std::uint32_t(column)) + e.to_figure]; }; e.x(figure(0x2D01) | figure(0x2D21) << 8); e.y(figure(0x2D41) | figure(0x2D61) << 8); return rest(m, next_picture, 900); }
    e.size = entry[1];
    for (int who = 0; who < combatant_count; ++who) fighter(ram, 0xE94F, who) &= std::uint8_t(~marks::touched_by_beam);
    const auto [x, y] = middle_of(e, e.from); e.start_x = x; e.start_y = y;
    e.x(place_on_screen(ram, std::uint8_t(x + 11), false)); e.y(place_on_screen(ram, std::uint8_t(y + 2), true));
    const auto what = e.what; const bool beam = what == 0x38 || what == 0xFC || what == 9 || what == 0xFB;      // straight ahead
    auto [to_x, to_y] = middle_of(e, beam ? e.from : e.to);
    if (beam) to_y = e.from < party_slots ? 0 : 17;
    auto flight = e.flight(); const bool down = flight.aim(to_x - x, to_y - y, ram[in_code(0x70, 0x7BA5)]); const int way_on = down ? on_its_way<true>() : on_its_way<false>();
    if (hurried(ram) || kept_hurrying(ram)) { m.cpu.x = std::uint8_t(e.task); m.cpu.pc = std::uint16_t(way_on); m.spend(2000); return true; }
    return rest(m, way_on, 2000);
}

// "Shows magic glowing": the whole picture turns to its negative and back, ten times.
inline void turn_negative(Memory ram) {
    ram[fades_running] ^= 0x80; ram[colours_changed] = 2;
    for (std::uint32_t i = 0; i < 0x400; ++i) ram[work(0x3600 + i)] ^= i & 1 ? 1 : 0xFF;
}
inline bool glow_frame(Machine m) {
    if (!my_turn(m) || m.cpu.mpr[3] != 0x70) return false;
    const Actor me(game(m)); const auto ram = me.ram;
    if (!--me.at(0x28F4)) { Loaded stage(ram); stage.also(effects_running, ram[effects_running] - 1); return task_over(m, stage, 400); }
    turn_negative(ram); Loaded stage(ram); return wait(m, stage, language::either(0x7976, 0x7977), 9000, 3);
}
inline bool glow_starts(Machine m) {
    if (!my_turn(m) || m.cpu.mpr[3] != 0x70) return false;
    const Actor me(game(m)); const auto ram = me.ram;
    if (hurried(ram)) { Loaded stage(ram); stage.also(effects_running, ram[effects_running] - 1); return task_over(m, stage, 400); }
    me.at(0x28F4) = 10; turn_negative(ram); Loaded stage(ram); return wait(m, stage, language::either(0x7976, 0x7977), 9000, 3);
}

// ---------------------------------------------------------------- whose turn it is

inline std::uint8_t with_palette(std::uint8_t high, int palette) { return std::uint8_t((high & 15) | palette << 4); }
// Marks a party member's part of the panel, or takes the mark away.
inline void mark_panel(Machine& m, int place, bool on) {
    const auto ram = game(m); const int palette = on ? ram[in_code(0x6D, 0x782F)] & 15 : 0; auto& picture = *m.bus.vdc.vram;
    ram[in_code(0x6D, 0x786D)] = std::uint8_t(palette << 4);
    const int top = ram[in_code(0x6D, 0x78C2) + std::uint32_t(place)] / 2;
    ram[work(0x2071)] = 0; ram[work(0x2072)] = std::uint8_t(top * 2 + 8);
    for (int row = top; row < top + 4; ++row) for (int column = 0; column < 10; ++column) { const int at = background_cell(ram, column, row); to_picture(m, at, std::uint16_t((picture[std::size_t(at)] & 0xFFF) | palette << 12)); }
}
// The points left, in the figure below the arrow. The ten digits share tiles: two next to each other in one, eight lines each.
inline void draw_points(Machine& m, int digit, bool right) {
    auto& picture = *m.bus.vdc.vram; const int from = 0x0D40 + ((digit & 0xFC) << 4 & 0xFF) + (digit & 2 ? 8 : 0);
    for (int plane = 0; plane < 4; ++plane) for (int line = 0; line < 8; ++line) {
        const int at = 0x0D00 + plane * 16 + line; const auto two = picture[std::size_t(from + plane * 16 + line)], old = picture[std::size_t(at)];
        const int drawn = digit & 1 ? two & 0xFF : two >> 8;
        to_picture(m, at, std::uint16_t(right ? (old & 0xFF00) | drawn : (old & 0xFF) | drawn << 8));
    }
}
inline bool arrow_frame(Machine m) {
    if (!my_turn(m) || m.cpu.mpr[3] != 0x70) return false;
    const Actor arrow(game(m)); const auto ram = arrow.ram; const int actor = ram[memory::attacker];
    auto &marked = arrow.at(0x2778), &frames = arrow.at(0x279E);
    if (actor == 0xFF || !arrow.valid() || (actor >= combatant_count && actor < 0x80)) return false;
    ++frames;
    int place = actor;
    if (actor < party_slots) { const auto order = ram.subspan(work(0x3226), party_slots); place = int(std::find(order.begin(), order.end(), actor) - order.begin()); if (place == party_slots) return false; }
    if (place != marked) { if (marked < party_slots) mark_panel(m, marked, false); marked = std::uint8_t(place); frames = 0; }
    if (place < party_slots) mark_panel(m, place, true);
    if (actor & 0x80) arrow.show(false);
    else {                                                       // below them, or above if there is no room
        const Actor f(ram, ram[stats(0xEB4A) + std::uint32_t(actor)]); const auto figure = f.at(0x298C); ram[in_code(0x70, 0x7F52)] = figure;
        const int width = fighter(ram, 0xE983, actor) * 4 & 0xFF, height = fighter(ram, 0xE990, actor); const bool above = std::uint8_t(height + fighter(ram, 0xE824, actor) + 2) >= 19;
        ram[in_code(0x70, 0x7F71)] = above ? 4 : 3;
        arrow.x(f.x() + (width >= 8 ? width - 8 : 0)); arrow.y((f.y() & 0xFF00) + ((f.y() + (above ? 0xF0 : height * 8)) & 0xFF));
        arrow.show(true); arrow.picture() = above ? 4 : 3;
    }
    const auto left = divide(ram[points], 10); draw_points(m, left.quotient, false); draw_points(m, left.rest, true);
    return rest(m, 0x7E8E, 900);
}

// ---------------------------------------------------------------- what the rules ask to see

// Something appears: glows, flies from the actor to the target, or stays on the target.
inline bool effect_task(Machine& m, int address, int flies) {
    const auto ram = game(m); Loaded stage(ram); const int actor = ram[memory::attacker], target = ram[memory::target];
    const auto task = stage.start_task(stage.me().priority, {0x70, std::uint16_t(address)});
    if (!task) return false;
    stage.also(latest_task, *task); stage.also(effects_running, ram[effects_running] + 1);
    if (flies >= 0) stage.also(last_effect_shown, 0);
    keep(m, stage);
    if (flies >= 0) {
        const Effect e(ram, *task); const auto figure = [&](std::uint8_t of) { return ram[work(0x298C) + of]; };
        auto &from_task = e.at(0x279E), &to_task = e.at(0x27C4);
        e.what = ram[action]; e.from = std::uint8_t(actor); from_task = ram[stats(0xEB4A) + std::uint32_t(actor)]; e.from_figure = figure(from_task);
        e.to = std::uint8_t(target); to_task = ram[stats(0xEB4A) + std::uint32_t(target)]; e.to_figure = figure(to_task); e.flies = std::uint8_t(flies);
    }
    m.cpu.x = std::uint8_t(*task); m.go_back(); m.spend(400); return true;
}
inline bool in_fight(Machine& m) { return my_turn(m) && m.cpu.mpr[3] == 0x6F; }

// The turn menu asks for the remaining AP through two tiny shared helpers.
// Keep their exact 8-bit flags: the second helper is an LDA followed by CMP #$ff.
inline bool points_left(Machine m) {
    if (!in_fight(m)) return false;
    m.result(game(m)[points]); m.go_back(); m.spend(16); return true;
}
inline bool points_left_if_known(Machine m) {
    if (!in_fight(m)) return false;
    const auto value = game(m)[points];
    const auto difference = std::uint8_t(value - 0xFF);
    m.cpu.a = value;
    m.cpu.p = std::uint8_t((m.cpu.p & ~(pce::N | pce::Z | pce::C)) |
        (difference & 0x80 ? pce::N : 0) | (difference == 0 ? pce::Z : 0) | (value == 0xFF ? pce::C : 0));
    m.go_back(); m.spend(16); return true;
}
inline bool actor_glows(Machine m) { return in_fight(m) && effect_task(m, 0x7962, -1); }
inline bool something_flies(Machine m) { return in_fight(m) && effect_task(m, 0x79C4, 1); }
inline bool target_glows(Machine m) { return in_fight(m) && effect_task(m, 0x79C4, 0); }

// Orders the target to do something, unless it is busy.
inline bool order_target(Machine& m, std::uint8_t order) {
    const auto ram = game(m); const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(ram[memory::target])]);
    ram[in_code(0x6F, 0x7F70)] = order;
    if (f.order & 0x80) { f.order = order; ++ram[effects_running]; }
    m.cpu.x = std::uint8_t(f.task); m.go_back(); m.spend(80); return true;
}
// Who isn't on the field has no figure: task 255 then, and the original looks it up all the same.
inline bool target_task_valid(Machine& m) { return in_fight(m) && game(m)[memory::target] < combatant_count; }
inline bool target_reacts(Machine m) { return target_task_valid(m) && order_target(m, m.cpu.a); }
inline bool target_trembles(Machine m) {
    if (!target_task_valid(m)) return false;
    const auto ram = game(m); const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(ram[memory::target])]);
    if (!f.valid()) return false;
    Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    f.x(f.x() + (random.below(3) - 1) * 8); f.y(f.y() + (random.below(3) - 1) * 8);
    ram[memory::random_low] = random.low; ram[memory::random_high] = random.high;
    m.cpu.x = std::uint8_t(f.task); m.go_back(); m.spend(500); return true;
}

// Waits until nothing moves any more. As while printing, the stack is kept elsewhere meanwhile.
inline constexpr std::uint32_t stack_top = work(0x2B55), kept_count = work(0x2B5E), kept = work(0x2B5F);
inline bool effects_awaited(Machine m) {
    if (!in_fight(m)) return false;
    const auto ram = game(m); const int count = std::uint8_t(ram[stack_top] - m.cpu.sp);
    if (count > 24) return false;
    for (int i = 0; i < count; ++i) ram[kept + std::uint32_t(i)] = pce::pop(m.bus, m.cpu);
    ram[kept_count] = std::uint8_t(count - 1); ram[last_effect_shown] = 1;
    Loaded stage(ram); stage.yield(0x7F2B); keep(m, stage); m.go_back(); m.spend(200); return true;
}
inline bool effects_checked(Machine m) {
    if (!in_fight(m)) return false;
    const auto ram = game(m);
    if (ram[effects_running]) { Loaded stage(ram); return wait(m, stage, 0x7F2B, 40); }
    for (int i = ram[kept_count]; i >= 0 && i < 128; --i) pce::push(m.bus, m.cpu, ram[kept + std::uint32_t(i)]);
    m.go_back(); m.spend(100); return true;
}
inline bool number_ready(Machine m) {                            // the damage, for the message
    const auto ram = game(m); if (m.cpu.mpr[1] != 0xF8 || m.cpu.mpr[7] != 0x87) return false;
    ram[stats(0xEDBA)] = ram[memory::amount]; ram[stats(0xEDC3)] = ram[memory::amount + 1]; ram[stats(0xEDCC)] = ram[stats(0xEDD5)] = 0;
    m.go_back(); m.spend(50); return true;
}
// Someone's figure and task disappear.
inline bool fighter_leaves(Machine m) {
    if (!my_turn(m) || m.cpu.y >= combatant_count) return false;
    const auto ram = game(m); const auto of = stats(0xEB4A) + m.cpu.y; const int task = ram[of];
    if (task >= most_tasks || task == ram[now]) return false;
    Loaded stage(ram); const auto figure = stage.tasks[task].figure;
    if (figure >= most_figures || !stage.tasks[task].priority || !stage.drop_set(stage.figures[figure].set) || !stage.remove_figure(figure)) return false;
    stage.end_task(task); stage.also(of, no_one); stage.also(latest_task, task); keep(m, stage);
    m.cpu.x = std::uint8_t(task); m.go_back(); m.spend(1200); return true;
}

// Keeps the colours for a fade, or brings them back.
inline void copy_colours(Machine& m, bool back) {
    const auto ram = game(m); const auto shown = work(0x3600), own = stats(0xF000);
    std::copy_n(ram.begin() + (back ? own : shown), 0x400, ram.begin() + (back ? shown : own));
    ram[in_code(0x69, 0x6C84)] = back ? 0xF4 : 0x3A; ram[in_code(0x69, 0x6C87)] = back ? 0x3A : 0xF4;
    m.cpu.x = m.cpu.y = 0; m.go_back(); m.spend(10000);
}
template <bool back> bool colours_copied(Machine m) { if (m.cpu.mpr[1] != 0xF8 || m.cpu.mpr[7] != 0x87) return false; copy_colours(m, back); return true; }
inline bool colours_turned(Machine m) {
    if (m.cpu.mpr[1] != 0xF8) return false;
    const auto ram = game(m); const auto as_before = ram[colours_changed]; turn_negative(ram); ram[colours_changed] = as_before; m.go_back(); m.spend(9000); return true;
}

// ---------------------------------------------------------------- the player's turn

// A task that has asked another one for something, such as a menu, goes on once that has answered.
template <int again> bool answer_awaited(Machine m) {
    if (!my_turn(m)) return false;
    if (again == 0x6AE9 && m.cpu.mpr[3] == 0x6F && game(m)[in_code(0x6F, 0x6AB1)] >= 0x40) return false;      // the list of an ally's spells: ally_orders.hpp
    Loaded stage(game(m)); const auto answer = stage.me().answer;
    if (!answer) return wait(m, stage, again, 40);
    m.cpu.x = stage.now; m.result(answer); m.cpu.pc = std::uint16_t(again + 5); m.spend(20); return true;
}

// Whom or what someone would run into. `top`: the first row they may use, `first`: enemies only or everybody.
enum { nothing = -1, the_edge = 0xFF };
inline int in_the_way(Memory ram, int who, int way, int top, int first) {
    const auto go = offsets[way]; const auto of = [&](std::uint32_t column, int i) { return fighter(ram, column, i); };
    const auto x = std::uint8_t(of(0xE817, who) + go.x), y = std::uint8_t(of(0xE824, who) + go.y), width = of(0xE983, who), height = of(0xE990, who);
    if (x >= field_width || x + width > field_width || y < top || y >= field_height || y + height > field_height) return the_edge;
    for (int i = first; i < combatant_count; ++i) {
        ram[stepper] = std::uint8_t(i);                          // the original counts here
        if (i != who && of(0xE80A, i) && !(status_of(ram, i) & status::defeated) && Effect::within(x, width, of(0xE817, i), of(0xE983, i)) && Effect::within(y, height, of(0xE824, i), of(0xE990, i))) return i;
    }
    return nothing;
}
inline std::uint8_t chosen_way(Ram ram, std::uint8_t buttons_too) { return ram[in_code(0x68, 0x421B) + ((buttons_too | ram[buttons]) >> 4)]; }     // bit 7: none
inline std::uint8_t new_buttons(Memory ram) { return ram[pressed_so_far] |= ram[pressed_since]; }

inline bool go_to(Machine& m, int address, unsigned cycles) { m.cpu.pc = std::uint16_t(address); m.spend(cycles); return true; }
inline bool player_ready(Machine& m) {
    return in_fight(m) && game(m)[memory::attacker] < combatant_count;
}
// Walks with the pad, attacks whoever is in the way, or opens the menu.
inline bool player_waits(Machine& m, unsigned cycles) {
    const auto ram = game(m); ram[pressed_so_far] = 0;
    return ram[points] ? rest(m, 0x6447, cycles) : go_to(m, 0x640B, cycles);
}
inline bool player_turn(Machine m) { return player_ready(m) && player_waits(m, 80); }
inline bool player_moves(Machine m) {
    if (!player_ready(m)) return false;
    const auto ram = game(m); const int me = ram[memory::attacker]; const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(me)]);
    const auto now_pressed = new_buttons(ram);
    if (!(f.order & 0x80)) return rest(m, 0x6447, 80);
    ram[pressed_so_far] = 0;
    if (now_pressed & 2) return go_to(m, 0x64B8, 80);
    if (now_pressed & 4 && ram[stats(0xE80A) + std::uint32_t(me)] != atrushan) { memory::decides_alone = me; return go_to(m, 0x64CB, 80); }      // only when you move your allies
    const auto way = chosen_way(ram, now_pressed);
    if (way & 0x80) return player_waits(m, 120);
    ram[wanted_way] = way;
    if (const int other = in_the_way(ram, me, way, 0, 0); other != nothing) {
        if (other < party_slots || other >= combatant_count) return player_waits(m, 600);
        ram[memory::target] = std::uint8_t(other); const auto cost = fighter(ram, 0xEAFC, me);
        if (ram[points] < cost) { ram[points] = 0; return player_waits(m, 600); }
        ram[points] = std::uint8_t(ram[points] - cost);
        pce::push(m.bus, m.cpu, 0x64); pce::push(m.bus, m.cpu, 0x91); m.cpu.x = ram[memory::target]; return go_to(m, 0x71BB, 600);
    }
    f.order = way;
    if (--ram[points]) return player_waits(m, 600);
    return rest(m, 0x64AB, 600);
}
inline bool last_step(Machine m) {
    if (!player_ready(m)) return false;
    const auto ram = game(m); const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(ram[memory::attacker])]);
    return f.order & 0x80 ? player_waits(m, 80) : rest(m, 0x64AB, 60);
}

// Somebody walks along the path that was chosen; the last step comes first in the list.
inline constexpr std::uint32_t path_length = work(0x35BD), path = work(0x35BE), steps_to_leave = in_code(0x6F, 0x6882), after_walk = in_code(0x6F, 0x68A0);
inline bool path_starts(Machine& m, int who) {
    const auto ram = game(m); const int low = pce::pop(m.bus, m.cpu), high = pce::pop(m.bus, m.cpu), back = (low | high << 8) + 1;
    ram[steps_to_leave] = 0; ram[stepper] = std::uint8_t(who); ram[after_walk] = std::uint8_t(back); ram[after_walk + 1] = std::uint8_t(back >> 8);
    return rest(m, 0x686A, 100);
}
inline bool actor_walks(Machine m) { return player_ready(m) && path_starts(m, game(m)[memory::attacker]); }
inline bool someone_walks(Machine m) { return in_fight(m) && path_starts(m, m.cpu.y); }
inline bool path_goes_on(Machine m) {
    const auto ram = game(m); const int who = ram[stepper];
    if (!in_fight(m) || who >= combatant_count) return false;                       // without a figure it is task 255, as in the original
    const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(who)]);
    if (!(f.order & 0x80)) return rest(m, 0x686A, 60);
    const bool own = who == ram[memory::attacker];
    if ((own && !ram[points]) || ram[path_length] <= ram[steps_to_leave]) return go_to(m, memory::word(ram, after_walk), 80);
    f.order = ram[path + --ram[path_length]];
    if (own) --ram[points];
    return rest(m, 0x686A, 100);
}

// Until the button is released.
inline bool menu_released(Machine m) {
    if (!in_fight(m)) return false;
    return game(m)[buttons] & 2 ? rest(m, 0x6A37, 40) : go_to(m, 0x6A3D, 40);
}
// "Formation" on the main menu: everybody is moved in turn, in the lower half.
inline bool formation_moves(Machine m) {
    if (!player_ready(m)) return false;
    const auto ram = game(m); const int me = ram[memory::attacker]; const Fighter f(ram, ram[stats(0xEB4A) + std::uint32_t(me)]);
    const auto now_pressed = new_buttons(ram);
    if (!(f.order & 0x80)) return rest(m, 0x6D22, 80);
    ram[pressed_so_far] = 0;
    if (now_pressed & 3) return go_to(m, now_pressed & 1 ? 0x6D67 : 0x6D74, 80);
    const auto way = chosen_way(ram, now_pressed);
    if (way & 0x80) return rest(m, 0x6D22, 100);
    ram[wanted_way] = way;
    if (in_the_way(ram, me, way, 11, 0) == nothing) f.order = way;
    return rest(m, 0x6D22, 500);
}

// "Orders": a frame is moved over the field to choose whom to go after.
struct Pointer : Fighter {
    using Fighter::Fighter;
    std::uint8_t& found = at(0x285C);                            // an enemy, or bit 7
    void blink_over_enemy() const { show(found & 0x80 || !(ram[frame_count] & 8)); }
    void look() const { const int other = in_the_way(ram, who, 8, 0, party_slots); found = other >= party_slots && other < combatant_count ? std::uint8_t(other) : nobody; }
};
inline bool pointer_ready(Machine& m) { return my_turn(m) && m.cpu.mpr[3] == 0x70 && Pointer(game(m)).valid() && Pointer(game(m)).who < combatant_count; }
inline bool pointer_waits(Machine m) {
    if (!pointer_ready(m)) return false;
    const Pointer p(game(m)); const auto ram = p.ram; const auto now_pressed = ram[pressed];
    if (now_pressed & 7 || ram[in_code(0x6F, 0x6AB1)] == 0x42) return false;             // 42: ally_orders.hpp
    p.blink_over_enemy();
    const auto way = chosen_way(ram, now_pressed);
    if (way & 0x80) return rest(m, 0x72AA, 200);
    p.order = way;
    if (in_the_way(ram, p.who, way, 0, 0) == the_edge) return rest(m, 0x72AA, 600);
    p.take_cell(way); p.frames_left = 4; return rest(m, 0x72EA, 600);
}
inline bool pointer_moves(Machine m) {
    if (!pointer_ready(m)) return false;
    const Pointer p(game(m)); p.blink_over_enemy(); p.walk_pixels(p.order);
    if (--p.frames_left) return rest(m, 0x72EA, 300);
    p.look(); return rest(m, 0x72AA, 700);
}

inline constexpr std::array<Routine, 0> table{};
inline constexpr LiveRoutine live_table[] = {
    {"fighter arrives",     0x70, 0x6D03, {0x20,0xBB,0x6D,0x20,0xC4,0x54,0xA6,0x2C}, fighter_arrives},
    {"fighter stands",      0x70, 0x6D09, {0xA6,0x2C,0xA9,0xFF,0x9D,0x52,0x27,0x20}, fighter_stands},
    {"fighter waits",       0x70, 0x6D16, {0x20,0xF3,0x6D,0x20,0xC7,0x6D,0x20,0x3D}, fighter_frame},
    {"fighter walks",       0x70, 0x6D3D, {0x20,0xF3,0x6D,0x20,0xC7,0x6D,0x20,0x3D}, fighter_walks},
    {"fighter sparks",      0x70, 0x70AC, {0x20,0xCA,0x70,0x20,0xF3,0x6D,0xDE,0x82}, fighter_sparks},
    {"fighter shakes",      0x70, 0x70E4, {0x20,0x3D,0x6E,0x20,0xF3,0x6D,0x20,0xC7}, fighter_shakes},
    {"fades away",          0x70, 0x71F1, {0x20,0xC0,0x70,0xDE,0x82,0x28,0x10,0xF3}, fades_away},
    {"fades in",            0x70, 0x71BC, {0x20,0xC0,0x70,0xFE,0x82,0x28,0xBD,0x82}, fades_in},
    {"fighter swings",      0x70, 0x7217, {0x20,0x2D,0x72,0xDE,0xA8,0x28,0x10,0xF5}, fighter_swings},
    {"swing over",          0x70, 0x7227, {0x4C,0xC2,0x7F,0x4C,0xC8,0x7F,0xA9,0xF4}, swing_over},
    {"fighter thrown",      0x70, 0x7179, {0x20,0x3D,0x6E,0x20,0xF3,0x6D,0x20,0xC7}, fighter_thrown},
    {"fighter leaves",      0x70, 0x6CEA, {0xBE,0x4A,0xEB,0x86,0x2D,0xA9,0xFF,0x99}, fighter_leaves},
    {"effect starts",       0x70, 0x79EA, {0xA6,0x2C,0x9D,0x8C,0x29,0x20,0x17,0x7D}, effect_starts},
    {"effect stays",        0x70, 0x7A06, {0x20,0xC2,0x7C,0xDE,0xF4,0x28,0xD0,0xF5}, effect_stays},
    {"effect flies across", 0x70, 0x7AC2, {0x20,0x69,0x48,0x2C,0x41,0x7F,0xBD,0x40}, effect_flies<false>},
    {"effect flies down",   0x70, 0x7B01, {0x20,0x69,0x48,0x2C,0x56,0x7F,0xBD,0x40}, effect_flies<true>},
    {"glow starts",         0x70, 0x7962, {0x20,0x57,0x48,0x2C,0x26,0x7B,0x4A,0xB0}, glow_starts},
    {"glow",                0x70, 0x7976, {0xDE,0xF4,0x28,0xD0,0xF0,0xCE,0xE2,0x35}, glow_frame},
    {"arrow",               0x70, 0x7E8E, {0xFE,0x9E,0x27,0x44,0x61,0xC9,0xFF,0xF0}, arrow_frame},
    {"pointer",             0x70, 0x72AA, {0x20,0x66,0x73,0xAD,0x2D,0x22,0x89,0x04}, pointer_waits},
    {"pointer moves",       0x70, 0x72EA, {0x20,0x66,0x73,0x20,0x85,0x6D,0xDE,0xC4}, pointer_moves},
    {"actor glows",         0x6F, 0x7EFB, {0x20,0x81,0x48,0x2C,0x58,0x79,0x60,0x20}, actor_glows},
    {"jp: swing over",          0x70, 0x7227, {0xCE,0xE2,0x35,0x4C,0x09,0x6D,0xA9,0xF4}, swing_over},
    {"jp: glow starts",         0x70, 0x7962, {0xA9,0x0A,0x9D,0xF4,0x28,0x20,0x57,0x48}, glow_starts},
    {"jp: glow",                0x70, 0x7977, {0xDE,0xF4,0x28,0xD0,0xEB,0xCE,0xE2,0x35}, glow_frame},
    {"jp: effect flies across", 0x70, 0x7ABD, {0x20,0xC2,0x7C,0x20,0x0C,0x7C,0xA9,0x02}, effect_flies<false>},
    {"jp: effect flies down",   0x70, 0x7AFC, {0x20,0xC2,0x7C,0x20,0x0C,0x7C,0xA9,0x02}, effect_flies<true>},
    {"something flies",     0x6F, 0x7F02, {0x20,0x81,0x48,0x2C,0x82,0x79,0x60,0x20}, something_flies},
    {"target glows",        0x6F, 0x7F09, {0x20,0x81,0x48,0x2C,0x85,0x79,0x60,0xBA}, target_glows},
    {"effects awaited",     0x6F, 0x7F10, {0xBA,0xA0,0xFF,0x80,0x06,0xC8,0x68,0x99}, effects_awaited},
    {"effects checked",     0x6F, 0x7F2B, {0xAD,0xE2,0x35,0xD0,0xF8,0xAC,0x5E,0x2B}, effects_checked},
    {"target reacts",       0x6F, 0x7F62, {0xA4,0xAF,0xBE,0x4A,0xEB,0x8D,0x70,0x7F}, target_reacts},
    {"target trembles",     0x6F, 0x7C23, {0xA4,0xAF,0xBE,0x4A,0xEB,0xBC,0x8C,0x29}, target_trembles},
    {"number ready",        0x6F, 0x7E53, {0xAD,0xB8,0x35,0x8D,0xBA,0xED,0xAD,0xB9}, number_ready},
    {"points left",         0x6F, 0x64BE, {0xAD,0xB1,0x35,0x80,0x07,0xAD,0xB1,0x35}, points_left},
    {"points left if known",0x6F, 0x64C3, {0xAD,0xB1,0x35,0xC9,0xFF,0xF0,0x00,0x60}, points_left_if_known},
    {"player's turn",       0x6F, 0x6439, {0x9C,0xBB,0x35,0x20,0xC3,0x64,0xAD,0xB1}, player_turn},
    {"player moves",        0x6F, 0x6447, {0xAD,0x34,0x26,0x0D,0xBB,0x35,0x8D,0xBB}, player_moves},
    {"last step",           0x6F, 0x64AB, {0xA4,0xAE,0xBE,0x4A,0xEB,0xBD,0x52,0x27}, last_step},
    {"actor walks",         0x6F, 0x6852, {0xA4,0xAE,0x9C,0x82,0x68,0x8C,0x25,0x32}, actor_walks},
    {"someone walks",       0x6F, 0x6854, {0x9C,0x82,0x68,0x8C,0x25,0x32,0x68,0x18}, someone_walks},
    {"path goes on",        0x6F, 0x686A, {0xAC,0x25,0x32,0xBE,0x4A,0xEB,0xBD,0x52}, path_goes_on},
    {"menu released",       0x6F, 0x6A37, {0x93,0x02,0x28,0x22,0xD0,0xF7,0x20,0x69}, menu_released},
    {"formation",           0x6F, 0x6D22, {0xAD,0x34,0x26,0x0D,0xBB,0x35,0x8D,0xBB}, formation_moves},
    {"keep colours",        0x69, 0x6C75, {0xA9,0x36,0x8D,0x84,0x6C,0x49,0xC6,0x8D}, colours_copied<false>},
    {"colours back",        0x69, 0x6C71, {0xA9,0xF0,0x80,0x02,0xA9,0x36,0x8D,0x84}, colours_copied<true>},
    {"colours turned",      0x69, 0x6E2D, {0xA9,0x80,0x45,0xAD,0x85,0xAD,0xA9,0x00}, colours_turned},
    {"answer 6A25",         0x6F, 0x6A25, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0x1C,0x6A}, answer_awaited<0x6A25>},
    {"answer 6A70",         0x6F, 0x6A70, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x1F,0x8D}, answer_awaited<0x6A70>},
    {"answer 6A8A",         0x6F, 0x6A8A, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x05,0xA9}, answer_awaited<0x6A8A>},
    {"answer 6ABB",         0x6F, 0x6ABB, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0xB1,0x6A}, answer_awaited<0x6ABB>},
    {"answer 6AE9",         0x6F, 0x6AE9, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x02,0x80}, answer_awaited<0x6AE9>},
    {"answer 6B70",         0x6F, 0x6B70, {0xBD,0x24,0x2A,0xF0,0xF8,0x30,0x06,0x8D}, answer_awaited<0x6B70>},
    {"answer 6B94",         0x6F, 0x6B94, {0xBD,0x24,0x2A,0xF0,0xF8,0x4C,0x43,0x6A}, answer_awaited<0x6B94>},
    {"answer 7D15",         0x6A, 0x7D15, {0xBD,0x24,0x2A,0xF0,0xF8,0x8D,0x09,0x7D}, answer_awaited<0x7D15>},
};
} // namespace ed::fight
