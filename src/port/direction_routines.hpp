// Connects the stage directions to the original's memory and task switch.
//
// `direction_table`: routines that only change memory. `direction_live_table`:
// those that wait, look at the picture or draw. One that waits leaves its place
// in the task, exactly like the original, so a saved game fits both.
#pragma once
#include "settings.hpp"
#include "story_memory.hpp"
#include "../rules/listener.hpp"
#include "../rules/shared_bag.hpp"
#include "../rules/stage_directions.hpp"
#include "live_routine.hpp"
#include <map>
#include "map_memory.hpp"
#include "walking_routines.hpp"

namespace ed {
namespace stage_memory {

using memory::work, memory::stats, memory::in_code;
using Ram = std::span<const std::uint8_t>;

inline constexpr std::uint32_t
    now = work(0x202C), latest_task = work(0x202D), position = work(0x2093), thread = work(0x2097), result = work(0x2099), acting_as = work(0x20A4), waiting_scripts = work(0x20A1),
    last_touched = work(0x3274), way_is_barred = work(0x327B), speech_running = in_code(0x6E, 0x72DB),
    fades_running = work(0x20AD), map_marks = work(0x2080), modes = work(0x2081), windows = work(0x2082), pauses = work(0x2083), quiet = work(0x2084), picture_modes = work(0x20F3), options = work(0x2088),
    on_map_x = work(0x206C), on_map_y = work(0x206D),          // the leader's place in blocks, for scripts
    text_at = work(0x207C), text_speed = work(0x2B57), text_credit = work(0x2B58), text_waits = work(0x2B5C), text_inside = work(0x2B56), hidden_picture = work(0x207B),
    colours_changed = work(0x221F), open_windows = work(0x3121), new_habit = work(0x3238), errand_speed = in_code(0x6E, 0x6FD6),
    manner = in_code(0x6D, 0x7199), portraits = stats(0xEDFD), portrait = stats(0xEDEA), money = stats(0xE7AE), amount = work(0x3471), bags = stats(0xEA05), chest = stats(0xE7BD);

// The original has room for this many people to bump into. In a fuller room its list runs on into the party's trail, which comes next,
// and the party's steps write over the last names there. So it is here.
inline constexpr std::uint32_t crowd_room = 24;

// Calls visit(address, byte) for everything the stage keeps, to read or to write.
template <class S, class Visit> void each_byte(S& s, Visit visit) {
    const auto halves = [&](std::uint32_t low, int apart, auto& v) { visit(low, v.low); visit(low + apart, v.high); };
    for (int i = 0; i < most_tasks; ++i) {
        auto& t = s.tasks[i]; const auto at = [&](int column) { return work(std::uint32_t(column + i)); };
        visit(at(0x266C), t.priority); visit(at(0x2706), t.sleep); visit(at(0x29FE), t.asked_by); visit(at(0x2A24), t.answer); visit(at(0x26E0), t.next.bank);
        visit(at(0x272C), t.note); halves(at(0x2752), 0x26, t.x); halves(at(0x279E), 0x26, t.y); visit(at(0x27EA), t.width); visit(at(0x2810), t.height);
        visit(at(0x2836), t.home_x); visit(at(0x2B08), t.home_y); visit(at(0x285C), t.cover); visit(at(0x2882), t.look); visit(at(0x28A8), t.stride);
        visit(at(0x28CE), t.habit); visit(at(0x28F4), t.way); visit(at(0x291A), t.pixels_left); visit(at(0x2940), t.speed); visit(at(0x2966), t.rest); visit(at(0x298C), t.figure);
        halves(at(0x29B2), 0x26, t.go_back); visit(at(0x2A4A), t.stride_so_far); visit(at(0x2A70), t.pose); visit(at(0x2A96), t.patience); visit(at(0x2B2E), t.patience_so_far);
        visit(at(0x2ABC), t.timer); visit(at(0x2AE2), t.phase);
    }
    for (std::size_t i = 0; i < s.next_task.size(); ++i) visit(std::uint32_t(work(0x2644) + i), s.next_task[i]);
    for (int i = 0; i < most_figures; ++i) {
        auto& f = s.figures[i]; const auto at = [&](int column) { return work(std::uint32_t(column + i)); }; const auto outline = [&](int column) { return stats(std::uint32_t(column + i)); };
        visit(at(0x2C7F), f.layer); visit(at(0x2CA1), f.picture); visit(at(0x2CC1), f.flags); visit(at(0x2CE1), f.spare); visit(at(0x2D81), f.set);
        halves(at(0x2D01), 0x20, f.x); halves(at(0x2D41), 0x20, f.y);
        visit(outline(0xE338), f.first_piece); visit(outline(0xE3D8), f.covered); halves(outline(0xE358), 0x20, f.cover_x); halves(outline(0xE398), 0x20, f.cover_y);
    }
    for (std::size_t i = 0; i < s.next_figure.size(); ++i) visit(std::uint32_t(work(0x2C5D) + i), s.next_figure[i]);
    visit(work(0x2BE8), s.figure_count); visit(work(0x2BEC), s.newest_set);
    for (std::uint32_t i = 0; i < s.sets.size(); ++i) { auto& set = s.sets[i]; visit(work(0x2BC8 + i), set.users); visit(work(0x2BD8 + i), set.number); visit(work(0x2C3D + i), set.palette); halves(work(0x2BED + i), 0x10, set.tiles); }
    for (std::uint32_t i = 0; i < s.pieces.size(); ++i) {
        auto& p = s.pieces[i];
        visit(stats(0xE3F8 + i), p.next); visit(stats(0xE518 + i), p.shape); visit(stats(0xE6F8 + i), p.empty); visit(stats(0xE578 + i), p.dx); visit(stats(0xE638 + i), p.dy); halves(stats(0xE458 + i), 0x60, p.mask);
    }
    for (std::uint32_t i = 0; i < s.old_masks.size(); ++i) visit(stats(0xE758 + i), s.old_masks[i]);
    for (std::uint32_t i = 0; i < s.sheets.size(); ++i) { visit(work(0x30B7 + i), s.sheets[i].at); visit(work(0x30C7 + i), s.sheets[i].used); }
    for (std::uint32_t i = 0; i < s.cast.size(); ++i) visit(stats(0xED54 + i), s.cast[i]);
    for (std::uint32_t i = 0; i < s.party.size(); ++i) visit(work(0x2FEF + i), s.party[i]);
    for (std::uint32_t i = 0; i < crowd_room; ++i) visit(stats(0xE300 + i), s.crowd[i]);
    visit(work(0x2FE8), s.crowd_size); visit(work(0x2FEB), s.facing);
    visit(work(0x2025), s.camera.fine_x); visit(work(0x2026), s.camera.fine_y); visit(work(0x2210), s.camera.scroll_y);
    const auto word = [&](std::uint32_t at, auto& v) { Halves h; h = v; halves(at, 1, h); v = h; };
    word(work(0x2046), s.camera.x); word(work(0x2048), s.camera.y); word(work(0x220C), s.camera.scroll_x); word(work(0x30D7), s.mask_blocks); word(work(0x2068), s.leader_x); word(work(0x206A), s.leader_y);
}

struct Shelves {                                                 // used entries first, the others are `none`
    std::uint32_t from, end; int count, none;
    void read(Ram ram, Shelf& shelf) const {
        shelf.count = count; shelf.spaces.reserve(std::size_t(count) + 1);
        for (int i = 0; i < count && ram[from + i] && !(none & ram[from + i] & 0x80); ++i) shelf.spaces.push_back({ram[from + i], ram[end + i]});
    }
    template <class Put> void write(Ram ram, const Shelf& shelf, Put put) const {
        const int used = int(shelf.spaces.size());
        for (int i = 0; i < used; ++i) { put(from + i, shelf.spaces[i].from); put(end + i, shelf.spaces[i].end); }
        for (int i = used; i < count && ram[from + i] && !(none & ram[from + i] & 0x80); ++i) { put(from + i, std::uint8_t(none)); put(end + i, std::uint8_t(none)); }
    }
};
inline constexpr Shelves scenery_shelf{work(0x2E65), work(0x2E75), 16, 0xFF};
inline constexpr Shelves tile_shelf{work(0x2DA1), work(0x2E01), 96, 0}, palette_shelf{work(0x2E85), work(0x2E95), 16, 0xFF};

class Book : public SceneBook {
public:
    explicit Book(Ram ram) : ram(ram) {}
    std::uint8_t picture(std::uint8_t pose) const override { return ram[in_code(0x6D, 0x6763) + pose]; }
    std::uint8_t cover(std::uint8_t number) const override { return ram[in_code(0x6D, 0x66AE) + number]; }
    std::vector<CoverPart> cover_parts(int cover) const override {
        const auto entry = in_code(0x6B, 0x65FA + std::uint32_t(cover * 2) % 256);
        const int at = memory::word(ram, entry);
        std::vector<CoverPart> parts;
        for (int i = 0; i < ram[in_code(0x6B, at)]; ++i) { const auto* p = &ram[in_code(0x6B, at + 1 + i * 5)]; parts.push_back({std::int8_t(p[1]), std::int8_t(p[0]), p[2]}); }
        return parts;
    }
    std::optional<std::vector<PicturePart>> parts(const Figure& f) const override {
        const auto set = [&](std::uint32_t column) { return ram[work(column + f.set)]; };
        if (f.set >= 16 || f.picture >= set(0x2C4D) || !set(0x2C1D)) return std::nullopt;
        const auto byte = [&](int at) { return ram[(std::uint32_t(set(0x2C2D)) << 13) + (at & 0x3FFF)]; };
        const int entry = (set(0x2C0D) | set(0x2C1D) << 8) + 1 + f.picture * 2, at = entry + (byte(entry) | byte(entry + 1) << 8);
        std::vector<PicturePart> parts;
        for (int i = 0; i < byte(at); ++i) {
            const int p = at + 1 + i * 5, look = byte(p + 4);
            parts.push_back({byte(p + 1) - (look & 2 ? 256 : 0), byte(p) - (look & 4 ? 256 : 0), byte(p + 2), byte(p + 3), std::uint8_t(look)});
        }
        return parts;
    }
private:
    Ram ram;
};

// The stage as it is now, and what has changed when we are done with it.
class Loaded : public Scene {
public:
    explicit Loaded(Ram ram) : ram(ram), paper(ram) {
        each_byte(*this, [&](std::uint32_t at, auto& v) { v = std::remove_reference_t<decltype(v)>(ram[at]); });
        for (int i = 0; i < most_tasks; ++i) tasks[i].next.address = std::uint16_t(memory::word(ram, resume(i)));
        for (std::uint32_t i = crowd_room; i < crowd.size(); ++i) crowd[i] = ram[stats(0xE300 + i)];
        crowd_before = crowd;
        tile_shelf.read(ram, tiles); tiles.last = 0x80; tiles.in_use = ram[work(0x2E64)];
        palette_shelf.read(ram, figure_palettes); figure_palettes.last = 0x10; scenery_shelf.read(ram, scenery_palettes); scenery_palettes.last = 0x10;
        now = ram[stage_memory::now]; book = &paper;
        camera.first_x = memory::word(ram, work(0x2F53)); camera.last_x = memory::word(ram, work(0x2F51)); camera.first_y = memory::word(ram, work(0x2F57)); camera.last_y = memory::word(ram, work(0x2F55));
        camera.crossed = ram[map_marks] & 4; frozen = ram[quiet] & 1; showing = ram[picture_modes] & 0x40;
        walk_speed = ram[work(0x322D)]; leader_speed = ram[work(0x322E)];
        const auto n = [&](int at) { return ram[work(std::uint32_t(at))]; };
        newcomer = {n(0x2FE7), n(0x3230), n(0x3235), n(0x3236), n(0x3237), n(new_habit & 0x1FFF), n(0x3239), n(0x323A), n(0x3240), {n(0x3231), n(0x3232)}, {n(0x3233), n(0x3234)}};
    }
    Loaded(const Loaded&) = delete;
    // Two bytes per task, in two tables that take turns.
    static std::uint32_t resume(int task) { return work(std::uint32_t(task & 1 ? 0x26B9 : 0x2694) + task); }
    template <class Put> void changes(Put put) {
        const auto changed = [&](std::uint32_t at, auto v) { if (ram[at] != std::uint8_t(v)) put(at, std::uint8_t(v)); };
        each_byte(*this, changed);
        for (int i = 0; i < most_tasks; ++i) { changed(resume(i), tasks[i].next.address); changed(resume(i) + 1, tasks[i].next.address >> 8); }
        // The trail may have been written since: only what the list itself has changed there.
        for (std::uint32_t i = crowd_room; i < crowd.size(); ++i) if (crowd[i] != crowd_before[i]) changed(stats(0xE300 + i), crowd[i]);
        tile_shelf.write(ram, tiles, changed); changed(work(0x2E64), tiles.in_use);
        palette_shelf.write(ram, figure_palettes, changed); scenery_shelf.write(ram, scenery_palettes, changed);
        changed(map_marks, (ram[map_marks] & 0xFB) | (camera.crossed ? 4 : 0));
        for (const auto& w : others) put(w.address, w.value);
    }
    Task& me() { return tasks[now]; }
    void also(std::uint32_t at, int value) { others.push_back({at, std::uint8_t(value)}); }       // whatever else changes with it
    const Ram ram;
private:
    Book paper; std::vector<Effects::Write> others; decltype(Scene::crowd) crowd_before{};
};

// The map around the camera as a walker who isn't the leader sees it.
class Surroundings : public Land {
public:
    explicit Surroundings(Ram ram) : ram(ram), people(ram) {}
    std::uint8_t tile(int x, int y, bool look) const { return ram[(std::uint32_t(ram[work(0x2042)]) << 13) + (look ? 0x1000 : 0) + (y & 63) * 64 + (x & 63)]; }
    bool wall(int x, int y) const override {
        const auto close_by = [](int at) { return at >= -8 && at < 40; };
        return (close_by(x) && close_by(y) ? tile(memory::word(ram, memory::camera_x) + x, memory::word(ram, memory::camera_y) + y, true) : ram[work(0x2F5A)]) & 0x0C;
    }
    bool solid(int x, int y) const override { return tile(x, y, true) & 0x0C; }
    std::optional<int> person(int x, int y) const override { return people.person(x, y); }
private:
    Ram ram; MapGround people;
};

inline int background_cell(Ram ram, int column, int row) {       // where the picture has this tile, scrolling included
    return (((memory::word(ram, work(0x2210)) >> 3) + row) & 31) * 64 + (((memory::word(ram, work(0x220C)) >> 3) + column) & 63);
}

class Picture : public Backdrop {
public:
    explicit Picture(Machine& m) : m(m), ram(m.bus.bytes->data(), m.bus.bytes->size()) {}
    Scenery at(std::uint8_t x, std::uint8_t y) const override {
        Scenery s;
        if (y >= 30 && !(ram[modes] & 0x40)) { s.kind = Scenery::beyond_the_screen; return s; }
        last_cell_ = background_cell(ram, x, y);
        const int cell = (*m.bus.vdc.vram)[std::size_t(last_cell_)];
        const int number = ((cell & 0xFFF) - memory::word(ram, work(0x2054)) % 256 - (ram[work(0x2056)] << 8)) & 0xFFFF;
        if (number >= memory::word(ram, work(0x2057))) { s.kind = Scenery::window; return s; }
        const auto entry = stats(0xF400 + std::uint32_t(number) * 2); const auto shape = ram[entry + 1];
        s.look = ram[entry];
        for (std::uint32_t i = 0; i < 8; ++i) s.solid[i] = s.look & 0x20 ? shape : ram[stats(0xF800 + shape * 8u + i)];
        return s;
    }
    void draw_mask(int place, const std::array<std::uint16_t, 16>& rows) override {
        begin_drawing(m, place);
        for (const auto row : rows) m.video_word(row);
        for (int i = 0; i < 48; ++i) m.video_word(0);
    }
    static void begin_drawing(Machine& m, int place) {
        m.put(0x20F7, 0); m.video(0, 0); m.video_word(place);
        m.put(0x20F7, 2); m.video(0, 2);
    }
    int next_read_address() const { return last_cell_ < 0 ? -1 : (last_cell_ + 1) & 0x7FFF; }
private:
    Machine& m; Ram ram; mutable int last_cell_ = -1;
};

} // namespace stage_memory

namespace directions {
using namespace stage_memory;

// ---------------------------------------------------------------- routines that only change memory

inline Effects changes(Loaded& stage) { Effects out; stage.changes([&](std::uint32_t at, std::uint8_t v) { out.writes.push_back({at, v}); }); return out; }

// Reads the operands of the command that is running.
struct Script {
    Ram ram; std::uint32_t bank; int at;
    explicit Script(Ram ram) : ram(ram), bank(ram[work(0x2ABC) + ram[thread]]), at(memory::word(ram, position)) {}
    std::uint8_t operand(int number = 1) const { return ram[((bank + ((at + number) >> 13 & 1)) << 13) | ((at + number) & 0x1FFF)]; }
    int amount() const { return ram[result] | ram[result + 1] << 8; }
    static void next(Effects& out, Ram ram, int length) { const int to = memory::word(ram, position) + length; out.writes.push_back({position, std::uint8_t(to)}); out.writes.push_back({position + 1, std::uint8_t(to >> 8)}); }
    void push(Effects& out, int value) const {
        const auto used = ram[work(0x2092)];
        out.writes.push_back({work(0x2100) + used, std::uint8_t(value)}); out.writes.push_back({work(0x2100) + used + 1u, std::uint8_t(value >> 8)}); out.writes.push_back({work(0x2092), std::uint8_t(used + 2)});
    }
    bool valid() const { return ram[thread] < most_tasks && at >= 0x8000 && at < 0xBFF8 && ram[work(0x2092)] < 0xF0; }
};
inline std::optional<Effects> done(Effects out, Ram ram, int length) { Script::next(out, ram, length); return out; }

// Someone comes on, played by the newcomer the script has described.
inline std::optional<Effects> enter(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); const auto habit = ram[new_habit];
    stage.newcomer.habit = habit & 0xBF;
    if (!stage.enter(ram[acting_as], {0x6D, 0x6DDC})) return std::nullopt;
    const int task = stage.cast[ram[acting_as]];
    if (habit & 0x40) stage.figures[stage.tasks[task].figure].flags &= std::uint8_t(~figure_flag::masked);
    auto out = changes(stage);
    out.writes.push_back({new_habit, std::uint8_t(habit & 0xBF)}); out.writes.push_back({latest_task, std::uint8_t(task)});
    return done(std::move(out), ram, 1);
}
inline std::optional<Effects> leave(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); const auto who = ram[acting_as]; const auto task = who < stage.cast.size() ? stage.cast[who] : no_one;
    if (!stage.leave(who)) return std::nullopt;
    auto out = changes(stage);
    if (!(task & 0x80)) out.writes.push_back({latest_task, task});
    return done(std::move(out), ram, 1);
}
inline std::optional<Effects> join_party(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); const auto place = stage.join_party({0x6D, 0x6DB6});
    if (!place) return std::nullopt;
    auto out = changes(stage);
    out.writes.push_back({work(0x206E), 8});                                             // from here on this bit of the ground means a wall; a film before this has wiped it
    if (*place != no_one) { out.writes.push_back({work(0x2FEE), std::uint8_t(*place)}); out.writes.push_back({latest_task, stage.party[*place]}); }
    return done(std::move(out), ram, 1);
}
inline std::optional<Effects> leave_party(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); std::uint8_t last = no_one;
    for (const auto task : stage.party) if (!(task & 0x80)) last = task;
    if (!stage.leave_party()) return std::nullopt;
    auto out = changes(stage);
    if (last != no_one) out.writes.push_back({latest_task, last});
    return done(std::move(out), ram, 1);
}

