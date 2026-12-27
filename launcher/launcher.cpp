// The launcher: a window in the style of the game's own menu. It does the one-time
// setup, offers every setting the in-game menu (F1) has, and starts the game, which
// is a program of its own. What is chosen here goes into the same file as there.
#define SDL_MAIN_HANDLED
#include "../src/port/data_folder.hpp"
#include "../src/port/language.hpp"
#include "../src/port/settings.hpp"
#include "../src/rules/undo.hpp"
#include "../src/window/pages.hpp"
#include "languages.hpp"
#include "process.hpp"
#include "setup.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef _WIN32
#include <shellapi.h>
#endif
#include "pce/controller_drivers.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

extern "C" const unsigned char ed_font_begin[];

namespace {

namespace fs = std::filesystem; namespace window = ed::window;
using window::Line;

#ifdef PUBLIC_EDITION
constexpr const char* title = "Emerald Horn";
#else
constexpr const char* title = "Emerald Dragon";
#endif

std::string utf8(const fs::path& p) { const auto s = p.u8string(); return {s.begin(), s.end()}; }
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

// Everything the player can choose, as the files and the menu have it.
class Choices {
public:
    explicit Choices(const fs::path& root) : folder_(root / "mods"), root_(root) { read(); }
    void read() {
        tuning_ = {}; extra_ = {}; settings = ed::all_settings(tuning_, extra_); std::vector<ed::Look> looks;
        const auto add = [&](const fs::path& in) { ed::read_rules_file(in / "battle-rules.txt", settings); std::ifstream file(in / "colours.txt"); ed::read_looks(file, looks); };      // the game says what is wrong with a file
        add(folder_); mods.load(folder_); for (const auto& mod : mods.mods) if (mod.on) add(mods.folder(mod.name));
        for (auto& s : settings) if (std::string_view(s.name) == "colours") for (const auto& l : looks) s.choices.push_back({l.name, ed::look_number(l.name)});
        kept.load(folder_ / ed::MenuChoices::file_name);
        for (const auto& s : settings) if (const auto found = kept.values.find(s.name); found != kept.values.end()) *s.value = unsigned(std::clamp(found->second, s.low, s.high));
        shader_ = 0; std::ifstream options(root_ / "options.txt"); std::string word;
        while (options >> word) { if (word[0] == '#') { std::getline(options, word); continue; } if (word == "--display-shader" && options >> word) for (std::size_t i = 0; i < std::size(window::shader_names); ++i) if (word == window::shader_names[i]) shader_ = long(i); }
    }
    long get(const std::string& name, long otherwise = 0) const { const auto found = kept.values.find(name); return found == kept.values.end() ? otherwise : found->second; }
    long shader() const { return std::clamp(get("shader", shader_), 0L, long(window::shader_choices.size()) - 1); }
    void set(const std::string& name, long value) {
        long before = name == "shader" ? shader() : get(name); for (const auto& s : settings) if (name == s.name) { before = *s.value; *s.value = unsigned(value); }
        undo.note(name, before, value); kept.set(name, value);
    }
    void set_mod(const std::string& name, bool on) { undo.note("mod." + name, !on, on); mods.set(name, on); }
    // How the menu calls a value; empty for keys and languages, which it has no list of.
    std::string name_of(const std::string& name, long value) const {
        for (const auto& s : settings) if (name == s.name) for (const auto& [label, v] : s.choices) if (long(v) == value) return label;
        for (const auto& [id, list] : {std::pair("shader", &window::shader_choices), {"widescreen", &window::widescreen_choices}}) if (name == id && value >= 0 && value < long(list->size())) return (*list)[std::size_t(value)];
        if (name == "built_in_card") return value ? "Built in" : "Yours";
        return name == "fullscreen" || name == "launcher_skip" || name.starts_with("mod.") ? value ? "On" : "Off" : "";
    }
    ed::Undo undo;                                                   // what is set between its begin and end is one step
    std::vector<ed::Setting> settings; ed::ModFolders mods; ed::MenuChoices kept;
private:
    ed::Tuning tuning_; ed::ExtraSettings extra_; fs::path folder_, root_; long shader_ = 0;
};

// The buttons of the game. The numbers are SDL's; see DesktopHost::bind_control.
struct Buttons {
    static constexpr const char* names[] = {"I (talk, confirm)", "II (menu, cancel)", "Select", "Run", "Up", "Right", "Down", "Left"};
    static constexpr int keys[] = {SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RETURN, SDL_SCANCODE_UP, SDL_SCANCODE_RIGHT, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT},
        pad[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
              SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT};
    // After those of the game: what DesktopHost::bind_hotkey calls chosen_hotkeys. On a gamepad
    // most of them have a combination with Back; a button of their own comes on top of it.
    static constexpr int of_the_game = 8, count = 16;
    static constexpr const char* more[] = {"Save state", "Load state", "Fast-forward", "Go back in time", "Screenshot", "Map", "Atlas", "Note on the map"};
    static constexpr int more_keys[] = {SDL_SCANCODE_F5, SDL_SCANCODE_F9, SDL_SCANCODE_TAB, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_F12, SDL_SCANCODE_M, SDL_SCANCODE_N, SDL_SCANCODE_B},
        more_pad[] = {-1, -1, -1, -1, -1, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_WEST};
    static constexpr const char* with_back[] = {"Back + RB", "Back + LB", "Back + RT", "Back + LT", "Back + Y / Triangle", "none", "none", "none"};
    static constexpr int left_trigger = 32, right_trigger = 33;
    static const char* label(int button) { return button < of_the_game ? names[button] : more[button - of_the_game]; }
    static std::string kept_as(bool on_pad, int button) { if (button >= of_the_game) return std::string("hotkey_") + (on_pad ? "pad_" : "key_") + std::to_string(button - of_the_game); return std::string("control_") + (on_pad ? "pad_" : "key_") + std::to_string(button); }
    static int now(const Choices& c, bool on_pad, int button) {
        if (button >= of_the_game) {                                 // one that is newer than the player's choice of keys gives way to it
            const int usual = on_pad ? more_pad[button - of_the_game] : more_keys[button - of_the_game], chosen = int(c.get(kept_as(on_pad, button), -2)); if (chosen != -2) return chosen;
            for (int i = 0; i < count; ++i) if (i != button && usual >= 0 && c.get(kept_as(on_pad, i), -2) == usual) return -1; return usual;
        }
        return int(c.get(kept_as(on_pad, button), on_pad ? pad[button] : keys[button]));
    }
    static std::string shown(const Choices& c, bool on_pad, int button) { const int at = now(c, on_pad, button); return at < 0 ? on_pad && button >= of_the_game ? with_back[button - of_the_game] : "none" : name(on_pad, at); }
    static std::string name(bool on_pad, int control) {
        if (!on_pad) { const char* n = SDL_GetScancodeName(SDL_Scancode(control)); return n && *n ? n : "key " + std::to_string(control); }
        static constexpr const char* all[] = {"A / Cross", "B / Circle", "X / Square", "Y / Triangle", "Back", "Guide", "Start", "Left stick", "Right stick", "LB", "RB", "Up", "Down", "Left", "Right"};
        if (control == left_trigger || control == right_trigger) return control == left_trigger ? "LT" : "RT";
        return control >= 0 && control < 15 ? all[control] : "button " + std::to_string(control);
    }
    // Those of the menu and the window; the others can be moved.
    static bool reserved(int key) { for (const int k : {SDL_SCANCODE_F1, SDL_SCANCODE_F8, SDL_SCANCODE_F11, SDL_SCANCODE_SPACE, SDL_SCANCODE_ESCAPE}) if (k == key) return true; return false; }
    // A direction of the D-pad as the player has set it.
    static int direction(const Choices& c, int control) {
        if (control >= SDL_GAMEPAD_BUTTON_DPAD_UP && control <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) for (int i = 4; i < 8; ++i) if (now(c, true, i) == control) return pad[i];
        return control;
    }
    // One that is in use already swaps places, within the game's own eight or within the others.
    static bool bind(Choices& c, bool on_pad, int button, int control) {
        const bool game = button < of_the_game; const int from = game ? 0 : of_the_game, to = game ? of_the_game : count; if (on_pad && (game ? control >= left_trigger : control == SDL_GAMEPAD_BUTTON_BACK)) return false;      // Back is held for the combinations
        int all[count]; for (int i = 0; i < count; ++i) all[i] = now(c, on_pad, i);
        for (int i = 0; i < count; ++i) if ((i < from || i >= to) && control >= 0 && all[i] == control) return false;
        for (int i = from; i < to; ++i) if (i != button && control >= 0 && all[i] == control) all[i] = all[button];
        for (int i = from; i < to; ++i) c.undo.note(kept_as(on_pad, i), now(c, on_pad, i), i == button ? control : all[i]);
        all[button] = control; for (int i = from; i < to; ++i) c.kept.set(kept_as(on_pad, i), all[i]);
        return true;
    }
};

class Launcher {
public:
    // `at_once`: straight into the game, if it is set up.
    Launcher(fs::path root, bool at_once, std::vector<fs::path> more) : at_once_(at_once), root_(std::move(root)), data_(ed::data_folder(root_)), screenshots_(data_ == root_ / "data" ? root_ / "screenshots" : data_ / "screenshots"), log_(data_ / (ed::looked_after() ? "last-run.log" : "last-run.txt")), more_(std::move(more)), choices_(root_), letters_(ed_font_begin), menu_(letters_) {
        if (!setup::done(data_)) files_ = setup::look_for_files(root_);
    }
    ~Launcher() { if (work_.joinable()) work_.join(); if (texture_) SDL_DestroyTexture(texture_); if (renderer_) SDL_DestroyRenderer(renderer_); if (window_) SDL_DestroyWindow(window_); for (auto* p : pads_) SDL_CloseGamepad(p); SDL_Quit(); }

