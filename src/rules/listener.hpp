// Somebody who listens to what the game says while it says it (the conversation
// log). The routines that tell texts call it where they know the whole of one.
#pragma once
#include <string>

namespace pce { struct Bus; struct Cpu; }

namespace ed::talk {

class Listener {
public:
    virtual ~Listener() = default;
    virtual void text_begins(pce::Bus&, const pce::Cpu&) = 0;        // in a window; it is ready to be told
    virtual void subtitle(const std::string& bytes, bool of_a_film) = 0;       // is shown now; \r: its second line
    virtual void answer(int number) = 0;                             // of a list in a text, from 1; 0: left without one
    virtual void player_walks() = 0;
    virtual void happened(const char* what, bool new_game = false) = 0;      // to the game itself: a save was loaded
};
inline Listener* listener = nullptr;

// Subtitles are written out of sight before they are shown: they wait here meanwhile.
struct NextSubtitle {
    std::string text;
    void show(bool of_a_film) { if (!text.empty() && listener) listener->subtitle(text, of_a_film); text.clear(); }
};
inline NextSubtitle next_subtitle;

} // namespace ed::talk
