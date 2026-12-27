// Where every setting stands, in the launcher and in the in-game menu alike.
#pragma once
#include "menu_window.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace ed::window {

enum Tab { play, picture, sound, controls, game, battle, extras, mods };
inline const std::vector<std::string> tab_names{"Play", "Picture", "Sound", "Controls", "Game", "Battle", "Extras", "Mods"};
struct Standing { Tab tab; int order; const char* heading; };

// `id` is the setting's name, in the menu's list with "rule." or "host." before it.
inline Standing standing(std::string_view id, std::string_view section) {
    struct Known { std::string_view id; Tab tab; const char* heading; };
    static constexpr Known known[] = {
        {"quick_save", play, "Quick saves"}, {"quick_load", play, "Quick saves"}, {"slots", play, "Quick saves"},
        {"story", play, "Your journey"}, {"party", play, "Your journey"}, {"guide", play, "Your journey"}, {"atlas", play, "Your journey"}, {"notes", play, "Your journey"}, {"talk", play, "Your journey"}, {"statistics", play, "Your journey"}, {"jukebox", play, "Your journey"}, {"films", play, "Your journey"},
        {"note.sign", play, "Your note"},
        {"language", play, "The game"}, {"screenshot", play, "The game"}, {"undo", play, "The game"}, {"recommended", play, "The game"}, {"originals", play, "The game"}, {"launcher", play, "The game"}, {"quit", play, "The game"},
        {"port_view", picture, "Window"}, {"fullscreen", picture, "Window"}, {"vsync", picture, "Window"}, {"drawing", picture, "Window"}, {"shader", picture, "Window"}, {"filter_strength", picture, "Window"}, {"fill_sides", picture, "Window"},
        {"internal_resolution", picture, "Dots and letters"}, {"pixel_style", picture, "Dots and letters"}, {"sharp_letters", picture, "Dots and letters"}, {"smooth_motion", picture, "Dots and letters"},
        {"colours", picture, "Colours"}, {"colour_filter", picture, "Colours"}, {"less_flashing", picture, "Colours"},
        {"play_timer", picture, "Shown on top"}, {"show_fps", picture, "Shown on top"}, {"show_boxes", picture, "Shown on top"}, {"compare_looks", picture, "Shown on top"},
        {"walk_speed_percent", game, "Walking about"}, {"always_run", game, "Walking about"}, {"encounter_percent", game, "Walking about"}, {"skip_weak_encounters", game, "Walking about"}, {"mouse", game, "Walking about"},
        {"instant_text", game, "Less waiting"}, {"skip_voices", game, "Less waiting"}, {"disc_speed", game, "Less waiting"}, {"pause_away", game, "Less waiting"},
        {"explain", game, "Help"}, {"shop_compare", game, "Help"}, {"talk_log", game, "Help"}, {"shared_bag", game, "Help"}, {"sort_bags", game, "Help"}, {"story_so_far", game, "Help"},
        {"live_map", game, "Maps"}, {"goal_help", game, "Maps"}, {"map_look", game, "Maps"}, {"map_chests", game, "Maps"}, {"map_notes", game, "Maps"}, {"guide_map", game, "Maps"}, {"map_corner", game, "Maps"}, {"map_size", game, "Maps"},
        {"resume", game, "Going back and on"}, {"after_ending", game, "Going back and on"}, {"rewind", game, "Going back and on"}, {"debug_menu", game, "Going back and on"},
        {"original_code", extras, "Unfinished parts"},
        {"battle_speed", battle, "Battles"}, {"control_allies", battle, "Battles"}, {"dragon_attacks", battle, "Battles"}, {"enemy_hp", battle, "Battles"}, {"party_initiative_bonus", battle, "Battles"}, {"hit_bonus", battle, "Battles"}, {"escape_bonus", battle, "Battles"},
        {"party_damage_percent", battle, "Your side"}, {"party_magic_damage_percent", battle, "Your side"}, {"party_action_points_percent", battle, "Your side"},
        {"enemy_damage_percent", battle, "Enemies"}, {"enemy_magic_damage_percent", battle, "Enemies"}, {"enemy_action_points_percent", battle, "Enemies"}, {"enemy_hp_percent", battle, "Enemies"}, {"enemy_attack_percent", battle, "Enemies"},
        {"enemy_defense_percent", battle, "Enemies"}, {"most_enemies", battle, "Enemies"},
    };
    if (id == "story.off") return {Tab(-1), 0, ""};                  // on no page while it is switched off
    if (id == "resume") return {play, -1, ""};                      // the menu's first line, not the setting of that name
    if (id.starts_with("rule.") || id.starts_with("host.")) id.remove_prefix(5);
    for (int i = 0; i < int(std::size(known)); ++i) if (known[i].id == id) return {known[i].tab, i, known[i].heading};
    const int after = int(std::size(known));                         // new ones stay in their order, below the others
    if (section == "Sound") return {sound, after, "Volume"};
    if (section == "Rewards") return {battle, after, "Rewards"};
    if (section == "Randomizer") return {extras, after, "Randomizer"};
    if (section == "Original mistakes") return {extras, after + 1, "Mistakes of the original"};
    if (section == "Mods") return {mods, after, "Folders in mods"};
    return {section == "Video" ? picture : section == "Battle" ? battle : section == "System" ? play : game, after, "More"};
}

// How a setting with these choices is drawn.
inline Line setting_line(const Standing& where, std::string label, const std::vector<std::string>& choices, int at, int original = -1) {
    Line line; line.heading = where.heading; line.label = std::move(label); line.at = at; line.last = int(choices.size()) - 1;
    if (at >= 0 && at <= line.last) line.value = choices[std::size_t(at)];
    if (original >= 0 && original <= line.last) { line.original = original; line.original_name = choices[std::size_t(original)]; }
    const auto percent = std::count_if(choices.begin(), choices.end(), [](const std::string& c) { return c.ends_with('%'); });
    line.kind = choices.size() == 2 && choices[0] == "Off" && choices[1] == "On" ? Line::on_off : percent > 3 ? Line::amount : Line::choice;
    return line;
}

// What the help line says after a step was taken back. `back_to`: the value, if it was one setting.
inline std::string undone(const std::string& what, const std::string& back_to) { return say("Undone") + ": " + say(what) + (back_to.empty() ? "" : ", " + say("back to") + " " + say(back_to)); }

// What the window itself can do, in the order of their numbers in menu-choices.txt.
inline const std::vector<std::string> widescreen_choices{"Off", "16:9", "21:9", "Fit window", "32:9"},
    shader_choices{"Off", "Sharp", "CRT", "Smooth", "LCD", "Mono", "CRT mask", "Fine lines", "Old television", "Handheld", "Arcade", "Soft", "CRT, glowing", "CRT, curved glass", "LCD, coloured cells"};
inline constexpr const char* shader_names[]{"off", "sharp", "crt", "smooth", "lcd", "mono", "crt-mask", "fine-lines", "television", "handheld", "arcade", "soft", "crt-glow", "crt-curved", "lcd-cells"};      // in options.txt

} // namespace ed::window