    int run() {
        const bool ready = setup::done(data_), at_once = ready && choices_.get("launcher_skip") && !shift_held() && fs::exists(data_ / "japanese.dif");
        if (at_once || (ready && at_once_)) { start_game(); if (!shown_) return result_; }
        open(); find_what_is_missing(); speak(); refresh();
        while (!quit_) {
            SDL_Event e; bool any = SDL_WaitEventTimeout(&e, working_ ? 30 : 250); while (any) { event(e); any = SDL_PollEvent(&e); }
            if (working_) look_at_work();
            if (dirty_ || working_) draw();
        }
        return result_;
    }

private:
    struct Entry { Line line; std::string help; std::function<void(int)> change; };         // -1: left, 1: right, 0: Enter
    enum class Screen { menu, setup, working, problem, told, originals, recommended };

    bool at_once_; fs::path root_, data_, screenshots_, log_; std::vector<fs::path> more_; Choices choices_; window::Letters letters_; window::MenuWindow menu_; std::optional<window::SavedParty> saved_;
    SDL_Window* window_ = nullptr; SDL_Renderer* renderer_ = nullptr; SDL_Texture* texture_ = nullptr; std::vector<SDL_Gamepad*> pads_;
    Screen screen_ = Screen::menu; int tab_ = window::play, selected_ = 0; std::vector<Entry> entries_; std::string problem_, note_; languages::Lines told_; int told_line_ = 0;
    bool new_game_ = false, quit_ = false, dirty_ = true, shown_ = false, pad_used_ = false; int result_ = 0; std::optional<std::pair<bool, int>> waiting_;      // for a key or button: on the pad?, which
    setup::Files files_; std::thread work_; bool working_ = false; std::mutex lock_; std::string doing_, went_wrong_, picked_; double part_ = 0; bool finished_ = false; int stick_ = 0;

