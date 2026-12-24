// Applies patches made with xdelta3 (.xdelta, the VCDIFF format of RFC 3284), so
// that nobody needs that program. It checks itself: every piece has a checksum.
#pragma once
#include "xz.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace patch {

using Bytes = std::vector<std::uint8_t>;
[[noreturn]] inline void wrong(const char* what = "The patch file is damaged.") { throw std::runtime_error(what); }

struct Reader {
    std::span<const std::uint8_t> bytes; std::size_t at = 0;
    bool done() const { return at >= bytes.size(); }
    std::uint8_t byte() { if (done()) wrong(); return bytes[at++]; }
    std::uint64_t number() { std::uint64_t n = 0; for (int i = 0; i < 10; ++i) { const auto b = byte(); n = n << 7 | (b & 0x7F); if (!(b & 0x80)) return n; } wrong(); }
    std::span<const std::uint8_t> take(std::uint64_t count) { if (count > bytes.size() - at) wrong(); const auto part = bytes.subspan(at, std::size_t(count)); at += std::size_t(count); return part; }
};

// What the 256 instruction bytes mean: one or two things to do each.
enum class Do : std::uint8_t { nothing, add, run, copy };
struct Half { Do what = Do::nothing; std::uint8_t size = 0, mode = 0; };
using Table = std::array<std::array<Half, 2>, 256>;
inline Table standard_table() {
    Table t{}; std::size_t i = 0; const auto put = [&](Half a, Half b = {}) { t[i++] = {a, b}; };
    put({Do::run, 0, 0}); for (int s = 0; s <= 17; ++s) put({Do::add, std::uint8_t(s), 0});
    for (int m = 0; m < 9; ++m) { put({Do::copy, 0, std::uint8_t(m)}); for (int s = 4; s <= 18; ++s) put({Do::copy, std::uint8_t(s), std::uint8_t(m)}); }
    for (int m = 0; m < 6; ++m) for (int a = 1; a <= 4; ++a) for (int c = 4; c <= 6; ++c) put({Do::add, std::uint8_t(a), 0}, {Do::copy, std::uint8_t(c), std::uint8_t(m)});
    for (int m = 6; m < 9; ++m) for (int a = 1; a <= 4; ++a) put({Do::add, std::uint8_t(a), 0}, {Do::copy, 4, std::uint8_t(m)});
    for (int m = 0; m < 9; ++m) put({Do::copy, 4, std::uint8_t(m)}, {Do::add, 1, 0});
    return t;
}

// Addresses are written in short ways: near a recent one, or the same as one.
class Addresses {
public:
    std::uint64_t next(Reader& in, std::uint64_t here, int mode) {
        std::uint64_t a;
        if (mode == 0) a = in.number(); else if (mode == 1) { const auto back = in.number(); if (back > here) wrong(); a = here - back; }
        else if (mode < 6) a = near_[std::size_t(mode - 2)] + in.number(); else a = same_[std::size_t(mode - 6) * 256 + in.byte()];
        if (a >= here) wrong();
        near_[turn_] = a; turn_ = (turn_ + 1) % 4; same_[std::size_t(a % 768)] = a; return a;
    }
private:
    std::array<std::uint64_t, 4> near_{}; std::array<std::uint64_t, 768> same_{}; std::size_t turn_ = 0;
};

inline std::uint32_t checksum(std::span<const std::uint8_t> bytes) {     // Adler-32
    std::uint32_t a = 1, b = 0; for (std::size_t i = 0; i < bytes.size();) { for (const std::size_t end = std::min(i + 5552, bytes.size()); i < end; ++i) { a += bytes[i]; b += a; } a %= 65521; b %= 65521; } return b << 16 | a;
}