inline std::optional<Effects> face(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Loaded stage(ram);
    const auto task = stage.person(script.operand(1), ram[acting_as]); const auto way = script.operand(2);
    if (!script.valid()) return std::nullopt;
    // Somebody who isn't on the stage: the original turned a figure that doesn't exist. Nothing happens here.
    if (!task) return done({}, ram, 3);
    if (stage.tasks[*task].figure >= most_figures) return std::nullopt;
    stage.face(*task, way);
    return done(changes(stage), ram, 3);
}

// Pictures of someone who is here already. Loading new ones is left to the original.
inline std::optional<Effects> borrow_pictures(Ram ram, Registers, const Tuning&) {
    const Script script(ram); const auto number = script.operand();
    if (!script.valid()) return std::nullopt;
    int set = 0;
    if (number != 0xFF) { for (set = 15; set >= 0 && ram[work(0x2BD8) + set] != number; --set) {} }
    else for (; set < 16 && !(ram[work(0x2BD8) + set] & 0x80); ++set) {}
    if (number == 0xFF || set < 0 || set > 15) return std::nullopt;
    Effects out;
    const auto put = [&](int at, int value) { out.writes.push_back({work(std::uint32_t(at)), std::uint8_t(value)}); };
    put(0x2BEC, set); put(0x2BC8 + set, ram[work(0x2BC8) + set] + 1);
    // Someone ordinary, unless the next commands say otherwise.
    put(0x2FE7, 0x80); put(0x3230, 0x21); put(0x3237, 0x10); put(0x3236, 0); put(0x3235, 0x20); put(0x3239, 4); put(0x3240, 12);
    return done(std::move(out), ram, 2);
}

// Another block of 2 x 2 tiles on the map, such as an opened chest.
inline std::optional<Effects> change_map(Ram ram, Registers in, const Tuning&) {
    const auto place = [&](std::uint32_t at) { return std::uint8_t(memory::word(ram, at) >> 1); };
    const auto x = place(memory::own_tile_x), y = place(memory::own_tile_y); const int count = ram[work(0x205D)];
    if (count > 31 || (memory::word(ram, memory::own_tile_x) | memory::word(ram, memory::own_tile_y)) & 0x8000) return std::nullopt;
    int slot = count - 1;
    while (slot >= 0 && (ram[work(0x2F5D) + slot] != x || ram[work(0x2F7D) + slot] != y)) --slot;
    Effects out; std::vector<std::uint8_t> changed;
    const auto put = [&](std::uint32_t at, int value) { out.writes.push_back({at, std::uint8_t(value)}); };
    if (slot < 0) { slot = count; put(work(0x205D), count + 1); put(work(0x2F5D) + slot, x); put(work(0x2F7D) + slot, y); }
    put(work(0x2F9D) + slot, in.x); put(work(0x2FBD) + slot, in.a);
    if (!(ram[picture_modes] & 0x80)) return out;
    // On the part that is unpacked? Then once more with the change.
    const auto close_by = [&](std::uint32_t at, std::uint32_t camera) { const int distance = std::int16_t(memory::word(ram, at) - memory::word(ram, camera)); return distance >= -16 && distance < 48; };
    if (!close_by(memory::own_tile_x, memory::camera_x) || !close_by(memory::own_tile_y, memory::camera_y)) return out;
    const auto list = [](int column, int i) { return in_code(0x69, std::uint32_t(column + i)); };
    const auto square = [](int column, int row) { return (row & 3) * 4 + (column & 3); };
    std::array<std::uint8_t, 16> xs, ys;
    for (int i = 0; i < 16; ++i) { xs[i] = ram[list(0x620B, i)]; ys[i] = ram[list(0x621B, i)]; }
    const auto column = std::uint8_t(memory::word(ram, memory::own_tile_x) >> 4), row = std::uint8_t(memory::word(ram, memory::own_tile_y) >> 4);
    xs[square(column, row)] = column | 0x80; ys[square(column, row)] = row;
    auto map = map_in_memory([&](std::uint32_t at) { return ram[at & 0x1FFFFF]; });
    const MapPatch patch{x, y, std::uint16_t(in.x | (in.a & 1) << 8)};
    if (slot < int(map.patches.size())) map.patches[slot] = patch; else map.patches.push_back(patch);
    const auto bank = std::uint32_t(ram[work(0x2042)]) << 13; int turn = ram[in_code(0x69, 0x622B)];
    if (turn > 15) return std::nullopt;
    for (int found = 1; found;) {
        found = 0;
        for (int i = 0; i < 16 && !found; ++i) {
            turn = (turn + 1) & 15;
            if (!(xs[turn] & 0x80)) continue;
            found = 1; xs[turn] &= 0x7F;
            const auto tiles = unpack_square(map, xs[turn], ys[turn]);
            const auto start = bank | (turn >> 2) << 10 | (turn & 3) << 4;
            for (int t = 0; t < 256; ++t) { const auto at = start + (t >> 4) * 64u + (t & 15); put(at, tiles[t].number); put(at | 0x1000, tiles[t].look); }
        }
    }
    put(in_code(0x69, 0x622B), turn);
    for (int i = 0; i < 16; ++i) { put(list(0x620B, i), xs[i]); put(list(0x621B, i), ys[i]); }
    return out;
}

// Starts the change to another area; the next command waits for nothing.
inline std::optional<Effects> change_area(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); const auto task = stage.start_task(0x20, {0x69, 0x668D});
    if (!task) return std::nullopt;
    auto out = changes(stage);
    out.writes.push_back({latest_task, std::uint8_t(*task)}); out.writes.push_back({work(0x263D), 0}); out.writes.push_back({windows, std::uint8_t(ram[windows] | 0x10)});
    return done(std::move(out), ram, 1);
}

// Moves the picture at once.
inline std::optional<Effects> nudge_camera(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Loaded stage(ram); const int way = script.operand(1) >> 1, pixels = script.operand(2);
    if (!script.valid() || way > 3 || !pixels || pixels > 0x7F) return std::nullopt;
    const auto go = ways[way * 2];
    stage.shift_figures(-go.x * pixels, -go.y * pixels);
    auto& c = stage.camera;
    if (go.x) { c.scroll_x = (c.scroll_x + go.x * pixels) & 0xFFFF; c.fine_x = c.scroll_x & 7; } else { c.scroll_y = std::uint8_t(c.scroll_y + go.y * pixels); c.fine_y = c.scroll_y & 7; }
    auto out = changes(stage);
    if (go.y) { const int before = memory::word(ram, work(0x2210)); out.writes.push_back({work(0x2211), std::uint8_t((before + go.y * pixels) >> 8)}); }
    return done(std::move(out), ram, 3);
}

// All colours of the picture as in a photographic negative, and back.
inline std::optional<Effects> negative(Ram ram, Registers, const Tuning&) {
    Effects out;
    for (std::uint32_t i = 0; i < 0x400; ++i) out.writes.push_back({work(0x3600 + i), std::uint8_t(ram[work(0x3600 + i)] ^ (i & 1 ? 1 : 0xFF))});
    out.writes.push_back({colours_changed, 2}); out.writes.push_back({fades_running, std::uint8_t(ram[fades_running] ^ 0x80)});
    return done(std::move(out), ram, 1);
}

// One step of a fade: colours at $F000 -> what is shown.
inline std::optional<Effects> fade_with(Ram ram, Registers in, int table) {
    if (in.x >= most_tasks || ram[now] != in.x) return std::nullopt;
    Loaded stage(ram); const ColourFade fade(stage.tasks[in.x]);
    if (fade.level > 7) return std::nullopt;
    const auto row = ram.subspan(in_code(0x69, std::uint32_t(table)) + fade.level * 8u, 8);
    Effects out;
    for (std::uint32_t palette = 0; palette < 32; ++palette) if (fade.palettes[palette / 8] >> palette % 8 & 1)
        for (std::uint32_t i = palette * 32; i < palette * 32 + 32; i += 2) {
            const auto colour = faded(std::uint16_t(memory::word(ram, stats(0xF000 + i))), row);
            out.writes.push_back({work(0x3600 + i), std::uint8_t(colour)}); out.writes.push_back({work(0x3601 + i), std::uint8_t(colour >> 8)});
        }
    return out;
}

inline std::optional<Effects> fade_colours(Ram ram, Registers in, const Tuning&) { return fade_with(ram, in, memory::word(ram, in_code(0x69, 0x6D58))); }

// --- bags and money

inline std::optional<int> bag_owner(Ram ram, int who) { for (int i = 4; i >= 0; --i) if (ram[stats(0xE80A) + i] == who) return i; return std::nullopt; }
inline bool in_party(Ram ram, int i) { const auto type = ram[stats(0xE80A) + i]; return type && !(type & 0x80); }

inline std::optional<Effects> count_room(Ram ram, Registers, const Tuning&) {
    const Script script(ram); const auto who = ram[work(0x3280)]; int room = 0, last = 0;
    const auto count = [&](int i) { for (int k = 0; k < bag_size; ++k) room += !ram[bags + i * bag_size + k]; last = i; };
    if (!who) { for (int i = 4; i >= 0; --i) if (in_party(ram, i)) count(i); last = 0xFF; }
    else if (const auto i = bag_owner(ram, who)) count(*i);
    Effects out; script.push(out, room);
    if (!who || bag_owner(ram, who)) out.writes.push_back({work(0x3225), std::uint8_t(who ? last : 0)});
    return done(std::move(out), ram, 1);
}
// Puts an item into the first free place (`wanted` 0), or looks for one.
template <bool give> std::optional<Effects> item(Ram ram, Registers, const Tuning&) {
    const Script script(ram); const auto who = ram[work(0x3280)], thing = ram[work(0x327D)], wanted = give ? std::uint8_t(0) : thing;
    Effects out; int answer = 0, asked = -1;
    for (int i = 0; i < 5 && !answer; ++i) {
        if (who ? bag_owner(ram, who) != i : false) continue;
        if (!who) asked = i;
        if (!who && !in_party(ram, i)) continue;
        asked = i;
        for (int k = 0; k < bag_size; ++k) if (ram[bags + i * bag_size + k] == wanted) {
            if (give) out.writes.push_back({std::uint32_t(bags + i * bag_size + k), thing});
            out.writes.push_back({work(0x3281), std::uint8_t(i * bag_size + k)}); answer = ram[stats(0xE80A) + i]; break;
        }
    }
    if (!answer && asked >= 0 && extras().shared_bag) {              // "one bag for everybody": it lies elsewhere, or the bags are full
        const int slot = who ? asked : bag_owner(ram, ram[stats(0xE80A) + ram[work(0x3226)]]).value_or(asked); std::map<int, std::uint8_t> changed;
        const auto at = [](int place) { return std::uint32_t(place < 40 ? bags + place : chest + place - 40); };
        SharedBag stock([&](int place) { const auto it = changed.find(place); return int(it != changed.end() ? it->second : ram[at(place)]); }, [&](int place, int item) { changed[place] = std::uint8_t(item); }, [&](int i) { return ram[stats(0xE80A) + i] != 0; });
        const int found = !give ? stock.bring(thing, slot) : stock.make_room(slot, 1) ? bag_size - 1 : -1;
        if (found >= 0) {
            int place = slot * bag_size + found; if (give) { while (changed.contains(place - 1) ? !changed[place - 1] : !ram[at(place - 1)]) --place; changed[place] = thing; }
            for (const auto& [where, item] : changed) out.writes.push_back({at(where), item});
            out.writes.push_back({work(0x3281), std::uint8_t(place)}); answer = ram[stats(0xE80A) + slot]; asked = slot;
        }
    }
    if (asked >= 0) out.writes.push_back({work(0x3225), std::uint8_t(asked)});
    script.push(out, answer);
    return done(std::move(out), ram, 1);
}
// Hands the item that was found to somebody who trades for it. What has no price is not
// given away: the answer is 255 then. All that is known of it comes to where the menus look, too.
inline std::optional<Effects> hand_over(Ram ram, Registers, const Tuning&) {
    const Script script(ram); const int place = ram[work(0x3281)], thing = place < 5 * bag_size ? ram[bags + place] : 0xFF;
    if (thing >= item_count) return std::nullopt;
    Effects out; int price = 0;
    for (int i = 0; i < 13; ++i) {
        const auto value = ram[memory::in_code(0x6B, std::uint16_t(0x6A14 + i * item_count + thing))]; out.writes.push_back({work(0x3241) + std::uint32_t(i), value});
        if (i == 3 || i == 4) price |= value;
    }
    if (price) {
        const int last = place | (bag_size - 1);
        for (int i = place; i < last; ++i) out.writes.push_back({std::uint32_t(bags + i), ram[bags + i + 1]});
        out.writes.push_back({std::uint32_t(bags + last), 0});
    }
    script.push(out, price ? thing : 0xFF);
    return done(std::move(out), ram, 1);
}
inline int three_bytes(Ram ram, std::uint32_t at) { return ram[at] | ram[at + 1] << 8 | ram[at + 2] << 16; }
template <int sign> std::optional<Effects> change_money(Ram ram, Registers, const Tuning&) {
    const int gold = std::clamp(three_bytes(ram, money) + sign * three_bytes(ram, amount), 0, 0xFFFFFF);
    Effects out; for (int i = 0; i < 3; ++i) out.writes.push_back({money + i, std::uint8_t(gold >> 8 * i)});
    out.go_on = sign < 0 ? 0x6E21 : 0x6E59;                      // the original shows it, should the amount be on the screen
    return out;
}
inline std::optional<Effects> enough_money(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Effects out; script.push(out, three_bytes(ram, money) >= three_bytes(ram, amount));
    return done(std::move(out), ram, 1);
}
// The chest things are left in.
inline std::optional<Effects> chest_room(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Effects out; script.push(out, int(std::count(ram.begin() + chest, ram.begin() + chest + 64, 0)));
    return done(std::move(out), ram, 1);
}
inline std::optional<Effects> chest_put(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Effects out; const int place = int(std::find(ram.begin() + chest, ram.begin() + chest + 64, 0) - (ram.begin() + chest)), told = place < 64 ? place : 0xFF;
    if (place < 64) out.writes.push_back({chest + place, ram[work(0x327D)]});
    out.writes.push_back({work(0x3281), std::uint8_t(told)}); script.push(out, told);
    return done(std::move(out), ram, 1);
}
inline std::optional<Effects> chest_take(Ram ram, Registers, const Tuning&) {
    Effects out; const int place = ram[work(0x3281)];
    if (place > 63) return std::nullopt;
    for (int i = place; i < 63; ++i) out.writes.push_back({std::uint32_t(chest + i), ram[chest + i + 1]});
    out.writes.push_back({chest + 63, 0});
    return done(std::move(out), ram, 1);
}

