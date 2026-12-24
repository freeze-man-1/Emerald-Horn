// The wide picture. The middle is the original's own frame, untouched. The sides
// come from the map in memory, with the tiles, colours and sprites of that
// frame. Outside the map (battles, menus, films) the sides stay black.
#include "map_memory.hpp"
#include "renderer.hpp"
#include "pce/desktop_view.hpp"
#include "pce/port_render.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>

namespace {
using namespace ed;

struct WideMap {
    MapSource source;
    std::vector<std::uint8_t> key;                       // what the squares were unpacked from
    std::map<std::pair<int, int>, MapSquare> squares;
    const MapTile& at(int x, int y) {                    // in tiles; may lie outside
        const std::pair place{x >> 4, y >> 4};
        auto found = squares.find(place);
        if (found == squares.end()) {
            if (squares.size() > 200) squares.clear();
            found = squares.emplace(place, unpack_square(source, place.first, place.second)).first;
        }
        return found->second[std::size_t((y & 15) * 16 + (x & 15))];
    }
};

struct Scene { int world_x, world_y; };                  // the map pixel in the picture's top left corner

// The memory already belongs to the next frame, so the difference between the
// camera and the scroll registers is used, and the registers as they were drawn.
std::optional<Scene> on_the_map(const pce::DesktopFrameInput& input, const pce::FrameVideoState& video, WideMap& map) {
    const auto work = [&](int at) { return int(input.peek(memory::work(std::uint32_t(at))).value_or(0)); };
    const auto word = [&](int at) { return work(at) | work(at + 1) << 8; };
    if (map.source.width < 1 || map.source.height < 1) return std::nullopt;
    const auto near_zero = [](int value, int size) { value &= size - 1; return value >= size / 2 ? value - size : value; };
    const int wide = 256 << std::min(video.vdc_registers[9] >> 4 & 3, 2), high = video.vdc_registers[9] & 0x40 ? 512 : 256;
    int row = 40; while (row < 200 && !video.line_displayed[std::size_t(row)]) ++row;
    Scene scene{int(std::int16_t(word(0x2046))) * 8 + work(0x2025) + near_zero(video.line_scroll_x[std::size_t(row)] - word(0x220C), wide),
                int(std::int16_t(word(0x2048))) * 8 + work(0x2026) + near_zero(video.line_scroll_y[std::size_t(row)] - row - word(0x2210), high)};
    // Is the map really what the picture shows? Compare some of its tiles.
    const int base = work(0x2054), base_high = work(0x2055); int same = 0, seen = 0;
    for (int y = 12; y < 220; y += 24) for (int x = 4; x < 252; x += 20) {
        const int bx = ((video.line_scroll_x[std::size_t(y)] + x) & (wide - 1)) >> 3, by = (video.line_scroll_y[std::size_t(y)] & (high - 1)) >> 3;
        const auto shown = video.vram[std::size_t((by * (wide >> 3) + bx) & 0x7FFF)];
        const auto& tile = map.at((scene.world_x + x) >> 3, (scene.world_y + y) >> 3);
        const int low = tile.number + base; same += shown == std::uint16_t((low & 0xFF) | ((tile.look & 0xF1) + base_high + (low >> 8)) << 8); ++seen;
    }
    if (same * 10 < seen * 4) return std::nullopt;       // windows may cover a good part
    return scene;
}

// Figures (people, chests, doors) that the original leaves out because they are
// beside its picture, as a sprite list in the hardware's format. The original
// builds its own list the same way at 68:5c98.
std::array<std::uint16_t, 256> figures_beside(const pce::DesktopFrameInput& input) {
    std::array<std::uint16_t, 256> list{};
    const auto work = [&](int at) { return int(input.peek(memory::work(std::uint32_t(at))).value_or(0)); };
    std::size_t count = 0;
    for (int figure = work(0x2C7D), n = 0; figure < 0x20 && n < 0x20; figure = work(0x2C5D + figure), ++n) {
        const int look = work(0x2CC1 + figure), set = work(0x2D81 + figure) & 15, frame = work(0x2CA1 + figure);
        if (look & 0x11 || frame >= work(0x2C4D + set)) continue;
        const int left = std::int16_t(work(0x2D01 + figure) | work(0x2D21 + figure) << 8), top = std::int16_t(work(0x2D41 + figure) | work(0x2D61 + figure) << 8);
        const auto bank = std::uint32_t(work(0x2C2D + set)) << 13;
        int at = (work(0x2C0D + set) | work(0x2C1D + set) << 8) + 1 + frame * 2 - 0x8000;
        const auto data = [&](int offset) { return int(input.peek(bank + std::uint32_t(at + offset)).value_or(0)); };
        if (at < 0) continue;
        at += data(0) | data(1) << 8; at &= 0x3FFF;
        const int parts = data(0); ++at;
        for (int part = 0; part < parts && count < 64; ++part, at += 5) {
            const int flags = data(4);
            const int y = data(0) - (flags & 4 ? 256 : 0) + top + 64, x = data(1) - (flags & 2 ? 256 : 0) + left + 32;
            if ((x > (flags & 1 ? 0 : 16) && x < 0x120) || x < -260 || x > 700 || y < 0 || y > 0x130) continue;   // the original drew it, or too far
            const int pattern = data(2) * 2 + (work(0x2BED + set) | work(0x2BFD + set) << 8);
            const int colours = ((look & 0x80 | work(0x2C3D + set)) + data(3)) | (look & 0x40 ? 15 : 0);
            list[count * 4] = std::uint16_t(y); list[count * 4 + 1] = std::uint16_t(x & 0x3FF);
            list[count * 4 + 2] = std::uint16_t(pattern); list[count * 4 + 3] = std::uint16_t((colours & 0xFF) | (flags & 0xB9) << 8);
            ++count;
        }
    }
    return list;
}

// The area's map, unpacked again only when it changed. Reads through this frame's
// input: set `source.byte` to {} when done.
WideMap& current_map(const pce::DesktopFrameInput& input) {
    static WideMap map;
    auto source = map_in_memory([&](std::uint32_t at) { return input.peek(at).value_or(0); });
    std::vector<std::uint8_t> key;
    for (const auto number : {source.list, source.squares, source.blocks}) for (int i = 0; i < 4; ++i) key.push_back(std::uint8_t(number >> 8 * i));
    key.insert(key.end(), {std::uint8_t(source.width), std::uint8_t(source.height), source.outside, source.many_blocks});
    for (const auto& p : source.patches) key.insert(key.end(), {p.x, p.y, std::uint8_t(p.block), std::uint8_t(p.block >> 8)});
    for (int i = 0; i < 64; ++i) key.push_back(source.byte(source.list + std::uint32_t(i)));
    if (key != map.key) { map.squares.clear(); map.key = key; }
    map.source = source;
    return map;
}

// How many dots across: enough for 32:9.
unsigned wide_width(const pce::DesktopFrameInput& input) { const auto normal = input.guest.width; return input.camera_width(normal * 3 / 4, normal, normal * 14 / 5) & ~1u; }

struct Colour { std::uint8_t r, g, b; }; static_assert(sizeof(Colour) == 3);
Colour colour(std::uint16_t c) { const auto level = [](int v) { return std::uint8_t((v & 7) * 255 / 7); }; return {level(c >> 3), level(c >> 6), level(c)}; }

} // namespace

