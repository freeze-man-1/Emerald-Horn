// The game's random number generator. `entropy` is changed by other code
// between calls; the generator only reads it.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ed {

// Replays the numbers the original game rolled, to compare turns. The console
// stirs the generator between frames too, so its state alone isn't enough.
struct RandomTape { const std::uint8_t* rolls = nullptr; std::size_t count = 0, used = 0; };

struct Random {
    std::uint8_t low = 0, high = 0, entropy = 0;
    RandomTape* tape = nullptr;

    std::uint8_t byte() {                              // 0-255
        if (tape) return tape->used < tape->count ? tape->rolls[tape->used++] : (++tape->used, 0);
        const unsigned feedback = ((high >> 6) ^ low) & 1;
        const unsigned mixed_high = high ^ low, mixed_low = low ^ entropy;
        low = static_cast<std::uint8_t>(mixed_low << 1 | feedback);
        high = static_cast<std::uint8_t>(mixed_high << 1 | mixed_low >> 7);
        return low ^ high;
    }
    std::uint8_t below(std::uint8_t limit) {           // 0 to limit-1
        return static_cast<std::uint8_t>(byte() * limit >> 8);
    }
    bool operator==(const Random&) const = default;
};

} // namespace ed
