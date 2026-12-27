// Where the story goes on, and the way there. What has happened is read from the game's
// own notes of the story; the doors, and who makes the next note, from the scripts of all
// areas on the player's disc. The list of steps in next_goal.cpp was put together by hand.
#pragma once
#include "field_guide.hpp"
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace ed::goal {

using Place = std::pair<int, int>;                                   // area, room

struct Step {
    int place = 0;                                                   // a number of the save list's names
    int until[2] = {-1, -1};                                         // flag_number(...): either of them, and it is done
    int closed[2] = {-1, -1};                                        // people bar the way from this area to that one meanwhile
};
std::vector<Step> all_steps();
// Which step comes now: the one after the last that is done, for some may be left out.
// `noted` answers for a flag_number. Nothing at the end of the story.
std::optional<std::size_t> step_now(const std::vector<Step>&, const std::function<bool(int flag)>& noted);

// The areas of the disc, as far as doors, names and notes go.
class World {
public:
    // Four areas are the makers' own, for trying things out; one could walk into them.
    using Memory = std::function<std::uint8_t(int)>;
    using Variables = std::function<int(int, bool)>;
    void add(int area, std::vector<std::uint8_t> data) { if (area != 0x02 && area != 0x15 && area != 0x1C && area != 0x1D) data_[area] = std::move(data); }
    bool empty() const { return data_.empty(); }
    static constexpr std::size_t area_size = 0x20000;
    static bool is_area(const std::vector<std::uint8_t>&);

    struct Goal {
        Place there{}; std::vector<guide::Area> places;              // the room, and where in it if that is known
        bool exact = false;                                          // the one who takes the story on; else only the place
    };
    // One way out of the room where the party is, and how many more doors it takes from there.
    // `arrives`: where the party stands behind the last of them, if it is the goal's room.
    struct Way { guide::Exit exit; int doors = 0; std::vector<std::pair<int, int>> arrives; };
    // `around`: the ways out that lead back into this room, for a goal that can't be reached on foot from where the party is.
    struct Route { bool found = false, here = false; Goal goal; std::vector<Way> ways, around; };    // here: in the room already
    // The story as `memory` has it decides which doors are open and which form of an area comes.
    // Without a way like that, doors that may still open count, too.
    Route route(Place from, const Step& step, const Memory& memory, const Variables& variables) const {
        auto r = route(from, step, memory, variables, false); return r.found ? r : route(from, step, memory, variables, true);
    }

private:
    Route search(Place from, const Step&, const Memory&, const Variables&, bool every_way, bool only_present) const;
    Route route(Place from, const Step&, const Memory&, const Variables&, bool every_way) const;
    std::map<int, std::vector<std::uint8_t>> data_;
    // As seen from there: the scripts ask where the party is.
    std::optional<guide::ScriptReader> reader(int area, int room, int entrance, const Memory&, const Variables&) const;
};

} // namespace ed::goal
