// Finds out where the original's own code still runs. Everything the game does
// should be C++ by now. What isn't comes by here, one instruction at a time.
//
// The setting "Original code" says what happens then: nothing, a note on the screen
// and in data/original-code.txt, or the game stops there as if that code were gone.
#pragma once
#include "battle_memory.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ed {

class OriginalCode {
public:
    static constexpr std::string_view build = "build 45";                        // heads what this build adds to the report
    enum Wish : unsigned { allow = 0, tell = 1, stop = 2 };
    // A stretch of original code: from where C++ left off until it took over again.
    struct Stretch {
        std::uint16_t pc = 0; std::uint8_t bank = 0; std::array<std::uint8_t, 8> code{};
        std::uint64_t times = 0, instructions = 0; std::uint8_t area = 0, room = 0; bool fight = false; std::uint64_t picture = 0;
    };
    // `ours`: C++ ran right before, so this is where it had to stop.
    void step(const pce::Bus& bus, const pce::Cpu& cpu, bool ours, Wish wish) {
        entered_ = false;
        if (wish == allow && !listing_) return;
        const auto place = pce::Bus::physical(cpu, cpu.pc);
        if ((cpu.pc >> 13 == 7 && !cpu.mpr[7]) || place >> 13 < 0x20 || (cpu.pc >= 0x2200 && cpu.pc < 0x2300)) { if (ours) now_ = nullptr; ++card; return; }                      // the System Card, if there is one
        if (ours || !now_ || cpu.pc < last_ - 0x100 || cpu.pc > last_ + 0x100) {
            const auto key = std::uint64_t(place) << 8 | bus.bytes->data()[place]; auto& s = found[key]; now_ = &s;
            entered_ = true;
            if (!s.times++) {
                const auto* m = bus.bytes->data(); s.pc = cpu.pc; s.bank = std::uint8_t(place >> 13); for (std::uint32_t i = 0; i < 8 && place + i < bus.bytes->size(); ++i) s.code[i] = m[place + i];
                s.area = m[memory::work(0x263A)]; s.room = m[memory::work(0x263B)]; s.fight = m[memory::work(0x2083)] & 1; s.picture = bus.vdc.video.sequence(); fresh_ = s;
            }
        }
        last_ = cpu.pc; ++now_->instructions; ++total;
        if (fresh_ && fresh_->bank == now_->bank && fresh_->pc == now_->pc) { fresh_->instructions = now_->instructions; fresh_->times = now_->times; }
        if (listing_) { std::uint64_t code = 0; for (std::uint32_t i = 0; i < 8; ++i) code = code << 8 | bus.bytes->data()[(place + i) & 0x1FFFFF]; auto& one = seen_[{place, std::uint32_t(code >> 40)}]; one.pc = cpu.pc; one.code = code; ++one.times; }
    }
    // The newest one that hasn't been told yet.
    std::optional<Stretch> news() { auto n = fresh_; fresh_.reset(); return n; }
    bool take_entry() { const bool entered = entered_; entered_ = false; return entered; }
    std::optional<Stretch> current() const { return now_ ? std::optional<Stretch>(*now_) : std::nullopt; }
    void ends() { now_ = nullptr; }
    static std::string line(const Stretch& s) {
        char text[200]; std::snprintf(text, sizeof text, "%02x:%04x  %02x %02x %02x %02x %02x %02x %02x %02x  area %02x room %02x%s  picture %llu  %llu times, %llu instructions", s.bank, s.pc, s.code[0], s.code[1], s.code[2], s.code[3], s.code[4], s.code[5], s.code[6], s.code[7], s.area, s.room, s.fight ? " fight" : "", static_cast<unsigned long long>(s.picture), static_cast<unsigned long long>(s.times), static_cast<unsigned long long>(s.instructions));
        return text;
    }
    std::string report() const {
        std::vector<const Stretch*> all; for (const auto& [key, s] : found) all.push_back(&s);
        std::sort(all.begin(), all.end(), [](auto* a, auto* b) { return a->instructions > b->instructions; });
        std::string out = "original code: " + std::to_string(total) + " instructions in " + std::to_string(all.size()) + " places, System Card " + std::to_string(card) + "\n"; for (const auto* s : all) out += line(*s) + "\n";
        return out;
    }
    // For whoever rewrites it: every instruction that ran, with how often and the code there. Films lie where the ordinary program does.
    void save(const char* file) const { std::ofstream out(file, std::ios::app); char line[80]; for (const auto& [key, one] : seen_) { std::snprintf(line, sizeof line, "%x %x %llu %016llx\n", key.first, one.pc, static_cast<unsigned long long>(one.times), static_cast<unsigned long long>(one.code)); out << line; } }
    std::map<std::uint64_t, Stretch> found; std::uint64_t total = 0, card = 0;
private:
    struct Seen { std::uint16_t pc = 0; std::uint64_t times = 0, code = 0; }; std::map<std::pair<std::uint32_t, std::uint32_t>, Seen> seen_; const bool listing_ = std::getenv("ED_STRICT");
    Stretch* now_ = nullptr; int last_ = 0; bool entered_ = false; std::optional<Stretch> fresh_;
};

} // namespace ed