// "Speak": with voices switched off there is nothing to do. "Load the music of this area": it may be loaded already.
inline std::optional<Effects> stay_silent(Ram ram, Registers, const Tuning&) {
    if (ram[options] & 1) return std::nullopt;
    Effects out; out.writes.push_back({modes, std::uint8_t(ram[modes] | 0x80)});
    return done(std::move(out), ram, 5);
}
inline std::optional<Effects> music_is_loaded(Ram ram, Registers, const Tuning&) {
    if (ram[work(0x2643)] != ram[work(0x2642)]) return std::nullopt;
    return done({}, ram, 1);
}

// Opens a menu in a task of its own. menu_answer picks up what was chosen.
inline std::optional<Effects> ask(Ram ram, Registers, const Tuning&) {
    const Script script(ram); Loaded stage(ram);
    if (!script.valid() || stage.now >= most_tasks) return std::nullopt;
    const auto task = stage.start_task(stage.me().priority, {0x6E, 0x6BCC});
    if (!task) return std::nullopt;
    stage.also(latest_task, *task); stage.also(in_code(0x6E, 0x6BCF), script.operand()); stage.also(in_code(0x6E, 0x6BCD), ram[result]); stage.also(waiting_scripts, ram[waiting_scripts] + 1);
    return done(changes(stage), ram, 2);
}

// A fight begins: its own task takes over when everything has come to rest.
inline std::optional<Effects> start_battle(Ram ram, Registers, const Tuning&) {
    if (ram[pauses] & 1) return Effects{};
    Loaded stage(ram); const auto task = stage.start_task(0x70, {0x6F, 0x601C});
    if (!task) return std::nullopt;
    stage.also(latest_task, *task); stage.also(pauses, ram[pauses] | 1); stage.also(work(0x2641), ram[acting_as]);
    return changes(stage);
}
// Puts a fighter on the battlefield. An enemy's strength is filled in by the routine at 70:6C3E.
inline std::optional<Effects> enter_battle(Ram ram, Registers, const Tuning&) {
    Loaded stage(ram); const auto who = ram[work(0x3225)]; const auto& n = stage.newcomer;
    const int palette = stage.sets[stage.newest_set & 15].palette | 0x10; const auto colours = std::uint32_t(palette * 32 + memory::word(ram, work(0x2220)));
    const auto task = stage.start_task(0x40, {0x70, 0x6D03});
    if (!task || who >= combatant_count || stage.newest_set > 15) return std::nullopt;
    auto& t = stage.tasks[*task];
    if (!stage.dress(t)) return std::nullopt;
    auto& f = stage.figures[t.figure];
    f.x = std::int8_t(n.x.low + 11) * 8 - stage.camera.fine_x; f.y = std::int8_t(n.y.low + 2) * 8 - stage.camera.fine_y; f.flags &= std::uint8_t(~figure_flag::absent);
    t.y.low = n.cover; t.width = 0; t.home_x = 0; t.pixels_left = n.look; t.way = 0; t.note = who;
    for (std::uint32_t i = 0; i < 32; ++i) stage.also(stats(colours + i - 0x3600 + 0xF000), ram[work(colours + i)]);     // kept for fades
    const auto fighter = [&](std::uint32_t column, int value) { stage.also(stats(column + who), value); };
    fighter(0xEB4A, *task); fighter(0xE817, n.x.low); fighter(0xE824, n.y.low); fighter(0xE983, n.size >> 4); fighter(0xE990, n.size & 15); fighter(0xE95C, 0); fighter(0xE94F, 0); fighter(0xE942, 0xFF);
    if (who >= party_slots) fighter(0xE935, 0);
    stage.also(latest_task, *task);
    auto out = changes(stage); if (who >= party_slots) out.go_on = 0x6C3E;
    return out;
}

inline std::optional<Effects> release_portrait(Ram ram, Registers in, const Tuning&) {
    Loaded stage(ram); int slot = 2;
    while (slot >= 0 && ram[portraits + slot] != in.a) --slot;
    if (slot < 0) return Effects{};
    const auto column = [&](std::uint32_t at) { return stats(at) + std::uint32_t(slot); };
    const auto users = std::uint8_t(ram[column(0xEDFA)] - 1); stage.also(portrait, slot); stage.also(column(0xEDFA), users);
    if (!users) {
        stage.also(column(0xEDFD), 0xFF);
        const auto page = ram[column(0xEE00)], palette = ram[column(0xEE03)];
        if ((page && !stage.tiles.give_back(page)) || (palette && !(palette & 0x80) && !stage.scenery_palettes.give_back(palette))) return std::nullopt;
    }
    return changes(stage);
}

// --- parts of other routines

inline std::optional<Effects> add_figure(Ram ram, Registers in, const Tuning&) {
    Loaded stage(ram); const auto figure = stage.add_figure(in.a);
    if (!figure || !in.a || in.a == 0xFF) return std::nullopt;
    auto out = changes(stage); out.a = std::uint8_t(*figure); out.carry = false; return out;
}
inline std::optional<Effects> remove_figure(Ram ram, Registers in, const Tuning&) {
    Loaded stage(ram); if (!stage.remove_figure(in.a)) return std::nullopt;
    return changes(stage);
}
inline std::optional<Effects> sort_figures(Ram ram, Registers, const Tuning&) { Loaded stage(ram); stage.sort_figures(); return changes(stage); }
inline std::optional<Effects> old_masks(Ram ram, Registers, const Tuning&) { Loaded stage(ram); if (!stage.forget_old_masks()) return std::nullopt; return changes(stage); }
inline std::optional<Effects> end_task(Ram ram, Registers in, const Tuning&) {
    if (in.x >= most_tasks) return std::nullopt;
    Loaded stage(ram); if (!stage.tasks[in.x].priority) return std::nullopt;
    stage.end_task(in.x);
    auto out = changes(stage); out.writes.push_back({latest_task, in.x}); out.carry = false; return out;
}
inline std::optional<Effects> reserve_tiles(Ram ram, Registers in, const Tuning&) {
    Loaded stage(ram); const auto from = in.a && in.a < 0x70 ? stage.tiles.take(in.a, 0x10, ram[windows] & 2) : std::nullopt;
    if (!from) return std::nullopt;
    auto out = changes(stage); out.writes.push_back({windows, std::uint8_t(ram[windows] & 0xFD)}); out.a = std::uint8_t(*from); out.carry = false; return out;
}
inline std::optional<Effects> release_tiles(Ram ram, Registers in, const Tuning&) {
    Loaded stage(ram); if (in.a && !stage.tiles.give_back(in.a)) return std::nullopt;
    auto out = changes(stage); out.carry = false; return out;
}

} // namespace directions

// ---------------------------------------------------------------- routines that wait or draw

namespace directions {

inline std::span<std::uint8_t> game(Machine& m) { return {m.bus.bytes->data(), m.bus.bytes->size()}; }
inline void keep(Machine& m, Loaded& stage) { auto ram = game(m); std::vector<Effects::Write> all; stage.changes([&](std::uint32_t at, std::uint8_t v) { all.push_back({at, v}); }); for (const auto& w : all) ram[w.address] = w.value; }

// Ends this turn; the task goes on at `address` in its next one.
inline bool wait(Machine& m, Loaded& stage, int address, unsigned cycles, int frames = 0) {
    stage.yield(std::uint16_t(address), frames); keep(m, stage); m.go_back(); m.spend(cycles);
    return true;
}
inline bool my_turn(Machine& m) { const auto ram = game(m); return ram[now] < most_tasks && m.cpu.mpr[1] == 0xF8 && m.cpu.mpr[2] == 0x68 && m.cpu.mpr[7] == 0x87; }

// A script command that waits puts the script's place and the return address
// into the task, since the stack is shared by all tasks.
inline bool set_script_aside(Machine& m, Loaded& stage) {
    const auto ram = game(m);
    if (ram[thread] != stage.now || m.cpu.x > 0xFE) return false;
    auto& t = stage.me();
    t.go_back.low = pce::pop(m.bus, m.cpu); t.go_back.high = pce::pop(m.bus, m.cpu);
    t.pose = ram[position]; t.patience = ram[position + 1]; t.timer = m.cpu.mpr[4]; t.patience_so_far = ram[acting_as];
    return true;
}
inline bool script_goes_on(Machine& m, Loaded& stage, int length, unsigned cycles) {
    const auto t = stage.me(); keep(m, stage);
    auto ram = game(m); const int to = (t.pose | t.patience << 8) + length;
    ram[thread] = stage.now; ram[position] = std::uint8_t(to); ram[position + 1] = std::uint8_t(to >> 8); ram[acting_as] = t.patience_so_far;
    m.cpu.mpr[4] = t.timer; m.cpu.mpr[5] = std::uint8_t(t.timer + 1);
    m.cpu.pc = std::uint16_t(t.go_back + 1); m.spend(cycles);
    return true;
}
inline bool command_done(Machine& m, Loaded& stage, int length, unsigned cycles) {
    const int to = memory::word(stage.ram, position) + length; stage.also(position, to); stage.also(position + 1, to >> 8);
    keep(m, stage); m.go_back(); m.spend(cycles);
    return true;
}
inline bool task_over(Machine& m, Loaded& stage, unsigned cycles) {
    stage.end_task(stage.now); stage.also(latest_task, stage.now); keep(m, stage); m.go_back(); m.spend(cycles);
    return true;
}
// Goes on in the original, which will come back to `back` (0: to whoever called us).
inline bool hand_over(Machine& m, Loaded& stage, int address, unsigned cycles, int back = 0) {
    keep(m, stage);
    if (back) { pce::push(m.bus, m.cpu, std::uint8_t((back - 1) >> 8)); pce::push(m.bus, m.cpu, std::uint8_t(back - 1)); }
    m.cpu.pc = std::uint16_t(address); m.spend(cycles);
    return true;
}
inline bool script_ready(Machine& m) { const auto ram = game(m); return my_turn(m) && ram[thread] == ram[now] && Script(ram).valid(); }

// --- starting scripts

inline constexpr std::uint8_t on_touch = 0x2A, on_push = 0x2C, on_talk = 0x2D;       // numbers of scripts that people may have

// Everybody on the stage has a table of scripts: number and place, a zero at the end.
inline std::optional<ScriptPlace> find_script(Ram ram, int who, int number) {
    const int scripts = ram[work(0x2F49)], cast = (ram[work(0x20A7)] << 13) + (memory::word(ram, work(0x20A5)) & 0x1FFF);
    const auto byte = [&](std::uint32_t at) { return ram[at & 0x1FFFFF]; };
    const auto start = [&](int offset) { return std::uint32_t(scripts << 13) + std::uint32_t(offset); };
    const int table = byte(std::uint32_t(cast + who * 2)) | byte(std::uint32_t(cast + who * 2 + 1)) << 8;
    if (const auto other = mod_scripts::instead_of({const_cast<std::uint8_t*>(ram.data()), ram.size()}, table, number)) return other;
    auto entry = start(table);
    for (int i = 0; i < 85 && byte(entry); ++i, entry += 3) if (byte(entry) == number) {
        const int offset = byte(entry + 1) | byte(entry + 2) << 8;
        return ScriptPlace{std::uint8_t(scripts + (offset >> 13)), std::uint16_t(0x8000 | (offset & 0x1FFF))};
    }
    return std::nullopt;
}
// A task that runs a script. `priority` 0x60 is behind all the people.
inline std::optional<int> script_task(Loaded& stage, ScriptPlace place, int who, int asked_by) {
    const auto task = stage.start_task(0x60, {0x6E, 0x6062});
    if (!task) return std::nullopt;
    auto& t = stage.tasks[*task];
    t.pose = std::uint8_t(place.at); t.patience = std::uint8_t(place.at >> 8); t.timer = place.bank; t.phase = 1; t.home_y = 0; t.patience_so_far = std::uint8_t(who); t.asked_by = std::uint8_t(asked_by);
    stage.also(latest_task, *task);
    return task;
}
// Somebody's script begins a scene, unless there is one already. False: they have no such script.
inline bool start_script(Loaded& stage, int who, int number) {
    const auto place = find_script(stage.ram, who, number);
    stage.also(acting_as, who); stage.also(work(0x20A8), number);
    if (!place) return false;
    stage.also(work(0x3273), 1);
    if (stage.ram[modes] & 1) return true;
    const auto task = script_task(stage, *place, who, stage.now);
    if (!task) return true;
    stage.tasks[*task].stride_so_far = 0; stage.me().answer = 0;
    stage.also(position, place->at); stage.also(position + 1, place->at >> 8); stage.also(work(0x2092), 0); stage.also(work(0x20AC), 0); stage.also(stats(0xEDB9), 0);
    stage.also(work(0x3279), stage.ram[work(0x322B)]); stage.also(waiting_scripts, 0); stage.also(modes, stage.ram[modes] | 1);
    return true;
}

// Another script beside this one. The variable that `wait_for_script` looks at gets this script's own number.
inline bool run_beside(Machine m) {
    if (!script_ready(m)) return false;
    auto ram = game(m); const Script script(ram); Loaded stage(ram);
    const auto place = find_script(ram, script.operand(2), script.operand(1));
    if (place) {
        const auto task = script_task(stage, *place, script.operand(2), stage.now);
        if (!task) return false;
        stage.tasks[*task].stride_so_far = 1; stage.me().answer = 0;
    }
    stage.also(result, place ? stage.now : 0xFF);
    return command_done(m, stage, 3, 900);
}
// Stops another script, or waits until it isn't in the middle of something.
inline bool stop_script(Machine m) {
    if (!script_ready(m)) return false;
    auto ram = game(m); const Script script(ram); Loaded stage(ram);
    const int variable = script.operand(1) | script.operand(2) << 8; const auto task = ram[variable >> 13 == 7 ? stats(std::uint32_t(variable)) : work(std::uint32_t(variable))];
    if ((variable >> 13 != 1 && variable >> 13 != 7) || (task != stage.now && (task >= most_tasks || !stage.tasks[task].priority))) return false;
    if (task != stage.now) {
        auto& t = stage.tasks[task];
        if (t.home_y) { t.next.address = 0x663F; stage.also(waiting_scripts, ram[waiting_scripts] + 1); }
        else { stage.end_task(task); stage.also(latest_task, task); }
    }
    return command_done(m, stage, 3, 300);
}
inline bool script_can_stop(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram);
    if (stage.me().home_y) return wait(m, stage, 0x6642, 40);
    stage.also(waiting_scripts, ram[waiting_scripts] - 1); return task_over(m, stage, 100);
}

// --- pauses

inline bool pause(Machine m) {
    if (!script_ready(m)) return false;
    const auto ram = game(m); const Script script(ram); Loaded stage(ram);
    const auto frames = script.operand(1), times = script.operand(2);
    if (!set_script_aside(m, stage)) return false;
    if (frames & 0x80 && !(ram[options] & 1)) return script_goes_on(m, stage, 3, 200);       // only with slow text
    Pause p(stage.me()); p.frames = frames & 0x7F; p.times = times;
    return wait(m, stage, 0x6F24, 250, p.frames);
}
inline bool pause_more(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); Pause p(stage.me());
    return --p.times ? wait(m, stage, 0x6F24, 60, p.frames) : script_goes_on(m, stage, 3, 150);
}

// --- people walking for a script

// Gives whoever is meant the next step once the last one is done.
inline bool errand(Machine& m, Loaded& stage, unsigned cycles) {
    Errand e(stage.me());
    if (e.who >= most_tasks) return false;
    auto& walker = stage.tasks[e.who]; const auto speed = game(m)[errand_speed];
    if (walker.way & 0x80) {
        if (e.steps) { walker.way = e.way; walker.speed = speed; --e.steps; }
        else { walker.speed = e.old_speed; return script_goes_on(m, stage, e.length, cycles + 100); }
    }
    return !(walker.way & 0x80) && wait(m, stage, 0x6FC8, cycles);
}
inline bool walk_on(Machine m) { if (!my_turn(m)) return false; Loaded stage(game(m)); return errand(m, stage, 80); }

enum class Walk { steps, steps_at_speed, until };
template <Walk kind> bool walk(Machine m) {
    if (!script_ready(m)) return false;
    auto ram = game(m); const Script script(ram); Loaded stage(ram);
    const auto who = stage.person(script.operand(1), ram[acting_as]);
    if (!who || script.operand(2) > 7 || ram[acting_as] >= stage.cast.size() || *who == stage.now) return false;
    auto& walker = stage.tasks[*who]; const int way = script.operand(2), before = walker.speed;
    int steps = script.operand(3), speed = 0x18;
    if (kind == Walk::steps_at_speed) speed = std::min(0x18 * ram[work(0x3283)] >> 4, 0xFF);
    if (kind == Walk::until) steps = steps_to(way, walker.x, walker.y, script.operand(3) | script.operand(4) << 8);
    if (!set_script_aside(m, stage)) return false;
    ram[errand_speed] = std::uint8_t(speed);
    Errand e(stage.me()); e.who = std::uint8_t(*who); e.way = std::uint8_t(way | way_order::scripted); e.steps = std::uint8_t(steps); e.old_speed = std::uint8_t(before); e.length = kind == Walk::until ? 5 : 4;
    return errand(m, stage, 400);
}

