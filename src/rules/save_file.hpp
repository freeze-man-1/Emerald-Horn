// The save file. The game packs everything it remembers into 274 bytes, giving
// each value only as many bits as it needs, and adds a checksum.
#pragma once
#include "battlefield.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ed {

inline constexpr int save_size = 274, story_flag_bytes = 96, saved_storage = 64;

struct SaveGame {
    template <class T> using PerMember = std::array<T, party_slots>;
    template <class T> using PerHero = std::array<T, 2>;              // Atrushan and Tamrin, the two who grow

    PerMember<std::uint8_t> order{0, 1, 2, 3, 4};                     // marching order
    PerMember<std::uint8_t> roster{};                                 // who is in the party
    PerMember<std::uint8_t> formation_x{}, formation_y{};             // where they stand when a battle starts
    PerMember<std::uint16_t> hp{};                                    // up to 2047
    PerHero<std::uint16_t> max_hp{}, attack{}, defense{}, intelligence{}, agility{};
    PerHero<std::uint32_t> exp{};                                     // 22 bits; the level follows from it
    PerHero<std::uint8_t> boosts{};
    std::array<PerMember<std::uint8_t>, 4> equipment{};               // weapon, armor, shield, helmet
    std::array<std::array<std::uint8_t, bag_size>, party_slots> bags{};
    std::array<std::uint8_t, saved_storage> storage{};
    std::uint32_t gold = 0;
    std::array<std::uint8_t, story_flag_bytes> flags{};               // 32 bytes each for the story, the area, the room
    std::uint8_t place_name = 0, area = 0, room = 0, entrance = 0;
    std::uint16_t x = 0, y = 0;                                       // in tiles
    std::uint8_t facing = 0;
    std::uint16_t minutes = 0;                                        // played
    std::uint8_t plays_itself = 0;                                    // battles without the player
    std::array<std::uint8_t, 4> spare{};                              // saved but never used
    bool operator==(const SaveGame&) const = default;
};

// Calls visit(value, bits) for everything, in the order of the file.
template <class Save, class Visit>
void each_saved(Save& s, Visit visit) {
    const auto all = [&](auto& values, int bits) { for (auto& v : values) visit(v, bits); };
    // A big number is split: its top bits come early, the rest later.
    const auto part = [&](auto& values, int shift, int bits) {
        for (auto& v : values) {
            const auto mask = (1u << bits) - 1; auto piece = std::uint8_t(v >> shift & mask);
            visit(piece, bits);
            if constexpr (!std::is_const_v<Save>) v = static_cast<std::remove_reference_t<decltype(v)>>((v & ~(mask << shift)) | unsigned(piece) << shift);
        }
    };
    all(s.roster, 6); all(s.formation_x, 5); all(s.formation_y, 4);
    part(s.hp, 8, 3); part(s.max_hp, 8, 3); part(s.exp, 16, 6); part(s.attack, 8, 5); part(s.defense, 8, 5); part(s.intelligence, 8, 1); part(s.agility, 8, 1);
    all(s.flags, 8);
    for (auto& bag : s.bags) all(bag, 8);
    all(s.storage, 8);
    visit(s.spare[0], 6); visit(s.spare[1], 6); visit(s.spare[2], 6);
    all(s.boosts, 6); visit(s.spare[3], 6);
    visit(s.place_name, 8);
    const auto number = [&](auto& value, int bits) { std::array one{&value}; for (int at = 0; at < bits; at += 8) {
        const int take = std::min(8, bits - at); const auto mask = (1u << take) - 1; auto piece = std::uint8_t(value >> at & mask);
        visit(piece, take);
        if constexpr (!std::is_const_v<Save>) *one[0] = static_cast<std::remove_reference_t<decltype(value)>>((value & ~(mask << at)) | unsigned(piece) << at); } };
    number(s.gold, 24);
    part(s.hp, 0, 8); part(s.max_hp, 0, 8); part(s.exp, 0, 8); part(s.exp, 8, 8);
    part(s.attack, 0, 8); part(s.defense, 0, 8); part(s.intelligence, 0, 8); part(s.agility, 0, 8);
    for (auto& worn : s.equipment) all(worn, 8);
    visit(s.area, 7); visit(s.room, 6); visit(s.entrance, 8);
    number(s.x, 9); number(s.y, 9); visit(s.facing, 3);
    number(s.minutes, 16); visit(s.plays_itself, 1);
}

std::array<std::uint8_t, save_size> pack_save(const SaveGame&);
// Nothing if the checksum is wrong.
std::optional<SaveGame> unpack_save(std::span<const std::uint8_t, save_size>);
// What the file holds, even if it is damaged.
SaveGame read_damaged_save(std::span<const std::uint8_t, save_size>);

// The marching order as one number, 0 to 119.
std::uint8_t order_number(std::array<std::uint8_t, party_slots> order);
std::array<std::uint8_t, party_slots> order_from_number(std::uint8_t number);

struct PlayTime { int hours, minutes; };
inline PlayTime play_time(std::uint16_t minutes) { return {minutes / 60, minutes % 60}; }

} // namespace ed
