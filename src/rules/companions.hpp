// "Party...", an extra: who walks with Atrushan and Tamrin is up to the player.
#pragma once
#include "party.hpp"
#include <string>
#include <vector>

namespace ed::companions {

inline constexpr int first_slot = 2;                                 // Atrushan and Tamrin always stay
using People = std::uint32_t;                                        // records, one bit each: bit 0 is record 1
inline People bit(int record) { return record > 0 && record <= record_count ? People(1) << (record - 1) : 0; }
People here(const Party&);

// Who may come: one record for each person. Those met, as they were when last met, and
// with `everybody` the others too, as they are when about as strong as Atrushan.
std::vector<int> choices(const Party&, const GameTables&, People met, bool everybody);

// `record` takes the place of whoever is in `slot`, or nobody does (0). What the one who
// leaves carries goes to the others' bags, then the storehouse; what they came with goes
// with them. Returns what is in the way, or nothing; then nothing has changed.
std::string change(Party&, const GameTables&, const PartyTuning&, int slot, int record);

// The story wants to bring somebody and all places are taken: a guest leaves. True if one did.
bool make_room(Party&, const GameTables&, const PartyTuning&, People guests);

} // namespace ed::companions