static bool sides_empty = false;                         // battles, menus, films: only the middle was drawn

bool pce::render_desktop_frame(const DesktopFrameInput& input, VideoFrame& output) {
    const auto& guest = input.guest; const auto* video = input.video_state();
    if (guest.width < 200 || guest.height < 200) return false;
    // On a television the picture was 4:3 however many dots it had across, so
    // the wide one gets as many more dots as it is wider.
    const unsigned width = wide_width(input);
    if (width <= guest.width) return false;
    const int left = int(width - guest.width) / 2, right = left + int(guest.width);
    output.display_aspect = double(width) / guest.width * 4 / 3;
    output.width = width; output.height = guest.height; output.rgb.assign(std::size_t(width) * guest.height * 3, 0);
    for (unsigned y = 0; y < guest.height; ++y) std::copy_n(guest.rgb.begin() + std::ptrdiff_t(y * guest.width * 3), guest.width * 3, output.rgb.begin() + std::ptrdiff_t((y * width + unsigned(left)) * 3));
    sides_empty = true; if (!video) return true;

    WideMap& map = current_map(input); const auto& source = map.source;
    const auto byte = [&](std::uint32_t at) { return input.peek(at).value_or(0); };
    const auto scene = on_the_map(input, *video, map);
    if (!scene) { map.source.byte = {}; return true; }
    sides_empty = false;

    const PortSpritePlane sprites = sample_port_sprites({.satb = video->satb, .vram = video->vram, .width = width, .height = guest.height, .x = -left, .y = 0, .mode = video->vdc_registers[9], .line_limit = 0, .wrap_x = true});
    const auto beside = figures_beside(input);
    const PortSpritePlane more_sprites = sample_port_sprites({.satb = beside, .vram = video->vram, .width = width, .height = guest.height, .x = -left, .y = 0, .mode = video->vdc_registers[9], .line_limit = 0, .wrap_x = true});
    const int base = byte(memory::work(0x2054)), base_high = byte(memory::work(0x2055));
    // Developer check (--port-setting check=1): draw the middle as well and count
    // the dots that differ from the original's. Windows and figures' own list aside, none should.
    const bool check = input.setting("check").value_or(0) != 0;
    const MapTile* tile = nullptr;
    static long long checked = 0, wrong = 0, frames = 0;
    for (int y = 0; y < int(guest.height); ++y) for (int x = 0; x < int(width); ++x) {
        if (x == left && !check) x = right;
        const int wx = scene->world_x + x - left, wy = scene->world_y + y;
        if (wx < 0 || wy < 0 || wx >= source.width * 128 || wy >= source.height * 128) { tile = nullptr; continue; }   // past the edge: black
        if (!tile || !(wx & 7) || x == 0 || x == right) tile = &map.at(wx >> 3, wy >> 3);
        const int low = tile->number + base, name = (low & 0xFF) | ((tile->look & 0xF1) + base_high + (low >> 8)) << 8;
        const auto pattern = std::size_t((name & 0x7FF) * 16 + (wy & 7)); const int bit = 7 - (wx & 7);
        const int planes = video->vram[pattern], more = video->vram[pattern + 8];
        const int dot = (planes >> bit & 1) | (planes >> (bit + 8) & 1) << 1 | (more >> bit & 1) << 2 | (more >> (bit + 8) & 1) << 3;
        const auto at = std::size_t(y) * width + std::size_t(x); const bool own = sprites.sprites[at] != 0;
        const auto sprite = own ? sprites.sprites[at] : more_sprites.sprites[at];
        const int index = sprite && ((own ? sprites : more_sprites).front[at] || !dot) ? sprite : dot ? (name >> 12) * 16 + dot : 0;
        const auto c = colour(video->palette[std::size_t(index)]);
        if (x >= left && x < right) {
            const auto* real = &guest.rgb[(std::size_t(y) * guest.width + std::size_t(x - left)) * 3];
            ++checked; wrong += real[0] != c.r || real[1] != c.g || real[2] != c.b;
            continue;
        }
        output.rgb[at * 3] = c.r; output.rgb[at * 3 + 1] = c.g; output.rgb[at * 3 + 2] = c.b;
    }
    if (check && ++frames % 100 == 0) std::fprintf(stderr, "wide picture: %lld frames, %lld dots, %lld differ\n", frames, checked, wrong), checked = wrong = 0;
    map.source.byte = {};
    return true;
}