// --- waiting for speech to end

inline bool wait_for_voice(Machine m) {
    if (!script_ready(m)) return false;
    auto ram = game(m); Loaded stage(ram);
    if (!set_script_aside(m, stage)) return false;
    ram[in_code(0x6E, 0x72DF)] = 0;
    return wait(m, stage, 0x72DA, 200);
}
inline bool voice_over(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram);
    if (ram[in_code(0x6E, 0x72DB)]) return wait(m, stage, 0x72DA, 40);
    if (!ram[in_code(0x6E, 0x72DF)]) ram[modes] &= 0x7F;
    return script_goes_on(m, stage, 1, 150);
}

// --- the picture

// Draws a row or column of map tiles beside what was visible so far.
inline void draw_edge(Machine& m, bool column, int number) {
    const auto ram = game(m); const Surroundings map(ram);
    const int left = memory::word(ram, memory::camera_x), top = memory::word(ram, memory::camera_y);
    const int first_number = memory::word(ram, work(0x2054)) & 0xFF, first_look = ram[work(0x2055)];
    const int count = column ? 32 : 34;
    for (int i = 0; i < count; ++i) {
        const int x = column ? number : i - 1, y = column ? i - 1 : number;
        const int tile = map.tile(left + x, top + y, false) + first_number, look = (map.tile(left + x, top + y, true) & ram[in_code(0x69, 0x63B1)]) | ram[in_code(0x69, 0x63B3)];
        Picture::begin_drawing(m, background_cell(ram, x, y));
        m.video_word((tile & 0xFF) | ((look + first_look + (tile >> 8)) & 0xFF) << 8);
    }
}
inline bool edges_ready(Machine& m) { const auto ram = game(m); return !ram[in_code(0x69, 0x6398)]; }      // no debug view
// Squares of the map that come near are put on the list for the unpacker.
inline void order_squares(Machine& m, bool column, int beside) {
    auto ram = game(m); const int left = memory::word(ram, memory::camera_x), top = memory::word(ram, memory::camera_y);
    int x = std::uint16_t(left + (column ? beside : -8)) >> 4, y = std::uint16_t(top + (column ? -8 : beside)) >> 4;
    for (int i = 0; i < 4; ++i, ++(column ? y : x)) {
        const auto slot = std::uint32_t((y & 3) * 4 + (x & 3));
        ram[in_code(0x69, 0x620B) + slot] = std::uint8_t(x | 0x80); ram[in_code(0x69, 0x621B) + slot] = std::uint8_t(y);
    }
}

// Moves the camera one way and draws what comes into view.
inline void scroll(Machine& m, Loaded& stage, int way, int pixels) {
    if (!pixels) return;
    const bool level = way == 0 || way == 4, ahead = way < 4;
    const bool crossed = way == 0 ? stage.scroll_right(pixels) : way == 2 ? stage.scroll_down(pixels) : way == 4 ? stage.scroll_left(pixels) : stage.scroll_up(pixels);
    if (!crossed) return;
    keep(m, stage);
    if (((level ? stage.camera.x : stage.camera.y) & 15) == (ahead ? 8 : 7)) order_squares(m, level, ahead ? 0x30 : -16);
    draw_edge(m, level, ahead ? (level ? 0x20 : 0x1E) : -1);
}
// A diagonal is two straight moves; the original starts with the one that isn't level, except towards up and right.
inline void scroll_with(Machine& m, Loaded& stage, int way, const Figure* followed, int pixels) {
    constexpr int parts[8][2] = {{0, -1}, {2, 0}, {2, -1}, {4, 2}, {4, -1}, {6, 4}, {6, -1}, {0, 6}}, by_script[8][2] = {{0, -1}, {0, 2}, {2, -1}, {4, 2}, {4, -1}, {4, 6}, {6, -1}, {0, 6}};
    for (const int part : followed ? parts[way & 7] : by_script[way & 7]) if (part >= 0)
        scroll(m, stage, part, followed ? Scene::too_far((part & 2 ? followed->y : followed->x).signed_value(), part < 4) : pixels);
}

inline bool turn_camera(Machine m) {                             // a script moves the camera; its own task does the work
    if (!script_ready(m)) return false;
    const auto ram = game(m); const Script script(ram); Loaded stage(ram); const auto way = script.operand(1), steps = script.operand(2);
    const auto task = stage.start_task(stage.me().priority, {0x6D, 0x61EC});
    if (!task || way > 7 || !set_script_aside(m, stage)) return false;
    auto& t = stage.tasks[*task]; t.speed = 0x18; t.way = way; t.stride_so_far = steps; t.asked_by = stage.now; stage.me().answer = 0;
    game(m)[latest_task] = std::uint8_t(*task);
    return wait(m, stage, 0x717A, 600);
}
template <int again, int length> bool wait_for_answer(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m));
    return stage.me().answer ? script_goes_on(m, stage, length, 150) : wait(m, stage, again, 40);
}

inline int pixels_now(Machine& m, Task& t) {
    auto ram = game(m); Motion motion{t.speed, t.rest, t.pixels_left};
    const int pixels = advance(motion, t.way & 1, ram[modes] & 1, ram[in_code(0x6D, 0x6458)]);
    t.rest = motion.rest; t.pixels_left = motion.pixels_left; ram[memory::pixels_moved] = std::uint8_t(pixels);
    return pixels;
}
template <bool start> bool camera_moves(Machine m) {
    if (!my_turn(m) || !edges_ready(m)) return false;
    Loaded stage(game(m)); auto& t = stage.me();
    if (start) { t.rest = 0; t.pixels_left = 8; }
    for (int guard = 0; guard < 256; ++guard) {
        if (const int pixels = pixels_now(m, t)) scroll_with(m, stage, t.way, nullptr, pixels);
        if (t.pixels_left) return wait(m, stage, 0x61F9, 700);
        if (!--t.stride_so_far) break;                           // here: how many tiles are left
        t.pixels_left = 8;
    }
    if (t.asked_by < most_tasks) stage.tasks[t.asked_by].answer = 1;
    stage.end_task(stage.now); keep(m, stage); game(m)[latest_task] = stage.now;
    m.go_back(); m.spend(700);
    return true;
}

// --- fades

inline bool fade_step(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); if (ram[now] >= most_tasks) return false;
    const int table = ram[work(0x2836) + ram[now]] ? 0x6DED : 0x6DAD;               // towards white or black
    const auto colours = fade_with(ram, {0, ram[now], 0}, table);
    if (!colours) return false;
    for (const std::uint32_t at : {0x6D58, 0x6D6B, 0x6D78}) { ram[in_code(0x69, at)] = std::uint8_t(table); ram[in_code(0x69, at + 1)] = std::uint8_t(table >> 8); }
    for (const auto& w : colours->writes) ram[w.address] = w.value;
    ram[colours_changed] = 2;
    if (ram[pauses] & 0x80) { ram[pauses] &= 0x7F; ram[picture_modes] |= 0xC0; }
    Loaded stage(ram); ColourFade fade(stage.me());
    if (fade.advance()) return wait(m, stage, 0x6CA8, 9000, fade.frames);
    --ram[fades_running]; stage.end_task(stage.now); keep(m, stage); ram[latest_task] = stage.now;
    m.go_back(); m.spend(9000);
    return true;
}

// --- what the area's data holds

// Bank and address, as the original leaves them behind.
struct Found { std::uint8_t bank, low, high; bool in_memory = true; std::uint32_t place() const { return std::uint32_t(bank << 13) + std::uint32_t((high << 8 | low) & 0x1FFF); } int address() const { return (high << 8 | low) + 2; } };
inline Found find_data(Ram ram, int number) {
    const int area = ram[work(0x203F)]; const auto* entry = &ram[std::uint32_t(area << 13) + 15];
    Found f{std::uint8_t(area + entry[0] + (entry[2] >> 5)), entry[1], std::uint8_t((entry[2] & 0x1F) | 0x80)};
    for (int i = 0; i < number; ++i) {                           // each thing starts with the way to the next
        const int low = f.low + ram[f.place() & 0x1FFFFF], high = (f.high + ram[(f.place() + 1) & 0x1FFFFF] + (low >> 8)) & 0xFF;
        f = {std::uint8_t(f.bank + (((high - 0x80) & 0xFF) >> 5)), std::uint8_t(low), std::uint8_t((high & 0x1F) | 0x80), f.in_memory && f.bank < 0x87};
    }
    return f;
}
inline std::uint32_t contents(Ram ram, int number) { return find_data(ram, number).place() + 2; }
inline auto bytes_from(Ram ram, std::uint32_t at) { return [ram, at]() mutable { return ram[at++ & 0x1FFFFF]; }; }
inline void to_picture(Machine& m, int at, std::uint16_t value) { auto& word = (*m.bus.vdc.vram)[std::size_t(at & 0x7FFF)]; if (word != value) { word = value; ++m.bus.vdc.vram_changes; } }

inline bool point_at_data(Machine m) {                           // for original code that reads it itself
    const auto ram = game(m); if (m.cpu.mpr[1] != 0xF8) return false;
    const auto f = find_data(ram, m.cpu.a); if (!f.in_memory || f.bank > 0x87) return false;     // no such thing
    const auto area = ram[work(0x203F)];
    ram[work(0x2040)] = std::uint8_t(area + ram[std::uint32_t(area << 13) + 15]);
    ram[work(0x2043)] = f.low; ram[work(0x2044)] = f.high; ram[work(0x2010)] = std::uint8_t(f.address()); ram[work(0x2011)] = std::uint8_t(f.address() >> 8);
    m.cpu.mpr[4] = f.bank; m.cpu.mpr[5] = std::uint8_t(f.bank + 1);
    m.go_back(); m.spend(300);
    return true;
}

// Loads what a scene shows. Picture memory is written at the very end, so that
// anything can still fail before.
class Loading {
public:
    Loading(Machine& m, Loaded& stage) : m(m), stage(stage), ram(stage.ram) {}
    // Tiles: how many words, how they are stored, then packed. They get whole pages.
    std::optional<int> tiles(int number, int elsewhere, bool even) {
        if (elsewhere && !m.bus.adpcm.enabled) return std::nullopt;
        const Source from{ram, elsewhere ? &m.bus.adpcm.ram : nullptr, elsewhere ? beside_the_speech(number) : contents(ram, number)};
        auto byte = from; const int first = byte(); pages = (byte() & 0x7F) + (first != 0);
        if (pages >= 0x80) return std::nullopt;
        const auto page = stage.tiles.take(pages, 0x10, even || ram[windows] & 2);
        if (!page) return std::nullopt;
        jobs.push_back({from, *page << 8}); all_pages += pages;
        stage.also(windows, ram[windows] & 0xFD); stage.also(work(0x2F26), pages); stage.also(work(0x2F27), *page);
        return page;
    }
    // Palettes of 16 colours; 0-15 are the scenery's, 16-31 the figures'.
    std::optional<int> palettes(int number, bool figures) {
        auto byte = bytes_from(ram, contents(ram, number)); const int count = byte();
        const auto first = count ? (figures ? stage.figure_palettes : stage.scenery_palettes).take(count, 1) : std::nullopt;
        if (!first) return std::nullopt;
        colours(byte, count, *first + (figures ? 16 : 0)); stage.also(work(0x2F28), *first);
        if (ram[picture_modes] & (figures ? 0x40 : 0x80)) stage.also(colours_changed, 2);
        return first;
    }
    template <class Byte> void colours(Byte& byte, int count, int first) {
        auto to = std::uint32_t(memory::word(ram, work(0x2220)) + first * 32);
        for (int eight = 0; eight < count * 2; ++eight) for (const auto c : read_colours([&] { return byte(); })) { stage.also(work(to), c); stage.also(work(to + 1), c >> 8); to += 2; }
    }
    void finish() { for (const auto& job : jobs) unpack(m, job.from, job.to); m.spend(unsigned(all_pages) * 10000); }
    template <class Byte> static void unpack(Machine& m, Byte byte, int to) {
        const int first = byte(), look = byte(), words = (look & 0x7F) * 256 + first; const bool two = look & 0x80;
        PictureReader reader(byte);
        for (int i = 0; i < words; ++i) { const int low = reader.next(0), high = reader.next(two); to_picture(m, to++, std::uint16_t(low | high << 8)); }
    }
    int pages = 0;
private:
    // Larger areas keep some tiles in the memory for speech. There too, everything starts with the way to the next.
    std::uint32_t beside_the_speech(int number) const {
        const auto& chip = m.bus.adpcm.ram; std::uint16_t at = 0;
        for (int i = 0; i < number; ++i) at = std::uint16_t(at + (chip[at] | chip[std::uint16_t(at + 1)] << 8));
        return at + 2u;
    }
    struct Source {
        Ram ram; const std::array<std::uint8_t, 65536>* chip; std::uint32_t at;
        std::uint8_t operator()() { const auto here = at++; return chip ? (*chip)[here & 0xFFFF] : ram[here & 0x1FFFFF]; }
    };
    struct Job { Source from; int to; };
    Machine& m; Loaded& stage; Ram ram; std::vector<Job> jobs; int all_pages = 0;
};

inline bool unpack_tiles(Machine m) {                            // from the pointer $10 to $12
    const auto ram = game(m); const auto from = memory::word(ram, work(0x2010));
    // The code that reads them is changed when they come from the sound chip's memory.
    if (!my_turn(m) || ram[in_code(0x68, 0x550F)] != 0xB2 || from < 0x8000 || from >= 0xC000 || m.cpu.mpr[5] != std::uint8_t(m.cpu.mpr[4] + 1)) return false;
    const auto at = std::uint32_t(m.cpu.mpr[4] << 13) + std::uint32_t(from & 0x3FFF); const int size = ram[at] | (ram[at + 1] & 0x7F) << 8;
    if (!size) return false;
    Loading::unpack(m, bytes_from(ram, at), memory::word(ram, work(0x2012)));
    m.result(ram[work(0x2F27)]); m.go_back(); m.spend(unsigned(size) * 40);
    return true;
}

// The pictures of a figure and how they are put together.
inline bool load_set(Loading& loading, Loaded& stage, int slot, int tiles, int elsewhere, int colours, int parts) {
    const auto ram = stage.ram; const auto layout = find_data(ram, parts); const auto look = ram[layout.place() + 2]; auto& set = stage.sets[std::size_t(slot)];
    const auto page = loading.tiles(tiles, elsewhere, look & 0x80);
    const auto palette = page ? loading.palettes(colours, true) : std::nullopt;
    if (!palette) return false;
    set.palette = std::uint8_t(*palette); set.tiles = *page << 3; stage.newest_set = std::uint8_t(slot);
    const auto put = [&](std::uint32_t column, int value) { stage.also(work(column + std::uint32_t(slot)), value); };
    put(0x2C0D, layout.address()); put(0x2C1D, layout.address() >> 8); put(0x2C2D, layout.bank); put(0x2C4D, look & 0x7F);
    return true;
}
inline constexpr std::pair<int, int> set_numbers[4] = {{0x2B98, 0x2B82}, {0x2B88, 0x2B83}, {0x2BA8, 0x2B84}, {0x2BB8, 0x2B86}};      // kept for each set; as the script gives them
inline bool load_pictures(Machine m) {                           // for someone new, by the number in A
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); const int wanted = m.cpu.a; Loading loading(m, stage);
    int slot = 15; while (slot >= 0 && (wanted == 0xFF || stage.sets[std::size_t(slot)].number != wanted)) --slot;
    if (slot < 0) {
        slot = 0; while (slot < 16 && !(stage.sets[std::size_t(slot)].number & 0x80)) ++slot;
        if (slot == 16) return false;
        stage.sets[std::size_t(slot)].number = std::uint8_t(wanted & 0x7F); stage.sets[std::size_t(slot)].users = 0;
        std::array<int, 4> n{}; for (std::size_t i = 0; i < 4; ++i) { n[i] = ram[work(std::uint32_t(set_numbers[i].second))]; stage.also(work(std::uint32_t(set_numbers[i].first + slot)), n[i]); }
        if (!load_set(loading, stage, slot, n[0], n[1], n[2], n[3])) return false;
    }
    ++stage.sets[std::size_t(slot)].users; stage.newest_set = std::uint8_t(slot);
    keep(m, stage); m.go_back(); loading.finish();
    return true;
}

// --- portraits