// `original` as it was before; the result goes to `write`, piece by piece.
inline void apply(std::span<const std::uint8_t> patch, std::span<const std::uint8_t> original, const std::function<void(std::span<const std::uint8_t>)>& write, const std::function<void(double)>& part = {}) {
    static const Table table = standard_table(); Reader in{patch};
    if (in.byte() != 0xD6 || in.byte() != 0xC3 || in.byte() != 0xC4 || in.byte() != 0) wrong("This isn't an xdelta patch.");
    const int kind = in.byte(); if (kind & 2) wrong("This patch has a code table of its own, which isn't supported.");
    if (kind & 1 && in.byte() != 2) wrong("This patch is packed in a way that isn't supported. Make it with xdelta3 -S lzma or -S none.");
    if (kind & 4) in.take(in.number());                              // the names of the files it was made from
    std::array<std::optional<xz::Unpacker>, 3> unpackers; Bytes window;
    while (!in.done()) {
        const int from = in.byte(); std::span<const std::uint8_t> source;
        if (from & 2) wrong("This patch copies from its own result, which isn't supported.");
        if (from & 1) { const auto size = in.number(), at = in.number(); if (at > original.size() || size > original.size() - at) wrong("This patch is for another file."); source = original.subspan(std::size_t(at), std::size_t(size)); }
        Reader now{in.take(in.number())}; const auto size = now.number(); if (size > 0x10000000) wrong();
        const int packed = now.byte(); const std::array<std::uint64_t, 3> lengths{now.number(), now.number(), now.number()};
        std::optional<std::uint32_t> sum; if (from & 4) { std::uint32_t s = 0; for (int i = 0; i < 4; ++i) s = s << 8 | now.byte(); sum = s; }
        std::array<Bytes, 3> unpacked; std::array<Reader, 3> sections;       // what to add, what to do, where to copy from
        for (std::size_t i = 0; i < 3; ++i) {
            sections[i].bytes = now.take(lengths[i]); if (!(packed >> i & 1)) continue;
            Reader& s = sections[i]; const auto whole = s.number(); if (!unpackers[i]) unpackers[i].emplace();
            unpacked[i] = unpackers[i]->piece(s.take(s.bytes.size() - s.at), std::size_t(whole)); s = Reader{unpacked[i]};
        }
        auto& [data, todo, places] = sections; Addresses addresses; window.clear(); window.reserve(std::size_t(size));
        while (!todo.done()) for (const Half half : table[todo.byte()]) {
            if (half.what == Do::nothing) continue;
            const auto count = half.size ? half.size : todo.number(); if (count > size - window.size()) wrong();
            if (half.what == Do::add) { const auto more = data.take(count); window.insert(window.end(), more.begin(), more.end()); }
            else if (half.what == Do::run) window.insert(window.end(), std::size_t(count), data.byte());
            else { auto at = addresses.next(places, source.size() + window.size(), half.mode); for (std::uint64_t i = 0; i < count; ++i, ++at) window.push_back(at < source.size() ? source[std::size_t(at)] : window[std::size_t(at - source.size())]); }
        }
        if (window.size() != size || (sum && *sum != checksum(window))) wrong("This patch is for another file.");
        write(window); if (part) part(double(in.at) / double(patch.size()));
    }
}

inline Bytes read(const std::filesystem::path& path) { std::ifstream in(path, std::ios::binary); if (!in) throw std::runtime_error("Could not read " + path.filename().string() + "."); in.seekg(0, std::ios::end); Bytes b(std::size_t(in.tellg())); in.seekg(0); in.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size())); if (!in) throw std::runtime_error("Could not read " + path.filename().string() + "."); return b; }
inline void apply(const std::filesystem::path& patch, const std::filesystem::path& original, const std::filesystem::path& result, const std::function<void(double)>& part = {}) {
    std::ofstream out(result, std::ios::binary | std::ios::trunc);
    apply(read(patch), read(original), [&](std::span<const std::uint8_t> piece) { out.write(reinterpret_cast<const char*>(piece.data()), std::streamsize(piece.size())); }, part);
    if (!out.flush()) throw std::runtime_error("Could not write " + result.filename().string() + ". Is the drive full?");
}

} // namespace patch