    static bool shift_held() {
#ifdef _WIN32
        return GetAsyncKeyState(VK_SHIFT) & 0x8000;
#else
        return false;
#endif
    }

    // --- the window

    void open() {
        if (shown_) return;
        SDL_SetAppMetadata(title, nullptr, nullptr);
        pce::controllers::choose_drivers();
        if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("No window could be opened: ") + SDL_GetError());
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        int w = 1200, h = 750; SDL_Rect room{}; if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room)) { const double fit = std::min({1.0 * room.w * 0.92 / w, 1.0 * room.h * 0.88 / h, std::max(1.0, room.h * 0.72 / h)}); w = int(w * fit); h = int(h * fit); }
        window_ = SDL_CreateWindow(title, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY); if (!window_) throw std::runtime_error(std::string("No window could be opened: ") + SDL_GetError());
        SDL_SetWindowMinimumSize(window_, 640, 480); renderer_ = SDL_CreateRenderer(window_, nullptr); if (!renderer_) throw std::runtime_error(std::string("Nothing could be drawn: ") + SDL_GetError());
        SDL_SetRenderVSync(renderer_, 1); shown_ = true;
    }
    void look_at_data() { menu_.art = window::read_art(data_ / "ed_en_02.iso"); saved_ = window::newest_save(data_ / "ed_en_02.iso", data_ / "save.bram"); }
    void find_what_is_missing() {
        if (!setup::done(data_)) { screen_ = Screen::setup; if (!files_.image.empty() && !files_.patch.empty()) selected_ = 2; return; }
        look_at_data(); std::error_code none; if (fs::exists(data_ / "japanese.dif", none)) return;
        fs::path image; setup::each_file(root_, [&](const fs::path& p, setup::u64 size) { if (size == setup::image_size && image.empty()) image = p; });
        if (!image.empty()) begin([this, image](const setup::Report& report) { setup::add_japanese(image, data_, report); });
    }

    // --- what takes time runs beside the window

    void begin(std::function<void(const setup::Report&)> what) {
        if (work_.joinable()) work_.join();
        doing_.clear(); went_wrong_.clear(); part_ = 0; finished_ = false; working_ = true; screen_ = Screen::working; refresh();
        work_ = std::thread([this, what] {
            std::string wrong;
            try { what([this](const std::string& doing, double part) { const std::lock_guard hold(lock_); doing_ = doing; part_ = part; }); } catch (const std::exception& e) { wrong = e.what(); }
            const std::lock_guard hold(lock_); went_wrong_ = wrong; finished_ = true;
        });
    }
    void look_at_work() {
        std::string wrong; { const std::lock_guard hold(lock_); if (!finished_) return; wrong = went_wrong_; }
        work_.join(); working_ = false; look_at_data(); selected_ = 0;
        if (!wrong.empty()) show_problem(wrong); else if (!told_.empty()) { screen_ = Screen::told; told_line_ = 0; refresh(); } else { screen_ = setup::done(data_) ? Screen::menu : Screen::setup; tab_ = window::play; refresh(); }
    }
    template <class F> void tell(F what) { try { told_ = what(); screen_ = Screen::told; told_line_ = selected_; selected_ = 0; refresh(); } catch (const std::exception& e) { show_problem(e.what()); } }
    void speak() { ed::language::use(root_ / "languages", unsigned(std::max(0L, choices_.get("language")))); window::in_other_words = &ed::language::say; look_at_data(); }
    void show_problem(std::string what) { problem_ = std::move(what); screen_ = Screen::problem; selected_ = 0; refresh(); }

    // --- the game

    std::vector<fs::path> arguments() const {
        const bool card = fs::exists(data_ / "syscard.pce") && !choices_.get("built_in_card");
        std::vector<fs::path> a{"--system-card-reset", "super", card ? data_ / "syscard.pce" : fs::path("free"), "9000000000000000", "9000000000000000000", "hybrid",
            "--disc", data_ / "ed_en.cue", "--bram", data_ / "save.bram", "--bram-live", data_ / "save.bram", "--joypad", "2", "--joypad-region", "usa",
            "--video-output", "continuous", "--audio-output", "on", "--cd-unknown-status", "gear-good",
            "--input-profile", root_ / "input.json", "--quick-state-dir", data_ / "quicksave", "--screenshot-dir", screenshots_,
            "--marks-dir", data_ / "marks", "--language-data", data_ / "japanese.dif", "--from-launcher", "on"};
        if (new_game_) { a.push_back("--new-game"); a.push_back("on"); }
#ifndef PUBLIC_EDITION
        unsigned n = 1; char name[32]; do std::snprintf(name, sizeof name, "play-%04u.jsonl", n++); while (fs::exists(root_ / "playlogs" / name));
        a.push_back("--residual-log"); a.push_back(root_ / "playlogs" / name);
#endif
        if (fs::exists(root_ / "mods" / "battle-rules.txt")) { a.push_back("--battle-rules-file"); a.push_back(root_ / "mods" / "battle-rules.txt"); }
        std::ifstream options(root_ / "options.txt"); std::string word;
        while (options >> word) { if (word[0] == '#') { std::getline(options, word); continue; } a.push_back(word); }
        if (const char* mode = std::getenv("RECOMPLAUNCHER_MODE"); mode && std::string_view(mode) == "bigpicture" && !choices_.kept.values.contains("fullscreen")) { a.push_back("--fullscreen"); a.push_back("on"); }
        a.insert(a.end(), more_.begin(), more_.end()); return a;
    }
    int play(const std::vector<fs::path>& with) {
#ifdef _WIN32
        const auto game = root_ / "EmeraldDragonGame.exe";
#else
        const auto game = root_ / "EmeraldDragonGame";
#endif
        process::Running running(game, with, log_);
        for (;;) { if (const auto code = running.ended(shown_ ? 50 : 1000)) return *code; if (shown_) { SDL_Event e; while (SDL_PollEvent(&e)) {} } }
    }
    void start_game(bool anew = false) {
        new_game_ = anew;
        for (const auto& folder : {data_ / "quicksave", data_ / "marks", screenshots_}) fs::create_directories(folder);
#ifndef PUBLIC_EDITION
        fs::create_directories(root_ / "playlogs");
#endif
        for (auto* p : pads_) SDL_CloseGamepad(p); pads_.clear(); if (shown_) SDL_HideWindow(window_);
        int code = 1; std::string wrong;
        try {
            do code = play(arguments()); while (code == ed::language::start_again_code && !(new_game_ = false));
            // Some graphics drivers can't do the shaders. The plain picture always works.
            if (code && code != ed::language::to_launcher_code) {
                std::ifstream log(log_); const std::string why((std::istreambuf_iterator<char>(log)), {});
                if (why.find("shader") != std::string::npos) { auto a = arguments(); if (const auto shader = std::find(a.begin(), a.end(), fs::path("--display-shader")); shader != a.end()) a.erase(shader, shader + 2); a.push_back("--menu-shader"); a.push_back("off"); code = play(a); }
            }
            if (code && code != ed::language::to_launcher_code) {
                std::ifstream log(log_); const std::string why((std::istreambuf_iterator<char>(log)), {}), stopped = "Original code is set to Stop. ";
                if (const auto at = why.find(stopped); at != std::string::npos) wrong = "The game reached original code at " + why.substr(at + stopped.size(), 7) + ", which has no C++ yet. To play on, set Original code (page Extras) to Report.";
            }
        } catch (const std::exception& e) { wrong = e.what(); }
        if (!code) { quit_ = true; return; }
        open(); SDL_ShowWindow(window_); SDL_RaiseWindow(window_); choices_.undo = {}; choices_.read(); speak(); open_pads(); tab_ = window::play; selected_ = 0; screen_ = Screen::menu;
        if (code != ed::language::to_launcher_code) { result_ = code; show_problem(!wrong.empty() ? wrong : "The game stopped with an error (code " + std::to_string(code) + "). Details are in " + utf8(log_.filename()) + ", in the folder " + utf8(data_.filename()) + "."); } else refresh();
    }

    // --- what stands on the pages

    void open_folder(const fs::path& what) { std::error_code none; if (!what.has_extension()) fs::create_directories(what, none); auto path = utf8(what); std::replace(path.begin(), path.end(), '\\', '/'); SDL_OpenURL(((path.starts_with('/') ? "file://" : "file:///") + path).c_str()); }
    void add(Line line, std::string help, std::function<void(int)> change) { entries_.push_back({std::move(line), std::move(help), std::move(change)}); }
    void action(const char* heading, std::string label, std::string value, std::string help, std::function<void()> what) { Line l; l.heading = heading; l.label = std::move(label); l.value = std::move(value); add(std::move(l), std::move(help), [what](int by) { if (!by) what(); }); }
    // A setting with these choices; `set` gets the number of the new one. `original`: which one is the original game's, or -1.
    void setting(const window::Standing& where, std::string label, const std::vector<std::string>& names, int at, std::string help, std::function<void(int)> set, int original = -1) {
        const int last = int(names.size()) - 1;
        add(window::setting_line(where, std::move(label), names, at, original), std::move(help), [=](int by) { const int to = by ? std::clamp(at + by, 0, last) : at == last ? 0 : at + 1; if (to != at) set(to); });
    }
    void refresh() {
        entries_.clear(); dirty_ = true;
        if (screen_ == Screen::setup) setup_lines();
        else if (screen_ == Screen::problem) action("", "Back", "", problem_, [this] { screen_ = setup::done(data_) ? Screen::menu : Screen::setup; refresh(); });
        else if (screen_ == Screen::told) {
            action("", "Back", "", "", [this] { screen_ = Screen::menu; told_.clear(); selected_ = told_line_; refresh(); });
            action("", "Open the folder", "", "", [this] { open_folder(root_ / "languages"); });
            for (const auto& t : told_) { Line l; l.kind = Line::note; l.heading = " "; l.label = t; add(std::move(l), "", [](int) {}); }
        } else if (screen_ == Screen::originals) {
            const char* what = "Language, System Card and keys stay. Mods are switched off"; const auto back = [this] { screen_ = Screen::menu; selected_ = told_line_; refresh(); };
            action("Set everything to original?", "No, keep my settings", "", what, back);
            action("Set everything to original?", "Yes", "", what, [this, back] {
                choices_.undo.rename("Set everything to original");
                for (const auto& s : choices_.settings) if (const auto original = ed::original_value(s.name)) choices_.set(s.name, *original);
                for (const char* name : {"widescreen", "shader"}) choices_.set(name, *ed::original_value(name));
                const auto mods = choices_.mods.mods; for (const auto& mod : mods) if (mod.on) choices_.set_mod(mod.name, false);
                choices_.read(); back(); });
        } else if (screen_ == Screen::recommended) {
            const auto back = [this] { screen_ = Screen::menu; selected_ = told_line_; refresh(); }; std::vector<std::pair<const ed::Setting*, unsigned>> changes;
            for (const auto& r : ed::recommended_extras) for (const auto& s : choices_.settings) if (std::string_view(s.name) == r.name && ed::still_to_do(r, *s.value)) changes.push_back({&s, r.value});
            if (changes.empty()) { action("All of them are on already", "Back", "", "", back); return; }
            action("Turn on the recommended extras?", "No, leave everything as it is", "", "Go down to see the whole list", back);
            action("Turn on the recommended extras?", "Yes, turn these on", "", "Undo takes all of it back in one step", [this, back, changes] { choices_.undo.rename("Recommended extras"); for (const auto& [s, value] : changes) choices_.set(s->name, value); back(); });
            for (const auto& [s, value] : changes) action("This is what changes", s->label, choices_.name_of(s->name, value), s->help, [] {});
        } else if (screen_ == Screen::menu) { if (tab_ == window::play) play_lines(); else if (tab_ == window::controls) control_lines(); else setting_lines(); }
        selected_ = std::clamp(selected_, 0, std::max(0, int(entries_.size()) - 1));
    }
    void setup_lines() {
        const bool english = !files_.patch.empty();
        action("First, once", "Disc image", files_.image.empty() ? "Choose..." : utf8(files_.image.filename()), files_.image.empty() ? "Your Emerald Dragon (Japan) (Rev 1), the whole .bin file, or the .cue file with one .bin for each track. You can also drop it on this window." : "Enter: choose another one", [this] { choose_image(); });
        const char* where = "The .xdelta file of version 1.0 by Stargood Translations: the file ending in iso-rev1.xdelta, in the folder auto_patch of its zip. The line below leads to its page";
        action("First, once", "English translation", english ? "Found" : "Choose...", english ? "By Stargood Translations. It is put in during setup" : where, [this] { choose_patch(); });
        if (!english) action("First, once", "Download the translation", "stargood.org", "Free. Opens the page of Stargood Translations in your browser. Extract the zip and choose the file ending in iso-rev1.xdelta, in its folder auto_patch", [] { SDL_OpenURL(setup::PATCH_PAGE); });
        Line begin_line; begin_line.heading = "Then"; begin_line.label = "Set up the game"; begin_line.off = files_.image.empty() || !english;
        add(begin_line, "Takes a minute and about 1 GB. Your disc image isn't changed, and isn't needed afterwards.", [this, english](int by) { if (!by && !files_.image.empty() && english) begin([this](const setup::Report& report) { setup::run(files_, data_, report); }); });
        action("Then", "Quit", "", "", [this] { quit_ = true; });
    }
    void play_lines() {
        std::string newest; if (saved_ && saved_->files) { char time[16]; std::snprintf(time, sizeof time, "  %d:%02d", saved_->minutes / 60, saved_->minutes % 60); newest = saved_->place + time; }
        action("", "Play", newest, newest.empty() ? "Starts the game" : "Starts the game. At the right is your newest save", [this] { start_game(); });
        if (!newest.empty()) action("", "New game", "", "Starts from the beginning. Your saves stay until you save over one", [this] { start_game(true); });
        const bool both = fs::exists(data_ / "japanese.dif"); const window::Standing start{window::play, 0, "Start"};
        std::vector<std::string> names{"English"}; std::vector<long> numbers{0}; if (both) { names.push_back("Japanese"); numbers.push_back(1); }
        for (const auto& f : ed::language::files_in(root_ / "languages")) { names.push_back(f.name); numbers.push_back(long(f.number)); }
        const auto chosen = std::find(numbers.begin(), numbers.end(), choices_.get("language")); const int language = chosen == numbers.end() ? 0 : int(chosen - numbers.begin());
        setting(start, "Language", names, language, both ? "Your saves work in all of them. More can be added: see below" : "For Japanese, copy your disc image (.bin) into this game's folder and open this window again", [this, numbers](int to) { choices_.set("language", numbers[std::size_t(to)]); speak(); refresh(); }, both ? 1 : -1);
        const long resume = choices_.get("resume"); setting(start, "Resume where you quit", {"Off", "On"}, resume != 0, "Goes on at the very moment you left the game", [this](int to) { choices_.set("resume", to); refresh(); }, 0);
        if (fs::exists(data_ / "syscard.pce")) setting(start, "System Card", {"Yours", "Built in"}, choices_.get("built_in_card") != 0, "Yours starts with its own program. Built in is quicker and all C++; a few instruments sound different. Quick saves only load with the same one", [this](int to) { choices_.set("built_in_card", to); refresh(); }, 0);
        setting(start, "Skip this window", {"Off", "On"}, choices_.get("launcher_skip") != 0, "Starts the game at once. Hold Shift while it starts, or choose Back to the launcher in the game's menu (F1), to see this again", [this](int to) { choices_.set("launcher_skip", to); refresh(); });
        action("Start", "Undo the last change", choices_.undo.last() ? choices_.undo.last()->what : "nothing", "Takes back what you changed last, step by step", [this] { take_back(false); });
        action("Start", "Recommended extras", "", "Asks first and shows the list. Nothing that makes fights easier", [this] { screen_ = Screen::recommended; told_line_ = selected_; selected_ = 0; refresh(); });
        action("Start", "Set everything to original", "", "Asks first. Looks, sound and rules as on the console", [this] { screen_ = Screen::originals; told_line_ = selected_; selected_ = 0; refresh(); });
        action("Folders", "Screenshots", "", "Opens the folder with your pictures", [this] { open_folder(screenshots_); });
        action("Folders", "Mods", "", "Opens the folder with the mods. README.txt in it says how to make one", [this] { open_folder(root_ / "mods"); });
        action("Folders", "Save editor", "", "Opens a page in your browser that changes save files", [this] { open_folder(root_ / "save-editor.html"); });
        action("Folders", "Read me", "", "Keys, features and how things work", [this] { open_folder(root_ / "README.txt"); });
        action("Add a language", "Write out all texts", "", "For translators: writes every text of the game into one file, from your own disc", [this] { begin([this](const setup::Report& report) { const auto lines = languages::write_all_texts(root_ / "languages", data_, report); const std::lock_guard hold(lock_); told_ = lines; }); });
        action("Add a language", "Check the languages", "", "How far each language in the folder is, and what the game can't show", [this] { tell([this] { return languages::check(root_ / "languages"); }); });
        action("Add a language", "Make copies for sharing", "", "Copies of the languages that have none of the original's words in them", [this] { tell([this] { return languages::share(root_ / "languages"); }); });
        action("Add a language", "Open the folder", "", "Every .po file in there is a language. README.txt says how to make one", [this] { open_folder(root_ / "languages"); });
        action(" ", "Quit", "", "", [this] { quit_ = true; });
    }
    void control_lines() {
        for (const bool pad : {false, true}) for (int b = 0; b < Buttons::count; ++b) {
            const bool now = waiting_ && *waiting_ == std::pair(pad, b);
            action(pad ? "Gamepad" : "Keyboard", Buttons::label(b), now ? "press it now" : Buttons::shown(choices_, pad, b), now ? (b >= Buttons::of_the_game ? "Esc: keep the old one. Delete: none" : "Esc: keep the old one") : pad ? "Enter: choose another button. The stick always walks" : "Enter: choose another key", [this, pad, b] { waiting_ = std::pair(pad, b); refresh(); });
        }
        action("Both", "Back to the original keys", "", "Z, X, Shift and Enter; A, B, Back and Start", [this] { for (const auto& [name, value] : choices_.kept.values) if (name.starts_with("control_") || name.starts_with("hotkey_")) choices_.undo.note(name, value, -100); for (auto i = choices_.kept.values.begin(); i != choices_.kept.values.end();) i = i->first.starts_with("control_") || i->first.starts_with("hotkey_") ? choices_.kept.values.erase(i) : std::next(i); choices_.kept.set("controls_changed", 0); refresh(); });
    }
    void setting_lines() {
        struct Placed { window::Standing where; std::function<void()> put; }; std::vector<Placed> all;
        const auto place = [&](std::string id, const char* section, std::function<void(const window::Standing&)> put) { const auto where = window::standing(id, section); if (where.tab == tab_) all.push_back({where, [=] { put(where); }}); };
        const auto keep = [this](const char* name) { return [this, name](int to) { choices_.set(name, to); refresh(); }; };
        place("host.port_view", "Video", [=, this](const auto& w) { setting(w, "Widescreen", window::widescreen_choices, int(std::clamp(choices_.get("widescreen"), 0L, 4L)), "Off shows the original picture. Battles, menus and films keep their own width", keep("widescreen"), 0); });
        place("host.fullscreen", "Video", [=, this](const auto& w) { setting(w, "Fullscreen", {"Off", "On"}, choices_.get("fullscreen") != 0, "F11 changes it in the game", keep("fullscreen")); });
        place("host.shader", "Video", [=, this](const auto& w) { setting(w, "Shader", window::shader_choices, int(choices_.shader()), "How the dots are drawn on your screen", keep("shader"), 0); });
        for (const auto& s : choices_.settings) if (!s.choices.empty()) place(std::string("rule.") + s.name, s.section, [this, &s](const auto& w) {
            // A value from the files that isn't offered gets a place of its own.
            std::vector<std::string> names; std::vector<unsigned> values; for (const auto& [n, v] : s.choices) { names.push_back(n); values.push_back(v); }
            auto at = std::find(values.begin(), values.end(), *s.value) - values.begin();
            if (at == std::ptrdiff_t(values.size())) { at = std::upper_bound(values.begin(), values.end(), *s.value) - values.begin(); values.insert(values.begin() + at, *s.value); names.insert(names.begin() + at, std::to_string(*s.value)); }
            const auto original = ed::original_value(s.name); const auto there = original ? std::find(values.begin(), values.end(), unsigned(*original)) : values.end();
            setting(w, s.label, names, int(at), s.help, [this, name = std::string(s.name), values](int to) { choices_.set(name, values[std::size_t(to)]); refresh(); }, there == values.end() ? -1 : int(there - values.begin())); });
        for (const auto& mod : choices_.mods.mods) place("mod." + mod.name, "Mods", [this, mod](const auto& w) { setting(w, mod.name, {"Off", "On"}, mod.on, "A folder in mods", [this, name = mod.name](int to) { choices_.set_mod(name, to != 0); choices_.read(); refresh(); }, 0); });
        std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.where.order < b.where.order; });
        for (const auto& p : all) p.put();
        if (tab_ == window::mods) action("", "Open the folder", "", "Every folder in there is a mod. README.txt says how to make one", [this] { open_folder(root_ / "mods"); });
    }

    // --- choosing the disc image

    static void SDLCALL chosen(void* self, const char* const* files, int) { if (!files || !*files) return; auto* l = static_cast<Launcher*>(self); const std::lock_guard hold(l->lock_); l->picked_ = *files; }
    void choose_image() { static constexpr SDL_DialogFileFilter kinds[] = {{"Disc image", "cue;bin;img"}, {"All files", "*"}}; SDL_ShowOpenFileDialog(&chosen, this, window_, kinds, 2, utf8(root_).c_str(), false); }
    void choose_patch() { static constexpr SDL_DialogFileFilter kinds[] = {{"Patch", "xdelta"}, {"All files", "*"}}; SDL_ShowOpenFileDialog(&chosen, this, window_, kinds, 2, utf8(root_).c_str(), false); }
    void take(const fs::path& file) {
        std::error_code none; const auto size = fs::file_size(file, none);
        if (screen_ != Screen::setup && !(screen_ == Screen::problem && !setup::done(data_))) return;
        if (!none && (file.extension() == ".xdelta" || (size < 64u << 20 && size > 4 && std::ifstream(file, std::ios::binary).get() == 0xD6))) {
            if (setup::file_sha(file) != setup::PATCH_SHA) { show_problem("\"" + utf8(file.filename()) + "\" is another patch. The right one is \"" + setup::PATCH_NAME + "\", in the folder " + setup::PATCH_FOLDER + " of the zip."); return; }
            files_.patch = file; screen_ = Screen::setup; selected_ = files_.image.empty() ? 0 : 2; refresh(); return;
        }
        if (const setup::Image image(file); !image.missing().empty()) { show_problem("\"" + image.missing() + "\" isn't there. The .bin files have to stand beside the .cue file."); return; }
        else if (none || image.size() != setup::image_size) { show_problem("\"" + utf8(file.filename()) + "\" isn't the whole disc image. It needs to be the .bin file of Emerald Dragon (Japan) (Rev 1), about 740 MB, or its .cue file."); return; }
        files_.image = file; screen_ = Screen::setup; selected_ = 2; refresh();
    }

    // --- keys, buttons and the mouse

    void open_pads() { int count = 0; if (auto* ids = SDL_GetGamepads(&count)) { for (int i = 0; i < count; ++i) if (std::none_of(pads_.begin(), pads_.end(), [&](auto* p) { return SDL_GetGamepadID(p) == ids[i]; })) { pce::controllers::set_right(ids[i]); if (auto* p = SDL_OpenGamepad(ids[i])) pads_.push_back(p); } SDL_free(ids); } }
    void show_tab(int tab) { if (screen_ != Screen::menu || tab == tab_) return; tab_ = tab; selected_ = 0; note_.clear(); choices_.undo.moved(); refresh(); }
    void move(int by) { if (entries_.empty()) return; note_.clear(); choices_.undo.moved(); const int n = int(entries_.size()); int tries = n; do selected_ = (selected_ + by + n) % n; while (--tries > 0 && entries_[std::size_t(selected_)].line.kind == Line::note); dirty_ = true; }
    void change(int by) { note_.clear(); if (selected_ < int(entries_.size())) { const auto what = entries_[std::size_t(selected_)].change; choices_.undo.begin(entries_[std::size_t(selected_)].line.label); what(by); choices_.undo.end(); refresh_undo_line(); } dirty_ = true; }
    void refresh_undo_line() { for (auto& e : entries_) if (e.line.label == "Undo the last change") e.line.value = choices_.undo.last() ? choices_.undo.last()->what : "nothing"; }
    // One step back. `by_key`: the line it belongs to becomes the chosen one, if it is on this page.
    void take_back(bool by_key) {
        if (screen_ != Screen::menu) return;
        choices_.undo.cancel(); const auto step = choices_.undo.take(); dirty_ = true; if (!step) { note_ = window::say("Nothing left to undo"); return; }
        for (const auto& c : step->changes) if (c.name.starts_with("mod.")) choices_.set_mod(c.name.substr(4), c.before != 0); else choices_.set(c.name, c.before);
        choices_.read(); speak(); refresh();
        const auto& first = step->changes[0]; const bool key = first.name.starts_with("control_") || first.name.starts_with("hotkey_"), one = step->changes.size() == 1; std::string value = one ? choices_.name_of(first.name, first.before) : "";
        for (std::size_t i = 0; one && !key && i < entries_.size(); ++i) if (entries_[i].line.label == step->what) { if (value.empty()) value = entries_[i].line.value; if (by_key) selected_ = int(i); }
        note_ = window::undone(step->what, value);
    }
    void back() { if (screen_ == Screen::problem) change(0); else if (screen_ == Screen::told) { selected_ = 0; change(0); } else if (screen_ == Screen::menu && tab_ != window::play) show_tab(window::play); else if (!working_) quit_ = true; }
    void next(int by) { constexpr int tabs = window::mods + 1; show_tab((tab_ + by + tabs) % tabs); }
    void bind(bool pad, int control) {
        const auto [on_pad, button] = *waiting_; if (!pad && control == SDL_SCANCODE_ESCAPE) { waiting_.reset(); refresh(); return; }
        const bool none = !pad && control == SDL_SCANCODE_DELETE && button >= Buttons::of_the_game;
        if (!none && (pad != on_pad || (!pad && Buttons::reserved(control)))) return;
        choices_.undo.begin(Buttons::label(button)); if (Buttons::bind(choices_, on_pad, button, none ? -1 : control)) { waiting_.reset(); refresh(); } choices_.undo.end();
    }
    void event(const SDL_Event& e) {
        switch (e.type) {
        case SDL_EVENT_QUIT: if (!working_) quit_ = true; break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_EXPOSED: dirty_ = true; break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: if (screen_ == Screen::setup) { const auto before = files_; files_ = setup::look_for_files(root_); if (!before.image.empty()) files_.image = before.image; if (files_.patch.empty()) files_.patch = before.patch; refresh(); } break;
        case SDL_EVENT_DROP_FILE: if (e.drop.data) take(from_utf8(e.drop.data)); break;
        case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED: std::erase_if(pads_, [](auto* p) { if (SDL_GamepadConnected(p)) return false; SDL_CloseGamepad(p); return true; }); open_pads(); break;
        case SDL_EVENT_KEY_DOWN:
            pad_used_ = false; if (waiting_) { if (!e.key.repeat) bind(false, e.key.scancode); break; }
            switch (e.key.scancode) {
            case SDL_SCANCODE_UP: move(-1); break; case SDL_SCANCODE_DOWN: move(1); break; case SDL_SCANCODE_LEFT: change(-1); break; case SDL_SCANCODE_RIGHT: change(1); break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: case SDL_SCANCODE_Z: if (!e.key.repeat) change(0); break;
            case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: case SDL_SCANCODE_X: if (!e.key.repeat) back(); break;
            case SDL_SCANCODE_U: if (!e.key.repeat) take_back(true); break;
            case SDL_SCANCODE_Q: case SDL_SCANCODE_PAGEUP: next(-1); break; case SDL_SCANCODE_E: case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_TAB: next(1); break;
            default: break;
            } break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            pad_used_ = true; if (waiting_) { bind(true, e.gbutton.button); break; }
            switch (Buttons::direction(choices_, e.gbutton.button)) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: move(-1); break; case SDL_GAMEPAD_BUTTON_DPAD_DOWN: move(1); break; case SDL_GAMEPAD_BUTTON_DPAD_LEFT: change(-1); break; case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: change(1); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: change(0); break; case SDL_GAMEPAD_BUTTON_EAST: back(); break;
            case SDL_GAMEPAD_BUTTON_WEST: take_back(true); break; case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: next(-1); break; case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: next(1); break;
            case SDL_GAMEPAD_BUTTON_START: if (screen_ == Screen::menu) start_game(); break;
            default: break;
            } break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (waiting_ && e.gaxis.value > 16384 && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) { bind(true, e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? Buttons::left_trigger : Buttons::right_trigger); break; }
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY && !waiting_) { const int now = e.gaxis.value < -18000 ? -1 : e.gaxis.value > 18000 ? 1 : std::abs(int(e.gaxis.value)) < 9000 ? 0 : stick_; if (now != stick_) { stick_ = now; if (now) { pad_used_ = true; move(now); } } } break;
        case SDL_EVENT_MOUSE_WHEEL: if (!waiting_) move(e.wheel.y > 0 ? -1 : 1); break;
        case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            if (waiting_) break;
            const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN; if (click && e.button.button == SDL_BUTTON_RIGHT) { back(); break; } if (click && e.button.button != SDL_BUTTON_LEFT) break;
            const float dense = SDL_GetWindowPixelDensity(window_); const auto spot = menu_.at(int((click ? e.button.x : e.motion.x) * dense), int((click ? e.button.y : e.motion.y) * dense));
            if (click && spot.tab >= 0) show_tab(spot.tab); else if (spot.line >= 0 && spot.line < int(entries_.size())) { if (selected_ != spot.line) { selected_ = spot.line; note_.clear(); choices_.undo.moved(); dirty_ = true; } if (click) change(spot.step); } break; }
        default: break;
        }
        std::string picked; { const std::lock_guard hold(lock_); picked.swap(picked_); } if (!picked.empty()) take(from_utf8(picked));
    }

    // --- the picture

    void draw() {
        if (!shown_ || quit_) return;
        int w = 0, h = 0; SDL_GetRenderOutputSize(renderer_, &w, &h); if (w < 64 || h < 64) return;
        window::Page page; page.pattern = &menu_.art.marble; page.selected = selected_; for (const auto& e : entries_) page.lines.push_back(e.line);
        if (screen_ == Screen::menu) { page.tabs = window::tab_names; page.tab = tab_; }
        else if (screen_ == Screen::setup) page.title = "Welcome"; else if (screen_ == Screen::problem) page.title = "Something is in the way"; else if (screen_ == Screen::told) page.title = "Languages"; else if (screen_ == Screen::originals) page.title = "The original game"; else if (screen_ == Screen::recommended) page.title = "Recommended extras";
        else { const std::lock_guard hold(lock_); page.title = "One moment"; page.progress = float(part_); page.help = doing_; }
        if (selected_ < int(entries_.size())) page.help = entries_[std::size_t(selected_)].help; page.note = note_;
        if (screen_ != Screen::working) {
            const std::string undo = screen_ == Screen::menu && choices_.undo.last() ? pad_used_ ? "X: undo    " : "U: undo    " : "";
            page.keys = pad_used_ ? "D-pad: choose, change    A: change    " + std::string(screen_ == Screen::menu ? "LB / RB: page    " + undo + "Start: play" : "B: back")
                : "Arrows: choose, change    " + std::string(screen_ == Screen::menu ? "Q / E: page    " + undo + (tab_ == window::play ? "Esc: quit" : "Esc: back") : "Enter: choose    Esc: back");
        }
        if (saved_) { for (const auto& m : saved_->members) page.party.push_back({m.name, m.level ? "L" + std::to_string(m.level) : "", "HP " + std::to_string(m.hp) + (m.max_hp ? "/" + std::to_string(m.max_hp) : "")}); page.party_note = saved_->place; }
        else if (screen_ == Screen::menu) page.party_note = "No saved game yet";
        window::Canvas canvas(w, h); menu_.draw(canvas, page);
        float tw = 0, th = 0; if (texture_) SDL_GetTextureSize(texture_, &tw, &th);
        if (!texture_ || int(tw) != w || int(th) != h) { if (texture_) SDL_DestroyTexture(texture_); texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, w, h); }
        SDL_UpdateTexture(texture_, nullptr, canvas.rgb.data(), w * 3); SDL_RenderTexture(renderer_, texture_, nullptr, nullptr); SDL_RenderPresent(renderer_); dirty_ = false;
    }
};