inline bool load_portrait(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); Loading loading(m, stage); int slot = 2;
    while (slot >= 0 && ram[portraits + slot] != m.cpu.a) --slot;
    const auto column = [&](std::uint32_t at) { return stats(at) + std::uint32_t(slot); };
    if (slot >= 0) stage.also(column(0xEDFA), ram[column(0xEDFA)] + 1);
    else {
        slot = 0; while (slot < 3 && !(ram[portraits + slot] & 0x80)) ++slot;
        if (slot == 3) return false;
        const auto want = [&](int at) { return ram[stats(std::uint32_t(at))]; };
        const auto page = loading.tiles(want(0xEDEB), want(0xEDEC), false); const auto palette = page ? loading.palettes(want(0xEDED), false) : std::nullopt;
        if (!palette) return false;
        stage.also(column(0xEDFD), m.cpu.a); stage.also(column(0xEDFA), 1); stage.also(column(0xEDF1), want(0xEDEB)); stage.also(column(0xEDF7), want(0xEDED)); stage.also(column(0xEE00), *page); stage.also(column(0xEE03), *palette);
    }
    stage.also(portrait, slot);
    keep(m, stage); m.go_back(); loading.finish();
    return true;
}
// Four numbers for each portrait's window, and those of the text window meanwhile, are kept inside the code.
inline std::uint32_t portrait_window(int number, int part) { return in_code(0x6E, std::uint32_t(0x7BAE + part * 3 + number)); }
inline std::uint32_t window_aside(int part) { return in_code(0x6E, std::uint32_t(0x7C4D + part)); }
inline std::uint32_t window_now(int part) { return work(std::uint32_t(0x2077 + part)); }
template <bool opening> bool frame_portrait(Machine m) {
    const auto ram = game(m); const auto number = ram[portrait]; if (!my_turn(m) || number > 2) return false;
    for (int i = 0; i < 4; ++i) {
        if (opening) ram[portrait_window(number, i)] = ram[work(std::uint32_t(0x3476 + i))];
        ram[window_aside(i)] = ram[window_now(i)]; ram[window_now(i)] = ram[portrait_window(number, i)];
    }
    if (!opening) ram[hidden_picture] = ram[portrait_window(number, 4)];
    m.cpu.pc = opening ? 0x7BE6 : 0x7C14; m.spend(300);
    return true;
}
inline std::optional<Effects> portrait_covers(Ram ram, Registers, const Tuning&) {       // remembers what is behind it
    if (ram[portrait] > 2) return std::nullopt;
    Effects out; out.writes.push_back({portrait_window(ram[portrait], 4), ram[hidden_picture]}); return out;
}
inline std::optional<Effects> window_as_before(Ram ram, Registers, const Tuning&) {
    Effects out; for (int i = 0; i < 4; ++i) out.writes.push_back({window_now(i), ram[window_aside(i)]}); return out;
}
// A picture made of tiles: every place is stored as the difference to the one before.
inline bool draw_portrait(Machine m) {                           // of the speaker
    const auto ram = game(m); if (!my_turn(m)) return false;
    int slot = 2; while (slot >= 0 && ram[portraits + slot] != ram[acting_as]) --slot;
    if (slot < 0) return false;
    const auto column = [&](std::uint32_t at) { return ram[stats(at) + std::uint32_t(slot)]; };
    const int left = std::uint8_t(ram[portrait_window(slot, 0)] + 1), top = std::uint8_t(ram[portrait_window(slot, 1)] + 1), base = column(0xEE00) << 4 | (column(0xEE03) & 15) << 12;
    auto byte = bytes_from(ram, contents(ram, ram[stats(0xEDEF)])); const int width = byte(), height = byte();
    if (!width || !height || width > 32) return false;
    PictureReader reader(byte); int tile = 0;
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) { const int low = reader.next(); tile = (tile + low + (reader.next() << 8)) & 0xFFFF; to_picture(m, background_cell(ram, left + x, top + y), std::uint16_t(tile + base)); }
    ram[portrait] = std::uint8_t(slot); ram[work(0x3476)] = std::uint8_t(left); ram[work(0x3477)] = std::uint8_t(top + height); ram[work(0x3478)] = std::uint8_t(width); ram[work(0x3479)] = 0;
    m.go_back(); m.spend(unsigned(width * height) * 200);
    return true;
}

// --- the map

inline bool map_in_order(Ram ram) { return ram[work(0x205D)] <= 32 && ram[in_code(0x69, 0x622B)] < 16; }
// Unpacks up to `most` of the squares that are on the list.
inline void unpack_squares(std::span<std::uint8_t> ram, int most) {
    const auto map = map_in_memory([ram](std::uint32_t at) { return ram[at & 0x1FFFFF]; }); const auto bank = std::uint32_t(ram[work(0x2042)]) << 13;
    auto& turn = ram[in_code(0x69, 0x622B)];
    for (int idle = 0; idle < 16 && most; ++idle) {
        turn = (turn + 1) & 15; auto& x = ram[in_code(0x69, 0x620B) + turn];
        if (!(x & 0x80)) continue;
        x &= 0x7F; const auto tiles = unpack_square(map, x, ram[in_code(0x69, 0x621B) + turn]); const auto start = bank | std::uint32_t(turn >> 2) << 10 | std::uint32_t(turn & 3) << 4;
        for (std::uint32_t t = 0; t < 256; ++t) { const auto at = start + (t >> 4) * 64 + (t & 15); ram[at] = tiles[t].number; ram[at | 0x1000] = tiles[t].look; }
        --most; idle = -1;
    }
}
inline bool next_square(Machine m) {                             // the map's own task does one each turn
    auto ram = game(m); if (m.cpu.mpr[1] != 0xF8 || !map_in_order(ram)) return false;
    const auto list = ram.subspan(in_code(0x69, 0x620B), 16); const bool any = std::any_of(list.begin(), list.end(), [](auto x) { return x & 0x80; });
    if (any) unpack_squares(ram, 1);
    m.flag(pce::C, any); m.go_back(); m.spend(any ? 12000 : 250);
    return true;
}
inline void unpack_all_around(std::span<std::uint8_t> ram) {
    const int x = std::uint16_t(memory::word(ram, memory::camera_x) - 8) >> 4, y = std::uint16_t(memory::word(ram, memory::camera_y) - 8) >> 4;
    for (int i = 0; i < 16; ++i) { const int column = x + i % 4, row = y + i / 4; const auto slot = std::uint32_t((row & 3) * 4 + (column & 3)); ram[in_code(0x69, 0x620B) + slot] = std::uint8_t(column | 0x80); ram[in_code(0x69, 0x621B) + slot] = std::uint8_t(row); }
    unpack_squares(ram, 16);
}
inline bool unpack_around(Machine m) {
    auto ram = game(m); if (m.cpu.mpr[1] != 0xF8 || !map_in_order(ram)) return false;
    unpack_all_around(ram); m.go_back(); m.spend(190000);
    return true;
}
inline bool draw_everything(Machine m) {
    if (m.cpu.mpr[1] != 0xF8 || !edges_ready(m)) return false;
    for (int row = -2; row < 31; ++row) draw_edge(m, false, row);
    m.go_back(); m.spend(60000);
    return true;
}
// Tiles, colours, shapes and the list of squares of a map, by the numbers in $2FDD to $2FE5.
inline bool set_up_map(Loading& loading, Loaded& stage, bool same_edges) {
    const auto ram = stage.ram; const auto want = [&](int at) { return ram[work(std::uint32_t(at))]; }; const auto put = [&](int at, int value) { stage.also(work(std::uint32_t(at)), value); };
    const auto code = [&](int at) { return in_code(0x69, std::uint32_t(at)); }; const auto word = [&](int at, int value) { put(at, value); put(at + 1, value >> 8); };
    int page = want(0x2F5C), first = want(0x2F5B);
    if (want(0x2FDD) != ram[code(0x6000)] || want(0x2FDE) != ram[code(0x6001)]) {
        if (page && !stage.tiles.give_back(page)) return false;
        const auto now = loading.tiles(want(0x2FDD), want(0x2FDE), false); if (!now) return false;
        page = *now; put(0x2F5C, page); word(0x2057, loading.pages << 4); stage.also(code(0x6000), want(0x2FDD)); stage.also(code(0x6001), want(0x2FDE));
        const auto look = ram[code(0x61FD) + std::uint32_t((loading.pages - 1) >> 4 & 0xFF)]; put(0x205C, look); stage.also(code(0x63B1), look | 0xF0);
    }
    if (want(0x2FDF) != ram[code(0x6002)]) {
        if (first) { if (!stage.scenery_palettes.give_back(first)) return false; stage.also(code(0x6002), 0xFF); }
        auto byte = bytes_from(ram, contents(ram, want(0x2FDF))); const int count = byte();        // the last one isn't counted
        const auto now = count > 1 ? stage.scenery_palettes.take(count - 1, 1) : std::nullopt; if (!now) return false;
        first = *now; put(0x2F5B, first); loading.colours(byte, count, first);
    }
    put(0x2054, page << 4); put(0x2056, page >> 4); put(0x2055, first << 4 | page >> 4);
    const auto point = [&](int number, int low, int high, int bank) { const auto f = find_data(ram, number); stage.also(code(low), f.address()); stage.also(code(high), f.address() >> 8); stage.also(code(bank), f.bank); return f; };
    point(want(0x2FE1), 0x650C, 0x6512, 0x64EA);
    {   // how high every tile is, and which of its dots hide what is behind
        auto byte = bytes_from(ram, contents(ram, want(0x2FE3))); const int low = byte(), size = low | byte() << 8; PictureReader reader(byte);
        if (!size || size > 0xC00) return false;
        for (std::uint32_t i = 0; i < std::uint32_t(size); ++i) stage.also(stats(0xF400 + i), reader.next());
        stage.also(in_code(0x6B, 0x64F8), 0xF8); stage.also(in_code(0x6B, 0x64F1), 0);
    }
    const auto list = point(want(0x2FE5), 0x662C, 0x6632, 0x6636); const auto at = list.place() + 2; const int width = ram[at] & 0x7F, height = ram[at + 1] & 0x7F;
    if (width > 63 || height > 63) return false;
    put(0x2053, ram[at] & 0x80); put(0x2F4F, width); put(0x2F50, height); put(0x2F59, 0); put(0x2F5A, 12);
    if (!same_edges) { word(0x2F53, 0); word(0x2F51, width * 16 - 32); word(0x2F57, 0); word(0x2F55, height * 16 - 30); }
    int squares = list.address() + width * height * 2 + 2, bank = list.bank;
    if (squares >= 0xA000) { squares -= 0x2000; ++bank; }
    word(0x2059, squares); put(0x205B, bank);
    stage.also(modes, ram[modes] & 0xDF);
    return true;
}
template <bool same_edges> bool map_command(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); Loading loading(m, stage);
    if (!set_up_map(loading, stage, same_edges || stage.ram[modes] & 0x20)) return false;
    keep(m, stage); m.go_back(); loading.finish();
    return true;
}

// --- everybody's sprites

inline bool list_sprites(Machine m) {
    const auto ram = game(m); const auto in_front = ram[in_code(0x6B, 0x65CA)]; if (m.cpu.mpr[1] != 0xF8 || in_front & 0x7F) return false;
    const int before = ram[work(0x2216)];                              // the subtitles of speech are there already
    const Loaded stage(ram); auto shown = stage.sprites(in_front); int at = memory::word(ram, work(0x2214)) + 4 * before;
    const auto room = std::size_t(std::max(most_figure_pieces - before, 0)); if (shown.size() > room) shown.erase(shown.begin() + std::ptrdiff_t(room), shown.end());
    for (std::size_t i = 0; i < room; ++i) { const auto s = i < shown.size() ? shown[i] : FigurePiece{}; for (const auto value : {s.y, s.x, s.tiles, s.look}) to_picture(m, at++, value); }
    ram[work(0x2216)] = std::uint8_t(before + int(shown.size())); m.cpu.pc = 0x5C80; m.spend(unsigned(shown.size()) * 350 + 800);
    return true;
}
inline bool look_behind_everybody(Machine m) {                   // after the background has changed
    if (m.cpu.mpr[1] != 0xF8) return false;
    auto ram = game(m); Loaded stage(ram); Picture picture(m);
    for (int i = stage.next_figure[most_figures], guard = 0; !stage.frozen && i < most_figures && guard < most_figures; i = stage.next_figure[i], ++guard)
        if (!(stage.figures[i].first_piece & 0x80)) stage.look_behind(stage.figures[i], picture);
    stage.also(in_code(0x6B, 0x65CA), ram[memory::switches] & 4 ? 0x80 : 0);
    keep(m, stage); m.go_back(); m.spend(3000);
    return true;
}

// A figure's outline is the chain of cover pieces. The original's
// 6b:606c/6097/6707 path does the same allocation in several small routines.
inline bool figure_outline(Machine m) {
    // Bit 0: the current picture is busy, everybody stays as they are.
    if (m.get(0x2084) & 1) { m.go_back(); m.spend(6); return true; }
    if (m.cpu.mpr[1] != 0xF8 || m.cpu.y >= most_figures) return false;
    auto ram = game(m); Loaded stage(ram); auto& figure = stage.figures[m.cpu.y];
    const int x = m.get(0x205E) | m.get(0x205F) << 8, y = m.get(0x2060) | m.get(0x2061) << 8;
    if (!stage.outline(figure, m.cpu.a, x, y)) return false;
    if (figure.first_piece & 0x80) { keep(m, stage); m.go_back(); m.spend(200); return true; }        // nothing to hide
    int last = figure.first_piece;
    for (int guard = 0; guard < int(stage.pieces.size()); ++guard) {
        const int next = stage.pieces[std::size_t(last)].next;
        if (next == last_piece) break;
        if (next >= stage.pieces.size()) return false;
        last = next;
    }
    keep(m, stage); m.cpu.a = 4; m.cpu.x = std::uint8_t(last); m.cpu.y = 1; m.cpu.nz(m.cpu.a);
    m.go_back(); m.spend(3000); return true;
}

// Compares each cover piece with the map and writes its 16-row mask to VRAM.
// Picture::draw_mask performs the same 16 words followed by 48 zero words as
// the original's 621b/6335/6369/64ac sequence.
inline bool look_behind_one(Machine m) {
    if (m.get(0x2084) & 1) { m.go_back(); m.spend(6); return true; }
    if (m.cpu.mpr[1] != 0xF8 || m.cpu.y >= most_figures) return false;
    auto ram = game(m); Loaded stage(ram); auto& figure = stage.figures[m.cpu.y];
    const int original_y = m.cpu.y;
    int last = m.cpu.x;
    if (!(figure.first_piece & 0x80)) {
        for (int at = figure.first_piece, guard = 0; guard < int(stage.pieces.size()); ++guard) {
            if (at >= stage.pieces.size()) return false;
            const auto& piece = stage.pieces[std::size_t(at)];
            last = at;
            if (piece.next == last_piece) break;
            at = piece.next;
        }
    }
    if (stage.frozen) { m.go_back(); m.spend(6); return true; }
    Picture picture(m); stage.look_behind(figure, picture); keep(m, stage);
    if (const int address = picture.next_read_address(); address >= 0) { m.video(0, 1); m.video_word(address); m.video(0, 2); }
    m.cpu.a = figure.covered & 0x80; m.cpu.x = std::uint8_t(last); m.cpu.y = std::uint8_t(original_y); m.cpu.nz(m.cpu.a);
    m.go_back(); m.spend(3000); return true;
}

// --- a picture instead of the map, and back

inline void hide_everybody(Loaded& stage, bool hide) {
    for (int i = stage.next_figure[most_figures], guard = 0; i < most_figures && guard < most_figures; i = stage.next_figure[i], ++guard) { auto& flags = stage.figures[i].flags; flags = std::uint8_t(hide ? flags | figure_flag::hidden : flags & ~figure_flag::hidden); }
    stage.also(in_code(0x68, 0x4D45), hide ? 0x10 : 0);
}
// Figures and map tiles are given up. Where the map was, the screen becomes empty.
inline bool clear_stage(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); const int tiles = memory::word(ram, work(0x2057)), first = ram[work(0x2054)] | ram[work(0x2056)] << 8;
    hide_everybody(stage, true);
    if (const auto palette = ram[work(0x2F5B)]) { if (!stage.scenery_palettes.give_back(palette)) return false; stage.also(work(0x2F5B), 0); stage.also(in_code(0x69, 0x6002), 0xFF); }
    if (const auto page = ram[work(0x2F5C)]) { if (!stage.tiles.give_back(page)) return false; for (const auto at : {0x2F5C, 0x2057, 0x2058}) stage.also(work(std::uint32_t(at)), 0); stage.also(in_code(0x69, 0x6000), 0xFF); stage.also(in_code(0x69, 0x6001), 0xFF); }
    for (std::size_t i = 1; i < stage.sets.size(); ++i) if (const auto& set = stage.sets[i]; !(set.number & 0x80)) {
        const int page = set.tiles >> 3 & 0xFF; stage.newest_set = std::uint8_t(i);
        if ((page && !stage.tiles.give_back(page)) || (!(set.palette & 0x80) && !stage.figure_palettes.give_back(set.palette))) return false;
    }
    if (!stage.drop_masks()) return false;
    stage.also(quiet, ram[quiet] | 1);
    keep(m, stage);
    const int empty = memory::word(ram, work(0x311F)) + 1;
    for (int y = 0; y < 30; ++y) for (int x = 0; x < 32; ++x) { const int at = background_cell(ram, x, y), cell = (*m.bus.vdc.vram)[std::size_t(at)]; if ((((cell & 0xFFF) - first) & 0xFFFF) < tiles) to_picture(m, at, std::uint16_t(empty)); }
    m.go_back(); m.spend(60000);
    return true;
}
inline bool restore_stage(Machine m) {                           // in the original's order, which decides where everything ends up
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); Loading loading(m, stage);
    hide_everybody(stage, false);
    if (!map_in_order(ram) || !set_up_map(loading, stage, true)) return false;
    for (int i = 1; i < 16; ++i) if (!(stage.sets[std::size_t(i)].number & 0x80)) {
        std::array<int, 4> n{}; for (std::size_t k = 0; k < 4; ++k) { n[k] = ram[work(std::uint32_t(set_numbers[k].first + i))]; stage.also(work(std::uint32_t(set_numbers[k].second)), n[k]); }
        if (!load_set(loading, stage, i, n[0], n[1], n[2], n[3])) return false;
    }
    if (!stage.renew_masks()) return false;
    stage.also(quiet, ram[quiet] & 0xFE);
    keep(m, stage); unpack_all_around(ram); m.cpu.pc = 0x4A51; loading.finish();
    return true;
}

