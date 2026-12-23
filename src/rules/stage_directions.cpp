#include "stage_directions.hpp"
#include <algorithm>
#include <cstdlib>

namespace ed {

// ---------------------------------------------------------------- tasks

std::optional<int> Scene::start_task(int priority, Entry entry) {
    const auto free = std::find_if(tasks.begin(), tasks.end(), [](const Task& t) { return !t.priority; });
    if (free == tasks.end()) return std::nullopt;
    const int task = int(free - tasks.begin());
    int before = most_tasks;                                     // the head of the list
    for (int guard = 0; guard <= most_tasks; ++guard) {
        const int after = next_task[before];
        if (after >= most_tasks || priority < tasks[after].priority) {       // behind those that are as urgent
            next_task[before] = std::uint8_t(task); next_task[task] = std::uint8_t(after);
            free->priority = std::uint8_t(priority); free->sleep = 0; free->next = entry; free->figure = no_one;
            return task;
        }
        before = after;
    }
    return std::nullopt;
}

void Scene::end_task(int task) {
    for (int before = most_tasks, guard = 0; before < int(next_task.size()) && guard <= most_tasks; before = next_task[before], ++guard)
        if (next_task[before] == task) { next_task[before] = next_task[task]; tasks[task].priority = 0; return; }
}

// ---------------------------------------------------------------- room in the graphics memory

std::optional<int> Shelf::take(int size, int first, bool even) {
    int from = first; std::size_t i = 0;
    for (;; ++i) {
        if (even) from = (from + 1) & 0xFE;
        if (i == spaces.size() || (spaces[i].from >= from && spaces[i].from - from >= size)) break;
        from = spaces[i].end;
    }
    if (from + size > last || int(spaces.size()) >= count) return std::nullopt;
    in_use = std::uint8_t(in_use + size);
    spaces.insert(spaces.begin() + int(i), {std::uint8_t(from), std::uint8_t(from + size)});
    return from;
}

std::optional<int> Shelf::give_back(int from) {
    const auto found = std::find_if(spaces.begin(), spaces.end(), [&](const Space& s) { return s.from == from; });
    if (found == spaces.end()) return std::nullopt;
    const int size = found->end - found->from;
    in_use = std::uint8_t(in_use - size);
    spaces.erase(found);
    return size;
}

// Masks of one to four blocks share a sheet: next to each other, one above the
// other, or both. A sheet is two blocks wide.
namespace {
constexpr std::uint8_t mask_pattern[7] = {0x01, 0x03, 0x05, 0x0F, 0x55, 0, 0x05};
constexpr std::array<std::uint8_t, 8> mask_places[7] = {{0, 1, 2, 3, 4, 5, 6, 7}, {0, 2, 4, 6, 9}, {0, 1, 4, 5, 9}, {0, 4, 9}, {0, 1, 9}, {9}, {0, 1, 4, 5, 9}};
constexpr int blocks_in[7] = {1, 2, 2, 4, 4, 8, 2};
}

std::optional<int> Scene::take_mask(int shape) {
    if (shape > 6) return std::nullopt;
    if (shape == 5) {                                            // a sheet of its own
        const auto at = tiles.take(2, 0x10, true);
        if (!at) return std::nullopt;
        mask_blocks = (mask_blocks + blocks_in[shape]) & 0xFFFF;
        return *at << 8;
    }
    for (auto& sheet : sheets) {
        if (!sheet.at) {
            const auto at = tiles.take(2, 0x10, true);
            if (!at) return std::nullopt;
            sheet = {std::uint8_t(*at), 0};
        }
        for (const int place : mask_places[shape]) {
            if (place > 7) break;
            const int pattern = mask_pattern[shape] << place;
            if (sheet.used & pattern) continue;
            sheet.used |= std::uint8_t(pattern); mask_blocks = (mask_blocks + blocks_in[shape]) & 0xFFFF;
            return (sheet.at << 8) + place * 0x40;
        }
    }
    return std::nullopt;
}

bool Scene::give_back_mask(int shape, int place) {
    if (shape > 6) return false;
    mask_blocks = (mask_blocks - blocks_in[shape]) & 0xFFFF;
    const int at = place >> 8 & 0xFE;
    if (shape == 5) return !at || tiles.give_back(at).has_value();
    const auto sheet = std::find_if(sheets.begin(), sheets.end(), [&](const MaskSheet& s) { return s.at == at; });
    if (sheet == sheets.end()) return false;
    sheet->used &= std::uint8_t(~(mask_pattern[shape] << (place >> 6 & 7)));
    if (sheet->used) return true;
    if (sheet->at && !tiles.give_back(sheet->at)) return false;
    std::move(sheet + 1, sheets.end(), sheet);
    sheets.back().at = 0;
    return true;
}

// ---------------------------------------------------------------- packed pictures

bool PictureReader::bit() {
    if (!bits_left) { bits = byte(); bits_left = 8; }
    const bool b = bits & 0x80; bits = std::uint8_t(bits << 1); --bits_left; return b;
}
int PictureReader::four_bits() {
    half = !half;
    if (half) { pair = byte(); return pair >> 4; }
    return pair & 15;
}
std::uint8_t PictureReader::next(int memory) {
    auto& r = recent[std::size_t(memory)]; std::uint8_t value;
    if (!r.copying && bit()) value = byte();
    else {
        if (!r.copying) { r.from = byte(); r.copying = four_bits() + 2; }
        value = r.bytes[r.from++]; --r.copying;
    }
    return r.bytes[r.end++] = value;
}

std::array<std::uint16_t, 8> read_colours(const std::function<std::uint8_t()>& byte) {
    const int high = byte(); std::array<std::uint16_t, 8> colours;
    for (int i = 0; i < 8; ++i) colours[std::size_t(i)] = std::uint16_t(byte() | (high << i & 0x80) << 1);
    return colours;
}

// ---------------------------------------------------------------- figures

std::optional<int> Scene::add_figure(int layer) {
    const auto free = std::find_if(figures.begin(), figures.end(), [](const Figure& f) { return !f.layer; });
    if (figure_count >= most_figures || free == figures.end()) return std::nullopt;
    const int figure = int(free - figures.begin());
    int before = most_figures;
    for (int guard = 0; guard <= most_figures; ++guard) {
        const int after = next_figure[before];
        if (after >= most_figures || layer < figures[after].layer) {
            next_figure[before] = std::uint8_t(figure); next_figure[figure] = std::uint8_t(after);
            free->layer = std::uint8_t(layer); free->spare = 0; free->first_piece = no_one; ++figure_count;
            return figure;
        }
        before = after;
    }
    return std::nullopt;
}

bool Scene::drop_pieces(int first) {
    for (int piece = first, guard = 0; piece != last_piece; ++guard) {
        if (guard > int(pieces.size()) || piece >= int(pieces.size())) return false;
        auto& p = pieces[piece];
        if (!(p.mask.high & 0x80) && !give_back_mask(p.shape, p.mask << 5 & 0xFFFF)) return false;
        piece = std::exchange(p.next, no_one);
    }
    return true;
}

bool Scene::remove_figure(int figure) {
    if (figure == no_one) return true;
    if (figure >= most_figures) return false;
    auto& f = figures[figure];
    if (!(f.first_piece & 0x80) && !drop_pieces(std::exchange(f.first_piece, no_one))) return false;
    for (int before = most_figures, guard = 0; guard <= most_figures; ++guard) {
        const int after = next_figure[before];
        if (after == figure) { next_figure[before] = next_figure[figure]; f.layer = 0; --figure_count; return true; }
        if (after >= most_figures) return false;
        before = after;
    }
    return false;
}

// Whoever stands further down is in front. The original's shortcut leaves the
// one that moved last out of the next round, so a big jump takes a few frames.
void Scene::sort_figures() {
    std::vector<int> standing; int before = most_figures;
    for (int at = next_figure[before]; at < most_figures && figures[at].layer < standing_layers; at = next_figure[at]) before = at;
    int after = next_figure[before];
    for (; after < most_figures && figures[after].layer < standing_layers + 0x10 && standing.size() < figures.size(); after = next_figure[after]) standing.push_back(after);
    for (int stop = no_one, moved = no_one; ; stop = std::exchange(moved, no_one)) {
        for (std::size_t i = 0; i + 1 < standing.size() && standing[i + 1] != stop; ++i)
            if (std::int16_t(figures[standing[i]].y - figures[standing[i + 1]].y) < 0) { std::swap(standing[i], standing[i + 1]); moved = standing[i]; }
        if (moved == no_one) break;
    }
    for (const int figure : standing) { next_figure[before] = std::uint8_t(figure); before = figure; }
    if (!standing.empty()) next_figure[before] = std::uint8_t(after);
}

void Scene::shift_figures(int dx, int dy) {
    for (int at = next_figure[most_figures], guard = 0; at < most_figures && guard < most_figures; at = next_figure[at], ++guard) {
        auto& f = figures[at];
        if (!(f.flags & figure_flag::scrolls)) continue;
        f.x = f.x + dx; f.cover_x = f.cover_x + dx; f.y = f.y + dy; f.cover_y = f.cover_y + dy;
    }
}

bool Scene::drop_set(int number) {
    if (number >= int(sets.size())) return false;
    auto& set = sets[number];
    if (--set.users) return true;
    set.number = no_one; newest_set = std::uint8_t(number);
    const int from = set.tiles >> 3 & 0xFF;
    if (from && !tiles.give_back(from)) return false;
    return set.palette & 0x80 || figure_palettes.give_back(set.palette);
}

// ---------------------------------------------------------------- hiding behind scenery

// Lists the pieces of an outline. A masked figure keeps its old mask until the
// next picture is shown.
bool Scene::outline(Figure& f, int number, int x, int y) {
    const bool masked = f.flags & figure_flag::masked;
    if (!(f.first_piece & 0x80)) {
        const auto old = std::exchange(f.first_piece, no_one);
        if (masked) {
            const auto room = std::find_if(old_masks.begin(), old_masks.end(), [](auto m) { return m & 0x80; });
            if (room == old_masks.end()) return false;
            *room = old;
        } else if (!drop_pieces(old)) return false;
    }
    std::vector<CoverPart> parts;
    if (masked) parts = book->cover_parts(number);
    else if (const auto own = book->parts(f)) for (const auto& p : *own) {
        constexpr std::uint8_t shapes[8] = {0, 1, 2, 3, 4, 5, 4, 5};      // by height and width of the sprite
        parts.push_back({std::int8_t(p.dx), std::int8_t(p.dy), shapes[(p.look >> 3 & 6) | (p.look & 1)]});
    }
    if (parts.empty()) return true;
    f.cover_x = x; f.cover_y = y;
    int free = 0; CoverPiece* before = nullptr;
    for (const auto& part : parts) {
        while (free < int(pieces.size()) && !(pieces[free].next & 0x80)) ++free;
        if (free == int(pieces.size())) return false;
        auto& piece = pieces[free];
        piece.shape = part.shape; piece.dx = part.dx; piece.dy = part.dy;
        if (masked) {
            const auto place = take_mask(part.shape);
            if (!place) return false;
            piece.mask = *place >> 5;
        } else piece.mask.high = no_one;
        (before ? before->next : f.first_piece) = std::uint8_t(free++);
        before = &piece;
    }
    before->next = last_piece;
    if (!masked && parts.size() == 1 && before->shape == 2) before->shape = 6;
    return true;
}

// Compares an outline with the background: draws the masks and finds out
// whether anything of the figure can be seen.
void Scene::look_behind(Figure& f, Backdrop& backdrop) {
    if (frozen) return;
    const bool masked = f.flags & figure_flag::masked;
    std::uint8_t whole = 0xFF;
    const auto tile = [](int at, int fine) { return std::uint8_t(std::int16_t(at + fine) >> 3); };
    for (int number = f.first_piece, guard = 0; number < int(pieces.size()) && guard < int(pieces.size()); ++guard) {
        auto& piece = pieces[number]; std::uint8_t found = 0xFF;
        const auto& shape = piece_shapes[std::min<int>(piece.shape, 6)];
        const auto x = tile(f.cover_x + piece.dx, camera.fine_x), y = tile(f.cover_y + piece.dy, camera.fine_y);
        const bool in_sight = (x < 32 || x >= 256 - (2 * shape.width + 1)) && (y < 30 || y >= 256 - (2 * shape.height + 1));
        for (int block = 0; in_sight && block < shape.width * shape.height; ++block) {
            const int column = block % shape.width, row = block / shape.width;
            std::array<std::uint16_t, 16> lines{};
            for (int part = shape.lower_half && !block; part < 2; ++part) for (int side = 0; side < 2; ++side) {
                const auto scenery = backdrop.at(std::uint8_t(x + 2 * column + side), std::uint8_t(y + 2 * row + part));
                // How far above the feet, in tiles; things that aren't higher are behind.
                const auto above = std::uint8_t(-(piece.dy >> 3) - 2 * row - part);
                std::array<std::uint8_t, 8> solid{};
                if (scenery.kind == Scenery::beyond_the_screen) solid.fill(0xFF);
                else if (scenery.kind == Scenery::window) {
                    if (!masked) { f.covered = 0x80; return; }
                    found &= 0xBF; solid.fill(0xFF);
                } else if (std::int8_t((scenery.look & 15) - above) <= 0) found &= 0x7F;
                else { found &= scenery.look; solid = scenery.solid; }
                for (int line = 0; line < 8; ++line) lines[part * 8 + line] |= std::uint16_t(solid[line] << (side ? 0 : 8));
            }
            if (masked) backdrop.draw_mask((piece.mask << 5) + (row * 2 + column) * 0x40, lines);
        }
        piece.empty = found & 0x40; whole &= found;
        number = piece.next;
    }
    f.covered = whole & 0x80;
}

bool Scene::drop_masks() {
    for (auto& p : pieces) if (!(p.next & 0x80) && !(p.mask.high & 0x80) && !give_back_mask(p.shape, p.mask << 5 & 0xFFFF)) return false;
    return true;
}
bool Scene::renew_masks() {
    for (auto& p : pieces) if (!(p.next & 0x80) && !(p.mask.high & 0x80)) {
        const auto place = take_mask(p.shape);
        if (!place) return false;
        p.mask = *place >> 5;
    }
    return true;
}

std::vector<FigurePiece> Scene::sprites(bool masks_in_front) const {
    std::vector<FigurePiece> shown;
    const auto full = [&] { return int(shown.size()) >= most_figure_pieces; };
    // Left out if nothing of it is on the screen. Sizes are in blocks of 16.
    const auto add = [&](int x, int y, int width, int height, int tiles, int look) {
        x = (x + 0x20) & 0xFFFF; y = (y + 0x40) & 0xFFFF;
        if (y < 0x41 - 16 * height || y >= 0x130 || x < 0x21 - 16 * width || x >= 0x120) return;
        shown.push_back({std::uint16_t(y), std::uint16_t(x), std::uint16_t(tiles), std::uint16_t(look)});
    };
    for (int at = next_figure[most_figures], guard = 0; at < most_figures && guard < most_figures && !full(); at = next_figure[at], ++guard) {
        const auto& f = figures[at];
        if (f.flags & (figure_flag::absent | figure_flag::hidden)) continue;
        if (f.flags & figure_flag::among_scenery && !(f.first_piece & 0x80)) {
            if (f.covered & 0x80) continue;
            if (f.flags & figure_flag::masked) for (int i = f.first_piece, n = 0; i < int(pieces.size()) && n < int(pieces.size()) && !full(); i = pieces[i].next, ++n) {
                const auto& p = pieces[i]; const auto& shape = piece_shapes[std::min<int>(p.shape, 6)];
                const int size = (shape.width - 1) << 8 | (shape.height == 4 ? 3 : shape.height - 1) << 12;
                if (!(p.empty & 0x40)) add(f.cover_x + p.dx, f.cover_y + p.dy, shape.width, shape.height, p.mask, size | (masks_in_front ? 0x80 : 0));
            }
            if (full()) break;
        }
        const auto parts = book->parts(f);
        if (!parts) continue;
        for (const auto& p : *parts) {
            const int height = (p.look >> 4 & 3) + 1, colours = ((f.flags & 0x80) | sets[f.set & 15].palette) + p.colours;
            add(f.x + p.dx, f.y + p.dy, p.look & 1 ? 2 : 1, height, sets[f.set & 15].tiles + p.tiles * 2,
                ((colours | (f.flags & 0x40 ? 15 : 0)) & 0xFF) | (p.look & 0xB9) << 8);
            if (full()) break;
        }
    }
    return shown;
}

bool Scene::cover(const Task& t, int way, Backdrop& backdrop) {
    if (t.figure >= most_figures) return false;
    const auto number = book->cover(std::uint8_t(t.cover + way));
    if (number & 0x80 || frozen) return true;
    auto& f = figures[t.figure];
    const Offset ahead = way < 8 ? ways[way] : Offset{0, 0};
    if (!outline(f, number, f.x + 8 * ahead.x, f.y + 8 * ahead.y)) return false;
    look_behind(f, backdrop);
    return true;
}

bool Scene::forget_old_masks() {
    if (frozen) return true;
    for (auto& mask : old_masks) {
        if (mask & 0x80) break;
        if (!drop_pieces(std::exchange(mask, no_one))) return false;
    }
    return true;
}

// ---------------------------------------------------------------- people

namespace {
void show(Scene& s, Task& t, int pose) {
    t.pose = std::uint8_t(pose & 31);
    const auto picture = s.book->picture(t.pose | t.look);
    if (!(picture & 0x80) && t.figure < most_figures) s.figures[t.figure].picture = picture;
}
}

// A pose: bits 2-4 are the way, bits 0-1 the foot.
void Scene::turn(Task& t, int way) { show(*this, t, (t.pose & 0xE3) | (way & 7) << 2); }
void Scene::face(int task, int way) {
    if (task == party[0]) facing = std::uint8_t(way);
    auto& t = tasks[task];
    t.patience = std::uint8_t(way << 5 | (t.patience & 31)); turn_politely(t, way);
}
void Scene::stand(Task& t) { show(*this, t, t.pose & 0xFC); }

void Scene::animate(Task& t, int pixels) {
    t.stride_so_far = std::uint8_t(t.stride_so_far + pixels);
    if (t.stride_so_far < t.stride) return;
    t.stride_so_far = std::uint8_t(t.stride_so_far - t.stride);
    const int other = t.pose ^ 1;
    show(*this, t, other & 1 ? other : other ^ 2);
}

void Scene::step_ahead(Task& t) const { const auto go = ways[t.way & 7]; t.x = t.x + go.x; t.y = t.y + go.y; }

void Scene::move(Task& t, int way, int pixels) {
    auto& f = figures[t.figure]; const auto go = ways[way & 7];
    f.x = f.x + go.x * pixels; f.y = f.y + go.y * pixels;
}

void Scene::put_on_screen(const Task& t) {
    auto& f = figures[t.figure];
    f.x = (t.x - camera.x) * 8 - camera.fine_x; f.y = (t.y - camera.y) * 8 - camera.fine_y;
}

void Scene::place(Task& t) const { t.x = newcomer.x; t.y = newcomer.y; }

std::pair<int, int> Scene::tile_of(const Task& t) const {
    const auto& f = figures[t.figure];
    return {std::int16_t(f.x + camera.fine_x) >> 3, std::int16_t(f.y + camera.fine_y) >> 3};
}

std::optional<int> Scene::person(int who, int self) const {
    const int task = who & 0x80 && who != 0xFF ? party[0] : who == 0xFF ? (self < int(cast.size()) ? cast[self] : no_one) : who < int(cast.size()) ? cast[who] : no_one;
    return task < most_tasks ? std::optional(task) : std::nullopt;
}

bool Scene::dress(Task& t) {
    const auto figure = add_figure(newcomer.layer);
    if (!figure) return false;
    t.figure = std::uint8_t(*figure);
    auto& f = figures[*figure];
    f.picture = 0; f.flags = 0x8F; f.set = newest_set;
    return true;
}

bool Scene::enter(int who, Entry walking) {
    if (who >= int(cast.size()) || !(cast[who] & 0x80)) return false;            // on already
    const auto task = start_task(0x40, walking);
    if (!task) return false;
    auto& t = tasks[*task]; const auto& n = newcomer;
    place(t);
    t.width = n.size >> 4; t.height = n.size & 15; t.cover = n.cover; t.look = n.look; t.stride = n.stride;
    t.patience = std::uint8_t(n.facing << 5 | n.patience); t.habit = n.habit; t.speed = n.speed; t.timer = 0; t.way = 0;
    if (!dress(t)) return false;
    put_on_screen(t);
    figures[t.figure].flags &= std::uint8_t(~figure_flag::absent);
    cast[who] = std::uint8_t(*task); t.note = std::uint8_t(who); t.home_y = 0xFF;
    return true;
}

void Scene::leave_crowd(int task) {
    for (int i = crowd_size - 1; i >= 0; --i) if (i < int(crowd.size()) - 1 && crowd[i] == task) {
        for (int k = i; k == i || (k < crowd_size && k + 1 < int(crowd.size())); ++k) crowd[k] = crowd[k + 1];
        --crowd_size; return;
    }
}

bool Scene::to_wings(int task) {
    auto& t = tasks[task];
    if (t.figure >= most_figures) return false;
    leave_crowd(task);
    if (!drop_set(figures[t.figure].set) || !remove_figure(t.figure)) return false;
    end_task(task);
    return true;
}

bool Scene::leave(int who) {
    if (who >= int(cast.size())) return false;
    const int task = std::exchange(cast[who], no_one);
    if (task & 0x80) return true;                                // wasn't here
    return task < most_tasks && to_wings(task);
}

std::optional<int> Scene::join_party(Entry walking) {
    const auto place_in_line = std::find_if(party.begin(), party.end(), [](auto p) { return p & 0x80; }) - party.begin();
    if (place_in_line == 5) return no_one;
    const auto task = start_task(0x30, walking);
    if (!task) return std::nullopt;
    constexpr std::uint8_t steps_behind[5] = {0, 2, 4, 6, 8};
    auto& t = tasks[*task]; const auto& n = newcomer;
    party[place_in_line] = std::uint8_t(*task);
    tasks[place_in_line].note = 0;                               // meant for the newcomer's own task, probably
    t.habit = steps_behind[place_in_line];
    place(t);
    t.width = n.size >> 4; t.height = n.size & 15; t.cover = n.cover; t.look = n.look; t.stride = 12; t.pose = 0;
    if (!dress(t)) return std::nullopt;
    auto& f = figures[t.figure];
    if (t.cover == 20) f.flags &= std::uint8_t(~figure_flag::masked);
    put_on_screen(t);
    if (showing) f.flags &= std::uint8_t(~figure_flag::absent);
    if (t.habit != 0x15) turn(t, facing);
    return int(place_in_line);
}

bool Scene::leave_party() {
    for (int i = int(party.size()) - 1; i >= 0; --i) if (!(party[i] & 0x80)) {
        const int task = std::exchange(party[i], no_one);
        return task < most_tasks && to_wings(task);
    }
    return true;
}

// ---------------------------------------------------------------- the camera

// The leader is kept between 119 and 121 pixels from the edge.
int Scene::too_far(int at, bool ahead) { return std::clamp(ahead ? at - 0x78 : 0x78 - at, 0, 8); }

bool Scene::scroll_right(int pixels) {
    if (camera.x >= camera.last_x) return false;
    const int fine = pixels + camera.fine_x;
    camera.scroll_x = (camera.scroll_x + pixels) & 0xFFFF; camera.fine_x = camera.scroll_x & 7;
    shift_figures(-pixels, 0);
    if (fine < 8) return false;
    camera.x = (camera.x + 1) & 0xFFFF;
    return true;
}

bool Scene::scroll_down(int pixels) {
    if (camera.y >= camera.last_y) return false;
    const int fine = pixels + camera.fine_y;
    camera.scroll_y = std::uint8_t(camera.scroll_y + pixels); camera.fine_y = camera.scroll_y & 7;
    shift_figures(0, -pixels);
    if (fine < 8) return false;
    camera.y = (camera.y + 1) & 0xFFFF;
    return true;
}

bool Scene::scroll_left(int pixels) {
    camera.crossed = pixels > camera.fine_x;
    if (camera.crossed && camera.x <= camera.first_x) {          // the map ends: only the rest of this tile
        if (!camera.fine_x) return false;
        pixels = camera.fine_x; camera.crossed = false;
    }
    camera.scroll_x = (camera.scroll_x - pixels) & 0xFFFF; camera.fine_x = camera.scroll_x & 7;
    shift_figures(pixels, 0);
    if (camera.crossed) camera.x = (camera.x - 1) & 0xFFFF;
    return camera.crossed;
}

bool Scene::scroll_up(int pixels) {
    camera.crossed = pixels > camera.fine_y;
    if (camera.crossed && camera.y <= camera.first_y) {
        if (!camera.fine_y) return false;
        pixels = camera.fine_y; camera.crossed = false;
    }
    camera.scroll_y = std::uint8_t(camera.scroll_y - pixels); camera.fine_y = camera.scroll_y & 7;
    shift_figures(0, pixels);
    if (camera.crossed) camera.y = (camera.y - 1) & 0xFFFF;
    return camera.crossed;
}

// ---------------------------------------------------------------- fades

std::uint16_t faded(std::uint16_t colour, std::span<const std::uint8_t> row) {
    return std::uint16_t(row[colour & 7] | row[colour >> 3 & 7] << 3 | row[colour >> 6 & 7] << 6);
}

bool ColourFade::advance() {
    const int before = level;
    level = std::uint8_t(level + step);
    return step & 0x80 ? before > goal : before < goal;
}

// ---------------------------------------------------------------- people on their own

namespace {
enum Habit : std::uint8_t {                                      // Task::habit, lower six bits
    stands = 0, strolls = 1, watches_leader = 2, strolls_slowly = 4, follows = 5, approaches = 6, pesters = 7, stops_to_talk = 8,
    guard_hunting = 9, guard_on_patrol = 10, guard_searching = 11, runs_away = 13, wanders = 0x12, comes_and_goes = 0x13, strolls_on = 0x14, statue = 0x15,
};
constexpr std::uint8_t out_of_sight = 0x40;                      // comes on when the place is off the screen
}

int Passerby::towards_leader() const {
    const auto dx = std::int8_t(s.leader_x - me.x), dy = std::int8_t(s.leader_y - me.y);
    const int across = std::uint8_t(dx < 0 ? -dx : dx), down = std::uint8_t(dy < 0 ? -dy : dy);
    const int level = dx < 0 ? 4 : 0, upright = dy < 0 ? 6 : 2;
    const bool steep = down >= across;
    if ((steep ? down : across) / 2 >= (steep ? across : down)) return steep ? upright : level;
    return dx < 0 ? (dy < 0 ? 5 : 3) : (dy < 0 ? 7 : 1);
}

bool Passerby::free(int way) const {
    asked = way & 7;
    const auto [x, y] = s.tile_of(me); const auto go = ways[way & 7];
    const auto on_screen = [](int at) { return at >= -0x80 && at < 0x80; };
    for (int row = 0; row < me.height; ++row) for (int column = 0; column < me.width; ++column) {
        const int at_x = std::int16_t(x + go.x + column), at_y = std::int16_t(y + go.y + row);
        if (!on_screen(at_x) || !on_screen(at_y) || ground.wall(at_x, at_y) || ground.person(at_x, at_y)) return false;
    }
    return true;
}

// Sets off, turned from the way I am facing. ways: 6 = straight ones, 7 = all.
void Passerby::ahead(int turned, int ways) { me.way = std::uint8_t(((me.pose >> 2) + turned) & ways); }

std::optional<bool> Passerby::other_way() {
    constexpr int turns[4] = {2, -2, 1, -1};
    switch (manner >> 1) {                                       // of whoever acted last, not always me
    case runs_away:
        if (me.timer & 0x80) {
            const int away = towards_leader() ^ 4;
            for (const int turned : {0, 1, -1, 2, -2}) if (free(away + turned)) { me.way = std::uint8_t((away + turned) & 7); return true; }
            return false;
        }
        [[fallthrough]];
    case follows: case approaches: case pesters: case guard_hunting: case wanders: ahead(turns[random_of(3)], 7); return true;
    case strolls: case strolls_slowly: case stops_to_talk: case guard_on_patrol: case strolls_on: ahead(turns[random_of(1)], 6); return true;
    case comes_and_goes: ahead(4, 6); return true;
    }
    return manner >> 1 <= statue ? std::optional(false) : std::nullopt;
}

// Someone who wasn't there at first comes on while nobody is looking.
void Passerby::come_on() {
    if (me.timer) { --me.timer; return; }
    const auto x = std::uint8_t(me.home_x - s.camera.x), y = std::uint8_t(me.home_y - s.camera.y);
    if (x == 0xFF || (x < 32 && y < 31)) return;
    me.x = me.home_x; me.y = me.home_y;
    s.put_on_screen(me);
    me.habit &= std::uint8_t(~out_of_sight);
    if (me.habit == 0x8A) me.speed = s.walk_speed / 2;
    if (me.habit == 0x8F) me.timer = 0;
    me.width = 2; me.height = 1; me.phase = random.byte();
    s.figures[me.figure].flags &= std::uint8_t(~figure_flag::absent);
}

// How far the leader is. More than 255 counts as 255.
Passerby::Gap Passerby::gap(int goal_x, int goal_y) const {
    const auto within_reach = [](int distance) -> std::optional<std::uint8_t> {
        const int high = distance >> 8 & 0xFF;
        return high == 0 ? std::uint8_t(distance) : high == 0xFF ? std::uint8_t(-distance) : std::optional<std::uint8_t>(); };
    const auto down = within_reach(goal_y - me.y), across = within_reach(goal_x - me.x);
    const int y = down.value_or(0xFF);
    if (!across || *across + y > 0xFF) return {across.value_or(0xFF), std::uint8_t(y), 0xFF, false};
    return {*across, std::uint8_t(y), std::uint8_t(*across + y), *across + y < 3 && y < 2};
}

bool Passerby::sees_leader() const {
    if (std::uint8_t(me.x - s.camera.x) >= 22 || std::uint8_t(me.y - s.camera.y) >= 20) return false;
    const int dx = std::int8_t(s.leader_x - me.x), dy = std::int8_t(s.leader_y - me.y);
    const int across = std::uint8_t(std::abs(dx)), down = std::uint8_t(std::abs(dy)); const bool steep = down >= across;
    const int main_way = steep ? (dy < 0 ? 6 : 2) : (dx < 0 ? 4 : 0);
    if (((me.pose >> 2) ^ main_way) & 6) return false;
    // Along a straight line, tile by tile.
    int x = me.x, y = me.y, part = std::max(across, down) / 2; const int most = std::max(across, down), least = std::min(across, down);
    int& on = steep ? y : x; int& aside = steep ? x : y; const int goal = steep ? s.leader_y : s.leader_x;
    const int side = std::uint8_t(steep ? s.leader_x : s.leader_y) >= std::uint8_t(aside) ? 1 : -1, step = main_way & 4 ? -1 : 1;
    for (int guard = 0; guard < 256; ++guard) {
        if (ground.solid(x, y)) return false;
        part = (part + least) & 0xFF;
        if (part >= most) { part -= most; aside += side; }
        on += step;
        if (std::uint8_t(on) == std::uint8_t(goal)) return true;
    }
    return false;
}

// Goes where the leader has been, a step further back after every one that was in the way.
bool Passerby::follow_trail(const Trail& trail) {
    if (me.timer >= 16) me.timer = 0;
    for (;; --me.timer) {
        const auto step = follow(trail, me.timer, me.x, me.y, 0);
        if (step.way) { me.way = std::uint8_t(*step.way); if (!free(me.way)) ++me.timer; return true; }
        if (!me.timer) return false;
    }
}

Acted Passerby::act(const Trail& trail, int goal_x, int goal_y) {
    if (const int patience = me.patience & 15) {
        const int so_far = me.patience_so_far + patience;
        me.patience_so_far = std::uint8_t(so_far);
        if (me.patience_so_far < 16) return Acted::yes;
        me.patience_so_far -= 16;
    }
    if (me.habit & out_of_sight) { come_on(); return Acted::yes; }
    const int habit = me.habit & 0x3F;
    if (habit > statue) return Acted::unknown;
    manner = std::uint8_t(habit * 2);
    const auto leader = gap(goal_x, goal_y);
    const auto caught = [&] { me.way = 8; return Acted::yes; };  // as if the leader had spoken to them
    switch (habit) {
    case stands: case 0x03: case 0x0E: case 0x0F: case 0x10:     // back to where they looked at first
        if (me.habit != statue) s.turn(me, me.patience >> 5);
        return Acted::yes;
    case watches_leader: s.turn(me, towards_leader()); return Acted::yes;
    case statue: return Acted::yes;
    case strolls: case strolls_slowly:                           // rest, walk on, turn, walk on ...
        --me.timer;
        if (!me.timer || me.timer >= 0xC0) { me.timer = std::uint8_t(random_of(31) | 0xA0); ahead(0, 6); }
        else if (me.timer < 20) ahead(0, 6);
        else if (me.timer < 0x80) { me.timer = std::uint8_t(random_of(15) + 4); if (!other_way()) return Acted::unknown; }
        return Acted::yes;
    case follows:
        if (leader.touching) return caught();
        follow_trail(trail); return Acted::yes;
    case approaches:
        if (leader.touching) return caught();
        if (--me.timer & 0x80) { me.timer = std::uint8_t(random_of(15) + 16); ahead(0, 7); }
        return Acted::yes;
    case pesters: case wanders:                                  // some steps towards the leader, or somewhere else if far away
        if (leader.touching) return caught();
        if (!(--me.timer & 0x80)) { ahead(0, 7); return Acted::yes; }
        {
            const int turned = leader.both >= 6 ? random_of(3) - 1 : 0; int steps = 2;
            if (turned) ahead(turned, 7); else me.way = std::uint8_t(towards_leader());
            if (leader.both >= 6) { steps = random_of(7) + 2; if (me.way & 1) steps *= 2; }
            me.timer = std::uint8_t(steps * 2);
        }
        return Acted::yes;
    case stops_to_talk:
        if (leader.touching) return caught();
        [[fallthrough]];
    case strolls_on:
        if (random_of(31)) ahead(0, 6); else if (!other_way()) return Acted::unknown;
        return Acted::yes;
    case comes_and_goes:
        if (leader.touching) return caught();
        if (leader.both < 6) { me.habit = 0x80 | follows; me.speed = s.walk_speed; }
        else if (random_of(63)) ahead(0, 6);
        else if (!other_way()) return Acted::unknown;
        return Acted::yes;
    case runs_away: {
        const auto close = [&](int least) { return std::max(std::uint8_t(std::abs(std::int8_t(s.leader_x - me.x))), std::uint8_t(std::abs(std::int8_t(s.leader_y - me.y)))) < least; };
        const auto run = [&] { me.way = std::uint8_t(towards_leader() ^ 4); }; const auto calm = [&] { me.timer = 0x41; return other_way() ? Acted::yes : Acted::unknown; };
        if (me.timer & 0x80) {
            if (!close(6)) return calm();
            if (--me.timer & 0x80) { ahead(0, 7); return Acted::yes; }
            run(); me.timer = std::uint8_t(random_of(7) + 0x90);
        } else if (close(4)) { run(); me.timer = std::uint8_t(random_of(7) + 0x90); }
        else if (!--me.timer) return calm();
        else if (!(me.timer & 15)) ahead(0, 6);
        return Acted::yes;
    }
    // --- guards: one who has seen you comes after you, and gives up when you are far away.
    case guard_hunting:
        if (leader.touching) return caught();
        if (leader.both >= 20) {
            if (!me.timer) { me.habit = 0x80 | guard_on_patrol; me.speed = s.walk_speed / 2; return Acted::yes; }
            --me.timer;
        }
        follow_trail(trail); return Acted::yes;
    case guard_on_patrol: case guard_searching: {
        if (leader.touching) return caught();
        const auto seen = [&] { me.habit = 0x80 | guard_hunting; me.speed = s.walk_speed; me.timer = 32; return Acted::saw_the_leader; };
        if (habit == guard_on_patrol) {
            if (sees_leader()) return seen();
            if (--me.timer & 0x80) { me.timer = std::uint8_t((random_of(7) + 4) * 8); if (!other_way()) return Acted::unknown; }
            else if (!(me.timer & 7)) ahead(0, 6);
            return Acted::yes;
        }
        if (!(--me.timer & 0x80) || !(me.timer & 1)) return Acted::yes;
        me.timer = std::uint8_t((random_of(8) + 12) * 2);
        int way = random_of(7); if (way & 1) way = 6;            // looks around
        s.face(s.now, way);
        return sees_leader() ? seen() : Acted::yes;
    }
    }
    return Acted::unknown;                                       // two whose own script decides
}

// Someone about to walk about: how they start.
void Passerby::arrive() {
    me.pixels_left = me.rest = me.stride_so_far = me.patience_so_far = 0;
    for (const int habit : {0x8E, 0x8F, 0x92, 0x8A, 0x8B, 0x4A}) if (me.habit == habit) {
        me.home_x = me.x.low; me.home_y = me.y.low; me.phase = random.byte(); me.speed = s.walk_speed / 2;
    }
    if (me.habit != statue) s.turn(me, me.patience >> 5);
}

int steps_to(int way, int x, int y, int goal) {
    const int at = way & 2 ? y : x, steps = way & 4 ? at - goal : goal - at;
    return steps < 0 ? 0 : steps & 0xFF;
}

} // namespace ed
