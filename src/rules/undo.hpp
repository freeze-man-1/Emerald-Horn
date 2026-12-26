// Taking back what was changed in the menu or in the launcher, one step after the other.
// A step is what one press did: one setting, or many ("Set everything to original").
#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace ed {

class Undo {
public:
    struct Change { std::string name; long before, after; };
    struct Step { std::string what; std::vector<Change> changes; };

    void begin(std::string what) { open_ = Step{std::move(what), {}}; }
    void rename(std::string what) { if (open_) open_->what = std::move(what); }      // the line that was pressed is only called "Yes"
    void note(const std::string& name, long before, long after) {
        if (!open_) return;
        const auto same = std::find_if(open_->changes.begin(), open_->changes.end(), [&](const Change& c) { return c.name == name; });
        if (same == open_->changes.end()) open_->changes.push_back({name, before, after}); else same->after = after;
    }
    void cancel() { open_.reset(); }                                 // taking back is no change itself
    void end() {
        if (!open_) return;
        auto step = std::move(*open_); open_.reset(); tidy(step); if (step.changes.empty()) return;
        // Going through the values of one line is one change: taking it back leads to the value before.
        if (stayed_ && !steps_.empty() && steps_.back().what == step.what && steps_.back().changes.size() == 1 && step.changes.size() == 1 && steps_.back().changes[0].name == step.changes[0].name) {
            steps_.back().changes[0].after = step.changes[0].after; tidy(steps_.back()); if (steps_.back().changes.empty()) steps_.pop_back();
        } else { steps_.push_back(std::move(step)); if (steps_.size() > most) steps_.erase(steps_.begin()); }
        stayed_ = true;
    }
    void moved() { stayed_ = false; }                                // to another line or page
    const Step* last() const { return steps_.empty() ? nullptr : &steps_.back(); }
    std::optional<Step> take() { stayed_ = false; if (steps_.empty()) return std::nullopt; auto step = std::move(steps_.back()); steps_.pop_back(); return step; }
private:
    static constexpr std::size_t most = 200;
    static void tidy(Step& step) { std::erase_if(step.changes, [](const Change& c) { return c.before == c.after; }); }
    std::vector<Step> steps_; std::optional<Step> open_; bool stayed_ = false;
};

} // namespace ed