std::vector<fs::path> words(int argc, char** argv) {
#ifdef _WIN32
    (void)argc; (void)argv; int count = 0; std::vector<fs::path> all;                    // main's own have lost letters that Windows' old alphabet hasn't
    if (auto** list = CommandLineToArgvW(GetCommandLineW(), &count)) { for (int i = 1; i < count; ++i) all.emplace_back(list[i]); LocalFree(list); } return all;
#else
    return {argv + std::min(argc, 1), argv + argc};
#endif
}

} // namespace

int main(int argc, char** argv) {
    SDL_SetMainReady();
    try {
#ifdef _WIN32
        std::wstring name(32768, 0); name.resize(GetModuleFileNameW(nullptr, name.data(), DWORD(name.size()))); const auto root = fs::path(name).parent_path();
#else
        const auto root = fs::canonical("/proc/self/exe").parent_path();
#endif
        // --play: no window of ours first. --prepare --game=FILE --patch=FILE: the setup, without a window at all.
        // Anything else goes to the game.
        bool at_once = ed::looked_after(), prepare = false; setup::Files files; std::vector<fs::path> more;
        for (const auto& word : words(argc, argv)) {
            const auto said = utf8(word); const auto file = [&](const char* name, fs::path& to) { const std::string start = std::string("--") + name + "="; if (!said.starts_with(start)) return false; to = from_utf8(said.substr(start.size())); return true; };
            if (said == "--play") at_once = true; else if (said == "--prepare") prepare = true;
            else if (!file("game", files.image) && !file("patch", files.patch)) more.push_back(word);
        }
        if (prepare) return setup::prepare(files, ed::data_folder(root));
        return Launcher(root, at_once, std::move(more)).run();
    } catch (const std::exception& e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, e.what(), nullptr); std::cerr << e.what() << '\n'; return 1;
    }
}
