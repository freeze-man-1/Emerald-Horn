#include "map.hpp"

namespace ed {
namespace {

// Bits come from bytes in between the data, highest first.
struct Packed {
    const MapSource& map; std::uint32_t at; std::uint8_t bits = 0; int left = 0;
    std::array<std::uint8_t, 64> window{}; int here = 0x37, from = 0, copying = 0;

    std::uint8_t byte() { return map.byte(at++); }
    bool bit() {
        if (!left) { bits = byte(); left = 8; }
        const bool b = bits & 0x80; bits = std::uint8_t(bits << 1); --left; return b;
    }
    std::uint8_t next() {                                // 1 = a plain byte; 0 = copy 2 to 9 from the last 64
        std::uint8_t value;
        if (!copying && bit()) value = byte();
        else {
            if (!copying) { const bool high = bit(); const auto b = byte(); from = high << 5 | b >> 3; copying = (b & 7) + 2; }
            value = window[from]; from = (from + 1) & 63; --copying;
        }
        window[here] = value; here = (here + 1) & 63;
        return value;
    }
};

} // namespace

MapSquare unpack_square(const MapSource& map, int x, int y) {
    std::array<std::uint16_t, 64> blocks;
    if (x < 0 || y < 0 || x >= map.width || y >= map.height) blocks.fill(std::uint16_t(0x100 | map.outside));
    else {
        const auto entry = map.list + 2 * std::uint32_t(y * map.width + x);
        const int low = map.byte(entry), high = map.byte(entry + 1);
        if (high >= 0xFE) blocks.fill(std::uint16_t((high & 1) << 8 | low));                 // all the same
        else {
            Packed in{map, map.squares + std::uint32_t(high << 8 | low)};
            const bool columns = in.bit();
            for (int i = 0; i < 64; ++i) blocks[columns ? (i & 7) * 8 + (i >> 3) : i] = in.next();
            if (map.many_blocks) { in.left = 0; for (auto& b : blocks) b |= std::uint16_t(in.bit() << 8); }
        }
    }
    // The first patch in the list wins.
    for (auto p = map.patches.rbegin(); p != map.patches.rend(); ++p)
        if (p->x >> 3 == x && p->y >> 3 == y) blocks[(p->y & 7) * 8 + (p->x & 7)] = p->block;
    MapSquare tiles;
    for (int i = 0; i < 64; ++i) {
        const auto from = map.blocks + blocks[i] * 8u; const int column = i % 8 * 2, row = i / 8 * 2;
        for (int t = 0; t < 4; ++t) tiles[(row + t / 2) * 16 + column + t % 2] = {map.byte(from + t * 2), map.byte(from + t * 2 + 1)};
    }
    return tiles;
}

} // namespace ed