// --- text and the windows around it

// Prints the text at the pointer. Whatever is on the stack goes into memory of
// the text's own, so that it can take its time.
inline bool print(Machine& m, Loaded& stage, int speed, int style) {
    const auto ram = stage.ram; const int bottom = ram[work(0x2B55)]; int kept = 0;
    if (bottom < m.cpu.sp || bottom - m.cpu.sp > 28) return false;
    for (int at = m.cpu.sp; at != bottom; ++at) stage.also(work(std::uint32_t(0x2B5F + kept++)), ram[work(std::uint32_t(0x2101 + at))]);
    m.cpu.sp = std::uint8_t(bottom);
    stage.also(work(0x2B81), style); stage.also(text_speed, speed); stage.also(work(0x2B5E), kept - 1); stage.also(work(0x2B7F), 0); stage.also(work(0x2B80), 0);
    if (ram[in_code(0x68, 0x506C)] == 0x9C) stage.also(work(0x2B5B), 0);         // some texts bring a style of their own; this instruction is changed for them
    stage.also(text_credit, 16); stage.also(text_waits, 0); stage.also(text_inside, 0); stage.also(in_code(0x68, 0x515A), m.cpu.mpr[3]);
    return hand_over(m, stage, 0x5093, 300);
}
inline bool text_begins(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m));
    // A text that is told from where it lies in the game's own memory: in another language it goes where messages are put together.
    if (const int at = m.word(0x207C); translation::now && at >= 0x4000 && at < 0x8000)
        if (const auto* other = story::other_words(stage.ram, story::whole_text([&](int place) { return m.get(place & 0xFFFF); }, at)); other && other->size() < 0xFF) {
            for (std::size_t i = 0; i <= other->size(); ++i) stage.also(work(std::uint32_t(0x3123 + i)), i < other->size() ? std::uint8_t((*other)[i]) : 0);
            stage.also(text_at, 0x23); stage.also(text_at + 1, 0x31);
        }
    if (!print(m, stage, m.cpu.a, m.cpu.y)) return false;
    if (talk::listener) talk::listener->text_begins(m.bus, m.cpu);
    return true;
}
inline bool text_goes_on(Machine m) {                            // with as many letters as a frame's time allows
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram;
    stage.also(text_at, ram[work(0x2B59)]); stage.also(text_at + 1, ram[work(0x2B5A)]); stage.also(text_credit, ram[text_credit] + (ram[text_speed] & 0x7F));
    return hand_over(m, stage, 0x5093, 60);
}
// Single bytes on top of each other: what texts and windows inside others have to find again.
struct Pile {
    Loaded& stage; int height;
    explicit Pile(Loaded& stage) : stage(stage), height(stage.ram[work(0x208C)]) {}
    void push(int value) { stage.also(stats(0xEB94) + std::uint32_t(height++), value); stage.also(work(0x208C), height); }
    std::uint8_t pop() { --height; stage.also(work(0x208C), height); return stage.ram[stats(0xEB94) + std::uint32_t(height & 0xFF)]; }
};
inline bool text_stops(Machine m) {                              // for now, or because it is over (carry)
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram;
    if (!(m.cpu.p & pce::C)) {
        stage.also(work(0x2B59), ram[text_at]); stage.also(work(0x2B5A), ram[text_at + 1]);
        return ram[text_waits] ? hand_over(m, stage, 0x50A3, 40) : wait(m, stage, 0x5084, 60);
    }
    if (ram[text_inside]) {                                      // a name or number within a text; the text goes on
        Pile pile(stage); const int speed = pile.pop();
        stage.also(text_speed, speed); stage.also(work(0x2B5B), pile.pop()); stage.also(text_at, pile.pop()); stage.also(text_at + 1, pile.pop());
        stage.also(text_inside, ram[text_inside] - 1); stage.also(text_credit, ram[text_credit] + (speed & 0x7F));
        return hand_over(m, stage, 0x5093, 200);
    }
    stage.also(quiet, ram[quiet] & 0xF7); keep(m, stage);
    for (int i = ram[work(0x2B5E)]; !(i & 0x80); --i) pce::push(m.bus, m.cpu, ram[work(std::uint32_t(0x2B5F + i))]);
    m.cpu.a = m.cpu.mpr[3] = ram[in_code(0x68, 0x515A)]; m.cpu.x = stage.now; m.go_back(); m.spend(300);
    return true;
}
inline bool button_awaited(Machine m) {                          // the sign for it blinks
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram; const auto sign = ram[text_waits], frames = ram[work(0x2B5D)];
    if (sign >= most_figures) return false;
    auto& flags = stage.figures[sign].flags; flags = std::uint8_t(frames & 8 ? flags | 1 : flags & 0xFE);
    const auto now = std::uint8_t(frames + 1); stage.also(work(0x2B5D), now);
    if (ram[windows] & 0x40 && ram[work(0x322C)] < now) return hand_over(m, stage, 0x50D6, 80);       // in a battle it goes on by itself
    constexpr int either_button = 3;
    return ram[work(0x2634)] & either_button ? hand_over(m, stage, 0x50D1, 80) : wait(m, stage, 0x50B7, 80);
}

// "Say line n": a task of its own does that, and the script goes on. Until it
// is through, the script counts as busy.
inline bool say(Machine m) {
    if (!script_ready(m)) return false;
    Loaded stage(game(m)); const int line = Script(stage.ram).operand(); const auto task = stage.start_task(stage.me().priority, {0x6E, 0x6587}); if (!task) return false;
    stage.tasks[std::size_t(*task)].asked_by = stage.now; ++stage.me().home_y;
    stage.also(latest_task, *task); stage.also(in_code(0x6E, 0x6598), line);
    return command_done(m, stage, 2, 500);
}
inline bool line_said(Machine m) {
    if (!my_turn(m) || game(m)[work(0x29FE) + game(m)[now]] >= most_tasks) return false;
    Loaded stage(game(m)); --stage.tasks[stage.me().asked_by].home_y;
    return task_over(m, stage, 100);
}
inline bool say_and_wait(Machine m) {                            // unpacks line n and prints it
    if (!my_turn(m) || !Script(game(m)).valid()) return false;
    // None of the game's scripts has this command. It writes where the last letter on the screen was, window or
    // not, and if the text takes its time, everything that runs meanwhile goes wrong. In a mod it is a line like any other.
    if (mod_scripts::here(Script(game(m)).bank)) return say(m);
    Loaded stage(game(m)); const Script script(stage.ram); m.cpu.a = script.operand();
    stage.also(work(0x207E), 0x23); stage.also(work(0x207F), 0x31); stage.also(work(0x20AB), stage.ram[work(0x327A)]);
    return hand_over(m, stage, 0x655B, 60, 0x6549);
}
// A pause in the middle of what somebody says, as long as a window is open.
inline bool breathe(Machine m) {
    if (!script_ready(m) || m.cpu.sp > 0xF0) return false;
    Loaded stage(game(m)); const int code = Script(stage.ram).operand(), bottom = stage.ram[work(0x2B55)];
    if (stage.ram[open_windows] && (bottom < m.cpu.sp + 2 || bottom - m.cpu.sp > 20)) return false;
    if (!set_script_aside(m, stage)) return false;
    stage.also(in_code(0x6E, 0x7AA9), code);
    if (!stage.ram[open_windows]) return script_goes_on(m, stage, 2, 200);
    stage.also(text_at, 0xA9); stage.also(text_at + 1, 0x7A); keep(m, stage);
    pce::push(m.bus, m.cpu, 0x70); pce::push(m.bus, m.cpu, 0xE5);
    Loaded again(game(m)); return print(m, again, 0, 1);
}

// Up to seven windows can lie on top of each other.
inline void choose_ink(Loaded& stage, int colour) {
    stage.also(in_code(0x6C, 0x623F), stage.ram[in_code(0x6C, 0x6241)]); stage.also(in_code(0x6C, 0x6241), colour);
    for (const auto at : {0x6210, 0x621D, 0x622A}) { stage.also(in_code(0x6C, std::uint32_t(at)), colour & 1 ? 0 : 3); colour >>= 1; }
}
inline std::uint32_t window_kept(int number, int part) { return in_code(0x6C, std::uint32_t(0x77C2 + part * 8 + number)); }
inline bool window_drawn(Machine m) {                            // the pen goes to the first line of the new one
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram; Pile pile(stage);
    for (const auto at : {0x311B, 0x2073, 0x2074}) pile.push(ram[work(std::uint32_t(at))]);
    stage.also(map_marks, ram[map_marks] & 0xFD); choose_ink(stage, 1);
    for (const auto at : {0x311B, 0x311C, 0x2073, 0x2074}) stage.also(work(std::uint32_t(at)), 1);
    int menu = 0;                                                // places to choose from: a list for every window
    if (ram[open_windows]) { const int before = ram[work(0x3251)]; pile.push(before); menu = (before + 1 + 2 * ram[stats(0xEC54) + std::uint32_t(before)]) & 0xFF; }
    stage.also(work(0x3251), menu); stage.also(stats(0xEC54) + std::uint32_t(menu), 0);
    return hand_over(m, stage, 0x794E, 500);
}
inline std::optional<Effects> window_opened(Ram ram, Registers, const Tuning&) {
    const int number = ram[open_windows]; if (number > 6) return std::nullopt;
    Effects out; for (int i = 0; i < 5; ++i) out.writes.push_back({window_kept(number, i), ram[window_now(i)]});
    out.writes.push_back({open_windows, std::uint8_t(number + 1)}); return out;
}
inline bool close_window(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram; const int number = ram[open_windows] - 1;
    if (number < 0 || number > 7) return false;
    stage.also(in_code(0x6C, 0x797D), 0); stage.also(open_windows, number);
    for (int i = 0; i < 5; ++i) stage.also(window_now(i), ram[window_kept(number, i)]);
    if (number) { Pile pile(stage); stage.also(work(0x3251), pile.pop()); }
    return hand_over(m, stage, 0x7976, 300);
}
inline bool window_text_gone(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); Pile pile(stage);
    for (const auto at : {0x2074, 0x2073, 0x311B}) stage.also(work(std::uint32_t(at)), pile.pop());
    keep(m, stage); m.go_back(); m.spend(150);
    return true;
}
inline std::optional<Effects> window_closed(Ram ram, Registers, const Tuning&) {         // the one below is written to again
    const int number = ram[open_windows] - 1; if (number > 7) return std::nullopt;
    Effects out; for (int i = 0; number >= 0 && i < 5; ++i) out.writes.push_back({window_now(i), ram[window_kept(number, i)]});
    return out;
}
// "Close the window", "close the portrait". 1: what was behind needn't come back, the whole picture changes anyway; 2: only during a film.
template <int close, int back> bool close_command(Machine m) {
    if (!script_ready(m)) return false;
    Loaded stage(game(m)); const int how = Script(stage.ram).operand();
    if (how == 1 || (how == 2 && stage.ram[windows] & 8)) stage.also(quiet, stage.ram[quiet] | 0x40);
    return hand_over(m, stage, close, 60, back);
}

// --- sound: what to play is decided here, the player is called by the original

inline bool sound(Machine m) {
    if (m.cpu.mpr[1] != 0xF8) return false;
    const auto ram = game(m); const auto number = m.cpu.a;
    if (number == 0xFE || number == 0xFD) { ram[work(0x248A)] = number == 0xFE ? 5 : 0; m.go_back(); m.spend(50); return true; }      // music fades out, or stops doing so
    pce::push(m.bus, m.cpu, m.cpu.x); pce::push(m.bus, m.cpu, m.cpu.y);
    if (number < 0x80) { ram[work(0x20F8)] = number; m.cpu.a = 0x0B; } else m.cpu.a = 0x10;                                             // plays it, or silence
    m.cpu.pc = 0x7A6A; m.spend(40);
    return true;
}
// A song has two numbers, one for each kind of sound in the options. $FF starts the last one again, $FD the one before, $FE stops it.
inline bool music_command(Machine m) {
    if (!script_ready(m)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram; const auto number = Script(ram).operand();
    if (number == 0xFE) return hand_over(m, stage, 0x6B25, 30);
    std::array<std::uint8_t, 2> song{number, number}; const std::array<std::uint8_t, 2> last{ram[work(0x3275)], ram[work(0x3276)]};
    if (number == 0xFF) song = last;
    else {
        if (number == 0xFD) song = {ram[work(0x3277)], ram[work(0x3278)]};
        for (std::uint32_t i = 0; i < 2; ++i) { stage.also(work(0x3277 + i), last[i]); stage.also(work(0x3275 + i), song[i]); }
    }
    if (ram[options] & 8) std::swap(song[0], song[1]);
    if (song[0] == ram[work(0x3285)]) return command_done(m, stage, 2, 200);            // it is playing already
    m.cpu.a = song[0]; m.cpu.x = song[1];
    return hand_over(m, stage, 0x6B4C, 100, 0x6B11);
}

// --- speech

// Reads speech from the disc and plays it. The music has to stop for that.
inline bool speak(Machine m) {
    if (!script_ready(m) || !(game(m)[options] & 1)) return false;
    Loaded stage(game(m)); const auto ram = stage.ram; const Script script(ram);
    std::array<std::uint8_t, 5> n; for (int i = 1; i < 5; ++i) n[std::size_t(i)] = script.operand(i);
    if (n[2] & 0x80) return false;                               // from the sound chip's memory; no script does that
    for (std::uint32_t entry = in_code(0x6C, 0x64EA), i = 0; i < 36; ++i, entry += 7) {            // some have notes for the lips
        if ((ram[entry] & ram[entry + 1]) == 0xFF) break;
        if (ram[entry] == n[1] && ram[entry + 1] == n[2]) return false;
    }
    stage.also(modes, ram[modes] | 0x80);
    if (const auto song = ram[work(0x3285)]; song && !(song & 0x80)) return hand_over(m, stage, 0x71C4, 200);
    stage.also(work(0x2642), 0); stage.also(work(0x3286), 0);
    const auto card = [&](std::uint32_t parameter, int value) { stage.also(work(0x20F8 + parameter), value); };
    card(4, 0); card(5, n[2]); card(6, n[1]);                    // where on the disc
    card(0, !n[4] && n[3] <= 32 ? 32 : n[3]); card(1, n[4]); card(2, 0);      // and how many sectors, at least 32
    keep(m, stage); pce::push(m.bus, m.cpu, n[3]); pce::push(m.bus, m.cpu, n[4]); m.cpu.pc = 0x71E3; m.spend(400);
    return true;
}
// How long it takes is known beforehand: a sector lasts 15.2 frames. A task counts them.
inline bool speech_started(Machine m) {
    speech_cut = false;
    if (!script_ready(m)) return false;
    Loaded stage(game(m)); const auto task = stage.start_task(stage.me().priority, {0x6E, 0x723C}); if (!task) return false;
    const int high = pce::pop(m.bus, m.cpu), low = pce::pop(m.bus, m.cpu); const unsigned frames = unsigned(low | high << 8) * 0x0F3C >> 8;
    auto& t = stage.tasks[std::size_t(*task)]; t.x.high = stage.ram[work(0x2241)]; t.note = std::uint8_t(frames); t.x.low = std::uint8_t(frames >> 8);
    stage.also(latest_task, *task); stage.also(speech_running, 0xFF);
    return command_done(m, stage, 5, 900);
}
inline bool speech_goes_on(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); auto& t = stage.me(); const auto now = stage.ram[work(0x2241)];
    const int left = (t.note | t.x.low << 8) - std::uint8_t(now - t.x.high);
    if (extras().skip_voices && (stage.ram[work(0x222D)] & 1) && !(stage.ram[work(0x2083)] & 1)) speech_cut = true;       // the player has heard enough
    if (left < 0 || speech_cut) return false;                    // over: "speech counts" silences the chip
    t.note = std::uint8_t(left); t.x.low = std::uint8_t(left >> 8); t.x.high = now;
    return wait(m, stage, 0x723F, 80);
}

