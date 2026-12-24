#include "companions.hpp"
#include <algorithm>
#include <map>

namespace ed::companions {
namespace {

int record_in(const Party& p, int slot) { return p.members[std::size_t(slot)].type ? p.roster[std::size_t(slot)] & ~roster_sitting_out : 0; }
const MemberRecord& of(const GameTables& t, int record) { return t.records[std::size_t(record - 1)]; }

} // namespace

People here(const Party& p) { People all = 0; for (int slot = 0; slot < party_slots; ++slot) all |= bit(record_in(p, slot)); return all; }

std::vector<int> choices(const Party& p, const GameTables& t, People met, bool everybody) {
    std::map<int, int> best; PartyRules rules(const_cast<Party&>(p), t);
    const auto walks_along = [&](int type) { return std::any_of(p.members.begin(), p.members.end(), [&](const Member& m) { return (m.type & ~sitting_out) == type; }); };
    for (int record = 3; record <= record_count; ++record) {
        const int type = of(t, record).type; if (!type || type == atrushan || type == tamrin || walks_along(type)) continue;
        if (met & bit(record)) { best[type] = record; continue; }     // the latest one met
        if (!everybody) continue;
        auto& now = best[type]; if (now && met & bit(now)) continue;
        if (!now || rules.equal_level(of(t, record)) <= p.members[0].level + 3) now = record;
    }
    std::vector<int> out; for (const auto& [type, record] : best) if (record) out.push_back(record);
    return out;
}

std::string change(Party& p, const GameTables& t, const PartyTuning& tuning, int slot, int record) {
    if (slot < first_slot || slot >= party_slots || record < 0 || record > record_count) return "That isn't possible";
    Party now = p; PartyRules rules(now, t, tuning); auto& who = now.members[std::size_t(slot)]; const int old = record_in(now, slot);
    if (old && p.roster[std::size_t(slot)] & roster_sitting_out) return "The story needs them just now";
    unsigned hp = 100;
    if (old) {
        std::vector<std::uint8_t> things; auto theirs = of(t, old).equipment;
        for (const auto item : who.equipment) if (item) { if (const auto at = std::find(theirs.begin(), theirs.end(), item); at != theirs.end()) *at = 0; else things.push_back(item); }
        for (const auto item : who.bag) if (item) things.push_back(item);
        who.bag = {}; hp = who.stats.max_hp ? who.hp * 100u / who.stats.max_hp : 100;
        for (const auto item : things) {
            bool given = false;
            for (int other = 0; other < party_slots && !given; ++other) given = other != slot && now.members[std::size_t(other)].active() && rules.give(other, item);
            if (!given && rules.store(item) == nowhere) return "No room for what they carry";
        }
        rules.leave(old);
    }
    if (record) {
        rules.join(record); int place = first_slot; while (place < party_slots && record_in(now, place) != record) ++place;
        if (place == party_slots) return "There is no place left";
        auto& m = now.members[std::size_t(place)]; m.hp = std::uint16_t(std::max(1u, m.stats.max_hp * std::min(hp, 100u) / 100));       // no free inn
    }
    p = now; return {};
}

bool make_room(Party& p, const GameTables& t, const PartyTuning& tuning, People guests) {
    for (int slot = first_slot; slot < party_slots; ++slot) if (!record_in(p, slot)) return false;
    for (int slot = party_slots - 1; slot >= first_slot; --slot) if (guests & bit(record_in(p, slot))) {
        if (!change(p, t, tuning, slot, 0).empty()) { PartyRules(p, t, tuning).leave(record_in(p, slot)); }      // their things are lost only if there is no room anywhere
        return true;
    }
    return false;
}

} // namespace ed::companions
