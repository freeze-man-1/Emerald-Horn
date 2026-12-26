// "The story so far": which of the sentences in story_so_far.inc tell of something that has
// happened, going by the notes that the game itself makes of the story. Only what is noted is
// told, so nothing can be given away, whatever the order in which the player did things.
#pragma once
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace ed::recap {

struct Happening {
    enum Kind { chapter, told, brief, aside } kind;                  // see story_so_far.inc
    int note; const char* text;                                      // note: guide::flag_number(...)
};
std::span<const Happening> everything();                             // in the order of the story

struct Chapter { const char* title; std::vector<const char*> lines; };
// `noted` answers for a flag_number. Empty before the story has begun.
std::vector<Chapter> so_far(const std::function<bool(int)>& noted);
// The last few lines of it, the newest at the end.
std::vector<const char*> lately(const std::vector<Chapter>&, std::size_t most);

} // namespace ed::recap
