#include "disc_art.hpp"
#include "../port/party_memory.hpp"
#include "../port/story_memory.hpp"
#include "../rules/backup_memory.hpp"
#include "../rules/picture.hpp"
#include "../rules/save_file.hpp"
#include "../rules/stage_directions.hpp"
#include <algorithm>
#include <fstream>

namespace ed::window {
namespace {

// Where things are in the data track of the English version.
inline constexpr long marble_map = 0x9C2A6A, marble_colours = 0x9EF25D, marble_tiles = 0x9CC000, logo_map = 0x5F2D5, logo_colours = 0x5F315, logo_tiles = 0x5F5F5;

// The program that runs the game, with its tables: banks 68 to 73.
inline constexpr long program = 0x41000; inline constexpr std::uint32_t first_bank = 0x68, banks = 12;

std::vector<std::uint8_t> bytes(std::ifstream& in, long at, std::size_t count) {
    std::vector<std::uint8_t> b(count); in.clear(); in.seekg(at); if (!in.read(reinterpret_cast<char*>(b.data()), std::streamsize(count))) b.clear(); return b;
}
std::vector<std::uint8_t> unpacked(const std::vector<std::uint8_t>& from, std::size_t count) {
    std::size_t at = 0; PictureReader reader([&] { return at < from.size() ? from[at++] : std::uint8_t(0); });
    std::vector<std::uint8_t> out(count); for (auto& b : out) b = reader.next(); return out;
}
int word(const std::vector<std::uint8_t>& b, std::size_t at) { return b[at] | b[at + 1] << 8; }

std::string file_name(int number) { std::string name(2, '\0'); return name + "EMEDORA.0" + (number < 10 ? char('0' + number) : 'Z'); }

using Colours = std::array<std::uint16_t, 16>;
// `cell(x, y)`: which tile; colour 0 stays see-through if wanted.
template <class Cell> Picture put_together(const std::vector<std::uint8_t>& tiles, int across, int down, const Colours& colours, bool see_through, Cell cell) {
    Picture p{across * 8, down * 8, {}}; p.rgba.assign(std::size_t(p.width * p.height * 4), 0);
    for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) {
        const int tile = cell(x / 8, y / 8); if (tile < 0 || std::size_t(tile + 1) * 32 > tiles.size()) continue;
        const auto* row = &tiles[std::size_t(tile * 32 + y % 8 * 2)]; int dot = 0; for (int plane = 0; plane < 4; ++plane) dot |= (row[plane / 2 * 16 + plane % 2] >> (7 - x % 8) & 1) << plane;
        if (!dot && see_through) continue;
        const auto c = screen::rgb(colours[std::size_t(dot)]); auto* to = &p.rgba[std::size_t((y * p.width + x) * 4)]; to[0] = c.r; to[1] = c.g; to[2] = c.b; to[3] = 255;
    }
    return p;
}

} // namespace

