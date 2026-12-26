// Connects the save file and the menu cursor to the original's memory.
#pragma once
#include "../rules/menu.hpp"
#include "../rules/save_file.hpp"
#include "rewritten_routines.hpp"

namespace ed {

// Since the program started, from the title or from the list, for "The story so far".
namespace saves { inline unsigned games_loaded = 0; }
namespace memory {

// Where the game keeps everything that is saved. visit(value, address of each byte...)
template <class Save, class Visit>
void each_saved_place(Save& s, Visit visit) {
    const auto row = [&](auto& values, std::uint32_t at) { for (std::size_t i = 0; i < values.size(); ++i) visit(values[i], std::uint32_t(at + i)); };
    const auto words = [&](auto& values, std::uint32_t low, std::uint32_t high) { for (std::size_t i = 0; i < values.size(); ++i) visit(values[i], std::uint32_t(low + i), std::uint32_t(high + i)); };
    row(s.order, work(0x3226)); row(s.roster, stats(0xE7FD)); row(s.formation_x, stats(0xE8F4)); row(s.formation_y, stats(0xE901));
    words(s.hp, stats(0xE87F), stats(0xE88C)); words(s.max_hp, stats(0xEABB), stats(0xEAC8));
    words(s.attack, stats(0xE84B), stats(0xE858)); words(s.defense, stats(0xE865), stats(0xE872));
    words(s.intelligence, stats(0xE831), stats(0xE83E)); words(s.agility, stats(0xE899), stats(0xE8A6));
    for (std::size_t i = 0; i < s.exp.size(); ++i) visit(s.exp[i], std::uint32_t(stats(0xE9AA) + i), std::uint32_t(stats(0xE9B7) + i), std::uint32_t(stats(0xE9C4) + i));
    row(s.boosts, stats(0xEB3D));
    for (int i = 0; i < 4; ++i) row(s.equipment[i], stats(0xE9D1 + 13 * i));
    for (int who = 0; who < party_slots; ++who) row(s.bags[who], stats(0xEA05 + bag_size * who));
    row(s.storage, stats(0xE7BD)); row(s.flags, stats(0xECF4));
    visit(s.gold, stats(0xE7AE), stats(0xE7AF), stats(0xE7B0));
    visit(s.place_name, work(0x348D)); visit(s.area, work(0x263A)); visit(s.room, work(0x263B)); visit(s.entrance, work(0x263C));
    visit(s.x, work(0x2068), work(0x2069)); visit(s.y, work(0x206A), work(0x206B)); visit(s.facing, work(0x2FEB));
    visit(s.minutes, work(0x2635), work(0x2636)); visit(s.plays_itself, work(0x35B7));
    visit(s.spare[0], stats(0xEB3F)); visit(s.spare[1], stats(0xEB40)); visit(s.spare[2], stats(0xEB41)); visit(s.spare[3], stats(0xEB66));
}

inline SaveGame read_game(std::span<const std::uint8_t> ram) {
    SaveGame s;
    each_saved_place(s, [&](auto& value, auto... at) { unsigned v = 0; int shift = 0; ((v |= unsigned(ram[at]) << shift, shift += 8), ...); value = static_cast<std::remove_reference_t<decltype(value)>>(v); });
    return s;
}

inline constexpr std::uint32_t save_checksum = in_code(0x6B, 0x7420), save_part = in_code(0x6B, 0x7370);

} // namespace memory

namespace routines {

// A and X hold the address of the packed save: one of two buffers.
inline std::optional<std::uint32_t> save_buffer(Registers in) {
    if (in.a == 0xFE && !in.x) return memory::stats(0xFE00);
    if (in.a == 0x34 && in.x == 0x90) return memory::work(0x3490);
    return std::nullopt;
}

inline std::optional<Effects> pack_game(Ram ram, Registers in, const Tuning&) {
    const auto to = save_buffer(in); if (!to) return std::nullopt;
    const auto game = memory::read_game(ram);
    for (int place = 0; place < party_slots; ++place) if (std::find(game.order.begin(), game.order.end(), place) == game.order.end()) return std::nullopt;
    const auto bytes = pack_save(game);
    Effects out;
    for (int i = 0; i < save_size; ++i) out.writes.push_back({*to + i, bytes[i]});
    out.writes.push_back({memory::work(0x20FC), std::uint8_t(save_size)}); out.writes.push_back({memory::work(0x20FD), std::uint8_t(save_size >> 8)});
    return out;
}

inline std::optional<Effects> unpack_game(Ram ram, Registers in, const Tuning&) {
    const auto from = save_buffer(in); if (!from || ram[memory::save_part] != 0xFF) return std::nullopt;
    const auto bytes = ram.subspan(*from).first<save_size>();
    Effects out; out.carry = unpack_save(bytes).has_value();
    const auto game = read_damaged_save(bytes);                      // even a bad one lands in memory; the menu puts the old state back
    memory::each_saved_place(game, [&](const auto& value, auto... at) { int shift = 0; ((out.writes.push_back({at, std::uint8_t(value >> shift)}), shift += 8), ...); });
    return out;
}

inline std::optional<Effects> move_cursor(Ram ram, Registers in, const Tuning&) {
    const int menu = ram[memory::work(0x202C)]; if (menu >= 0x26 || in.a > 15) return std::nullopt;
    const int kind = ram[memory::work(0x27C4) + menu], current = ram[memory::work(0x2752) + menu]; if (kind > 1) return std::nullopt;
    const std::uint32_t list = memory::stats(0xEC54) + ram[memory::work(0x3251)]; const int count = ram[list];
    if (count < 1 || count > 60 || current >= count) return std::nullopt;
    std::array<MenuPlace, 60> places; for (int i = 0; i < count; ++i) places[i] = {ram[list + 1 + i * 2], ram[list + 2 + i * 2]};
    const auto way = [&](int table) { return int(std::int8_t(ram[memory::in_code(0x68, std::uint32_t(table + in.a))])); };
    const auto next = next_option(std::span(places).first(std::size_t(count)), current, {way(0x41C7), way(0x41D7)}, kind == 0);
    Effects out; out.x = std::uint8_t(menu); out.writes.push_back({memory::work(0x2003), in.a});
    if (next) {
        out.writes.push_back({memory::work(0x2002), std::uint8_t(*next)});
        out.writes.push_back({memory::work(0x2073), std::uint8_t(places[*next].x)}); out.writes.push_back({memory::work(0x2074), std::uint8_t(places[*next].y)});
        out.go_on = 0x771A;                                          // a click, and the cursor is there
    } else out.go_on = 0x7710;
    return out;
}

} // namespace routines

inline constexpr Routine save_table[] = {
    {"pack save",   0x6B, 0x72A4, {0x20,0xB6,0x73,0x20,0x0A,0x75,0xC2,0xB9}, routines::pack_game},
    {"unpack save", 0x6B, 0x7324, {0x20,0xB6,0x73,0x20,0x16,0x75,0xC2,0xB9}, routines::unpack_game},
    {"menu cursor", 0x6D, 0x76BC, {0x85,0x03,0xA6,0x2C,0xBC,0xC4,0x27,0xB9}, routines::move_cursor},
};

} // namespace ed
