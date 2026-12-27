// "One bag for everybody", an extra: whatever anybody carries and what lies in the
// storehouse is one stock, shown once per kind with how many there are.
//
// Nothing new is kept for it. The game goes on having eight places for each member and 64
// in the storehouse, and five of a kind are five places. The stock is only another way of
// looking at them: 104 places. When something is to be used, worn or sold, one of it is
// first brought into the bag where the game expects it. So it can be switched on and off
// at any time, and the saves are the same.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ed {

// `Get` and `Put` reach the places: 0 to 39 are the bags, eight to a slot, then the storehouse.
template <class Get, class Put, class There> class SharedBag {
public:
    static constexpr int bag = 8, bags = 40, stored = 64, places = bags + stored, spare = 4, saves_a_life = 0x63;
    SharedBag(Get get, Put put, There there) : get(get), put(put), there(there) {}

    bool counts(int place) const { return place >= bags || there(place / bag); }
    int count(int item) const { int n = 0; for (int i = 0; i < places; ++i) n += counts(i) && get(i) == item; return n; }
    int free() const { return count(0); }

    // Each kind once: what can be used up first, then what is worn, by number.
    template <class Wanted, class Rank> std::vector<int> kinds(Wanted wanted, Rank rank) const {
        std::vector<int> all;
        for (int i = 0; i < places; ++i) if (counts(i)) if (const int item = get(i); item && std::find(all.begin(), all.end(), item) == all.end() && wanted(item)) all.push_back(item);
        std::sort(all.begin(), all.end(), [&](int a, int b) { return std::pair(rank(a), a) < std::pair(rank(b), b); });
        return all;
    }
    // One of these comes into this member's bag. Where it lies there then, or -1.
    int bring(int item, int slot) {
        const int first = slot * bag; if (!item) return -1;
        for (int k = 0; k < bag; ++k) if (get(first + k) == item) return k;
        int from = places; while (--from >= 0 && !(counts(from) && get(from) == item)) {}
        if (from < 0) return -1;
        for (int k = 0; k < bag; ++k) if (!get(first + k)) { put(first + k, item); remove(from); return k; }
        put(from, get(first + bag - 1)); put(first + bag - 1, item); return bag - 1;      // a full bag: they change places
    }
    // So many places of this bag are free afterwards, if there is room anywhere.
    bool make_room(int slot, int wanted) {
        const int first = slot * bag; const auto room = [&](int of) { int n = 0; for (int k = 0; k < bag; ++k) n += !get(of * bag + k); return n; };
        while (room(slot) < wanted) {
            int k = bag; while (--k >= 0 && (!get(first + k) || get(first + k) == saves_a_life)) {}
            if (k < 0) return false;
            int to = bags; while (to < places && get(to)) ++to;
            if (to == places) for (int other = 0; other < bags / bag; ++other) if (other != slot && there(other) && room(other) > wanted) { to = other * bag; while (get(to)) ++to; break; }
            if (to == places) return false;
            put(to, get(first + k)); remove(first + k);
        }
        return true;
    }
    // When nobody is looking: every bag gets some room, so that things that are found or bought always fit.
    // The one that saves a life in a fight has to be in somebody's bag.
    void settle() {
        for (int slot = 0; slot < bags / bag; ++slot) if (there(slot)) make_room(slot, spare);
        bool carried = false; for (int i = 0; i < bags; ++i) carried |= counts(i) && get(i) == saves_a_life;
        if (!carried) for (int slot = 0; slot < bags / bag; ++slot) if (there(slot)) { bring(saves_a_life, slot); break; }
    }

private:
    Get get; Put put; There there;
    void remove(int place) {                                     // the rest moves up, as the game does it
        const int end = place < bags ? place / bag * bag + bag : places;
        for (int i = place; i + 1 < end; ++i) put(i, get(i + 1));
        put(end - 1, 0);
    }
};

} // namespace ed
