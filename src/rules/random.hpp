// The game's random number generator. `entropy` is changed by other code
// between calls; the generator only reads it.
#pragma once
#include <cstdint>

namespace ed {

struct Random {
    std::uint8_t low = 0, high = 0, entropy = 0;

    std::uint8_t byte() {                              // 0-255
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
