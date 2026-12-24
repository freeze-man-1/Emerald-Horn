// The "Party..." page of the F1 menu: ../rules/companions.hpp on the game's memory.
#pragma once
#include "../rules/companions.hpp"
#include "explain.hpp"
#include "party_routines.hpp"
#include "settings.hpp"

namespace ed {

class PartyChange {
public:
    MenuChoices* kept = nullptr;                                     // whom you have met, and who is there because of you
    const Tuning* tuning = nullptr;
    using Ram = std::span<const std::uint8_t>;

    companions::People met() const { return number("party_met"); }
    companions::People guests() const { return number("party_guests"); }
    bool everybody() const { return number("party_everybody") != 0; }
    void toggle_everybody() { kept->set("party_everybody", !everybody()); }

    // Once in a while: remembers who walks along.
    void watch(Ram ram) {
        if (!kept || !playing(ram)) return;
        routines::invited = guests();
        const auto here = companions::here(memory::read_party(ram)); if (here & ~met()) kept->set("party_met", long(met() | here));
    }
    // Why nothing can be changed right now, or nothing.
    std::string problem(Ram ram) const {
        if (!playing(ram)) return "Start or load a game first";
        if (ram[memory::work(0x2083)] & 1) return "Not during a fight";
        if (ram[memory::work(0x3121)]) return "Close the game's own windows first";
        return {};
    }
    std::string line(Ram ram, int slot) const {
        const auto p = memory::read_party(ram); const auto& m = p.members[std::size_t(slot)];
        return std::to_string(slot + 1) + ". " + (m.type ? person(ram, m.type & 0x7F) + (m.active() ? "" : " (sits out)") : "nobody");
    }
    struct Choice { int record; std::string text; };
    std::vector<Choice> choices(Ram ram) const {
        const auto t = tables(ram); std::vector<Choice> out;
        for (const int record : companions::choices(memory::read_party(ram), t, met(), everybody())) {
            const auto& r = t.records[std::size_t(record - 1)]; auto name = person(ram, r.type); name.resize(std::max<std::size_t>(name.size(), 11), ' ');
            out.push_back({record, name + "HP " + std::to_string(r.max_hp) + "  STR " + std::to_string(r.attack) + "  DEF " + std::to_string(r.defense)});
        }
        return out;
    }
    std::string change(std::span<std::uint8_t> ram, int slot, int record) {
        if (auto why = problem(ram); !why.empty()) return why;
        auto p = memory::read_party(ram); const auto before = companions::here(p);
        if (auto why = companions::change(p, tables(ram), tuning->party, slot, record); !why.empty()) return why;
        memory::write_party(p, [&](std::uint32_t at, std::uint8_t value) { ram[at] = value; });
        kept->set("party_guests", long((guests() | (companions::here(p) & ~before)) & companions::here(p))); routines::invited = guests();
        return {};
    }
private:
    companions::People number(const char* name) const {
        if (!kept) return 0;
        const auto at = kept->values.find(name); return at == kept->values.end() ? 0 : companions::People(at->second);
    }
    static bool playing(Ram ram) { return (ram[memory::work(0x2635)] | ram[memory::work(0x2636)] << 8) != 0xFFFF && ram[memory::stats(0xE80A)] == atrushan && ram[memory::work(0x263A)] == ram[memory::work(0x2643)]; }
    GameTables tables(Ram ram) const { auto t = memory::read_tables(ram); if (tuning) apply_changes(t, tuning->data); return t; }
    static std::string person(Ram ram, int type) { return explain::name(ram, 0x71, 0x6AF6, type < 16 ? type : 0); }
};

} // namespace ed
