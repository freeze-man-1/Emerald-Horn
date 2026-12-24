// The randomizer: other things in chests and shops, enemies with other numbers.
// A seed decides everything, so the same seed always makes the same game.
#pragma once
#include "party.hpp"
#include <cstdint>

namespace ed {

struct RandomizerTuning {
    unsigned seed = 0;                       // 0 = the original game
    unsigned items = 1, shops = 1, enemies = 1;
    bool on(unsigned part) const { return seed && part; }
};

// Mixes numbers into one that looks random.
std::uint32_t shuffled(std::uint32_t seed, std::uint32_t a, std::uint32_t b, std::uint32_t c = 0);

// Another item of about the same worth, or the same one if nothing fits. Things that
// can't be sold matter to the story and are never replaced or handed out.
// `like`: only the same sort, equipment for equipment.
int other_item(const GameTables&, int item, std::uint32_t chance, bool like);

// Stronger or weaker by up to a third in everything, with a reward to match.
EnemyRecord other_enemy(EnemyRecord, const RandomizerTuning&);

} // namespace ed