// ---------------------------------------------------------------- pictures between two others

ed::BetweenPictures::Known ed::BetweenPictures::look(const pce::DesktopFrameInput& input) const {
    Known k; k.sequence = input.sequence; k.epoch = input.presentation_epoch; const auto* video = input.video_state();
    if (!video || input.guest.width < 200 || input.guest.height < 200 || input.peek(memory::work(0x2083)).value_or(1) & 1) return k;
    // The whole picture has to scroll as one.
    const int wide = 256 << std::min(video->vdc_registers[9] >> 4 & 3, 2), high = video->vdc_registers[9] & 0x40 ? 512 : 256; bool any = false;
    for (int y = 0; y < int(input.guest.height); ++y) if (video->line_displayed[std::size_t(y)]) {
        const int sx = video->line_scroll_x[std::size_t(y)] & (wide - 1), sy = (video->line_scroll_y[std::size_t(y)] - y) & (high - 1);
        if (!any) { k.scroll_x = sx; k.scroll_y = sy; any = true; } else if (sx != k.scroll_x || sy != k.scroll_y) return k;
    }
    if (!any) return k;
    WideMap& map = current_map(input);
    if (const auto scene = on_the_map(input, *video, map)) k.scene = Place{scene->world_x, scene->world_y};
    map.source.byte = {};
    if (k.scene && wide_width(input) > input.guest.width) k.beside = figures_beside(input);
    return k;
}

bool ed::BetweenPictures::prepare(const pce::DesktopFrameInput& before, const pce::DesktopFrameInput& now) {
    if (newest_.sequence == now.sequence && newest_.epoch == now.presentation_epoch) return can_;
    const auto began = std::chrono::steady_clock::now();
    const Known old = newest_.sequence == before.sequence && newest_.epoch == before.presentation_epoch ? newest_ : look(before);
    newest_ = look(now); can_ = false; ++counts.pairs;
    const auto done = [&] { counts.ns += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began).count(); return can_; };
    if (!old.scene || !newest_.scene || before.guest.width != now.guest.width || before.guest.height != now.guest.height) return done();
    const auto &was = *before.video_state(), &is = *now.video_state();
    if (was.vdc_registers[9] != is.vdc_registers[9]) return done();
    const int wide = 256 << std::min(is.vdc_registers[9] >> 4 & 3, 2), high = is.vdc_registers[9] & 0x40 ? 512 : 256;
    const Step moved{scroll_step(old.scroll_x, newest_.scroll_x, wide), scroll_step(old.scroll_y, newest_.scroll_y, high)};
    // The place on the map has to have changed by the same: otherwise this is another area or a cut.
    if (std::abs(moved.x) > longest_step || std::abs(moved.y) > longest_step || newest_.scene->x - old.scene->x != moved.x || newest_.scene->y - old.scene->y != moved.y) { ++counts.refused; return done(); }
    ground_ = {-moved.x, -moved.y};
    if (!(ground_ == Step{}) && now.peek(memory::work(0x3121)).value_or(1)) return done();      // a window that opens while the map still moves would move with it
    own_ = sprite_steps(was.satb, is.satb, ground_); more_ = sprite_steps(old.beside, newest_.beside, ground_);
    const auto still = [](const Step& s) { return s == Step{}; };
    if (still(ground_) && std::all_of(own_.begin(), own_.end(), still) && std::all_of(more_.begin(), more_.end(), still)) return done();
    ++counts.moving;
    static pce::VideoFrame check; draw(now, 1, 1, false, check);
    can_ = check.rgb == now.guest.rgb; counts.wrong += !can_;
    return done();
}

