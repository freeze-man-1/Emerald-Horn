// Unpacks .xz data (LZMA2), as far as xdelta patches need it: one stream that goes on
// from piece to piece, each ending where a chunk ends.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace xz {

class Unpacker {
public:
    // Everything this piece holds. `expected`: how many bytes that should be.
    std::vector<std::uint8_t> piece(std::span<const std::uint8_t> in, std::size_t expected) {
        in_ = in; at_ = 0; const std::size_t start = out_.size(); if (expected > 0x10000000) wrong();
        if (!begun_) { read_header(); begun_ = true; }
        while (!ended_ && at_ < in_.size()) chunk();
        if (out_.size() - start != expected) wrong();
        std::vector<std::uint8_t> result(out_.begin() + std::ptrdiff_t(start), out_.end());
        // Only the dictionary has to stay.
        if (out_.size() > 2 * std::size_t(dictionary_) + 0x1000000) { const std::size_t drop = out_.size() - dictionary_; out_.erase(out_.begin(), out_.begin() + std::ptrdiff_t(drop)); valid_from_ = valid_from_ > drop ? valid_from_ - drop : 0; }
        return result;
    }
private:
    [[noreturn]] static void wrong() { throw std::runtime_error("The packed data in the patch is damaged."); }
    std::uint8_t byte() { if (at_ >= in_.size()) wrong(); return in_[at_++]; }
    std::span<const std::uint8_t> in_; std::size_t at_ = 0, valid_from_ = 0; std::vector<std::uint8_t> out_; std::uint32_t dictionary_ = 0; bool begun_ = false, ended_ = false;

    void read_header() {
        static constexpr std::uint8_t magic[] = {0xFD, '7', 'z', 'X', 'Z', 0}; for (const auto m : magic) if (byte() != m) wrong();
        for (int i = 0; i < 6; ++i) byte();                          // which check, and the header's own
        const std::size_t start = at_, size = (std::size_t(byte()) + 1) * 4; const int flags = byte(); if (flags & 3 || size < 8) wrong();      // one filter
        const auto number = [&] { std::uint64_t n = 0; for (int shift = 0; shift < 63; shift += 7) { const auto b = byte(); n |= std::uint64_t(b & 0x7F) << shift; if (!(b & 0x80)) return n; } wrong(); };
        if (flags & 0x40) number(); if (flags & 0x80) number();
        if (number() != 0x21 || number() != 1) wrong();              // LZMA2
        const int bits = byte(); if (bits > 40) wrong(); dictionary_ = bits == 40 ? 0xFFFFFFFF : (2u | (bits & 1)) << (bits / 2 + 11);
        at_ = start + size; if (at_ > in_.size()) wrong();
    }
    void chunk() {
        const int control = byte(); if (!control) { ended_ = true; return; }
        if (control < 0x80) {                                        // not packed
            if (control > 2) wrong(); if (control == 1) valid_from_ = out_.size();
            std::size_t size = byte() << 8; size += std::size_t(byte()) + 1; if (at_ + size > in_.size()) wrong();
            out_.insert(out_.end(), in_.begin() + std::ptrdiff_t(at_), in_.begin() + std::ptrdiff_t(at_ + size)); at_ += size; return;
        }
        std::size_t size = std::size_t(control & 0x1F) << 16; size += std::size_t(byte()) << 8; size += std::size_t(byte()) + 1;
        std::size_t packed = std::size_t(byte()) << 8; packed += std::size_t(byte()) + 1; const int reset = control >> 5 & 3;
        if (reset == 3) valid_from_ = out_.size();
        if (reset >= 2) { int p = byte(); if (p >= 225) wrong(); lc_ = p % 9; p /= 9; lp_ = p % 5; pb_ = p / 5; if (lc_ + lp_ > 4) wrong(); }
        if (reset >= 1) forget();
        const std::size_t end = at_ + packed; if (end > in_.size() || packed < 5) wrong();
        byte(); range_ = 0xFFFFFFFF; code_ = 0; for (int i = 0; i < 4; ++i) code_ = code_ << 8 | byte();
        const std::size_t until = out_.size() + size; while (out_.size() < until) step(until);
        if (at_ != end) wrong();
    }