Art read_art(const std::filesystem::path& data_track) {
    Art art; std::ifstream in(data_track, std::ios::binary); if (!in) return art;
    if (const auto map = bytes(in, marble_map, 32 * 32 * 2), packed = bytes(in, marble_tiles, 0x6400), colours = bytes(in, marble_colours, 32); !map.empty() && !packed.empty() && !colours.empty()) {
        Colours c; for (std::size_t i = 0; i < 16; ++i) c[i] = std::uint16_t(word(colours, i * 2));
        const auto tiles = unpacked(packed, 0x8000); const int first = 0x200;
        art.title = put_together(tiles, 32, 32, c, false, [&](int x, int y) { return (word(map, std::size_t(y * 32 + x) * 2) & 0xFFF) - first; });
        // The same marble without the lettering: the lower part, which has none, laid out again and again, every other time turned round.
        constexpr int clean = 196, high = 60; art.marble = art.title;
        for (int y = 0; y < clean; ++y) for (int x = 0; x < 256; ++x) { const int part = (255 - y) / high;
            const int from_y = part % 2 ? clean + (255 - y) % high : 255 - (255 - y) % high, from_x = part & 2 ? 255 - x : (x + part * 64) % 256;
            std::copy_n(&art.title.rgba[std::size_t((from_y * 256 + from_x) * 4)], 4, &art.marble.rgba[std::size_t((y * 256 + x) * 4)]); }
    }
    if (const auto packed_map = bytes(in, logo_map, 0x100), packed = bytes(in, logo_tiles, 0xA00), colours = bytes(in, logo_colours, 18); !packed_map.empty() && !packed.empty() && !colours.empty()) {
        std::size_t at = 0; Colours c; for (int half = 0; half < 2; ++half) { const auto eight = read_colours([&] { return colours[at++]; }); std::copy(eight.begin(), eight.end(), c.begin() + half * 8); }
        const auto steps = unpacked(packed_map, 10 * 7 * 2), tiles = unpacked(packed, 0x8E0); std::vector<int> cells; int tile = 0;
        for (std::size_t i = 0; i < 70; ++i) cells.push_back((tile = (tile + word(steps, i * 2)) & 0xFFFF) & 0xFFF);
        // Its frame is drawn anew, and what surrounds the lettering stays see-through.
        auto whole = put_together(tiles, 10, 7, c, false, [&](int x, int y) { return cells[std::size_t(y * 10 + x)]; });
        const int left = 1, right = 78, bottom = 55; art.logo = {right - left, bottom, {}}; const std::array<std::uint8_t, 4> ground{whole.rgba[4 * 81], whole.rgba[4 * 81 + 1], whole.rgba[4 * 81 + 2], 255};
        for (int y = 0; y < bottom; ++y) for (int x = left; x < right; ++x) { const auto* dot = &whole.rgba[std::size_t((y * whole.width + x) * 4)]; const bool same = std::equal(ground.begin(), ground.end(), dot);
            for (int c = 0; c < 4; ++c) art.logo.rgba.push_back(c == 3 && same ? 0 : dot[c]); }
    }
    return art;
}

std::optional<SavedParty> newest_save(const std::filesystem::path& data_track, const std::filesystem::path& backup_memory) {
    BackupMemory::Bytes raw{}; std::ifstream saves(backup_memory, std::ios::binary);
    if (!saves.read(reinterpret_cast<char*>(raw.data()), std::streamsize(raw.size()))) return std::nullopt;
    const BackupMemory memory(raw); if (!memory.formatted()) return std::nullopt;
    std::optional<SaveGame> game; SavedParty found;
    int last = -1; if (const auto options = memory.find(file_name(35)); options && options->intact && options->length) last = memory.contents(*options)[0];
    for (int i = 0; i < 5; ++i) if (const auto file = memory.find(file_name(i + 1)); file && file->intact && file->length >= save_size) {
        auto one = unpack_save(memory.contents(*file).first<save_size>()); if (!one) continue;
        ++found.files; if (!game || i == last || (found.file - 1 != last && one->minutes > game->minutes)) { game = one; found.file = i + 1; }
    }
    if (!game) return std::nullopt;
    found.minutes = game->minutes;
    std::ifstream in(data_track, std::ios::binary); const auto code = bytes(in, program, banks * 0x2000); if (code.empty()) return found;
    std::vector<std::uint8_t> ram(0x100 * 0x2000); std::copy(code.begin(), code.end(), ram.begin() + first_bank * 0x2000);
    const auto listed = [&](std::uint32_t list, int number) { return story::listed_name(ram, list, number); };
    const auto tables = memory::read_tables(ram); const int place = game->place_name;
    found.place = place >= 0xFD ? listed(0x6595, place - 0xFD) : listed(0x6BCF, place < 0x52 ? place : 0);
    const auto level = [&](int slot) {                               // see PartyRules::exp_for_next
        std::uint32_t need = 20; int now = 1;
        while (now < top_level && game->exp[std::size_t(slot)] >= need) { ++now; need += tables.exp_steps[std::size_t(std::min(now - 2, curve_length - 1))] + (slot ? unsigned(5 * now) : 0u); }
        return now; };
    for (const int slot : game->order) if (slot < party_slots) if (const int record = game->roster[std::size_t(slot)] & 0x1F; record && record <= record_count && !(game->roster[std::size_t(slot)] & roster_sitting_out)) {
        const auto& r = tables.records[std::size_t(record - 1)]; SavedParty::Member m; m.name = listed(0x6AF6, r.type < 16 ? r.type : 0); m.hp = game->hp[std::size_t(slot)];
        if (slot < 2) { m.level = level(slot); m.max_hp = game->max_hp[std::size_t(slot)]; } else m.max_hp = r.max_hp;
        found.members.push_back(std::move(m));
    }
    return found;
}

} // namespace ed::window
