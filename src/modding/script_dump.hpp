// The game's own scripts, written as JavaScript that a mod can copy: from the player's disc into
// files on the player's computer. What the calls mean is in builder.js.inc.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ed::modding {

using Bytes = std::vector<std::uint8_t>;

// Where a script is entered in one of the lists of an area: `group` is the room, or below 0x13 one of the lists
// for the whole area; `table` is the person, 0 for the room itself; `number` says what the script is for.
struct Entry { int group, table, number, start, list; };          // `list`: where that table is; several groups can share one
std::string id_of(int area, const Entry&);                       // "03/13/02/2a"

class AreaScripts {
public:
    explicit AreaScripts(Bytes data);                            // the area as it is on the disc
    bool ok() const { return base_ > 0; }
    std::vector<Entry> entries;                                  // every script that is entered anywhere, tables shared by groups once
    std::uint8_t byte(int at) const { const auto place = std::size_t(base_ - 1 + at); return at >= 0 && place < data_.size() ? data_[place] : 0; }
    int word(int at) const { return byte(at) | byte(at + 1) << 8; }

    struct Instruction { int at, code, size, target = -1; bool stops = false; };
    // All that can be reached from there, in the order of the dump: from the beginning on, then other parts.
    struct Flow { std::vector<Instruction> code; bool good = true; };
    Flow follow(int start) const;
    int length_covered = 0;
private:
    Bytes data_; int base_ = 0, end_ = 0;                        // base_: one more than where offsets count from
};

using Lines = std::vector<std::string>;                          // the texts of a group, as people read them
std::string script_body(const AreaScripts&, const AreaScripts::Flow&, const Lines&, const std::function<std::string(int list, int number)>& name_of_script);

// The files, one for each area. `texts`: by group. `place`: the name of a place by its number.
struct Dump { std::string name, text; int area; };
std::string dump_area(int area, const AreaScripts&, const std::map<int, Lines>& texts, const std::function<std::string(int)>& place);
extern const char* const dump_readme;

} // namespace ed::modding