void ed::BetweenPictures::draw(const pce::DesktopFrameInput& now, double at, int scale, pce::VideoFrame& out) const { draw(now, at, scale, true, out); }

void ed::BetweenPictures::draw(const pce::DesktopFrameInput& now, double at, int scale, bool sides, pce::VideoFrame& out) const {
    const auto& guest = now.guest; const auto& video = *now.video_state();
    const int normal = int(guest.width), high = int(guest.height), wide = sides ? int(wide_width(now)) : normal, left = (wide - normal) / 2, k = scale;
    out.width = unsigned(wide * k); out.height = unsigned(high * k); out.pixel_scale = unsigned(k);
    out.display_aspect = wide > normal ? double(wide) / normal * 4 / 3 : guest.display_aspect; out.rgb.resize(std::size_t(wide * k) * std::size_t(high * k) * 3);
    const auto back = [&](int step) { return int(std::lround((1 - at) * step * k)); };      // how far something is behind its new place, in dots of `out`
    const int gx = back(ground_.x), gy = back(ground_.y);

    // The sprites, last first: the first in the list is on top.
    static std::vector<std::uint16_t> figures; figures.assign(std::size_t(wide * k) * std::size_t(high * k), 0);      // colour, and bit 15 in front of the map
    const bool two_bit = (video.vdc_registers[9] >> 2 & 3) == 1;
    const auto paint = [&](const std::array<std::uint16_t, 256>& list, const std::array<Step, sprites_in_list>& steps, bool only_beside) {
        constexpr int heights[] = {16, 32, 64, 64}, masks[] = {1023, 1021, 1017, 1017};
        for (int i = sprites_in_list - 1; i >= 0; --i) {
            const auto* s = &list[std::size_t(i) * 4]; const int look = s[3], tall = heights[look >> 12 & 3], broad = look & 0x100 ? 32 : 16;
            const int top = ((s[0] & 1023) - 64) * k - back(steps[std::size_t(i)].y); if (!s[0] || top + tall * k <= 0 || top >= high * k) continue;
            int pattern = s[2] >> 1 & masks[look >> 12 & 3]; if (broad == 32) pattern &= 1022;
            for (const int turn : {0, 1024}) {
                const int first = ((s[1] & 1023) - 32 - turn + left) * k - back(steps[std::size_t(i)].x); if (first + broad * k <= 0 || first >= wide * k) continue;
                for (int row = 0; row < tall; ++row) {
                    if (top + row * k + k <= 0 || top + row * k >= high * k) continue;
                    const int line = look & 0x8000 ? tall - 1 - row : row;
                    for (int half = 0; half < broad / 16; ++half) {
                        const int cell = look & 0x800 && broad == 32 ? 1 - half : half, word = (pattern + cell) * 64 + line / 16 * 128 + (line & 15) + (two_bit ? (s[2] & 1) * 32 : 0);
                        int planes[4] = {}; for (int p = 0; p < (two_bit ? 2 : 4); ++p) if (const int from = (word + p * 16) & 0xFFFF; from < 0x8000) planes[p] = video.vram[std::size_t(from)];
                        if (!(planes[0] | planes[1] | planes[2] | planes[3])) continue;
                        for (int dot = 0; dot < 16; ++dot) {
                            const int bit = look & 0x800 ? dot : 15 - dot, c = (planes[0] >> bit & 1) | (planes[1] >> bit & 1) << 1 | (planes[2] >> bit & 1) << 2 | (planes[3] >> bit & 1) << 3;
                            if (!c) continue;
                            const auto value = std::uint16_t((256 + (look & 15) * 16 + c) | (look & 0x80 ? 0x8000 : 0));
                            for (int dy = 0; dy < k; ++dy) for (int dx = 0; dx < k; ++dx) {
                                const int x = first + (half * 16 + dot) * k + dx, y = top + row * k + dy;
                                if (x < 0 || y < 0 || x >= wide * k || y >= high * k || (only_beside && x >= left * k && x < (left + normal) * k)) continue;
                                figures[std::size_t(y) * std::size_t(wide * k) + std::size_t(x)] = value;
                            }
                        }
                    }
                }
            }
        }
    };
    if (wide > normal) paint(newest_.beside, more_, true);
    paint(video.satb, own_, false);

    std::array<Colour, 512> colours; for (std::size_t i = 0; i < 512; ++i) colours[i] = colour(video.palette[i]);
    WideMap& map = current_map(now);
    const int base = now.peek(memory::work(0x2054)).value_or(0), base_high = now.peek(memory::work(0x2055)).value_or(0);
    const int across = 256 << std::min(video.vdc_registers[9] >> 4 & 3, 2), down = video.vdc_registers[9] & 0x40 ? 512 : 256;
    // One row of the map in the newer picture's dots, with a margin for what comes in at the edges.
    constexpr int margin = longest_step + 1; std::vector<std::int16_t> ground(std::size_t(wide + 2 * margin));
    const auto dots = [&](int name, int row, int bit) {
        const auto pattern = std::size_t((name & 0x7FF) * 16 + row); const int a = video.vram[pattern], b = video.vram[pattern + 8];
        const int dot = (a >> bit & 1) | (a >> (bit + 8) & 1) << 1 | (b >> bit & 1) << 2 | (b >> (bit + 8) & 1) << 3; return dot ? (name >> 12) * 16 + dot : 0;
    };
    const auto fill = [&](int y) {
        const int by = (newest_.scroll_y + y) & (down - 1);
        for (int i = 0; i < wide + 2 * margin; ++i) {
            const int x = i - margin - left;                         // of the original's picture
            // Outside the original's picture its memory may already hold something else.
            if (x < 0 || x >= normal || y < 0 || y >= high) {
                const int wx = newest_.scene->x + x, wy = newest_.scene->y + y;
                if (wx < 0 || wy < 0 || wx >= map.source.width * 128 || wy >= map.source.height * 128) { ground[std::size_t(i)] = -1; continue; }      // past the edge: black
                const auto& tile = map.at(wx >> 3, wy >> 3); const int low = tile.number + base;
                ground[std::size_t(i)] = std::int16_t(dots((low & 0xFF) | ((tile.look & 0xF1) + base_high + (low >> 8)) << 8, wy & 7, 7 - (wx & 7)));
            } else {
                const int bx = (newest_.scroll_x + x) & (across - 1);
                ground[std::size_t(i)] = std::int16_t(dots(video.vram[std::size_t((by >> 3) * (across >> 3) + (bx >> 3)) & 0x7FFF], by & 7, 7 - (bx & 7)));
            }
        }
    };
    const auto floor_div = [](int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); };
    std::vector<std::uint16_t> from(out.width); for (int X = 0; X < wide * k; ++X) from[std::size_t(X)] = std::uint16_t(floor_div(X + gx, k) + margin);
    std::vector<Colour> row(out.width); int row_of = -1000;          // without the sprites; the same for `k` rows
    for (int Y = 0; Y < high * k; ++Y) {
        auto* to = &out.rgb[std::size_t(Y) * out.width * 3]; const auto* sprites = &figures[std::size_t(Y) * out.width];
        if (const int y = floor_div(Y + gy, k); y != row_of) {
            fill(row_of = y); for (std::size_t X = 0; X < row.size(); ++X) { const int c = ground[from[X]]; row[X] = c < 0 ? Colour{0, 0, 0} : colours[std::size_t(c)]; }
        }
        std::memcpy(to, row.data(), row.size() * 3);
        for (std::size_t X = 0; X < row.size(); ++X) if (const int figure = sprites[X]) if (figure & 0x8000 || !ground[from[X]]) std::memcpy(to + X * 3, &colours[std::size_t(figure & 0x1FF)], 3);
        if (!video.line_displayed[std::size_t(Y / k)]) for (int x = 0; x < normal * k; ++x) std::memcpy(to + (left * k + x) * 3, &guest.rgb[(std::size_t(Y / k) * guest.width + std::size_t(x / k)) * 3], 3);      // the border stays
    }
    map.source.byte = {};
}