    // --- LZMA
    using Bit = std::uint16_t;                                       // how likely a 0 is, of 2048
    struct Length { Bit choice, choice2; Bit low[16][8], middle[16][8], high[256]; };
    struct Model { Bit match[12][16], repeat[12], repeat0[12], repeat1[12], repeat2[12], repeat0_long[12][16], slot[4][64], special[128], align[16]; Length length, repeat_length; Bit literal[16 * 0x300]; } m_;
    int lc_ = 0, lp_ = 0, pb_ = 0, state_ = 0; std::array<std::uint32_t, 4> distance_{}; std::uint32_t range_ = 0, code_ = 0;
    void forget() { auto* b = reinterpret_cast<Bit*>(&m_); std::fill(b, b + sizeof m_ / sizeof(Bit), Bit(1024)); state_ = 0; distance_ = {}; }
    void refill() { if (range_ < 0x1000000) { range_ <<= 8; code_ = code_ << 8 | byte(); } }
    int bit(Bit& p) {
        refill(); const std::uint32_t bound = (range_ >> 11) * p;
        if (code_ < bound) { range_ = bound; p = Bit(p + ((2048 - p) >> 5)); return 0; }
        range_ -= bound; code_ -= bound; p = Bit(p - (p >> 5)); return 1;
    }
    int tree(Bit* p, int bits) { int n = 1; for (int i = 0; i < bits; ++i) n = n << 1 | bit(p[n]); return n - (1 << bits); }
    int turned_tree(Bit* p, int bits) { int n = 1, value = 0; for (int i = 0; i < bits; ++i) { const int b = bit(p[n]); n = n << 1 | b; value |= b << i; } return value; }
    int length(Length& l, int place) { if (!bit(l.choice)) return 2 + tree(l.low[place], 3); if (!bit(l.choice2)) return 10 + tree(l.middle[place], 3); return 18 + tree(l.high, 8); }
    void step(std::size_t until) {
        const std::size_t here = out_.size() - valid_from_; const int place = int(here & ((1u << pb_) - 1));
        if (!bit(m_.match[state_][place])) {
            const int before = here ? out_.back() : 0; Bit* p = m_.literal + 0x300 * (((here & ((1u << lp_) - 1)) << lc_) + std::size_t(before >> (8 - lc_))); int n = 1;
            if (state_ >= 7) {
                if (distance_[0] >= here) wrong(); int other = out_[out_.size() - distance_[0] - 1];
                while (n < 0x100) { const int o = other >> 7 & 1; other <<= 1; const int b = bit(p[((1 + o) << 8) + n]); n = n << 1 | b; if (b != o) break; }
            }
            while (n < 0x100) n = n << 1 | bit(p[n]);
            out_.push_back(std::uint8_t(n)); state_ = state_ < 4 ? 0 : state_ < 10 ? state_ - 3 : state_ - 6; return;
        }
        int size;
        if (bit(m_.repeat[state_])) {
            if (!here) wrong();
            if (!bit(m_.repeat0[state_])) {
                if (!bit(m_.repeat0_long[state_][place])) { state_ = state_ < 7 ? 9 : 11; if (distance_[0] >= here) wrong(); out_.push_back(out_[out_.size() - distance_[0] - 1]); return; }
            } else {
                std::uint32_t d; if (!bit(m_.repeat1[state_])) d = distance_[1]; else { if (!bit(m_.repeat2[state_])) d = distance_[2]; else { d = distance_[3]; distance_[3] = distance_[2]; } distance_[2] = distance_[1]; }
                distance_[1] = distance_[0]; distance_[0] = d;
            }
            size = length(m_.repeat_length, place); state_ = state_ < 7 ? 8 : 11;
        } else {
            distance_[3] = distance_[2]; distance_[2] = distance_[1]; distance_[1] = distance_[0];
            size = length(m_.length, place); state_ = state_ < 7 ? 7 : 10;
            const int slot = tree(m_.slot[std::min(size - 2, 3)], 6); std::uint32_t d = std::uint32_t(slot);
            if (slot >= 4) {
                const int more = (slot >> 1) - 1; d = (2u | (slot & 1)) << more;
                if (slot < 14) d += std::uint32_t(turned_tree(m_.special + d - slot, more));
                else { std::uint32_t direct = 0; for (int i = 0; i < more - 4; ++i) { refill(); range_ >>= 1; const bool b = code_ >= range_; if (b) code_ -= range_; direct = direct << 1 | b; } d += (direct << 4) + std::uint32_t(turned_tree(m_.align, 4)); }
            }
            distance_[0] = d;
        }
        if (distance_[0] >= here || out_.size() + std::size_t(size) > until) wrong();
        for (int i = 0; i < size; ++i) out_.push_back(out_[out_.size() - distance_[0] - 1]);
    }
};

} // namespace xz
