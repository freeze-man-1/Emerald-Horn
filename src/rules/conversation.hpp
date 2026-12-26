// The conversation log: what people said, to be read again. Here is how a text of
// the game becomes a line of it, which lines are kept, and how its file looks.
// Who listens to the game: ../port/talk_log.hpp.
//
// The file is for people, too. "== place" begins a conversation, "-- words" says
// what happened to the game, "[name] text" is somebody speaking, "~ text" a
// subtitle, "> answer" what was chosen and "- answer" what else there was. All
// else was told by nobody. A line that begins with a tab belongs to the one above.
#pragma once
#include <cstdint>
#include <deque>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace ed::talk {

struct Line {
    enum Kind : std::uint8_t { said, subtitle, place, event };       // place: a conversation begins there; event: "Save loaded"
    Kind kind = said;
    std::string speaker, text;                                       // UTF-8; a new line only where the text is a list
    std::vector<std::string> answers; int chosen = -1;               // -1: not yet, or none
    bool operator==(const Line&) const = default;
    bool empty() const { return text.empty() && speaker.empty() && answers.empty(); }
};

bool ends_a_sentence(std::string_view text);

// Puts a text together while it is told, letter by letter. Where the game goes on
// in a new line, the sentence just goes on.
class LineMaker {
public:
    static constexpr int name_colour = 2;                            // the one for people's names
    explicit LineMaker(bool spaces = true) : spaces_(spaces) {}      // Japanese has none
    void letter(char32_t);                                           // 0: a gap
    void colour(int number) { colour_ = number; }
    void line_ends();                                                // or the window is emptied, or a key awaited
    void answer_begins();
    Line finish();
private:
    void tidy_answer();
    std::string& now() { return answering_ ? line_.answers.back() : line_.text; }
    Line line_; int colour_ = 1; bool spaces_, answering_ = false, broken_ = false, gap_ = false, named_ = false, only_a_name_ = true;
};

class Log {
public:
    static constexpr std::size_t most = 500, longest = 2000;         // lines, and bytes of one
    int changes = 0;                                                 // for whoever draws or keeps it

    // `where`: the place's name. `fresh`: the player has walked since the last line.
    void say(Line, const std::string& where, bool fresh);
    void happened(const std::string& what);                          // "Save loaded"; the next line begins a conversation
    void answer(int number);                                         // from 1; 0: none of them
    void moved_on() { waiting_ = false; }
    // The game went back in time: what was said after that moment hasn't been said.
    std::uint64_t moment() const { return first_ + lines_.size(); }
    void back_to(std::uint64_t moment);

    // As it is read: parts of one sentence that came as several subtitles are one line.
    std::vector<Line> lines() const;
    bool empty() const { return lines_.empty(); }
    void read(std::istream&);
    void write(std::ostream&) const;
private:
    void add(Line);
    std::deque<Line> lines_; std::uint64_t first_ = 0; bool waiting_ = false, begin_ = true;
};

} // namespace ed::talk
