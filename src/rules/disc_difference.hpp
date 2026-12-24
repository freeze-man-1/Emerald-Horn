// The Japanese and the English game share a disc: only some of the data track's
// 2048-byte pieces differ. This file holds the ones of the other language. The start
// program makes it on the player's machine, from the player's own disc.
//   "EDDIFF1\n", how many (4 bytes, low first), then each: its number (4), 2048 bytes
#pragma once
#include <cstdint>
#include <cstring>
#include <istream>
#include <map>
#include <optional>
#include <ostream>
#include <vector>

namespace ed {

class DiscDifference {
public:
    static constexpr std::size_t piece = 2048;
    std::map<std::uint32_t, std::vector<char>> pieces;               // by number in the data track

    // What `wanted` has that `have` has not. Nothing if they are not equally long.
    static std::optional<DiscDifference> between(std::istream& have, std::istream& wanted) {
        DiscDifference d; std::vector<char> a(piece), b(piece);
        for (std::uint32_t n = 0;; ++n) {
            have.read(a.data(), std::streamsize(piece)); wanted.read(b.data(), std::streamsize(piece));
            if (have.gcount() != wanted.gcount()) return std::nullopt;
            if (have.gcount() != std::streamsize(piece)) return have.gcount() ? std::nullopt : std::optional(std::move(d));
            if (a != b) d.pieces.emplace(n, b);
        }
    }
    void write(std::ostream& out) const {
        out.write(sign, 8); number(out, std::uint32_t(pieces.size()));
        for (const auto& [n, bytes] : pieces) { number(out, n); out.write(bytes.data(), std::streamsize(piece)); }
    }
    // Nothing if it is no such file, or not all of it is there.
    static std::optional<DiscDifference> read(std::istream& in) {
        char start[8]; if (!in.read(start, 8) || std::memcmp(start, sign, 8)) return std::nullopt;
        const auto count = number(in); if (!count || *count > 400000) return std::nullopt;
        DiscDifference d;
        for (std::uint32_t i = 0; i < *count; ++i) {
            const auto n = number(in); std::vector<char> bytes(piece);
            if (!n || !in.read(bytes.data(), std::streamsize(piece))) return std::nullopt;
            d.pieces.emplace(*n, std::move(bytes));
        }
        return in.peek() == std::istream::traits_type::eof() ? std::optional(std::move(d)) : std::nullopt;
    }
private:
    static constexpr char sign[9] = "EDDIFF1\n";
    static void number(std::ostream& out, std::uint32_t n) { for (int i = 0; i < 4; ++i) out.put(char(n >> 8 * i)); }
    static std::optional<std::uint32_t> number(std::istream& in) {
        unsigned char b[4]; if (!in.read(reinterpret_cast<char*>(b), 4)) return std::nullopt;
        return std::uint32_t(b[0]) | std::uint32_t(b[1]) << 8 | std::uint32_t(b[2]) << 16 | std::uint32_t(b[3]) << 24;
    }
};

} // namespace ed
