#include "film.hpp"
#include <algorithm>

namespace ed {

// ---- The tasks ----------------------------------------------------------------

int Film::start_task(int routine, int priority) {
    if (priority == 0 || priority == 0xFF) return -1;
    const auto free = std::find_if(tasks.begin(), tasks.end(), [](const auto& t) { return !t.priority; });
    if (free == tasks.end()) return -1;
    // Behind everybody with the same priority or a more urgent one.
    auto* link = &first;
    while (*link < film_tasks && tasks[*link].priority <= priority) link = &tasks[*link].next;
    free->next = *link; free->priority = std::uint8_t(priority); free->rest = 0;
    free->routine = std::uint16_t(routine); free->bank = tasks[current % film_tasks].bank;
    const int number = int(free - tasks.begin());
    *link = std::uint8_t(number);
    return number;
}

bool Film::stop_task(int number) {
    auto* link = &first;
    for (int i = 0; *link != number; ++i) { if (*link >= film_tasks || i > film_tasks) return false; link = &tasks[*link].next; }
    *link = tasks[number].next; tasks[number].priority = 0;
    return true;
}

// ---- Memory for pictures ------------------------------------------------------

std::optional<std::uint8_t> FilmPictures::take(std::uint8_t blocks) {
    std::uint8_t at = lowest;
    for (int i = 0; i < most; ++i) {
        if (start[i] && (start[i] < at || start[i] - at < blocks)) { at = end[i]; continue; }
        if (start[most - 1]) return std::nullopt;                                   // the list is full
        std::copy_backward(start.begin() + i, start.end() - 1, start.end()); std::copy_backward(end.begin() + i, end.end() - 1, end.end());
        const std::uint8_t behind = std::uint8_t(at + blocks);
        if (behind > full) return std::nullopt;
        start[i] = at; end[i] = behind;
        return at;
    }
    return std::nullopt;
}

bool FilmPictures::give_back(std::uint8_t block) {
    if (!block) return true;
    const auto found = std::find(start.begin(), start.end(), block);
    if (found == start.end()) return false;
    const auto i = found - start.begin();
    std::copy(found + 1, start.end(), found); std::copy(end.begin() + i + 1, end.end(), end.begin() + i);
    start.back() = 0; end.back() = 0;
    return true;
}

// ---- The film's script --------------------------------------------------------

const FilmCommand* film_command(int number) {
    static constexpr FilmCommand commands[] = {
        {"call", 5}, {"new figure", 11}, {"start task", 3}, {"remove all figures", 0}, {"remove figure", 1}, {"repeat", 3}, {"go to", 2},
        {"script state", 1}, {"wait", 1}, {"walk", 7}, {"call", 2}, {"animate", 5}, {"fade", 8}, {"wait until", 3}, {"load picture", 5},
        {"forget picture", 2}, {"reserve picture memory", 3}, {"load picture into", 5}, {"nothing", 2}, {"fade to colours", 6},
        {"draw background", 8}, {"load colours", 2}, {"background at", 4}, {"scroll", 6}, {"draw background from store", 8}, {"width", 1},
        {"height", 1}, {"console", 2}, {"place figure", 5}, {"set", 3}, {"figure visible", 2}, {"wait for pictures", 0}, {"colours", 2}};
    if (number == 0xFF) { static constexpr FilmCommand end{"end", 1}; return &end; }
    return number & 1 || number / 2 >= int(std::size(commands)) ? nullptr : &commands[number / 2];
}

const FilmCommand* animation_command(int number) {
    static constexpr FilmCommand commands[] = {
        {"picture, shifted", 4}, {"palette", 1}, {"picture", 2}, {"repeat", 3}, {"wait", 1}, {"visible", 1}, {"shift back", 0}, {"shift to", 2},
        {"go to", 2}, {"shift by", 3}, {"wait up to", 1}, {"shake", 2}, {"visible, wait", 2}, {"repeat outer", 3}, {"walk", 6}};
    if (number >= 0xFE) { static constexpr FilmCommand ends[] = {{"end", 0}, {"end and remove figure", 0}}; return &ends[number - 0xFE]; }
    return number & 1 || number / 2 >= int(std::size(commands)) ? nullptr : &commands[number / 2];
}

bool FilmPlayer::stop_animation(int slot) {
    auto& number = film.animations[slot];
    if (!number) return true;
    if (!film.stop_task(number)) return false;
    number = 0; --film.animation_count; --film.both_count;
    return true;
}
bool FilmPlayer::stop_figure(int slot) {
    auto& number = film.figures[slot];
    if (!number) return true;
    if (!film.stop_task(number)) return false;
    number = 0; --film.figure_count; --film.both_count;
    return true;
}
std::optional<int> FilmPlayer::find_picture(int list, int number) const {
    const auto pictures = memory.word(places.picture_lists + (list * 2 & 0xFF));
    return pictures ? memory.word(*pictures + (number * 2 & 0xFF)) : std::nullopt;
}
bool FilmPlayer::show_picture(int slot, int list, int number) {
    const auto found = find_picture(list, number);
    if (found) film.figure(slot).word(figure_task::picture, figure_task::picture_high, *found);
    return found.has_value();
}
// Speeds are words of 1/256 pixels.
void FilmPlayer::set_speed(FilmTask& figure, int x, int y, int steps) {
    using namespace figure_task;
    figure.word(speed_x, speed_x_pixels, x); figure.own[sign_x] = x & 0x8000 ? 0xFF : 0;
    figure.word(speed_y, speed_y_pixels, y); figure.own[sign_y] = y & 0x8000 ? 0xFF : 0;
    figure.word(figure_task::steps, steps_high, steps);
}
void FilmPlayer::put_figure(FilmTask& figure, int x, int y) {
    using namespace figure_task;
    figure.own[figure_task::x] = 0; figure.word(x_pixels, x_high, x);
    figure.own[figure_task::y] = 0; figure.word(y_pixels, y_high, y);
}

FilmStep FilmPlayer::script(std::uint16_t& place) {
    auto& me = film.tasks[film.current]; auto& own = me.own;
    const int command = byte(place); const auto* known = film_command(command);
    if (!known) return FilmStep::not_mine;
    const std::uint16_t here = place;
    std::array<std::uint8_t, 11> op{}; for (int i = 0; i < known->operands; ++i) op[i] = std::uint8_t(byte(place + 1 + i));
    const auto word = [&](int i) { return op[i] | op[i + 1] << 8; };
    const auto rest = [&](int at) { own[script_task::place] = std::uint8_t(at); own[script_task::place_high] = std::uint8_t(at >> 8); return FilmStep::rest; };
    std::uint16_t next = std::uint16_t(place + 1 + known->operands);
    switch (command) {
    case 0x02: {                                                                    // where its picture is loaded, palette, slot, pictures, first one and visible, priority, x, y
        const auto from = memory.read(word(0)); const auto first = find_picture(op[4], op[5] >> 1); if (!from || !first) return FilmStep::not_mine;
        const int number = film.start_task(places.figure, op[6]); if (number < 0) return FilmStep::not_mine;
        using namespace figure_task;
        film.block = *from; film.look = op[2]; film.slot = op[3] & 15; film.with_background = op[3] & 0xF0;
        auto& figure = film.tasks[number]; auto& his = figure.own;
        for (int i : {steps, steps_high, speed_x, speed_x_pixels, speed_y, speed_y_pixels, shift_x, shift_y}) his[i] = 0;
        figure.word(picture, picture_high, *first); his[visible] = op[5] & 1;
        his[figure_task::look] = film.look; his[block] = film.block; his[with_background] = film.with_background;
        film.figures[film.slot] = std::uint8_t(number); ++film.figure_count; ++film.both_count;
        put_figure(figure, word(7), word(9));
        break; }
    case 0x04: if (film.start_task(word(1), op[0]) < 0) return FilmStep::not_mine; break;      // priority, the task's code
    case 0x06:
        for (int i = 0; i < film_slots; ++i) if (!stop_animation(i) || !stop_figure(i)) return FilmStep::not_mine;
        film.animation_count = film.figure_count = film.both_count = 0; film.slot = 1;
        break;
    case 0x08: if (op[0] >= film_slots || !stop_figure(op[0]) || !stop_animation(op[0])) return FilmStep::not_mine; break;
    case 0x0A: {                                                                    // times, from where
        auto& left = own[script_task::loops];
        if (!left) left = op[0]; else if (!--left) break;
        next = std::uint16_t(word(1)); break; }
    case 0x0C: next = std::uint16_t(word(0)); break;
    case 0x0E: film.script_state = op[0]; break;
    case 0x10: me.rest = op[0]; return rest(next);
    case 0x12: if (op[0] >= film_slots) return FilmStep::not_mine; set_speed(film.figure(op[0]), word(1), word(3), word(5)); break;
    case 0x16: {                                                                    // the script, the figure's pictures, slot, on
        if (op[3] >= film_slots) return FilmStep::not_mine;
        film.slot = op[3];
        if (!stop_animation(film.slot)) return FilmStep::not_mine;
        const int number = film.start_task(places.animation, 5); if (number < 0) return FilmStep::not_mine;
        using namespace animation_task;
        auto& animation = film.tasks[number]; auto& its = animation.own;
        its[on] = op[4]; its[loops] = its[outer_loops] = 0; its[pictures] = op[2]; its[animation_task::slot] = film.slot;
        animation.word(start, start_high, word(0)); animation.word(animation_task::place, animation_task::place_high, word(0));
        film.animations[film.slot] = std::uint8_t(number); ++film.animation_count; ++film.both_count;
        break; }
    case 0x18: case 0x26: {                                                         // kind, delay, first step, frames per step, which palettes or what colours
        if (op[0] & 1 || op[0] / 2 >= int(places.fades.size())) return FilmStep::not_mine;
        const int number = film.start_task(places.fades[op[0] / 2], 0x40); if (number < 0) return FilmStep::not_mine;
        using namespace fade_task;
        auto& fade = film.tasks[number]; auto& its = fade.own;
        fade.rest = op[1]; its[step] = op[2]; its[frames_per_step] = op[3]; its[9] = its[10] = its[11] = 0;
        fade.word(palettes, palettes + 1, 0x7FFF); fade.word(palettes + 2, palettes + 3, 0x7FFF); fade.word(colours, colours_high, 0);
        for (int i : {0, 2}) its[palettes + i] = 0xFF, its[palettes + i + 1] = 0x7F;
        if (command == 0x18) std::copy_n(op.begin() + 4, 4, its.begin() + palettes); else fade.word(colours, colours_high, word(4));
        ++film.fades;
        break; }
    case 0x1A: {
        const auto value = memory.read(word(0)); if (!value) return FilmStep::not_mine;
        if (*value != op[2]) return rest(here);
        break; }
    case 0x1E: { const auto block = memory.read(word(0)); if (!block) return FilmStep::not_mine; film.memory.give_back(*block); break; }
    case 0x20: { const auto block = film.memory.take(op[2]); if (!block) return FilmStep::not_mine; memory.changed.push_back({std::uint16_t(word(0)), *block}); break; }
    case 0x00: if (!call(word(0), op[4], op[2], op[3])) return FilmStep::not_mine; break;
    case 0x14: if (!call(word(0), op[1], command, 1)) return FilmStep::not_mine; break;
    case 0x24: break;
    case 0x36: {                                                                    // the console's own routines, by address
        constexpr std::uint8_t figures = 0x40, background = 0x80;
        switch (word(0)) {
        case 0xE08A: film.screen |= background; break;
        case 0xE08D: film.screen &= std::uint8_t(~background); break;
        case 0xE090: film.screen |= figures; break;
        case 0xE093: film.screen &= std::uint8_t(~figures); break;
        case 0xE096: film.screen |= figures | background; break;
        case 0xE099: film.screen &= std::uint8_t(~(figures | background)); break;
        default: return FilmStep::not_mine;
        }
        break; }
    case 0x2C: {
        using namespace scroll_task; auto& task = film.tasks[film.scroll % film_tasks];
        film.scroll_x = std::uint16_t(word(0)); film.scroll_y = std::uint16_t(word(2));
        task.word(x, x_high, film.scroll_x); task.word(y, y_high, film.scroll_y); task.own[x_part] = task.own[y_part] = 0; ++film.scrolled;
        break; }
    case 0x2E: {                                                                    // speeds in 1/256 pixels, frames
        using namespace scroll_task; auto& task = film.tasks[film.scroll % film_tasks]; auto& its = task.own;
        its[speed_x] = op[0]; its[speed_x_pixels] = op[1]; its[sign_x] = op[1] & 0x80 ? 0xFF : 0;
        its[speed_y] = op[2]; its[speed_y_pixels] = op[3]; its[sign_y] = op[3] & 0x80 ? 0xFF : 0;
        task.word(frames, frames_high, word(4)); its[on] = 1;
        break; }
    case 0x32: film.width = op[0]; film.new_size |= 1; break;
    case 0x34: film.height = op[0]; film.new_size |= 2; break;
    case 0x38: if (op[0] >= film_slots) return FilmStep::not_mine; put_figure(film.figure(op[0]), word(1), word(3)); break;
    case 0x3A: if (!memory.read(word(0))) return FilmStep::not_mine; memory.changed.push_back({std::uint16_t(word(0)), op[2]}); break;
    case 0x3C: if (op[0] >= film_slots) return FilmStep::not_mine; film.figure(op[0]).own[figure_task::visible] = op[1]; break;
    case 0x3E: if (film.pictures_loading) return rest(here); break;
    case 0xFF: film.script_state = 0; film.script_result = 4; film.next_program = op[0]; return film.stop_task(film.current) ? FilmStep::over : FilmStep::not_mine;
    default: return FilmStep::not_mine;                                             // loading and drawing: see the port
    }
    place = next;
    return FilmStep::next;
}

// The pieces of code a film calls.
bool FilmPlayer::call(int address, int a, int x, int y) {
    const auto callee = places.callee(address);
    const auto flag = [&](int value) { memory.changed.push_back({std::uint16_t(callee.data + x), std::uint8_t(value)}); };
    const auto start = [&](int priority) -> FilmTask* { const int number = film.start_task(callee.routine, priority); return number < 0 ? nullptr : &film.tasks[number]; };
    switch (callee.call) {
    case FilmCall::show_colours: painted.shown = painted.wanted; film.colours_changed = 1; return true;
    case FilmCall::keep_colours: painted.wanted = painted.shown; return true;
    case FilmCall::colours_changed: film.colours_changed = 1; return true;
    case FilmCall::all_black: painted.shown.fill(0); return true;
    case FilmCall::all_white: std::fill_n(painted.shown.begin(), callee.data * Palettes::size, std::uint16_t(0x1FF)); film.colours_changed = 1; return true;
    case FilmCall::forget_pictures: film.memory = {}; return true;
    case FilmCall::picture_memory_from: film.memory = {}; film.memory.lowest = std::uint8_t(a); return true;
    case FilmCall::stop_scrolling: film.tasks[film.scroll % film_tasks].own[scroll_task::on] = 0; return true;
    case FilmCall::figure_picture: return y < film_slots && show_picture(y, x, a);
    case FilmCall::figure_palette: if (x >= film_slots) return false; film.figure(x).own[figure_task::look] = std::uint8_t(a); return true;
    case FilmCall::figure_visible: if (x >= film_slots) return false; film.figure(x).own[figure_task::visible] = std::uint8_t(a); return true;
    case FilmCall::figure_rest: if (x >= film_slots) return false; film.figure(x).rest = std::uint8_t(a); return true;
    case FilmCall::freeze: case FilmCall::go_on:                                    // both steps of drawing the figures
        for (const int at : {callee.data, callee.flag}) memory.changed.push_back({std::uint16_t(at), std::uint8_t(callee.call == FilmCall::freeze ? byte(at) + 1 : 0)});
        return true;
    case FilmCall::talk: flag(1); memory.changed.push_back({std::uint16_t(callee.flag), std::uint8_t(x)}); return true;
    case FilmCall::be_quiet: flag(0); return true;
    case FilmCall::start_mouth: {                                                   // which script, column, row
        const auto script = memory.word(callee.data + (a * 2 & 0xFF)); if (!script) return false;
        const auto pictures = memory.word(*script); auto* mouth = pictures ? start(0x14) : nullptr; if (!mouth) return false;
        using namespace mouth_task; auto& its = mouth->own;
        mouth->first = std::uint8_t(*pictures); its[cells] = std::uint8_t(*pictures >> 8); mouth->word(mouth_task::script, script_high, *script + 2);
        its[place] = 0; its[column] = std::uint8_t(x); its[row] = std::uint8_t(y); if (callee.flag >= 0) its[mouth_task::flag] = std::uint8_t(callee.flag);
        return true; }
    case FilmCall::start_speech: { auto* speech = start(0x20); if (speech) speech->first = std::uint8_t(a); return speech; }
    case FilmCall::start_twinkle: {                                                 // between two sets of colours
        auto* twinkle = start(0x14); if (!twinkle) return false;
        twinkle->first = std::uint8_t(x); twinkle->own[twinkle_task::second] = std::uint8_t(y); twinkle->own[twinkle_task::frames] = std::uint8_t(a); return true; }
    case FilmCall::unknown: break;
    }
    return false;
}

std::optional<MouthPicture> next_mouth(FilmTask& mouth, const std::function<std::uint8_t(int)>& read, bool simple, bool careful) {
    using namespace mouth_task; auto& its = mouth.own;
    for (int tries = 0; tries < 1000; ++tries) {
        const int script = mouth.word(mouth_task::script, script_high); const auto number = read(script + its[place]);
        if (number == 0xFF) { its[place] = 0; continue; }                           // from the beginning
        if (!simple && number == 0xFE) return std::nullopt;
        if (!simple && (number == 0xFD || (!careful && number >= 0x80))) {          // go on with what comes next
            mouth.word(mouth_task::script, script_high, script + its[place] + 2); its[place] = 0; continue;
        }
        its[frames] = read(script + std::uint8_t(its[place] + 1)); its[place] = std::uint8_t(its[place] + 2);
        return MouthPicture{number};
    }
    return std::nullopt;
}

// ---- A figure's animation -----------------------------------------------------

FilmStep FilmPlayer::animation(std::uint16_t& place) {
    auto& me = film.tasks[film.current]; auto& own = me.own;
    const int command = byte(place); const auto* known = animation_command(command);
    if (!known || film.slot >= film_slots) return FilmStep::not_mine;
    std::array<std::uint8_t, 6> op{}; for (int i = 0; i < known->operands; ++i) op[i] = std::uint8_t(byte(place + 1 + i));
    const auto word = [&](int i) { return op[i] | op[i + 1] << 8; };
    std::uint16_t next = std::uint16_t(place + 1 + known->operands);
    auto& figure = film.figure(film.slot); auto& his = figure.own;
    using namespace figure_task;
    const auto rest = [&](int frames) { if (frames >= 0) me.rest = std::uint8_t(frames); place = next; me.word(animation_task::place, animation_task::place_high, next); return FilmStep::rest; };
    const auto rest_unless_none = [&](int frames) { if (frames != 0xFF) return rest(frames); place = next; me.word(animation_task::place, animation_task::place_high, next); return FilmStep::next; };
    const auto repeat = [&](std::uint8_t& left) {                                   // 255: for ever
        if (!left) left = op[0];
        else if (op[0] != 0xFF && !--left) return;
        next = std::uint16_t(word(1));
    };
    switch (command) {
    case 0x00: if (!show_picture(film.slot, film.pictures, op[0])) return FilmStep::not_mine; his[shift_x] = std::uint8_t(his[shift_x] + op[1]); his[shift_y] = std::uint8_t(his[shift_y] + op[2]); return rest_unless_none(op[3]);
    case 0x02: his[look] = op[0]; break;
    case 0x04: if (!show_picture(film.slot, film.pictures, op[0])) return FilmStep::not_mine; return rest_unless_none(op[1]);
    case 0x06: repeat(own[animation_task::loops]); break;
    case 0x08: return rest(op[0]);
    case 0x0A: his[visible] = op[0]; break;
    case 0x0C: his[shift_x] = his[shift_y] = 0; break;
    case 0x0E: his[shift_y] = op[0]; his[shift_x] = op[1]; break;
    case 0x10: next = std::uint16_t(word(0)); break;
    case 0x12: his[shift_y] = std::uint8_t(his[shift_y] + op[0]); his[shift_x] = std::uint8_t(his[shift_x] + op[1]); return rest_unless_none(op[2]);
    case 0x18: his[visible] = op[0]; return rest(op[1]);
    case 0x1A: repeat(own[animation_task::outer_loops]); break;
    case 0x1C: set_speed(figure, word(0), word(2), word(4)); return rest(-1);
    case 0xFE: case 0xFF: {
        if (command == 0xFF) { const int number = film.figures[film.slot]; if (!film.stop_task(number)) return FilmStep::not_mine; film.figures[film.slot] = 0; --film.figure_count; --film.both_count; }
        --film.animation_count; --film.both_count; film.animations[film.slot] = 0;
        return film.stop_task(film.current) ? FilmStep::over : FilmStep::not_mine; }
    case 0x14: return rest(film.random.below(op[0]));
    case 0x16: {                                                                    // shaking, either way
        const auto any = [&](std::uint8_t most) { return most < 0x80 ? int(film.random.below(most)) : -int(film.random.below(std::uint8_t(-most))); };
        const int across = any(op[0]), down = any(op[1]);
        his[shift_x] = std::uint8_t(his[shift_x] + across); his[shift_y] = std::uint8_t(his[shift_y] + down); break; }
    default: return FilmStep::not_mine;
    }
    place = next; me.word(animation_task::place, animation_task::place_high, next);
    return FilmStep::next;
}

// ---- Moving -------------------------------------------------------------------

namespace {
// Adds a speed to a position of three bytes: 1/256 pixels, pixels, high byte.
void advance(std::array<std::uint8_t, 27>& own, int part, int low, int high, int speed_part, int speed, int sign) {
    const int sum = (own[part] | own[low] << 8 | own[high] << 16) + (own[speed_part] | own[speed] << 8 | own[sign] << 16);
    own[part] = std::uint8_t(sum); own[low] = std::uint8_t(sum >> 8); own[high] = std::uint8_t(sum >> 16);
}
}

void scroll_background(Film& film, FilmTask& task, bool later_version, bool shaking) {
    using namespace scroll_task;
    auto& own = task.own;
    const bool moves = own[on] == 1;
    if (moves) {
        const int left = std::uint16_t(task.word(frames, frames_high) - 1);
        task.word(frames, frames_high, left); if (!left) own[on] = 0;
        advance(own, x_part, x, x_high, speed_x, speed_x_pixels, sign_x);
        advance(own, y_part, y, y_high, speed_y, speed_y_pixels, sign_y);
        film.scroll_x = std::uint16_t(task.word(x, x_high)); film.scroll_y = std::uint16_t(task.word(y, y_high)); ++film.scrolled;
    }
    if (shaking) {                                                                  // up to three pixels off, without losing the way
        const auto off = [&] { const int a = film.random.byte() & 3; return (film.random.byte() & 3) - a; };
        film.scroll_x = std::uint16_t(task.word(x, x_high) + off()); film.scroll_y = std::uint16_t(task.word(y, y_high) + off()); ++film.scrolled;
    }
    // How far everything in the picture moves. The later version also notices jumps.
    if (later_version ? film.scrolled != 0 : moves) { film.moved_x = std::uint16_t(film.shown_x - film.scroll_x); film.moved_y = std::uint16_t(film.shown_y - film.scroll_y); }
}

void show_scroll(Film& film, bool later_version) {
    if (!film.scrolled) return;
    film.shown_x = film.scroll_x; film.shown_y = film.scroll_y; film.scrolled = 0;
    if (!later_version) film.moved_x = film.moved_y = 0;
}

void move_figure(const Film& film, FilmTask& figure) {
    using namespace figure_task;
    auto& own = figure.own;
    if (own[with_background]) {                                                     // stays where it is in the picture
        if (!film.scrolled) return;
        figure.word(x_pixels, x_high, figure.word(x_pixels, x_high) + film.moved_x); figure.word(y_pixels, y_high, figure.word(y_pixels, y_high) + film.moved_y);
        return;
    }
    const int left = figure.word(steps, steps_high);
    if (!left) return;
    advance(own, x, x_pixels, x_high, speed_x, speed_x_pixels, sign_x);
    advance(own, y, y_pixels, y_high, speed_y, speed_y_pixels, sign_y);
    figure.word(steps, steps_high, left - 1);
}

// ---- Colours ------------------------------------------------------------------

namespace {
template <class Each> std::uint16_t each_part(Each each) { return std::uint16_t(each(0) | each(3) << 3 | each(6) << 6); }
}
std::uint16_t dimmed(std::uint16_t colour, int brightness, int added) {
    return each_part([&](int shift) { return std::min((colour >> shift & 7) * brightness / 7 + added, 7); });
}
std::uint16_t nudged(std::uint16_t from, std::uint16_t to) {
    return each_part([&](int shift) { const int a = from >> shift & 7, b = to >> shift & 7; return a + (a < b) - (a > b); });
}

void fade_step(Palettes& p, Fade kind, std::uint8_t step, std::uint32_t which) {
    const bool white = kind == Fade::to_white || kind == Fade::from_white;
    for (int i = 0; i < int(p.shown.size()); ++i) if (which >> (i / Palettes::size) & 1)
        p.shown[i] = kind == Fade::across ? nudged(p.shown[i], p.wanted[i]) : white ? dimmed(p.wanted[i], 7, step) : dimmed(p.wanted[i], step, 0);
}
std::optional<std::uint8_t> next_fade_step(Fade kind, std::uint8_t step) {
    const int next = step + (kind == Fade::to_black || kind == Fade::from_white ? -1 : 1);
    if (next < 0 || next > 7) return std::nullopt;
    return std::uint8_t(next);
}

// ---- Pictures -----------------------------------------------------------------

FilmPicture unpack_picture(const std::function<std::uint8_t()>& source) {
    FilmPicture picture; std::array<std::uint8_t, 256> window{}; PictureUnpacker unpacker;
    const int kind = source(); picture.figure = kind & 0x40; picture.depth = kind & 3;
    picture.pieces = source(); picture.pieces |= source() << 8;
    const auto next = [&] { return unpacker.next(source, [&](std::uint8_t at) -> std::uint8_t& { return window[at]; }); };
    const auto put = [&](int bytes) { while (bytes--) picture.bytes.push_back(next()); };
    const auto empty = [&](int bytes) { picture.bytes.insert(picture.bytes.end(), std::size_t(bytes), 0); };
    // Two of the four bit planes are always there. The others: all, none, or only one.
    for (int i = 0; i < picture.pieces; ++i) {
        if (picture.figure) { put(64); if (picture.depth == 0) put(64); else if (picture.depth == 1) empty(64); else { put(32); empty(32); } }
        else { put(16); if (picture.depth == 0) put(16); else if (picture.depth == 1) empty(16); else for (int row = 0; row < 8; ++row) { put(1); empty(1); } }
    }
    return picture;
}

std::optional<Sprite> place_sprite(std::span<const std::uint8_t, 6> part, const FigurePlace& at, int screen_width) {
    const auto y = std::uint16_t(at.y + std::int8_t(part[2])), x = std::uint16_t(at.x + std::int8_t(part[3]));
    if (y >= 0x140 || x >= 0x200) return std::nullopt;                              // the picture starts at 32, 64
    if (x >= 32 && (x - 32) / 8 >= screen_width) return std::nullopt;
    return Sprite{y, x, std::uint16_t(at.tile + (part[0] | part[1] << 8)), std::uint16_t((at.own_palettes ? std::uint8_t(at.look + part[5]) : at.look) | part[4] << 8)};
}

} // namespace ed
