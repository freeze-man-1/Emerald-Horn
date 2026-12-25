// Routines that every film brings along at another address, with other addresses in
// them. They are recognised by their code: a pattern of bytes in which ".." stands for
// anything. What differs is read from the code itself, relative to where it was found.
#pragma once
#include "kernel_routines.hpp"
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ed::moved {

using kernel::Core;

struct Pattern {
    static constexpr int most = 48;
    std::uint8_t byte[most]{}, mask[most]{}; int size = 0;
    constexpr Pattern(std::string_view text) {
        const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : throw "a pattern is made of hex digits and dots"; };
        for (std::size_t i = 0; i < text.size();) {
            if (text[i] == ' ') { ++i; continue; }
            if (size == most) throw "pattern too long";
            if (text[i] != '.') { byte[size] = std::uint8_t(digit(text[i]) << 4 | digit(text[i + 1])); mask[size] = 0xFF; }
            ++size; i += 2;
        }
        if (size < 8 || !mask[0]) throw "a pattern has eight bytes or more and starts with one that is known";
    }
    bool fits(const std::uint8_t* code) const { for (int i = 0; i < size; ++i) if ((code[i] & mask[i]) != byte[i]) return false; return true; }
};

struct Routine { const char* name; Pattern code; bool (*run)(ed::Machine); bool anywhere = false; };   // anywhere: also in an interrupt, while the System Card is shown

// The routine that starts at this place, or null. What was found before is kept, and
// checked again each time, since the next film overwrites the code.
class Finder {
public:
    template <class... Tables> explicit Finder(const Tables&... tables) { (add(tables), ...); for (std::size_t i = 0; i < all_.size(); ++i) by_first_[all_[i]->code.byte[0]].push_back(int(i)); }
    int find(const std::uint8_t* game, std::uint32_t place) const {
        if (all_.empty() || (place & 0x1FFF) > 0x2000 - 8) return -1;
        std::uint64_t code = 0; for (int i = 0; i < 8; ++i) code = code << 8 | game[place + i];
        auto& kept = kept_[(place ^ place >> 12) & (kept_.size() - 1)];
        if (kept.place == place && kept.code == code && (kept.index < 0 || whole(kept.index, game, place))) return kept.index;
        kept = {place, code, -1};
        for (const int i : by_first_[game[place]]) if (whole(i, game, place)) { kept.index = i; break; }
        return kept.index;
    }
    const Routine& operator[](int i) const { return *all_[std::size_t(i)]; }
    std::size_t size() const { return all_.size(); }
private:
    template <class Table> void add(const Table& table) { for (const auto& r : table) all_.push_back(&r); }
    bool whole(int i, const std::uint8_t* game, std::uint32_t place) const { const auto& c = all_[std::size_t(i)]->code; return (place & 0x1FFF) + std::uint32_t(c.size) <= 0x2000 && c.fits(game + place); }
    struct Kept { std::uint32_t place = ~0u; std::uint64_t code = 0; int index = -1; };
    std::vector<const Routine*> all_; std::array<std::vector<int>, 256> by_first_; mutable std::array<Kept, 4096> kept_;
};

// The ordinary program starts with a jump, all film programs with STZ $2e.
inline bool film_program(const std::uint8_t* game) { return game[memory::in_code(0x68, 0x4000)] == 0x64 && game[memory::in_code(0x68, 0x4001)] == 0x2E; }

} // namespace ed::moved
