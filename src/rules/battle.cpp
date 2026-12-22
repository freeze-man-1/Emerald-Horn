#include "battle.hpp"
#include <algorithm>

namespace ed {
namespace {

std::uint16_t capped(std::uint64_t value) {
    return static_cast<std::uint16_t>(std::min<std::uint64_t>(value, max_damage));
}

std::uint16_t scaled(std::uint16_t damage, unsigned percent) {
    return percent == 100 ? damage : capped(std::uint64_t(damage) * percent / 100);
}

// The original long division keeps only 16 bits of remainder, so it goes wrong
// when the divisor is 32768 or more. No normal stat is that large, but this
// keeps the rules identical for every possible value.
std::uint32_t original_divide(std::uint32_t value, std::uint16_t divisor) {
    if (divisor < 0x8000) return value / divisor;
    std::uint16_t remainder = 0;
    for (int bit = 0; bit < 32; ++bit) {
        remainder = static_cast<std::uint16_t>(remainder << 1 | value >> 31);
        value <<= 1;
        if (remainder >= divisor) { remainder -= divisor; value |= 1; }
    }
    return value;
}

} // namespace

std::uint8_t Random::byte() {
    const unsigned feedback = ((high >> 6) ^ low) & 1;
    const unsigned mixed_high = high ^ low;
    const unsigned mixed_low = low ^ entropy;
    low = static_cast<std::uint8_t>(mixed_low << 1 | feedback);
    high = static_cast<std::uint8_t>(mixed_high << 1 | mixed_low >> 7);
    return low ^ high;
}

std::uint8_t Random::below(std::uint8_t limit) {
    return static_cast<std::uint8_t>(byte() * limit >> 8);
}

bool attack_hits(const Attacker& attacker, const Defender& defender, Random& random,
                 const BattleTuning& tuning) {
    // The game does this in 16 bits, so the result wraps like it does there.
    const auto chance = static_cast<std::int16_t>(
        attacker.agility + tuning.hit_bonus - defender.agility);
    if (chance < 0) return false;
    if (chance > 0xFF) return true;   // certain: no roll is made
    return random.below(static_cast<std::uint8_t>(tuning.hit_roll)) < chance;
}

std::uint16_t base_damage(std::uint16_t attack, std::uint16_t defense) {
    if (defense == 0) return max_damage;
    return capped(original_divide(std::uint32_t(attack) * attack, defense));
}

std::uint16_t vary_damage(std::uint16_t damage, Random& random) {
    if (damage <= 10) return static_cast<std::uint16_t>(damage + damage / 2 + 1);
    const unsigned roll = random.byte() / 2;                   // 0-127
    return capped(std::uint64_t(damage) + damage * roll / 256);
}

Hit physical_hit(const Attacker& attacker, const Defender& defender,
                 std::uint8_t& critical_charge, Random& random, const BattleTuning& tuning) {
    Hit hit;
    hit.damage = vary_damage(base_damage(attacker.attack, defender.defense), random);

    // From a charge of 50 up, the chance is (charge - 50) in 256.
    hit.critical = critical_charge >= tuning.critical_start &&
                   random.byte() < critical_charge - tuning.critical_start;
    if (hit.critical) {
        critical_charge = critical_charge > 100 ? critical_charge - 100 : 0;
        hit.damage = attacker.in_party ? capped(std::uint64_t(hit.damage) * 4)
                                       : capped(std::uint64_t(hit.damage) + hit.damage / 2);
    } else {
        critical_charge = static_cast<std::uint8_t>(critical_charge + random.byte() % 8);
    }

    hit.damage = scaled(hit.damage, attacker.in_party ? tuning.party_damage_percent
                                                      : tuning.enemy_damage_percent);
    return hit;
}

std::uint16_t subtract_hp(std::uint16_t hp, std::uint16_t damage) {
    return hp > damage ? static_cast<std::uint16_t>(hp - damage) : 0;
}

} // namespace ed