// ---------------------------------------------------------------- walking

// Arrived: the place follows from where the figure stands on the screen.
inline void land(Machine& m, Loaded& stage, Task& t) {
    const auto [x, y] = stage.tile_of(t); auto ram = game(m);
    t.x = stage.camera.x + x; t.y = stage.camera.y + y;
    ram[memory::own_tile_x] = t.x.low; ram[memory::own_tile_x + 1] = t.x.high; ram[memory::own_tile_y] = t.y.low; ram[memory::own_tile_y + 1] = t.y.high;
}
// Eight pixels, in as many turns as the speed needs. True when done.
inline bool step_goes_on(Machine& m, Loaded& stage) {
    auto& t = stage.me();
    if (const int pixels = pixels_now(m, t)) { stage.move(t, t.way, pixels); stage.animate(t, pixels); }
    if (t.pixels_left) return false;
    land(m, stage, t);
    return true;
}
inline bool set_off(Machine& m, Loaded& stage) {
    auto& t = stage.me(); Picture picture(m);
    stage.step_ahead(t);
    if (!stage.cover(t, t.way & 7, picture)) return false;
    stage.turn(t, t.way); t.pixels_left = 8;
    return true;
}
inline bool walker_valid(Loaded& stage) { return stage.me().figure < most_figures; }

template <bool only_way> bool start_step(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m)); auto& t = stage.me();
    if (!walker_valid(stage)) return false;
    t.way = only_way ? m.cpu.a & 7 : m.cpu.a;
    if (!set_off(m, stage)) return false;
    const auto low = m.get(0x2100 | std::uint8_t(m.cpu.sp + 1)), high = m.get(0x2100 | std::uint8_t(m.cpu.sp + 2));
    t.go_back.low = low; t.go_back.high = high;
    if (step_goes_on(m, stage)) { keep(m, stage); m.go_back(); m.spend(3000); return true; }
    m.cpu.sp = std::uint8_t(m.cpu.sp + 2);
    return wait(m, stage, 0x6731, 3000);
}
inline bool next_step_frame(Machine m) {
    if (!my_turn(m)) return false;
    Loaded stage(game(m));
    if (!walker_valid(stage)) return false;
    if (!step_goes_on(m, stage)) return wait(m, stage, 0x6731, 500);
    keep(m, stage); m.cpu.pc = std::uint16_t(stage.me().go_back + 1); m.spend(600);
    return true;
}

// --- everybody but the party

inline bool idle(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m);
    if (ram[pauses] & 1 || ram[map_marks] & 0x10 || ram[windows] & 0x10) { m.go_back(); m.spend(30); return true; }
    Loaded stage(ram); auto& t = stage.me();
    if (!walker_valid(stage)) return false;
    const Surroundings ground(ram); Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    std::uint8_t manner = ram[stage_memory::manner]; Passerby me(stage, t, ground, random, manner);
    const auto remember = [&] { ram[memory::random_low] = random.low; ram[memory::random_high] = random.high; ram[stage_memory::manner] = manner; if (me.asked >= 0) ram[memory::asked_way] = std::uint8_t(me.asked); };
    if (t.way & 0x80 && (t.habit == 0x11 || !(ram[modes] & 1))) {
        const auto acted = me.act(routines::read_trail(ram), ram[in_code(0x6D, 0x75BA)] | ram[in_code(0x6D, 0x75C1)] << 8, ram[in_code(0x6D, 0x759E)] | ram[in_code(0x6D, 0x75A5)] << 8);
        if (acted == Acted::unknown) return false;
        if (acted == Acted::saw_the_leader) {                    // the original shouts, and comes back to where `act` would have
            keep(m, stage); remember(); pce::push(m.bus, m.cpu, 0x6E); pce::push(m.bus, m.cpu, 0x0E); m.cpu.pc = 0x7081; m.spend(900);
            return true;
        }
    }
    if (t.way & 0x80) {
        if (t.habit & 0x80) { t.pixels_left = 8; stage.animate(t, pixels_now(m, t)); t.pixels_left = 0; }                 // marks time
        if (!((ram[work(0x2639)] - stage.now) & 3)) { Picture picture(m); if (!stage.cover(t, 8, picture)) return false; }
        keep(m, stage); remember(); m.go_back(); m.spend(900);
        return true;
    }
    if (t.way & way_order::react) {                              // someone wants something
        enum { done, step, talk } next = done;
        if (t.way & way_order::touched && ram[last_touched] == stage.now) next = done;
        else if (t.way & way_order::touched && start_script(stage, t.note, on_touch)) {
            stage.also(last_touched, stage.now);
            stage.turn_politely(t, t.way ^ 4);
            if (stage.party[0] < most_tasks) stage.turn_politely(stage.tasks[stage.party[0]], t.way);
        } else {
            if (t.way & way_order::pushed) stage.also(way_is_barred, 0);
            if (t.way & way_order::pushed && start_script(stage, t.note, on_push)) next = step;
            else if (t.way & way_order::spoken_to) next = talk;
        }
        if (next != step) {
            remember();
            if (next == talk) return wait(m, stage, 0x6E80, 300);
            t.way = waiting; return wait(m, stage, 0x6DF4, 1500);
        }
    }
    if (!(t.way & way_order::scripted)) {
        if (!t.width || !t.height || t.width > 8 || t.height > 8) return false;
        int way = t.way & 7; bool free = me.free(way);
        if (!free) {
            stage.turn(t, t.way); const auto another = me.other_way();
            if (!another) return false;
            if (*another) { way = t.way & 7; free = me.free(way); }
        }
        if (!free) { remember(); t.way = waiting; return wait(m, stage, 0x6DF4, 2500); }
    }
    t.way &= 7;
    if (!set_off(m, stage)) return false;
    remember();
    t.go_back = 0x6EC7;
    if (!step_goes_on(m, stage)) return wait(m, stage, 0x6731, 3500);
    t.way = waiting;
    return wait(m, stage, 0x6DF4, 3500);
}
// Once the picture stands still, they answer, or at least look up.
inline bool answer_leader(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); auto& t = stage.me();
    if (stage.camera.fine_x || stage.camera.fine_y) return wait(m, stage, 0x6E80, 40);
    if (!(ram[modes] & 1) && !(ram[pauses] & 1) && !(ram[map_marks] & 0x10) && !(ram[windows] & 0x10) && !start_script(stage, t.note, on_talk)) {
        const Surroundings ground(ram); Random none; std::uint8_t manner = 0;
        stage.turn_politely(t, Passerby(stage, t, ground, none, manner).towards_leader());
    }
    t.way = waiting;
    return wait(m, stage, 0x6DF4, 1500);
}
inline bool idle_again(Machine m) { if (!my_turn(m)) return false; Loaded stage(game(m)); stage.me().way = waiting; return wait(m, stage, 0x6DF4, 60); }

// The script that opened a menu gets the answer: 0 if it was left without a choice.
inline bool menu_answer(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); const auto answer = stage.me().answer; const auto used = ram[work(0x2092)];
    if (!answer) return wait(m, stage, 0x6BD6, 40);
    if (used >= 0x7E) return false;
    if (talk::listener) talk::listener->answer(answer & 0x80 ? 0 : answer);
    stage.also(work(0x2100) + used, answer & 0x80 ? 0 : answer); stage.also(work(0x2100) + used + 1u, 0); stage.also(work(0x2092), used + 2);
    stage.also(waiting_scripts, ram[waiting_scripts] - 1);
    return task_over(m, stage, 200);
}

inline bool come_on(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); auto& t = stage.me();
    if (!walker_valid(stage) || stage.crowd_size + 1u >= stage.crowd.size()) return false;
    const Surroundings ground(ram); Random random{ram[memory::random_low], ram[memory::random_high], ram[memory::random_entropy]};
    std::uint8_t manner = 0; Passerby(stage, t, ground, random, manner).arrive();
    stage.crowd[stage.crowd_size++] = stage.now;
    Picture picture(m); if (!stage.cover(t, 8, picture)) return false;
    ram[memory::random_low] = random.low; ram[memory::random_high] = random.high;
    return wait(m, stage, 0x6DEA, 3000);
}

// --- the party

inline void note_place(std::span<std::uint8_t> ram, const Task& t) {      // the leader's, for the figures on the main menu
    ram[in_code(0x6D, 0x75BA)] = t.x.low; ram[in_code(0x6D, 0x75C1)] = t.x.high; ram[in_code(0x6D, 0x759E)] = t.y.low; ram[in_code(0x6D, 0x75A5)] = t.y.high;
}
inline bool leader_waits(Machine& m, Loaded& stage, unsigned cycles) { auto& t = stage.me(); t.way = waiting; t.speed = stage.leader_speed; return wait(m, stage, 0x6838, cycles); }

inline bool leader_step_goes_on(Machine& m, Loaded& stage, unsigned cycles) {
    auto& t = stage.me(); auto ram = game(m);
    if (const int pixels = pixels_now(m, t)) {
        stage.move(t, t.way, pixels);
        const Figure figure = stage.figures[t.figure];
        scroll_with(m, stage, t.way, &figure, 0);
        stage.animate(t, pixels);
    }
    if (t.pixels_left) return wait(m, stage, 0x6897, cycles);
    land(m, stage, t);
    stage.leader_x = t.x; stage.leader_y = t.y;
    ram[on_map_x] = std::uint8_t((t.x & 0x1FF) >> 3); ram[on_map_y] = std::uint8_t((t.y & 0x1FF) >> 3);
    if (!(ram[modes] & 1) && ram[memory::switches] & 2) { keep(m, stage); m.cpu.pc = 0x68E2; m.spend(cycles); return true; }     // a script for every step
    return leader_waits(m, stage, cycles);
}
inline bool leader_sets_off(Machine& m, Loaded& stage) {
    auto ram = game(m); auto& t = stage.me();
    // The camera draws as it goes, so everything that can fail comes first.
    Picture picture(m); stage.step_ahead(t);
    if (!stage.cover(t, t.way & 7, picture)) return false;
    note_place(ram, t);
    auto trail = routines::read_trail(ram); trail.add(t.x.low, t.y.low);
    for (const auto& w : routines::write_trail(ram, trail).writes) ram[w.address] = w.value;
    stage.turn(t, t.way); t.pixels_left = 8;
    return leader_step_goes_on(m, stage, 3500);
}
inline bool leader_ready(Machine& m) { return my_turn(m) && edges_ready(m); }
inline bool leader_walks(Machine m) {                            // the way in A has been checked
    if (!leader_ready(m) || m.cpu.a > 7) return false;
    Loaded stage(game(m)); if (!walker_valid(stage)) return false;
    stage.me().way = stage.facing = m.cpu.a;
    if (talk::listener) talk::listener->player_walks();
    return leader_sets_off(m, stage);
}
inline bool leader_step_frame(Machine m) { if (!leader_ready(m)) return false; Loaded stage(game(m)); return walker_valid(stage) && leader_step_goes_on(m, stage, 900); }
inline bool leader_idle(Machine m) {
    if (!leader_ready(m)) return false;
    auto ram = game(m); Loaded stage(ram); auto& t = stage.me();
    if (!walker_valid(stage)) return false;
    if (ram[pauses] & 1) { m.go_back(); m.spend(20); return true; }
    if (!(t.way & 0x80)) {
        if (!(t.way & way_order::scripted)) return false;        // the pad's way: checked by the original's next lines and leader_step
        t.way &= 7;
        return leader_sets_off(m, stage);
    }
    if (ram[modes] & 1) return wait(m, stage, 0x6838, 40);
    stage.stand(t); keep(m, stage); m.go_back(); m.spend(100);
    return true;
}
inline bool party_member_idle(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); auto& t = stage.me();
    if (!walker_valid(stage)) return false;
    bool go = !(t.way & 0x80);
    std::optional<Effects> step;
    if (!go) {
        step = routines::follow_leader(ram, {0, stage.now, 0}, {});
        if (!step) return false;
        go = *step->carry;
        for (const auto& w : step->writes) if (w.address == memory::task.speed + stage.now) t.speed = w.value; else if (w.address == memory::task.way + stage.now) t.way = w.value;
        if (go && ram[waiting_scripts]) t.way |= way_order::scripted;
    }
    if (go) {
        if (!set_off(m, stage)) return false;
        t.go_back = 0x642E;
        if (!step_goes_on(m, stage)) return wait(m, stage, 0x6731, 3500);
        t.way = waiting; t.speed = 0x20;
        return wait(m, stage, 0x641E, 3500);
    }
    stage.stand(t); keep(m, stage); m.go_back(); m.spend(400);
    return true;
}
inline bool party_member_waits(Machine m) { if (!my_turn(m)) return false; Loaded stage(game(m)); auto& t = stage.me(); t.way = waiting; t.speed = 0x20; return wait(m, stage, 0x641E, 60); }

// Someone of the party appears: in line from now on, and waiting.
inline bool member_comes_on(Machine m) {
    if (!my_turn(m)) return false;
    auto ram = game(m); Loaded stage(ram); auto& t = stage.me();
    if (!walker_valid(stage) || stage.crowd_size + 1u >= stage.crowd.size()) return false;
    stage.crowd[stage.crowd_size++] = stage.now; t.rest = 0; t.stride_so_far = 0; t.pixels_left = 0;
    Picture picture(m); if (!stage.cover(t, 8, picture)) return false;
    if (stage.now == stage.party[0]) { note_place(ram, t); return leader_waits(m, stage, 3000); }
    t.way = waiting; t.speed = 0x20; return wait(m, stage, 0x641E, 3000);
}

// Somebody is put elsewhere at once, at the place that was named for the next newcomer. Only mods use this command (36).
inline bool put_somebody(Machine m) {
    if (!my_turn(m) || !Script(game(m)).valid()) return false;       // it may be somebody else's turn: a script's first commands run at once
    auto ram = game(m); const Script script(ram); Loaded stage(ram); const auto task = stage.person(script.operand(), ram[acting_as]);
    if (task) {                                                  // nobody there: the original wrote into other things
        auto& t = stage.tasks[*task]; if (t.figure >= most_figures) return false;
        stage.place(t); if (*task == stage.party[0]) { stage.leader_x = t.x; stage.leader_y = t.y; note_place(ram, t); }
        stage.put_on_screen(t); Picture picture(m); if (!stage.cover(t, 8, picture)) return false;
    }
    keep(m, stage); Effects out; Script::next(out, ram, 2); for (const auto& w : out.writes) ram[w.address] = w.value;
    m.go_back(); m.spend(2500);
    return true;
}

// The command that puts the party where the leader is.
inline bool leader_arrives(Machine m) {
    if (!script_ready(m)) return false;
    auto ram = game(m); Effects camera = *routines::place_camera(ram, {}, {});
    const auto trail = routines::line_up_party(ram, {}, {});
    Loaded stage(ram);
    if (!trail || stage.party[0] >= most_tasks) return false;
    for (const auto p : stage.party) if (!(p & 0x80) && (p >= most_tasks || stage.tasks[p].figure >= most_figures)) return false;
    const auto written = [&](std::uint32_t at) { for (const auto& w : camera.writes) if (w.address == at) return int(w.value); return 0; };
    stage.camera.x = written(memory::camera_x) | written(memory::camera_x + 1) << 8; stage.camera.y = written(memory::camera_y) | written(memory::camera_y + 1) << 8;
    auto& leader = stage.tasks[stage.party[0]];
    leader.x = stage.leader_x; leader.y = stage.leader_y;
    stage.put_on_screen(leader); stage.figures[leader.figure].flags &= std::uint8_t(~figure_flag::absent);
    Picture picture(m); if (!stage.cover(leader, 8, picture)) return false;
    for (const auto p : stage.party) if (!(p & 0x80) && stage.tasks[p].habit != 0x15) stage.turn(stage.tasks[p], stage.facing);
    for (const auto& w : trail->writes) ram[w.address] = w.value;
    note_place(ram, leader); keep(m, stage);
    Effects out; Script::next(out, ram, 1); for (const auto& w : out.writes) ram[w.address] = w.value;
    m.go_back(); m.spend(5000);
    return true;
}

} // namespace directions

