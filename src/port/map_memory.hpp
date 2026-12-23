// Finds the current map in the original's memory.
#pragma once
#include "../rules/map.hpp"
#include "battle_memory.hpp"

namespace ed {

inline MapSource map_in_memory(std::function<std::uint8_t(std::uint32_t)> byte) {
    MapSource map; map.byte = std::move(byte);
    const auto work = [&](int at) { return map.byte(memory::work(std::uint32_t(at))); };
    map.width = work(0x2F4F); map.height = work(0x2F50); map.outside = work(0x2F59); map.many_blocks = work(0x2053) & 0x80;
    // Each area's tables are written into the unpacking code itself.
    const auto code = [&](int at) { return map.byte(memory::in_code(0x69, std::uint32_t(at))); };
    map.list = (std::uint32_t(code(0x6636)) << 13) + (code(0x662C) | code(0x6632) << 8) - 0x8000 + 2;
    map.blocks = (std::uint32_t(code(0x64EA)) << 13) + (code(0x650C) | code(0x6512) << 8) - 0x8000;
    map.squares = (std::uint32_t(work(0x205B)) << 13) + (work(0x2059) | work(0x205A) << 8) - 0x8000;
    for (int i = 0; i < std::min<int>(work(0x205D), 32); ++i) map.patches.push_back({work(0x2F5D + i), work(0x2F7D + i), std::uint16_t(work(0x2F9D + i) | (work(0x2FBD + i) & 1) << 8)});
    return map;
}

} // namespace ed
