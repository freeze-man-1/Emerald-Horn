// The area's map around the picture, read from the memory that a picture was made
// from. For the wide picture and for the layers of the fine one.
#pragma once
#include "map_memory.hpp"
#include "pce/desktop_view.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <vector>

namespace ed::wide {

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
inline std::optional<Scene> on_the_map(const pce::DesktopFrameInput& input, const pce::FrameVideoState& video, WideMap& map) {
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
inline std::array<std::uint16_t, 256> figures_beside(const pce::DesktopFrameInput& input) {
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
inline WideMap& current_map(const pce::DesktopFrameInput& input) {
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
inline unsigned wide_width(const pce::DesktopFrameInput& input) { const auto normal = input.guest.width; return input.camera_width(normal * 3 / 4, normal, normal * 14 / 5) & ~1u; }

struct Colour { std::uint8_t r, g, b; }; static_assert(sizeof(Colour) == 3);
inline Colour colour(std::uint16_t c) { const auto level = [](int v) { return std::uint8_t((v & 7) * 255 / 7); }; return {level(c >> 3), level(c >> 6), level(c)}; }

} // namespace ed::wide
