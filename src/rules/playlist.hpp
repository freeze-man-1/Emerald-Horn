// What the jukebox plays after a song, and what "next" and "previous" mean. Songs
// are numbers; `pool` are those that may follow by themselves, in the list's order.
#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <vector>

namespace ed {

enum class AfterSong : unsigned { stop, next, repeat_one, repeat_all, shuffle, count };

class Playlist {
public:
    using Pool = std::vector<int>;
    explicit Playlist(std::uint32_t seed = std::random_device{}()) : random_(seed) {}
    void started(int song) { if (going_back_) going_back_ = false; else { before_.push_back(song); if (before_.size() > 200) before_.erase(before_.begin()); } heard_.insert(song); }
    void forget() { before_.clear(); heard_.clear(); going_back_ = false; }          // the numbers mean other songs now

    // When `now` has ended.
    std::optional<int> after(int now, const Pool& pool, AfterSong what) {
        if (what == AfterSong::repeat_one) return now;
        if (what == AfterSong::stop || pool.empty()) return std::nullopt;
        if (what == AfterSong::shuffle) return any(now, pool);
        const auto later = std::upper_bound(pool.begin(), pool.end(), now);
        if (later != pool.end()) return *later;
        return what == AfterSong::repeat_all ? std::optional(pool.front()) : std::nullopt;
    }
    // By hand there is always a next and a previous one. Shuffled, back is what was heard before.
    std::optional<int> skip(int now, int by, const Pool& pool, AfterSong what) {
        if (pool.empty()) return std::nullopt;
        if (by > 0) { if (what == AfterSong::shuffle) return any(now, pool); return after(now, pool, AfterSong::repeat_all); }
        if (what == AfterSong::shuffle && before_.size() > 1) { before_.pop_back(); going_back_ = true; return before_.back(); }
        const auto here = std::lower_bound(pool.begin(), pool.end(), now); return here == pool.begin() ? pool.back() : *std::prev(here);
    }
private:
    // One that hasn't been heard; once all have, everything starts over, but not with the same song.
    int any(int now, const Pool& pool) {
        Pool left; const auto collect = [&] { left.clear(); for (const int s : pool) if (!heard_.count(s)) left.push_back(s); };
        collect(); if (left.empty()) { heard_.clear(); collect(); if (left.size() > 1) left.erase(std::remove(left.begin(), left.end(), now), left.end()); }
        return left[random_() % left.size()];
    }
    std::mt19937 random_; std::vector<int> before_; std::set<int> heard_; bool going_back_ = false;
};

} // namespace ed