// The collision view: what the walking rules see. Red: walls, with a line where
// they begin. Green: the leader. Blue: everybody and everything else that stands
// in the way. Places are counted in tiles of 8 dots, so a box jumps to the next
// tile when its owner sets off, and the figure follows.
void ed::draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame) {
    const auto* video = input.video_state(); if (!video || input.guest.width < 200 || input.guest.height < 200 || frame.height != input.guest.height) return;
    WideMap& map = current_map(input);
    if (const auto scene = on_the_map(input, *video, map)) {
        const auto work = [&](int at) { return int(input.peek(memory::work(std::uint32_t(at))).value_or(0)); };
        const int left = (int(frame.width) - int(input.guest.width)) / 2, wall_bit = work(0x206E), wide = map.source.width * 128, high = map.source.height * 128;
        // Windows cover the map: there the picture shows other tiles than the map has.
        const int across = 256 << std::min(video->vdc_registers[9] >> 4 & 3, 2), down = video->vdc_registers[9] & 0x40 ? 512 : 256, base = work(0x2054), base_high = work(0x2055);
        const auto covered = [&](int x, int y) {
            if (x < left || x >= left + int(input.guest.width) || !video->line_displayed[std::size_t(y)]) return false;
            const int bx = ((video->line_scroll_x[std::size_t(y)] + x - left) & (across - 1)) >> 3, by = (video->line_scroll_y[std::size_t(y)] & (down - 1)) >> 3;
            const auto& tile = map.at((scene->world_x + x - left) >> 3, (scene->world_y + y) >> 3); const int low = tile.number + base;
            return video->vram[std::size_t((by * (across >> 3) + bx) & 0x7FFF)] != std::uint16_t((low & 0xFF) | ((tile.look & 0xF1) + base_high + (low >> 8)) << 8);
        };
        const auto tint = [&](int x, int y, Colour c, int percent) {
            if (x < 0 || y < 0 || x >= int(frame.width) || y >= int(frame.height) || covered(x, y)) return;
            auto* dot = &frame.rgb[(std::size_t(y) * frame.width + std::size_t(x)) * 3]; const std::uint8_t to[3] = {c.r, c.g, c.b};
            for (int i = 0; i < 3; ++i) dot[i] = std::uint8_t((dot[i] * (100 - percent) + to[i] * percent) / 100);
        };
        const auto wall = [&](int tx, int ty) { return tx < 0 || ty < 0 || tx * 8 >= wide || ty * 8 >= high || map.at(tx, ty).look & wall_bit; };
        for (int y = 0; y < int(frame.height); ++y) for (int x = 0; x < int(frame.width); ++x) {
            const int wx = scene->world_x + x - left, wy = scene->world_y + y;
            if (wx < 0 || wy < 0 || wx >= wide || wy >= high || !wall(wx >> 3, wy >> 3)) continue;
            const int ix = wx & 7, iy = wy & 7;
            const bool edge = (ix == 0 && !wall((wx >> 3) - 1, wy >> 3)) || (ix == 7 && !wall((wx >> 3) + 1, wy >> 3)) || (iy == 0 && !wall(wx >> 3, (wy >> 3) - 1)) || (iy == 7 && !wall(wx >> 3, (wy >> 3) + 1));
            tint(x, y, {255, 32, 32}, edge ? 90 : 35);
        }
        const int leader_x = work(0x2068) | work(0x2069) << 8, leader_y = work(0x206A) | work(0x206B) << 8;
        for (int i = std::min(work(0x2FE8), 38) - 1; i >= 0; --i) {
            const int who = input.peek(memory::stats(0xE300) + std::uint32_t(i)).value_or(0xFF); if (who >= 38) continue;
            const int tx = std::int16_t(work(0x2752 + who) | work(0x2778 + who) << 8), ty = std::int16_t(work(0x279E + who) | work(0x27C4 + who) << 8), w = work(0x27EA + who) * 8, h = work(0x2810 + who) * 8;
            if (w > 128 || h > 128) continue;
            const Colour c = tx == leader_x && ty == leader_y ? Colour{32, 255, 64} : Colour{64, 128, 255};
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
                tint(tx * 8 - scene->world_x + left + x, ty * 8 - scene->world_y + y, c, !x || !y || x == w - 1 || y == h - 1 ? 90 : 40);
        }
    }
    map.source.byte = {};
}

