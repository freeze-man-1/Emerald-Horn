// After the staff roll the original shows its last picture for ever: the film's script
// goes round in a circle there. "After the ending" lets it leave as other films do: it
// fades to black and names the ordinary program as the next one. That is told to begin
// with its list of saves and New game, as if the button for it were held at the start.
#pragma once
#include "battle_memory.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace ed {

class AfterEnding {
public:
    // Once per picture. A button leads on at once, else it goes on by itself after a minute.
    void look(pce::Bus& bus, bool wanted) {
        const auto now = bus.vdc.video.sequence(); if (now == seen_) return;
        seen_ = now; if (!wanted || !there(bus)) { since_ = 0; return; }
        if (!since_) since_ = now;
        auto* ram = bus.bytes->data();
        if (now < since_ + 60 || (!(ram[memory::work(0x222D)] & 0x0B) && now < since_ + 3600)) return;      // I, II or Run
        ram[script(0x6322)] = 0xDD; ram[script(0x6323)] = 0x62;        // not to 631f once more but to "fade to black"
        ram[script(0x62EA)] = 0xFF; ram[script(0x62EB)] = 1;           // and then: end, go on with program 1
        ram[memory::work(0x261F)] = 0x80;                              // how to begin: choose a save (connecting_start.hpp)
        since_ = 0;
    }
private:
    std::uint64_t seen_ = 0, since_ = 0;
    static std::uint32_t script(std::uint32_t at) { return memory::in_code(0x69, at); }
    static bool there(const pce::Bus& bus) {
        static constexpr std::array<std::uint8_t, 8> last{0x36, 0x96, 0xE0, 0x10, 0x00, 0x0C, 0x1F, 0x63};       // screen on, wait, go to the wait
        const auto* ram = bus.bytes->data(); const int place = ram[memory::work(0x208A)] | ram[memory::work(0x208B)] << 8;
        return place >= 0x631F && place <= 0x6322 && std::equal(last.begin(), last.end(), ram + script(0x631C));
    }
};

} // namespace ed