inline constexpr Routine direction_table[] = {
    {"leave",            0x6E, 0x6AD7, {0xA5,0xA4,0x20,0x6F,0x48,0x2C,0x7A,0x75}, directions::leave},
    {"enter",            0x6E, 0x6AB1, {0xAD,0x38,0x32,0x48,0xA9,0x40,0x1C,0x38}, directions::enter},
    {"join party",       0x6E, 0x6A9F, {0x20,0x6F,0x48,0x2C,0x01,0x6D,0x4C,0x63}, directions::join_party},
    {"leave party",      0x6E, 0x6AA8, {0x20,0x6F,0x48,0x2C,0x94,0x6D,0x4C,0x63}, directions::leave_party},
    {"face",             0x6E, 0x6EF7, {0xB1,0x93,0x20,0x97,0x66,0xA0,0x02,0xB1}, directions::face},
    {"borrow pictures",  0x6E, 0x6A5C, {0xB1,0x93,0x20,0xB0,0x4B,0x44,0x03,0x4C}, directions::borrow_pictures},
    {"change map",       0x69, 0x6AE7, {0x48,0xDA,0xA5,0x4D,0x4A,0xA5,0x4C,0x6A}, directions::change_map},
    {"change area",      0x6E, 0x6999, {0x20,0x57,0x48,0x2C,0x7F,0x66,0x4C,0x63}, directions::change_area},
    {"nudge camera",     0x6E, 0x7444, {0xB1,0x93,0x4A,0xAA,0xC8,0xB1,0x93,0x22}, directions::nudge_camera},
    {"negative",         0x6E, 0x7455, {0x20,0x57,0x48,0x2C,0x2D,0x6E,0xA9,0x02}, directions::negative},
    {"fade colours",     0x69, 0x6CE3, {0xBD,0xC4,0x27,0x8D,0x75,0x6D,0x0A,0x0A}, directions::fade_colours},
    {"count room",       0x6E, 0x6BE6, {0xAD,0x80,0x32,0xF0,0x14,0x20,0x37,0x6C}, directions::count_room},
    {"give item",        0x6E, 0x6C42, {0xAD,0x80,0x32,0xF0,0x24,0x20,0x37,0x6C}, directions::item<true>},
    {"find item",        0x6E, 0x6CA3, {0xAD,0x80,0x32,0xF0,0x21,0x20,0x37,0x6C}, directions::item<false>},
    {"hand over",        0x6E, 0x6D00, {0xAC,0x81,0x32,0xB9,0x05,0xEA,0x20,0x63}, directions::hand_over},
    {"pay",              0x6E, 0x6E1F, {0x44,0x09,0x20,0x5D,0x48,0x2C,0xB2,0x68}, directions::change_money<-1>},
    {"earn",             0x6E, 0x6E56, {0x20,0xEC,0x48,0x20,0x5D,0x48,0x2C,0xB2}, directions::change_money<1>},
    {"enough money",     0x6E, 0x6E49, {0x20,0x0D,0x49,0x62,0x90,0x01,0x1A,0x20}, directions::enough_money},
    {"chest room",       0x6E, 0x76D4, {0x20,0x63,0x48,0x2C,0x4C,0x67,0x20,0x71}, directions::chest_room},
    {"chest put",        0x6E, 0x76E0, {0xAD,0x7D,0x32,0x20,0x63,0x48,0x2C,0x59}, directions::chest_put},
    {"chest take",       0x6E, 0x76F2, {0xAE,0x81,0x32,0x20,0x63,0x48,0x2C,0x72}, directions::chest_take},
    {"stay silent",      0x6E, 0x7185, {0xF7,0x81,0x0F,0x88,0x76,0x4C,0xF7,0x7E}, directions::stay_silent},
    {"music is loaded",  0x6E, 0x72EA, {0x20,0x57,0x48,0x2C,0x84,0x67,0x4C,0x63}, directions::music_is_loaded},
    {"ask",              0x6E, 0x6BB7, {0xB1,0x93,0x8D,0xCF,0x6B,0xA5,0x99,0x8D}, directions::ask},
    {"start battle",     0x6F, 0x6005, {0x8F,0x83,0x0E,0x87,0x83,0x20,0x33,0x4B}, directions::start_battle},
    {"enter battle",     0x70, 0x6BA4, {0x44,0x55,0xA6,0x2D,0xAD,0x36,0x32,0x9D}, directions::enter_battle},
    {"release portrait", 0x69, 0x7135, {0x44,0xDB,0x90,0x1B,0xDE,0xFA,0xED,0xD0}, directions::release_portrait},
    {"portrait covers",  0x6E, 0x7BEC, {0xAE,0xEA,0xED,0xA5,0x7B,0x9D,0xBA,0x7B}, directions::portrait_covers, 0x7BF4},
    {"window as before", 0x6E, 0x7C66, {0xAD,0x4D,0x7C,0x85,0x77,0xAD,0x4E,0x7C}, directions::window_as_before},
    {"window opened",    0x6C, 0x7951, {0x20,0x90,0x79,0xEE,0x21,0x31,0xAD,0x21}, directions::window_opened},
    {"window closed",    0x6C, 0x7986, {0xAC,0x21,0x31,0xF0,0x04,0x88,0x20,0xB0}, directions::window_closed},
    {"add figure",       0x68, 0x5BD4, {0xDA,0x5A,0xAE,0xE8,0x2B,0xE0,0x20,0xB0}, directions::add_figure},
    {"remove figure",    0x68, 0x5C11, {0xC9,0xFF,0xF0,0x25,0xDA,0x5A,0x85,0x37}, directions::remove_figure},
    {"sort figures",     0x68, 0x4CCF, {0xA2,0x20,0xBC,0x5D,0x2C,0x02,0xBD,0x7F}, directions::sort_figures},
    {"old masks",        0x6B, 0x6053, {0x8F,0x84,0x15,0xC2,0xBE,0x58,0xE7,0x30}, directions::old_masks},
    {"end task",         0x68, 0x54E3, {0x86,0x2D,0xA0,0x26,0xB9,0x44,0x26,0xC5}, directions::end_task},
    {"reserve tiles",    0x68, 0x570A, {0xDA,0x5A,0x8D,0x61,0x2E,0x18,0x6D,0x64}, directions::reserve_tiles},
    {"release tiles",    0x68, 0x5777, {0xDA,0x5A,0xAA,0xF0,0x3D,0x82,0xDD,0xA1}, directions::release_tiles},
};

inline constexpr LiveRoutine direction_live_table[] = {
    {"pause",            0x6E, 0x6F09, {0x20,0xDC,0x66,0xB1,0x93,0x10,0x05,0x0F}, directions::pause},
    {"pause goes on",    0x6E, 0x6F24, {0xDE,0x52,0x27,0xD0,0xF5,0x20,0x0A,0x67}, directions::pause_more},
    {"walk",             0x6E, 0x6F8F, {0xA9,0x18,0x8D,0xD6,0x6F,0x20,0xDC,0x66}, directions::walk<directions::Walk::steps>},
    {"walk at a speed",  0x6E, 0x6F6E, {0x5A,0xA9,0x18,0xAC,0x83,0x32,0x20,0xBB}, directions::walk<directions::Walk::steps_at_speed>},
    {"walk until",       0x6E, 0x6F2F, {0xA9,0x18,0x8D,0xD6,0x6F,0x20,0xDC,0x66}, directions::walk<directions::Walk::until>},
    {"walk goes on",     0x6E, 0x6FC8, {0x80,0xF3,0xBD,0x78,0x27,0xF0,0x10,0xBD}, directions::walk_on},
    {"wait for voice",   0x6E, 0x72D0, {0x62,0x8D,0xDF,0x72,0x20,0xDC,0x66,0x20}, directions::wait_for_voice},
    {"voice over",       0x6E, 0x72DA, {0xA9,0x00,0xD0,0xF9,0xA9,0x00,0xD0,0x02}, directions::voice_over},
    {"turn camera",      0x6E, 0x7166, {0x20,0xDC,0x66,0xB1,0x93,0xAA,0xC8,0xB1}, directions::turn_camera},
    {"camera answers",   0x6E, 0x717A, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x0A,0x67}, directions::wait_for_answer<0x717A, 3>},
    {"fade answers",     0x6E, 0x7367, {0xBD,0x24,0x2A,0xF0,0xF8,0x20,0x0A,0x67}, directions::wait_for_answer<0x7367, 2>},
    {"leader arrives",   0x6E, 0x698A, {0x20,0x6F,0x48,0x2C,0x14,0x63,0x20,0x6F}, directions::leader_arrives},
    {"answers leader",   0x6D, 0x6E80, {0xA5,0x25,0x05,0x26,0xD0,0xF7,0x8F,0x81}, directions::answer_leader},
    {"run beside",       0x6E, 0x65C0, {0xA5,0xA8,0x48,0xA5,0xA4,0x48,0xA0,0x01}, directions::run_beside},
    {"stop script",      0x6E, 0x6616, {0x20,0x80,0x66,0xB2,0x95,0xAA,0xE4,0x97}, directions::stop_script},
    {"script can stop",  0x6E, 0x6642, {0xBD,0x08,0x2B,0xD0,0xF8,0xC6,0xA1,0x4C}, directions::script_can_stop},
    {"menu answer",      0x6E, 0x6BD6, {0xBD,0x24,0x2A,0xF0,0xF8,0x10,0x01,0x62}, directions::menu_answer},
    {"point at data",    0x68, 0x47FE, {0x44,0xBE,0xA9,0x02,0x18,0x65,0x43,0x85}, directions::point_at_data},
    {"unpack tiles",     0x68, 0x468E, {0x64,0xF7,0x03,0x00,0xA5,0x12,0x8D,0x02}, directions::unpack_tiles},
    {"load pictures",    0x68, 0x4BB0, {0xC9,0xFF,0xF0,0x05,0x20,0x5D,0x4C,0xB0}, directions::load_pictures},
    {"load portrait",    0x69, 0x70CF, {0x44,0x41,0xB0,0x19,0x48,0x20,0x23,0x71}, directions::load_portrait},
    {"portrait opens",   0x6E, 0x7BC5, {0xAE,0xEA,0xED,0xAD,0x76,0x34,0x9D,0xAE}, directions::frame_portrait<true>},
    {"portrait closes",  0x6E, 0x7C09, {0x20,0x51,0x7C,0x20,0x7B,0x7C,0xBD,0xBA}, directions::frame_portrait<false>},
    {"draw portrait",    0x6E, 0x7C21, {0xA5,0xA4,0x20,0x57,0x48,0x2C,0x12,0x71}, directions::draw_portrait},
    {"next square",      0x69, 0x6488, {0xA2,0x10,0xAD,0x2B,0x62,0x1A,0x29,0x0F}, directions::next_square},
    {"unpack around",    0x69, 0x63BC, {0xA9,0xF8,0x20,0x95,0x4D,0x20,0xEB,0x4D}, directions::unpack_around},
    {"draw everything",  0x69, 0x62B1, {0xA9,0xFE,0x48,0x20,0xBE,0x62,0x68,0x1A}, directions::draw_everything},
    {"set up map",       0x69, 0x6005, {0x64,0x53,0xA9,0x00,0x8D,0x59,0x2F,0xA9}, directions::map_command<false>},
    {"set up map again", 0x69, 0x6003, {0xD7,0x81,0x64,0x53,0xA9,0x00,0x8D,0x59}, directions::map_command<true>},
    {"list sprites",     0x68, 0x5C5A, {0xA2,0x20,0xBC,0x5D,0x2C,0xC0,0x20,0xB0}, directions::list_sprites},
    {"look behind",      0x6B, 0x602E, {0x8F,0x84,0x17,0xA2,0x20,0xBC,0x5D,0x2C}, directions::look_behind_everybody},
    {"figure outline",   0x6B, 0x6097, {0x8F,0x84,0xFC,0x0A,0xAA,0xBD,0xFA,0x65}, directions::figure_outline},
    {"look behind one",  0x6B, 0x61BF, {0x8F,0x84,0x58,0xB9,0xC1,0x2C,0x29,0x04}, directions::look_behind_one},
    {"clear stage",      0x68, 0x49B9, {0xA5,0x58,0x8D,0x07,0x4A,0xA5,0x57,0x8D}, directions::clear_stage},
    {"restore stage",    0x68, 0x4A39, {0x20,0x37,0x4D,0x20,0x57,0x48,0x2C,0x03}, directions::restore_stage},
    {"text begins",      0x68, 0x504D, {0x8C,0x81,0x2B,0x8D,0x57,0x2B,0xBA,0xA0}, directions::text_begins},
    {"text goes on",     0x68, 0x5084, {0x20,0x17,0x51,0xAD,0x57,0x2B,0x29,0x7F}, directions::text_goes_on},
    {"text stops",       0x68, 0x5099, {0xB0,0x50,0x20,0x0C,0x51,0xAD,0x5C,0x2B}, directions::text_stops},
    {"button awaited",   0x68, 0x50B7, {0x20,0x87,0x48,0x2C,0xC9,0x62,0xEE,0x5D}, directions::button_awaited},
    {"put somebody",     0x6E, 0x7034, {0xB1,0x93,0x20,0x97,0x66,0x20,0x6F,0x48}, directions::put_somebody},
    {"say",              0x6E, 0x6566, {0xB1,0x93,0x44,0x0A,0x4C,0x5D,0x64,0xA5}, directions::say},
    {"line said",        0x6E, 0x65B4, {0xA6,0x2C,0xBD,0xFE,0x29,0xAA,0xDE,0x08}, directions::line_said},
    {"say and wait",     0x6E, 0x6545, {0xB1,0x93,0x44,0x03,0x4C,0x5D,0x64,0x48}, directions::say_and_wait},
    {"breathe",          0x6E, 0x70D6, {0x20,0xDC,0x66,0xB1,0x93,0x8D,0xA9,0x7A}, directions::breathe},
    {"window drawn",     0x6C, 0x7942, {0x20,0x69,0x48,0x2C,0x06,0x66,0x20,0x6F}, directions::window_drawn},
    {"close window",     0x6C, 0x7967, {0x9C,0x7D,0x79,0xCE,0x21,0x31,0x20,0xAD}, directions::close_window},
    {"text gone",        0x6C, 0x6631, {0x20,0x77,0x45,0x85,0x74,0x20,0x77,0x45}, directions::window_text_gone},
    {"close command",    0x6E, 0x6B8B, {0xB1,0x93,0xF0,0x0D,0xC9,0x01,0xF0,0x07}, directions::close_command<0x4990, 0x6B9F>},
    {"close portrait",   0x6E, 0x74BA, {0xB1,0x93,0xF0,0x0D,0xC9,0x01,0xF0,0x07}, directions::close_command<0x7C01, 0x74CE>},
    {"sound",            0x6C, 0x7A61, {0xDA,0x5A,0xA8,0x30,0x0A,0x85,0xF8,0xA9}, directions::sound},
    {"music",            0x6E, 0x6B00, {0xB1,0x93,0xC9,0xFF,0xF0,0x0E,0xC9,0xFE}, directions::music_command},
    {"speak",            0x6E, 0x7185, {0xF7,0x81,0x0F,0x88,0x76,0x4C,0xF7,0x7E}, directions::speak},
    {"speech started",   0x6E, 0x71E6, {0x68,0x85,0xF9,0x68,0x85,0xF8,0xA9,0x3C}, directions::speech_started},
    {"speech goes on",   0x6E, 0x723F, {0xAD,0x41,0x22,0xA8,0x38,0xFD,0x78,0x27}, directions::speech_goes_on},
    {"camera sets off",  0x6D, 0x61EC, {0x9E,0x66,0x29,0xA9,0x08,0x9D,0x1A,0x29}, directions::camera_moves<true>},
    {"camera moves",     0x6D, 0x61F9, {0x20,0x32,0x64,0xF0,0x05,0x20,0x10,0x62}, directions::camera_moves<false>},
    {"step",             0x6D, 0x670A, {0xA6,0x2C,0x9D,0xF4,0x28,0x68,0x9D,0xB2}, directions::start_step<false>},
    {"step one way",     0x6D, 0x6708, {0x29,0x07,0xA6,0x2C,0x9D,0xF4,0x28,0x68}, directions::start_step<true>},
    {"step goes on",     0x6D, 0x6731, {0x20,0x32,0x64,0xF0,0x08,0x20,0xC1,0x64}, directions::next_step_frame},
    {"comes on",         0x6D, 0x6DDC, {0x20,0xB7,0x73,0x20,0xA5,0x62,0xA6,0x2C}, directions::come_on},
    {"member comes on",  0x6D, 0x6DB6, {0x20,0xA5,0x62,0xA6,0x2C,0x9E,0x66,0x29}, directions::member_comes_on},
    {"idle again",       0x6D, 0x6DEA, {0xA6,0x2C,0xA9,0xFF,0x9D,0xF4,0x28,0x20}, directions::idle_again},
    {"idle",             0x6D, 0x6DF4, {0x8F,0x83,0x31,0xCF,0x80,0x2E,0xCF,0x82}, directions::idle},
    {"follower waits",   0x6D, 0x640F, {0xA6,0x2C,0xA9,0xFF,0x9D,0xF4,0x28,0xA9}, directions::party_member_waits},
    {"follower",         0x6D, 0x641E, {0xBD,0xF4,0x28,0x10,0x09,0x20,0xF2,0x65}, directions::party_member_idle},
    {"leader idle",      0x6D, 0x6838, {0x8F,0x83,0x0B,0xBD,0xF4,0x28,0x10,0x07}, directions::leader_idle},
    {"leader walks",     0x6D, 0x686F, {0xA6,0x2C,0x9D,0xF4,0x28,0x8D,0xEB,0x2F}, directions::leader_walks},
    {"leader goes on",   0x6D, 0x6897, {0x20,0x32,0x64,0xF0,0x0D,0x20,0xC1,0x64}, directions::leader_step_frame},
    {"fade",             0x69, 0x6CA8, {0xBD,0xC4,0x27,0x20,0x8B,0x6D,0x20,0xE3}, directions::fade_step},
};

} // namespace ed