// The black sides get the picture's own colours, blurred, darker and slow to change.
void ed::fill_sides(pce::VideoFrame& frame, unsigned guest_width) {
    constexpr int across = 16, down = 12; static std::array<int, across * down * 3> glow{};
    const int width = int(frame.width), height = int(frame.height), middle = int(guest_width), left = (width - middle) / 2;
    if (!sides_empty || left < 4 || height < down) { glow = {}; return; }
    for (int gy = 0; gy < down; ++gy) for (int gx = 0; gx < across; ++gx) {
        const int x0 = left + gx * middle / across, x1 = left + (gx + 1) * middle / across, y0 = gy * height / down, y1 = (gy + 1) * height / down;
        int sum[3]{}, count = 0;
        for (int y = y0; y < y1; y += 2) for (int x = x0; x < x1; x += 2, ++count) for (int c = 0; c < 3; ++c) sum[c] += frame.rgb[std::size_t(y * width + x) * 3 + std::size_t(c)];
        for (int c = 0; c < 3; ++c) { auto& g = glow[std::size_t((gy * across + gx) * 3 + c)]; g += (sum[c] * 256 / std::max(count, 1) - g) / 8; }
    }
    // The whole blurred picture is stretched behind the real one.
    for (int y = 0; y < height; ++y) {
        const int fy = std::clamp((y * 2 + 1) * down * 128 / height - 128, 0, (down - 1) * 256), gy = std::min(fy >> 8, down - 2), wy = fy - gy * 256;
        for (int x = 0; x < width; ++x) {
            if (x == left) x = left + middle;
            if (x >= width) break;
            const int fx = std::clamp((x * 2 + 1) * across * 128 / width - 128, 0, (across - 1) * 256), gx = std::min(fx >> 8, across - 2), wx = fx - gx * 256;
            const int from_picture = x < left ? left - x : x - left - middle + 1, light = 190 - 90 * from_picture / left;       // of 256
            for (int c = 0; c < 3; ++c) {
                const auto at = [&](int px, int py) { return glow[std::size_t((py * across + px) * 3 + c)]; };
                const long top = long(at(gx, gy)) * (256 - wx) + long(at(gx + 1, gy)) * wx, bottom = long(at(gx, gy + 1)) * (256 - wx) + long(at(gx + 1, gy + 1)) * wx;
                frame.rgb[std::size_t(y * width + x) * 3 + std::size_t(c)] = std::uint8_t(((top >> 8) * (256 - wy) + (bottom >> 8) * wy) / 256 * light / 256 / 256);
            }
        }
    }
}

