// "The story so far" (../rules/story_so_far.hpp) for the page in the menu, and for the small
// panel that comes up by itself when a game is loaded after some time away.
#pragma once
#include "../rules/next_goal.hpp"
#include "../rules/story_so_far.hpp"
#include "glue_routines.hpp"
#include "language_files.hpp"
#include "live_goal.hpp"
#include "party_change.hpp"
#include "settings.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace ed {

class StoryPage {
public:
    enum When : unsigned { off, in_the_menu, after_a_day, always };  // the setting
    using Ram = std::span<const std::uint8_t>;
    struct Chapter { std::string title; std::vector<std::string> lines; };
    std::vector<Chapter> chapters;                                   // empty: the story hasn't begun
    std::string where, with, next;                                   // as things are now; `next` only as far as the player wants help

    // In the player's language, or as a mod has it.
    static std::string words(const char* english) {
        if (!translation::now && glue::text_changes) if (const auto* own = glue::text_changes->find(english)) return *own;
        return language::say(english);
    }
    void open(Ram ram, const ExtraSettings& set, const std::function<std::string(Ram, int)>& name_of_place) {
        constexpr std::uint32_t first_note = 0xECF4;
        const bool playing = !(ram[memory::work(0x2635)] == 0xFF && ram[memory::work(0x2636)] == 0xFF);
        const auto noted = [&](int flag) { return playing && (ram[memory::stats(first_note + std::uint32_t(flag >> 8) * 0x20 + std::uint32_t((flag & 255) >> 3))] >> (flag & 7) & 1); };
        chapters.clear(); where = with = next = {}; latest_.clear(); scroll = far_down;
        const auto told = recap::so_far(noted);
        for (const auto& c : told) { Chapter chapter{words(c.title), {}}; for (const char* l : c.lines) chapter.lines.push_back(words(l)); chapters.push_back(std::move(chapter)); }
        for (const char* l : recap::lately(told, 4)) latest_.push_back(words(l));
        chapter = int(chapters.size()) - 1; if (!playing) return;
        where = name_of_place(ram, ram[memory::work(0x348D)]);
        for (const auto& m : PartyChange::walkers(ram)) with += (with.empty() ? "" : ", ") + m.name;
        // The same that the maps say about it.
        if (set.goal_help == LiveGoal::own_hint) { if (FieldGuide::here(ram, false).on_a_map) next = LiveGoal::hint(ram); }
        else if (set.goal_help != LiveGoal::off) { const auto steps = goal::all_steps(); if (const auto step = goal::step_now(steps, noted)) next = name_of_place(ram, steps[*step].place); }
    }
    const std::vector<std::string>& latest() const { return latest_; }

    // ---- reading, in units of the menu's letters. The drawing says how long it all is.
    static constexpr float far_down = 1e9f;
    float scroll = far_down; int chapter = -1;                       // the one that is being read
    std::vector<float> tops; float whole = 0, room = 0;              // where each chapter begins; the length of all, and of what is seen
    float end() const { return std::max(0.0f, whole - room); }
    void move(float by) {
        const float from = std::clamp(scroll, 0.0f, end()); scroll = std::clamp(from + by, 0.0f, end()); if (tops.empty()) return;
        chapter = 0; for (std::size_t i = 0; i < tops.size(); ++i) if (tops[i] <= scroll + room / 3 || scroll >= end()) chapter = int(i);
    }
    void turn(int by) {                                              // another chapter
        if (tops.empty()) return;
        chapter = std::clamp(chapter + by, 0, int(tops.size()) - 1); scroll = std::clamp(tops[std::size_t(chapter)], 0.0f, end());
    }
    void page(int by) { move(float(by) * std::max(24.0f, room - 30)); }

    // ---- by itself after loading
    // When the game was last played: the date of a file that is written while it runs.
    void last_played(const std::filesystem::path& file) {
        std::error_code none; const auto then = std::filesystem::last_write_time(file, none); if (none) return;
        long_ago_ = std::filesystem::file_time_type::clock::now() - then > std::chrono::hours(24);
    }
    void loaded(unsigned when) { due_ = when == always || (when == after_a_day && long_ago_); long_ago_ = false; calm_ = waited_ = 0; }
    void forget() { due_ = false; }                                  // a quick save, or back in time: the player knows the story
    // Once for every picture; true when it is time: the party has been standing in its place for a moment.
    bool time_for_it(bool ready) {
        if (!due_) return false;
        calm_ = ready ? calm_ + 1 : 0; if (ready && waited_ < 3300) waited_ = 3300; ++waited_;          // a minute for loading, but five seconds from the first calm picture on:
        if (calm_ < 40 && waited_ < 3600) return false;              // somebody who is talking or reading menus by then has begun to play
        due_ = false; return calm_ >= 40;
    }
private:
    std::vector<std::string> latest_; bool long_ago_ = false, due_ = false; int calm_ = 0, waited_ = 0;
};

} // namespace ed
