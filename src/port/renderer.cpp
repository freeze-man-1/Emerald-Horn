// The wide picture. The middle is the original's own frame, untouched. The sides
// come from the map in memory, with the tiles, colours and sprites of that
// frame. Outside the map (battles, menus, films) the sides stay black.
#include "map_memory.hpp"
#include "renderer.hpp"
#include "pce/desktop_view.hpp"
#include "pce/port_render.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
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
            if ((x > (flags & 1 ? 0 : 16) && x < 0x120) || x < -200 || x > 700 || y < 0 || y > 0x130) continue;   // the original drew it, or too far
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

struct Colour { std::uint8_t r, g, b; };
Colour colour(std::uint16_t c) { const auto level = [](int v) { return std::uint8_t((v & 7) * 255 / 7); }; return {level(c >> 3), level(c >> 6), level(c)}; }

} // namespace

bool pce::render_desktop_frame(const DesktopFrameInput& input, VideoFrame& output) {
    const auto& guest = input.guest; const auto* video = input.video_state();
    if (guest.width < 200 || guest.height < 200) return false;
    // On a television the picture was 4:3 however many dots it had across, so
    // the wide one gets as many more dots as it is wider.
    const unsigned width = input.camera_width(guest.width * 3 / 4, guest.width, guest.width * 5 / 2) & ~1u;
    if (width <= guest.width) return false;
    const int left = int(width - guest.width) / 2, right = left + int(guest.width);
    output.display_aspect = double(width) / guest.width * 4 / 3;
    output.width = width; output.height = guest.height; output.rgb.assign(std::size_t(width) * guest.height * 3, 0);
    for (unsigned y = 0; y < guest.height; ++y) std::copy_n(guest.rgb.begin() + std::ptrdiff_t(y * guest.width * 3), guest.width * 3, output.rgb.begin() + std::ptrdiff_t((y * width + unsigned(left)) * 3));
    if (!video) return true;

    WideMap& map = current_map(input); const auto& source = map.source;
    const auto byte = [&](std::uint32_t at) { return input.peek(at).value_or(0); };
    const auto scene = on_the_map(input, *video, map);
    if (!scene) { map.source.byte = {}; return true; }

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