void ed::draw_area_map(const pce::Bus& bus, const std::array<std::uint16_t, 512>& palette, const AreaMapView& view, std::vector<std::uint8_t>& rgb) {
    WideMap map; map.source = map_in_memory([&](std::uint32_t at) { return bus.peek(at).value_or(0); });
    const auto& video = *bus.vdc.vram; const auto work = [&](int at) { return int(bus.peek(memory::work(std::uint32_t(at))).value_or(0)); };
    const int base = work(0x2054), base_high = work(0x2055), wide = map.source.width * 128, high = map.source.height * 128;
    std::array<Colour, 256> colours; for (std::size_t i = 0; i < 256; ++i) colours[i] = colour(palette[i & 15 ? i : 0]);
    // The average of a few dots when the map is made smaller, the nearest one otherwise.
    const int samples = std::clamp(int(view.scale + 0.99), 1, 3); int tx = -1, ty = -1; const MapTile* tile = nullptr; bool shown = false;
    for (int y = 0; y < view.height; ++y) for (int x = 0; x < view.width; ++x) {
        int sum[3] = {};
        for (int k = 0; k < samples * samples; ++k) {
            const int wx = int(std::floor(view.left + (x + (k % samples + 0.5) / samples) * view.scale)), wy = int(std::floor(view.top + (y + (k / samples + 0.5) / samples) * view.scale));
            if (wx < 0 || wy < 0 || wx >= wide || wy >= high) continue;
            if (wx >> 3 != tx || wy >> 3 != ty) { tx = wx >> 3; ty = wy >> 3; shown = !view.seen || view.seen(tx, ty); if (shown) tile = &map.at(tx, ty); }
            if (!shown) { for (const int i : {0, 1}) sum[i] += 14; sum[2] += 24; continue; }
            const int low = tile->number + base, name = (low & 0xFF) | ((tile->look & 0xF1) + base_high + (low >> 8)) << 8;
            const auto pattern = std::size_t((name & 0x7FF) * 16 + (wy & 7)); const int bit = 7 - (wx & 7), planes = video[pattern], more = video[pattern + 8];
            const auto& c = colours[std::size_t((name >> 8 & 0xF0) | (planes >> bit & 1) | (planes >> (bit + 8) & 1) << 1 | (more >> bit & 1) << 2 | (more >> (bit + 8) & 1) << 3)];
            sum[0] += c.r; sum[1] += c.g; sum[2] += c.b;
        }
        for (int i = 0; i < 3; ++i) rgb[std::size_t((y * view.width + x) * 3 + i)] = std::uint8_t(sum[i] / (samples * samples));
    }
}

void ed::draw_explanation(pce::VideoFrame& frame, unsigned guest_width, const Explanation& text, bool letters) {
    if (text.lines.empty() || frame.height < 200 || frame.width < guest_width) return;
    constexpr int line_height = 9;
    const int width = int(frame.width), left = (width - int(guest_width)) / 2, high = int(text.lines.size()) * line_height + 3, top = int(frame.height) - high;
    const auto dot = [&](int x, int y, Colour c) { if (x < 0 || x >= int(guest_width) || y < 0 || y >= int(frame.height)) return; auto* to = &frame.rgb[std::size_t(y * width + left + x) * 3]; to[0] = c.r; to[1] = c.g; to[2] = c.b; };
    for (int y = 0; y < high; ++y) for (int x = 0; x < int(guest_width); ++x) dot(x, top + y, y ? Colour{0, 0, 73} : Colour{182, 182, 219});
    for (std::size_t n = 0; letters && n < text.lines.size(); ++n) {
        int x = 4; bool name = text.lines[n].find("):") != std::string::npos;       // a spell's name comes first
        for (std::size_t i = 0; i < text.lines[n].size();) {
            const auto c = translation::next_letter(text.lines[n], i); const auto letter = text.letter(c);
            for (int y = 0; y < 10; ++y) for (int bit = 0; bit < letter.width; ++bit) if (letter.rows[std::size_t(y)] & 0x80 >> bit) dot(x + bit, top + 2 + int(n) * line_height + y, name ? Colour{255, 219, 73} : Colour{255, 255, 255});
            x += letter.width; if (c == ':') name = false;
        }
    }
}

