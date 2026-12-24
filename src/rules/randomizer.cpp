#include "randomizer.hpp"
#include <algorithm>
#include <vector>

namespace ed {

std::uint32_t shuffled(std::uint32_t seed, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    std::uint32_t h = seed * 0x9E3779B1u;
    for (const auto n : {a, b, c}) { h ^= n * 0x85EBCA6Bu; h = (h << 13 | h >> 19) * 5 + 0xE6546B64u; }
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; return h ^ h >> 16;
}

namespace {
// Weapons, protection, things to use, and what makes somebody stronger for good.
enum Sort { arms, protection, supplies, forever };
Sort sort_of(const ItemInfo& i, int number) {
    if (boost_from(number)) return forever;
    return i.kind & item_kind::weapon ? arms : i.kind & (item_kind::armor | item_kind::shield | item_kind::helmet) ? protection : supplies;
}
}

int other_item(const GameTables& tables, int number, std::uint32_t chance, bool like) {
    if (number <= 0 || number >= item_count || !tables.items[std::size_t(number)].price) return number;
    const auto& old = tables.items[std::size_t(number)]; const auto sort = sort_of(old, number);
    const unsigned least = old.price * 2u / 5, most = std::max(old.price * 5u / 2, 120u); std::vector<int> choices;
    for (int i = 1; i < item_count; ++i) {
        const auto& info = tables.items[std::size_t(i)]; const auto other = sort_of(info, i);
        if (!info.price || (sort == forever) != (other == forever)) continue;
        if (sort != forever && (info.price < least || info.price > most || (like && (sort == supplies) != (other == supplies)))) continue;
        choices.push_back(i);
    }
    return choices.empty() ? number : choices[chance % choices.size()];
}

EnemyRecord other_enemy(EnemyRecord e, const RandomizerTuning& tuning) {
    if (!tuning.on(tuning.enemies) || !e.type || e.type == 0x7F) return e;      // a trap stays one
    unsigned sum = 0;
    const auto percent = [&](unsigned what) { const auto p = 70 + shuffled(tuning.seed, 0xE4E, e.type, what) % 64; sum += p; return p; };      // 70 to 133
    const auto change = [](std::uint16_t value, unsigned p) { return value ? std::uint16_t(std::clamp(value * p / 100u, 1u, 0xFFFFu)) : value; };
    e.hp = change(e.hp, percent(0)); e.attack = change(e.attack, percent(1)); e.defense = change(e.defense, percent(2));
    const unsigned strength = sum / 3; e.exp = change(e.exp, strength); e.gold = change(e.gold, strength);
    return e;
}

} // namespace ed
