// Where the original game keeps the party, its belongings and its data tables.
#pragma once
#include "../rules/party.hpp"
#include "battle_memory.hpp"

namespace ed::memory {

inline constexpr std::uint32_t
    current_slot = work(0x3225), current_place = work(0x3223),
    gift = work(0x327D), whose = work(0x3280), position = work(0x3281), price = work(0x3471),
    item_info = work(0x3241);

template <class State, class Visit>
void each_party_byte(State& s, Visit visit) {
    for (int who = 0; who < party_slots; ++who) {
        auto& m = s.members[who];
        const auto byte = [&](std::uint32_t table, auto& value) { visit(stats(table + who), value); };
        const auto word = [&](std::uint32_t low, std::uint32_t high, auto& value) { visit(stats(low + who), stats(high + who), value); };
        byte(0xE80A, m.type); byte(0xE95C, m.status); byte(0xE99D, m.level); byte(0xEB3D, m.boosts);
        visit(stats(0xE9AA + who), stats(0xE9B7 + who), stats(0xE9C4 + who), m.exp);
        word(0xE87F, 0xE88C, m.hp);
        word(0xE831, 0xE83E, m.stats.intelligence); word(0xE84B, 0xE858, m.stats.attack); word(0xE865, 0xE872, m.stats.defense);
        word(0xE899, 0xE8A6, m.stats.agility); word(0xEABB, 0xEAC8, m.stats.max_hp); byte(0xE8B3, m.stats.action_points);
        word(0xEA6D, 0xEA7A, m.before_battle.intelligence); word(0xEA87, 0xEA94, m.before_battle.attack); word(0xEAA1, 0xEAAE, m.before_battle.defense);
        word(0xEAD5, 0xEAE2, m.before_battle.agility); word(0xE90E, 0xE91B, m.before_battle.max_hp); byte(0xEAEF, m.before_battle.action_points);
        for (int i = 0; i < 4; ++i) { byte(0xE8C0 + 13 * i, m.actions[i]); byte((i == 0 ? 0xE9D1 : 0xE9DE + 13 * (i - 1)), m.equipment[i]); }
        for (int i = 0; i < bag_size; ++i) visit(stats(0xEA05 + who * bag_size + i), m.bag[i]);
        byte(0xEAFC, m.attack_cost); byte(0xEB09, m.weapon_range);
        visit(stats(0xE7FD + who), s.roster[who]); visit(marching_order + who, s.order[who]);
    }
    visit(stats(0xE7AE), stats(0xE7AF), stats(0xE7B0), s.gold);
    for (int i = 0; i < storage_size; ++i) visit(stats(0xE7BD + i), s.storage[i]);
    visit(work(0x35E0), work(0x35E1), s.rewards.exp); visit(work(0x35DE), work(0x35DF), s.rewards.gold);
}

struct PartyReader : Reader {
    using Reader::operator();
    void operator()(std::uint32_t low, std::uint32_t middle, std::uint32_t high, std::uint32_t& value) const { value = ram[low] | ram[middle] << 8 | std::uint32_t(ram[high]) << 16; }
};
template <class Put> struct PartyWriter : Writer<Put> {
    using Writer<Put>::operator();
    void operator()(std::uint32_t low, std::uint32_t middle, std::uint32_t high, const std::uint32_t& value) const {
        this->put(low, std::uint8_t(value)); this->put(middle, std::uint8_t(value >> 8)); this->put(high, std::uint8_t(value >> 16)); }
};

inline Party read_party(std::span<const std::uint8_t> ram) { Party p; each_party_byte(p, PartyReader{{ram}}); return p; }
template <class Put> void write_party(const Party& p, Put put) { each_party_byte(p, PartyWriter<Put>{{put}}); }

inline ItemInfo read_item(std::span<const std::uint8_t> ram, int number) {
    const auto field = [&](int i) { return ram[in_code(0x6B, 0x6A14 + i * item_count + number)]; };
    ItemInfo info;
    info.kind = field(0); info.users_high = field(1); info.users_low = field(2);
    info.price = std::uint16_t(field(3) | field(4) << 8); info.effect = ItemEffect(field(5));
    info.amount = std::int16_t(field(6) | field(7) << 8);
    info.intelligence = std::int8_t(field(8)); info.agility = std::int8_t(field(9)); info.action_points = std::int8_t(field(10));
    info.attack_cost = field(11); info.range = field(12);
    return info;
}

inline GameTables read_tables(std::span<const std::uint8_t> ram) {
    GameTables t;
    for (int i = 0; i < item_count; ++i) t.items[i] = read_item(ram, i);
    for (int i = 0; i < record_count; ++i) {
        const auto* p = &ram[in_code(0x70, 0x64CC + i * 18)]; auto& r = t.records[i];
        const auto word = [&](int at) { return std::uint16_t(p[at] | p[at + 1] << 8); };
        r.type = p[0]; r.intelligence = p[1]; r.agility = p[2]; r.action_points = p[3];
        r.attack = word(4); r.defense = word(6); r.max_hp = word(8);
        std::copy(p + 10, p + 14, r.actions.begin()); std::copy(p + 14, p + 18, r.equipment.begin());
    }
    for (int i = 0; i < curve_length; ++i) t.exp_steps[i] = std::uint16_t(ram[in_code(0x70, 0x60A6 + i)] | ram[in_code(0x70, 0x613A + i)] << 8);
    for (int i = 0; i < skill_steps; ++i) std::copy_n(&ram[in_code(0x70, 0x66B3 + i * 4)], 4, t.skills[i].begin());
    const auto* g = &ram[in_code(0x70, 0x6B5B)];
    for (int i = 0; i < 2; ++i) t.gains[i] = {g[i], g[2 + i], g[4 + i], g[6 + i], g[8 + i]};
    return t;
}

// The variables the original fills when it looks an item up.
template <class Put> void write_item_info(const ItemInfo& info, Put put) {
    const std::uint8_t bytes[] = {info.kind, info.users_high, info.users_low, std::uint8_t(info.price), std::uint8_t(info.price >> 8),
        std::uint8_t(info.effect), std::uint8_t(info.amount), std::uint8_t(info.amount >> 8), std::uint8_t(info.intelligence),
        std::uint8_t(info.agility), std::uint8_t(info.action_points), info.attack_cost, info.range};
    for (int i = 0; i < 13; ++i) put(item_info + i, bytes[i]);
}

} // namespace ed::memory
