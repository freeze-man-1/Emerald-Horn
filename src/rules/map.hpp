// The maps. A map is made of squares of 16 x 16 tiles; a square of 8 x 8 blocks;
// a block of 2 x 2 tiles. The original only unpacks the 16 squares around the
// camera. Here any square can be had, which is what a wider view needs.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ed {

struct MapTile { std::uint8_t number = 0, look = 0; bool operator==(const MapTile&) const = default; };   // look: palette, bit 3 = wall, bit 0 = number's ninth bit
using MapSquare = std::array<MapTile, 256>;

// A block replaced by the story, such as an opened chest. Places are in blocks.
struct MapPatch { std::uint8_t x, y; std::uint16_t block; bool operator==(const MapPatch&) const = default; };

struct MapSource {
    std::function<std::uint8_t(std::uint32_t)> byte;     // the game's memory
    std::uint32_t list = 0;                              // two bytes per square
    std::uint32_t squares = 0;                           // where their packed blocks start
    std::uint32_t blocks = 0;                            // eight bytes per block
    int width = 0, height = 0;                           // in squares
    std::uint8_t outside = 0;                            // the block beyond the edge
    bool many_blocks = false;                            // more than 256: a ninth bit each
    std::vector<MapPatch> patches;
};

MapSquare unpack_square(const MapSource&, int x, int y);

} // namespace ed