// Hit points under every enemy in a fight, as bars, numbers or both.
void ed::draw_enemy_hp(const pce::DesktopFrameInput& input, pce::VideoFrame& frame, unsigned how) {
    const auto work = [&](int at) { return int(input.peek(memory::work(std::uint32_t(at))).value_or(0)); };
    const auto of = [&](int column, int who) { return int(input.peek(memory::stats(std::uint32_t(column + who))).value_or(0)); };
    if (!how || !(work(0x2083) & 1) || (work(0x20F3) & 0xC0) != 0xC0 || input.guest.height < 200 || frame.height != input.guest.height) return;      // no fight, or not to be seen
    const int left = (int(frame.width) - int(input.guest.width)) / 2;
    // Windows over the field: the two lowest are the party's panels and the messages.
    struct Box { int x0, y0, x1, y1; }; std::vector<Box> windows; const int open = work(0x3121); if (open < 2 || open > 7) return;
    for (int i = 2; i < open; ++i) {
        const auto part = [&](int k) { return i == open - 1 ? work(0x2077 + k) : int(input.peek(memory::in_code(0x6C, std::uint32_t(0x77C2 + 8 * k + i))).value_or(0)); };
        windows.push_back({part(0) * 8, part(1) * 8, (part(0) + part(2)) * 8, (part(1) + part(3)) * 8});
    }
    const auto dot = [&](int x, int y, Colour c) {
        if (x < 0 || y < 0 || x >= int(input.guest.width) || y >= int(frame.height)) return;
        auto* to = &frame.rgb[(std::size_t(y) * frame.width + std::size_t(x + left)) * 3]; to[0] = c.r; to[1] = c.g; to[2] = c.b;
    };
    constexpr Colour black{0, 0, 0}, white{255, 255, 255}, empty{72, 24, 24};
    for (int who = party_slots; who < combatant_count; ++who) {
        const int type = of(0xE80A, who), task = of(0xEB4A, who); if (!type || type == 0x7F || of(0xE95C, who) & 0x80 || task >= 38) continue;       // nobody, a trap, defeated
        const int figure = work(0x298C + task); if (figure >= 0x20 || work(0x2CC1 + figure) & 0x10) continue;
        const int now = of(0xE87F, who) | of(0xE88C, who) << 8, most = std::max(of(0xEABB, who) | of(0xEAC8, who) << 8, 1); if (!now) continue;
        const int wide = std::max(of(0xE983, who) * 8, 16), x = std::int16_t(work(0x2D01 + figure) | work(0x2D21 + figure) << 8), y = std::int16_t(work(0x2D41 + figure) | work(0x2D61 + figure) << 8) + of(0xE990, who) * 8;
        const Box mine{x, y, x + wide, y + 9};
        if (std::any_of(windows.begin(), windows.end(), [&](const Box& w) { return mine.x0 < w.x1 && w.x0 < mine.x1 && mine.y0 < w.y1 && w.y0 < mine.y1; })) continue;
        int line = y;
        if (how & 1) {
            const int full = std::clamp(now * (wide - 2) / most, 1, wide - 2); const Colour c = now * 2 > most ? Colour{48, 224, 72} : now * 4 > most ? Colour{248, 208, 40} : Colour{248, 64, 48};
            for (int dy = 0; dy < 4; ++dy) for (int dx = 0; dx < wide; ++dx) dot(x + dx, line + dy, !dy || dy == 3 || !dx || dx == wide - 1 ? black : dx <= full ? c : empty);
            line += 3;
        }
        if (how & 2) {
            const std::string text = std::to_string(now); const int start = x + (wide - int(text.size()) * 4 + 1) / 2;
            for (int pass = 0; pass < 2; ++pass) for (std::size_t i = 0; i < text.size(); ++i) for (int k = 0; k < 15; ++k) if (small_digits[text[i] - '0'] >> (14 - k) & 1) {
                const int px = start + int(i) * 4 + k % 3, py = line + 1 + k / 3;
                if (pass) dot(px, py, white); else for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) dot(px + dx, py + dy, black);
            }
        }
    }
}
