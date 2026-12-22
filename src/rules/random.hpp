// The game's random number generator. `entropy` is changed by other code
// between calls; the generator only reads it.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ed {

// Replays the generator's state as the original game saw it at each roll: the
// console stirs it between frames too. Used to compare turns.
struct RandomTape {
    struct Seed { std::uint8_t low, high, entropy; };
    const Seed* seeds = nullptr; std::size_t count = 0, used = 0;
};

struct Random {
    std::uint8_t low = 0, high = 0, entropy = 0;
    RandomTape* tape = nullptr;

    std::uint8_t byte() {                              // 0-255
        if (tape) {
            if (tape->used < tape->count) { const auto& seed = tape->seeds[tape->used]; low = seed.low; high = seed.high; entropy = seed.entropy; }
            ++tape->used;
        }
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
