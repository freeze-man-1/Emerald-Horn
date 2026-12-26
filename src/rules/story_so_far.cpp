#include "story_so_far.hpp"
#include "field_guide.hpp"
#include <algorithm>

namespace ed::recap {
namespace {
constexpr int story(int n) { return guide::flag_number(0, n); }
constexpr int note(int n) { return guide::flag_number(1, n); }       // of the second set

constexpr Happening happenings[] = {
#define CHAPTER(title) {Happening::chapter, -1, title},
#define TOLD(flag, text) {Happening::told, flag, text},
#define BRIEF(flag, text) {Happening::brief, flag, text},
#define ASIDE(flag, text) {Happening::aside, flag, text},
#include "story_so_far.inc"
#undef CHAPTER
#undef TOLD
#undef BRIEF
#undef ASIDE
};

// The game wipes some of its notes out again. These have happened as soon as anything later has;
// all others count only by themselves, since some things can be left out or done in another order.
constexpr int wiped_out[] = {note(226), note(223), story(1), note(224), story(6), story(164), story(212), story(211), story(35)};
bool can_be_gone(int flag) { return std::find(std::begin(wiped_out), std::end(wiped_out), flag) != std::end(wiped_out); }
} // namespace

std::span<const Happening> everything() { return happenings; }

std::vector<Chapter> so_far(const std::function<bool(int)>& noted) {
    std::size_t end = 0;                                             // behind the last step of the main story
    for (std::size_t i = 0; i < std::size(happenings); ++i) if (const auto& h = happenings[i]; (h.kind == Happening::told || h.kind == Happening::brief) && noted(h.note)) end = i + 1;
    std::vector<Chapter> out; if (!end) return out;
    const char* title = "";
    const auto tell = [&](const Happening& h) { if (out.empty() || out.back().title != title) out.push_back({title, {}}); out.back().lines.push_back(h.text); };
    for (std::size_t i = 0; i < std::size(happenings); ++i) {
        const auto& h = happenings[i]; const bool last = i + 1 == end;
        if (h.kind == Happening::chapter) { if (i < end) title = h.text; }
        else if (h.kind == Happening::aside) { if (noted(h.note)) tell(h); }              // one from later on goes to the chapter that is open now
        else if (i < end && (last || (h.kind == Happening::told && (noted(h.note) || can_be_gone(h.note))))) tell(h);
    }
    return out;
}

std::vector<const char*> lately(const std::vector<Chapter>& chapters, std::size_t most) {
    std::vector<const char*> out;
    for (const auto& c : chapters) out.insert(out.end(), c.lines.begin(), c.lines.end());
    if (out.size() > most) out.erase(out.begin(), out.end() - std::ptrdiff_t(most));
    return out;
}

} // namespace ed::recap
