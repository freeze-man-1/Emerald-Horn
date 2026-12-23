// Compares the C++ map unpacker with the squares the original has unpacked in
// a memory snapshot taken while walking about.
#include "../src/port/map_memory.hpp"
#include <cstdio>
#include <fstream>
#include <vector>
using namespace ed;
int main(int argc, char** argv) {
    long squares = 0, wrong = 0;
    for (int file = 1; file < argc; ++file) {
        std::vector<std::uint8_t> ram(0x200000); std::ifstream f(argv[file], std::ios::binary); if (!f.read(reinterpret_cast<char*>(ram.data()), 0x200000)) { std::puts("cannot read snapshot"); return 2; }
        const auto map = map_in_memory([&](std::uint32_t at) { return ram[at & 0x1FFFFF]; });
        const auto bank = std::uint32_t(ram[memory::work(0x2042)]) << 13; int here = 0, bad = 0;
        for (int slot = 0; slot < 16; ++slot) {
            const int x = ram[memory::in_code(0x69, 0x620B + slot)], y = ram[memory::in_code(0x69, 0x621B + slot)];
            if (x & 0x80 || x == 0x7F) continue;                                  // not unpacked yet
            const auto tiles = unpack_square(map, x, y); int differ = 0;
            const auto start = ram[memory::in_code(0x68, 0x4E6E + slot)] | ram[memory::in_code(0x68, 0x4E7E + slot)] << 8;
            for (int i = 0; i < 256; ++i) {
                const auto at = std::uint32_t(start + i / 16 * 64 + i % 16);
                if (ram[bank | (at & 0x0FFF)] != tiles[i].number || ram[bank | (at & 0x0FFF) | 0x1000] != tiles[i].look) ++differ;
            }
            ++here; if (differ) { ++bad; if (bad < 4) std::printf("  %s square %d,%d: %d tiles differ\n", argv[file], x, y, differ); }
        }
        std::printf("%s: map of %d x %d squares, %d compared, %d wrong\n", argv[file], map.width, map.height, here, bad); squares += here; wrong += bad;
    }
    std::printf("%ld squares, %ld wrong\n", squares, wrong);
    return wrong != 0 || !squares;
}
