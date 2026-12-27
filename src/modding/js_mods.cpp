#include "js_mods.hpp"
#include "../port/mod_scripts.hpp"
#include "../rules/translation.hpp"
#include "quickjs.h"
#include "script_words.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace ed::modding {
namespace {

constexpr char builder[] =
#include "builder.js.inc"
    ;
constexpr char game_object[] =
#include "game.js.inc"
    ;

// How much a mod may take. The engine asks about every 10,000 steps whether it should go on.
constexpr std::size_t most_memory = 64u << 20, most_stack = 256u << 10;
constexpr int patience_loading = 20000, patience_hook = 400;
constexpr std::array events{"areaEntered", "fightStarted", "fightWon", "fightLost", "fightLeft", "damage", "itemUsed", "levelUp", "frame"};
enum Event { area_entered, fight_started, fight_won, fight_lost, fight_left, damage, item_was_used, level_up, frame };

std::string file_text(const std::filesystem::path& path) { std::ifstream in(path, std::ios::binary); std::ostringstream all; all << in.rdbuf(); auto text = all.str(); if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3); return text; }
std::string utf8(const std::filesystem::path& path) { const auto wide = path.generic_u8string(); return {wide.begin(), wide.end()}; }

struct Values {                                                      // releases what it holds
    JSContext* js; std::vector<JSValue> all;
    explicit Values(JSContext* js) : js(js) {}
    ~Values() { for (const auto& v : all) JS_FreeValue(js, v); }
    Values(const Values&) = delete;
    JSValue operator()(JSValue v) { all.push_back(v); return v; }
};

} // namespace

// One mod's own world.
struct Sandbox {
    std::string mod; JSRuntime* runtime = nullptr; JSContext* js = nullptr; int patience = 0; std::string error;
    std::vector<std::pair<int, JSValue>> hooks; JSValue tools = JS_UNDEFINED;
    std::vector<std::unique_ptr<mod_scripts::Script>> scripts;
    // Only for the developers' check of the dump.
    const std::function<int(const std::string&)>* start_of = nullptr; const Expect* expect = nullptr; Checked* checked = nullptr;
    // Lent by JsMods while a hook runs.
    std::span<std::uint8_t> ram; bool may_write = true; std::uint64_t chance = 1;
    std::function<void(const std::string&)> tell, note; std::function<std::string(const std::string&, int)> name_of; std::function<bool()> shared_bag;

    explicit Sandbox(std::string name) : mod(std::move(name)) {
        runtime = JS_NewRuntime(); JS_SetMemoryLimit(runtime, most_memory); JS_SetMaxStackSize(runtime, most_stack);
        JS_SetInterruptHandler(runtime, [](JSContext*, void* self) { return int(--static_cast<Sandbox*>(self)->patience < 0); }, this);
        js = JS_NewContextRaw(runtime); JS_SetContextOpaque(js, this);
        // Everything of the language but Date: with a clock the same moment wouldn't always go the same way.
        JS_AddIntrinsicBaseObjects(js); JS_AddIntrinsicEval(js); JS_AddIntrinsicRegExp(js); JS_AddIntrinsicJSON(js); JS_AddIntrinsicProxy(js); JS_AddIntrinsicMapSet(js); JS_AddIntrinsicTypedArrays(js); JS_AddIntrinsicPromise(js); JS_AddIntrinsicBigInt(js);
    }
    ~Sandbox() { for (auto& [event, hook] : hooks) JS_FreeValue(js, hook); JS_FreeValue(js, tools); JS_FreeContext(js); JS_FreeRuntime(runtime); }
    Sandbox(const Sandbox&) = delete;
    static Sandbox& of(JSContext* js) { return *static_cast<Sandbox*>(JS_GetContextOpaque(js)); }

    // ---- small helpers
    static std::string text(JSContext* js, JSValueConst v) { const char* s = JS_ToCString(js, v); std::string out = s ? s : ""; if (s) JS_FreeCString(js, s); return out; }
    JSValue field(JSValueConst of, const char* name) { return JS_GetPropertyStr(js, of, name); }
    int whole(JSValueConst v) { std::int32_t n = 0; JS_ToInt32(js, &n, v); return n; }
    template <class Each> void each(JSValueConst list, Each what) { std::int64_t n = 0; JS_GetLength(js, list, &n); for (std::int64_t i = 0; i < n; ++i) { const auto v = JS_GetPropertyInt64(js, list, i); what(v); JS_FreeValue(js, v); } }
    std::vector<std::uint8_t> bytes(JSValueConst list, int from = 0) { std::vector<std::uint8_t> out; int i = 0; each(list, [&](JSValueConst v) { if (i++ >= from) out.push_back(std::uint8_t(whole(v))); }); return out; }
    void give(JSValueConst to, const char* name, JSValue v) { JS_SetPropertyStr(js, to, name, v); }
    void give(JSValueConst to, const char* name, JSCFunction* f, int count) { give(to, name, JS_NewCFunction(js, f, name, count)); }

    // What went wrong, with the place in the mod's own file.
    bool failed(JSValue result) {
        if (!JS_IsException(result)) { JS_FreeValue(js, result); return false; }
        const auto problem = JS_GetException(js); std::string where; const auto stack = field(problem, "stack");
        if (JS_IsString(stack)) {
            std::istringstream lines(text(js, stack));
            for (std::string line; std::getline(lines, line) && where.empty();) {
                const auto js_at = line.rfind(".js:"); if (js_at == line.npos || line.find("(port)") != line.npos) continue;
                auto from = line.find_last_of("( ", js_at); from = from == line.npos ? 0 : from + 1; auto to = js_at + 4; while (to < line.size() && std::isdigit(static_cast<unsigned char>(line[to]))) ++to;
                where = line.substr(from, to - from); if (const auto colon = where.rfind(':'); colon != where.npos) where = where.substr(0, colon) + ", line " + where.substr(colon + 1);
            }
        }
        JS_FreeValue(js, stack); auto what = text(js, problem); JS_FreeValue(js, problem); if (what.starts_with("Error: ")) what.erase(0, 7);
        if (what.find("interrupted") != what.npos) what = "it goes round and round and was stopped";
        if (what == "TypeError: not a function") what = "there is no such call";
        if (what.find("out of memory") != what.npos) what = "it wants too much memory";
        if (error.empty()) error = (where.empty() ? "" : where + ": ") + what;
        return true;
    }
    static JSValue refuse(JSContext* js, const std::string& why) { return JS_ThrowPlainError(js, "%s", why.c_str()); }

    // ---- what the builder is lent
    JSValue words() {
        const auto native = JS_NewObject(js), list = JS_NewArray(js), odd = JS_NewObject(js), names = JS_NewObject(js), signs = JS_NewArray(js); std::uint32_t n = 0;
        for (const auto& c : commands) {
            const auto one = JS_NewObject(js); int length = 1; for (const char* o = c.operands; *o; ++o) length += *o == 'w' ? 2 : 1;
            give(one, "code", JS_NewInt32(js, c.code)); give(one, "name", JS_NewString(js, c.name)); give(one, "operands", JS_NewString(js, c.operands)); give(one, "gives", JS_NewBool(js, c.gives)); give(one, "length", JS_NewInt32(js, length));
            JS_SetPropertyUint32(js, list, n++, one);
        }
        for (const auto& u : unnamed) JS_SetPropertyUint32(js, odd, u.code, JS_NewInt32(js, u.length));
        for (const auto& v : variables) { const auto one = JS_NewObject(js); give(one, "number", JS_NewInt32(js, v.number)); give(one, "wide", JS_NewBool(js, v.wide)); give(names, v.name, one); }
        n = 0; for (const auto& o : operators) { const auto one = JS_NewArray(js); JS_SetPropertyUint32(js, one, 0, JS_NewString(js, o.name)); JS_SetPropertyUint32(js, one, 1, JS_NewInt32(js, o.code)); JS_SetPropertyUint32(js, signs, n++, one); }
        give(native, "commands", list); give(native, "unnamed", odd); give(native, "variables", names); give(native, "operators", signs);
        for (const auto& [name, value] : {std::pair{"byteVariables", byte_variables}, {"wordVariables", word_variables}, {"ownByte", first_own_byte}, {"ownBytes", own_bytes}, {"ownWord", first_own_word}, {"ownWords", own_words}}) give(native, name, JS_NewInt32(js, value));
        give(native, "original", JS_NewBool(js, expect != nullptr));
        give(native, "textBytes", text_bytes, 1); give(native, "addScript", add_script, 3); give(native, "hook", add_hook, 2); give(native, "startOf", begins_at, 1); give(native, "random", random, 0);
        return native;
    }
    // A text with what it reads like in front, and its length: see own_text in port/mod_scripts.hpp.
    static JSValue text_bytes(JSContext* js, JSValueConst, int, JSValueConst* v) {
        const auto s = text(js, v[0]); std::string wrong; const auto bytes = translation::Pack::in_the_games_letters(s, wrong);
        if (!bytes) return refuse(js, wrong);
        if (bytes->size() > 420) return refuse(js, "the text is too long by about " + std::to_string(bytes->size() - 420) + " letters: say it in two");
        const auto list = JS_NewArray(js); std::uint32_t n = 0; const auto put = [&](int b) { JS_SetPropertyUint32(js, list, n++, JS_NewInt32(js, b & 255)); };
        const auto like = mod_scripts::number_of_text(s); for (int i = 0; i < 8; ++i) put(int(like >> 8 * i & 255));
        put(int(bytes->size())); put(int(bytes->size() >> 8)); for (const unsigned char c : *bytes) put(c);
        return list;
    }
    static JSValue begins_at(JSContext* js, JSValueConst, int, JSValueConst* v) { auto& me = of(js); return JS_NewInt32(js, me.start_of ? (*me.start_of)(text(js, v[0])) : 0); }
    static JSValue random(JSContext* js, JSValueConst, int, JSValueConst*) {
        auto& x = of(js).chance; x += 0x9E3779B97F4A7C15u; auto z = x; z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9u; z = (z ^ z >> 27) * 0x94D049BB133111EBu; z ^= z >> 31;
        return JS_NewFloat64(js, double(z >> 11) / 9007199254740992.0);
    }
    static JSValue add_hook(JSContext* js, JSValueConst, int, JSValueConst* v) {
        const auto name = text(js, v[0]); const auto found = std::find(events.begin(), events.end(), name);
        if (found == events.end()) { std::string all; for (const auto* e : events) all += (all.empty() ? "" : ", ") + std::string(e); return refuse(js, "there is no event \"" + name + "\". There are " + all); }
        of(js).hooks.emplace_back(int(found - events.begin()), JS_DupValue(js, v[1])); return JS_UNDEFINED;
    }
    static JSValue add_script(JSContext* js, JSValueConst, int, JSValueConst* v) {
        auto& me = of(js); const auto kind = text(js, v[0]), id = text(js, v[1]);
        if (me.expect) return me.check(id, v[2]);
        auto s = std::make_unique<mod_scripts::Script>(); s->id = id; s->mod = me.mod; s->key = mod_scripts::key_of(me.mod + "\n" + id + "\n" + std::to_string(me.scripts.size()));
        if (id.size() == 11 && id[2] == '/' && id[5] == '/' && id[8] == '/') { const auto part = [&](std::size_t at) { return int(std::strtol(id.substr(at, 2).c_str(), nullptr, 16)); }; s->area = part(0); s->group = part(3); s->table = part(6); s->number = part(9); if (!s->number) return refuse(js, "scripts are numbered from 01"); }
        else s->key = mod_scripts::key_of(id);
        Values keep(js); s->code = me.bytes(keep(me.field(v[2], "bytes"))); me.each(keep(me.field(v[2], "originals")), [&](JSValueConst at) { s->originals.push_back(me.whole(at)); });
        me.each(keep(me.field(v[2], "calls")), [&](JSValueConst call) {
            const auto at = std::size_t(me.whole(keep(JS_GetPropertyUint32(js, call, 0)))); const auto name = text(js, keep(JS_GetPropertyUint32(js, call, 1))); const auto key = mod_scripts::key_of(name); s->calls.push_back(name);
            for (std::size_t i = 0; i < 4; ++i) s->code[at + i] = std::uint8_t(key >> 8 * i); });
        for (const auto& other : me.scripts) if (other->id == id && kind != "around") return refuse(js, "\"" + id + "\" is there twice in this mod");
        me.scripts.push_back(std::move(s)); return JS_UNDEFINED;
    }
    JSValue check(const std::string& id, JSValueConst made) {
        Values keep(js); std::vector<std::pair<int, std::vector<std::uint8_t>>> parts; std::vector<std::pair<int, std::string>> texts;
        each(keep(field(made, "parts")), [&](JSValueConst p) { const auto at = keep(JS_GetPropertyUint32(js, p, 0)); parts.emplace_back(whole(at), bytes(p, 1)); });
        each(keep(field(made, "texts")), [&](JSValueConst p) { texts.emplace_back(whole(keep(JS_GetPropertyUint32(js, p, 0))), text(js, keep(JS_GetPropertyUint32(js, p, 1)))); });
        ++checked->scripts; checked->texts += int(texts.size());
        if (const auto wrong = (*expect)(id, parts, texts); wrong.empty()) ++checked->same; else checked->different.push_back(id + ": " + wrong);
        return JS_UNDEFINED;
    }

    // ---- what `game` is lent
    static std::optional<std::uint32_t> place(int at) { if (at >= 0x2000 && at < 0x4000) return memory::work(std::uint32_t(at)); if (at >= 0xE000 && at < 0x10000) return memory::stats(std::uint32_t(at)); return std::nullopt; }
    static JSValue peek(JSContext* js, JSValueConst, int, JSValueConst* v) {
        auto& me = of(js); if (me.ram.empty()) return refuse(js, "nobody plays yet: use game only inside on(...)");
        const auto at = place(me.whole(v[0])); return at ? JS_NewInt32(js, me.ram[*at]) : refuse(js, "there is nothing to read at this address");
    }
    static JSValue poke(JSContext* js, JSValueConst, int, JSValueConst* v) {
        auto& me = of(js); if (me.ram.empty()) return refuse(js, "nobody plays yet: use game only inside on(...)");
        if (!me.may_write) return refuse(js, "during \"damage\" only d.amount can be changed"); 
        const auto at = place(me.whole(v[0])); if (!at) return refuse(js, "there is nothing to write at this address");
        me.ram[*at] = std::uint8_t(me.whole(v[1])); return JS_UNDEFINED;
    }
    static JSValue name_for(JSContext* js, JSValueConst, int, JSValueConst* v) { auto& me = of(js); return JS_NewString(js, me.name_of ? me.name_of(text(js, v[0]), me.whole(v[1])).c_str() : ""); }
    static JSValue is_shared(JSContext* js, JSValueConst, int, JSValueConst*) { auto& me = of(js); return JS_NewBool(js, me.shared_bag && me.shared_bag()); }
    static JSValue message(JSContext* js, JSValueConst, int, JSValueConst* v) { auto& me = of(js); if (me.tell) me.tell(text(js, v[0]).substr(0, 120)); return JS_UNDEFINED; }
    static JSValue log(JSContext* js, JSValueConst, int, JSValueConst* v) { auto& me = of(js); if (me.note) me.note(text(js, v[0]).substr(0, 1000)); return JS_UNDEFINED; }
    static JSValue run_script(JSContext* js, JSValueConst, int, JSValueConst* v) {
        auto& me = of(js); const auto name = text(js, v[0]);
        for (auto s = mod_scripts::all.rbegin(); s != mod_scripts::all.rend(); ++s) if ((*s)->id == name) { mod_scripts::wanted_scene = (*s)->key; return JS_UNDEFINED; }
        return refuse(js, me.ram.empty() ? "nobody plays yet: use game only inside on(...)" : "no mod has a script \"" + name + "\"");
    }

    // Runs one of the port's own pieces: a function that takes what it is lent.
    JSValue set_up(const char* code, std::size_t size, const char* name, JSValue native) {
        const auto f = JS_Eval(js, code, size, name, JS_EVAL_TYPE_GLOBAL); if (JS_IsException(f)) { JS_FreeValue(js, native); return f; }
        JSValueConst given[] = {native}; const auto out = JS_Call(js, f, JS_UNDEFINED, 1, given); JS_FreeValue(js, f); JS_FreeValue(js, native); return out;
    }
    bool begin() {
        patience = patience_loading; if (failed(set_up(builder, sizeof builder - 1, "(port) builder", words()))) return false;
        if (expect) return true;
        const auto native = JS_NewObject(js); give(native, "peek", peek, 1); give(native, "poke", poke, 2); give(native, "nameOf", name_for, 2); give(native, "sharedBag", is_shared, 0); give(native, "message", message, 1); give(native, "log", log, 1); give(native, "runScript", run_script, 1);
        tools = set_up(game_object, sizeof game_object - 1, "(port) game", native); if (JS_IsException(tools)) { failed(tools); tools = JS_UNDEFINED; return false; }
        return true;
    }
    bool run_file(const std::string& name, const std::string& code) { patience = patience_loading; return !failed(JS_Eval(js, code.c_str(), code.size(), name.c_str(), JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_STRICT)); }
    JSValue somebody(int slot) { const auto f = field(tools, "somebody"), n = JS_NewInt32(js, slot); JSValueConst given[] = {n}; const auto out = JS_Call(js, f, JS_UNDEFINED, 1, given); JS_FreeValue(js, f); return out; }
    // Calls every hook for this event with the same object. False: something went wrong.
    bool call(int event, JSValueConst about) {
        patience = patience_hook; JSValueConst given[] = {about};
        for (std::size_t i = 0; i < hooks.size(); ++i) if (hooks[i].first == event) if (failed(JS_Call(js, hooks[i].second, JS_UNDEFINED, 1, given))) return false;
        return true;
    }
    bool listens(int event) const { return std::any_of(hooks.begin(), hooks.end(), [&](const auto& h) { return h.first == event; }); }
};

// ---------------------------------------------------------------- about a mod

About about(const std::filesystem::path& folder) {
    About a; a.folder = a.name = utf8(folder.filename()); std::error_code none;
    for (const auto& f : std::filesystem::directory_iterator(folder / "scripts", none)) a.has_code |= f.path().extension() == ".js";
    const auto text = file_text(folder / "mod.json"); if (text.empty()) return a;
    Sandbox s("mod.json"); const auto all = JS_ParseJSON(s.js, text.c_str(), text.size(), "mod.json");
    if (JS_IsException(all)) { s.failed(all); a.problem = "mod.json: " + s.error; return a; }
    for (const auto& [name, to] : {std::pair{"name", &a.name}, {"author", &a.author}, {"version", &a.version}, {"description", &a.description}}) { const auto v = s.field(all, name); if (JS_IsString(v) || JS_IsNumber(v)) *to = Sandbox::text(s.js, v); JS_FreeValue(s.js, v); }
    JS_FreeValue(s.js, all); return a;
}
std::string About::line() const {
    if (!problem.empty()) return "Switched off: " + problem;
    std::string out; const auto add = [&](const std::string& s, const char* between) { if (!out.empty()) out += between; out += s; };
    if (scripts) add(std::to_string(scripts) + (scripts == 1 ? " script" : " scripts"), "");
    if (hooks) add(std::to_string(hooks) + (hooks == 1 ? " hook" : " hooks"), ", ");
    if (!author.empty()) add((out.empty() ? "By " : "by ") + author, ", ");
    if (!version.empty()) add((out.empty() ? "Version " : "version ") + version, ", ");
    if (!description.empty()) add(description, ". ");
    if (!clashes.empty()) add(clashes[0] + (clashes.size() > 1 ? " and " + std::to_string(clashes.size() - 1) + " more" : ""), out.ends_with('.') ? " " : ". ");
    return out;
}

Checked check_dump(const std::string& file_name, const std::string& code, const std::function<int(const std::string&)>& start_of, const Expect& expect) {
    Checked out; Sandbox s("check"); s.start_of = &start_of; s.expect = &expect; s.checked = &out; JS_SetMemoryLimit(s.runtime, 1u << 30);
    if (!s.begin() || (s.patience = 1 << 30, s.failed(JS_Eval(s.js, code.c_str(), code.size(), file_name.c_str(), JS_EVAL_TYPE_GLOBAL)))) out.problem = s.error;
    return out;
}

// ---------------------------------------------------------------- all mods

struct JsMods::Impl {
    JsMods& mine; explicit Impl(JsMods& mine) : mine(mine) {}
    void switch_off(std::string mod, const std::string& problem); void check_calls();
    using Tell = std::function<void(Sandbox&, JSValueConst)>;
    void fire(std::span<std::uint8_t> ram, int event, const Tell& make = {}, const Tell& then = {});
    std::vector<std::unique_ptr<Sandbox>> all; std::vector<std::string> messages; std::vector<std::pair<int, int>> used; int lines_noted = 0;
    // What was there at the picture before, to notice what has just happened.
    struct Seen { bool known = false, fighting = false; int outcome = 0, area = -1, room = -1, steady = 0; std::array<std::uint8_t, party_slots> types{}, levels{}; } seen; std::uint64_t turn = 0;                                 // counts the calls within one picture
};
JsMods::JsMods() : impl_(std::make_unique<Impl>(*this)) {}
JsMods::~JsMods() { mod_scripts::all.clear(); }
const About* JsMods::find(const std::string& folder) const { for (const auto& m : mods) if (m.folder == folder) return &m; return nullptr; }

namespace {
// What was changed twice: each knows the one before.
void link(std::vector<About>& mods) {
    std::map<std::string, const mod_scripts::Script*> last; std::map<std::string, std::set<std::string>> told; for (auto& m : mods) m.clashes.clear();
    for (auto& s : mod_scripts::all) {
        if (s->area < 0) continue;
        auto& before = last[s->id]; s->before = before; before = s.get();
        if (s->before && s->before->mod != s->mod && told[s->mod].insert(s->id).second) for (auto& m : mods) if (m.folder == s->mod) m.clashes.push_back(s->id + " is also changed by " + s->before->mod + ", but this one comes later");
    }
}
}

// A name that nobody has would only show as a scene that does nothing. Another mod can be the one that has it.
void JsMods::Impl::check_calls() {
    const auto known = [](const std::string& name) { return std::any_of(mod_scripts::all.begin(), mod_scripts::all.end(), [&](const auto& s) { return s->area < 0 && s->id == name; }); };
    for (;;) {                                                       // one that is switched off can be missed by another
        std::string mod, problem;
        for (const auto& s : mod_scripts::all) for (const auto& name : s->calls) if (problem.empty() && !known(name)) { mod = s->mod; problem = "the script \"" + s->id + "\" calls \"" + name + "\", and no mod has a script of that name"; }
        if (problem.empty()) return;
        switch_off(mod, problem);
    }
}
// Off for now, and all it has changed with it. A scene that runs already goes on to its end.
void JsMods::Impl::switch_off(std::string mod, const std::string& problem) {
    for (auto& m : mine.mods) if (m.folder == mod) { m.problem = problem; mine.hooks_ -= m.hooks; m.hooks = m.scripts = 0; }
    std::erase_if(mod_scripts::all, [&](const auto& one) { return one->mod == mod; }); link(mine.mods);
    std::erase_if(all, [&](const auto& s) { if (s->mod != mod) return false; s->note("switched off: " + problem); s->tell("Mod " + mod + " is switched off: " + problem); return true; });
}

void JsMods::load(const std::vector<Folder>& folders) {
    impl_ = std::make_unique<Impl>(*this); mods.clear(); mod_scripts::all.clear(); mod_scripts::wanted_scene = 0; hooks_ = 0;
    for (const auto& f : folders) {
        auto a = about(f.path); a.folder = f.name; if (!a.has_code || !a.problem.empty()) { mods.push_back(a); continue; }
        auto s = std::make_unique<Sandbox>(f.name); std::vector<std::filesystem::path> files; std::error_code none;
        for (const auto& e : std::filesystem::directory_iterator(f.path / "scripts", none)) if (e.path().extension() == ".js") files.push_back(e.path());
        std::sort(files.begin(), files.end());
        s->tell = [this](const std::string& text) { if (impl_->messages.size() < 8) impl_->messages.push_back(text); };
        s->note = [this, name = f.name](const std::string& text) { if (log.empty() || ++impl_->lines_noted > 2000) return; std::error_code e; std::filesystem::create_directories(log.parent_path(), e); std::ofstream(log, std::ios::app) << name << ": " << text << '\n'; };
        s->name_of = [this](const std::string& kind, int n) -> std::string { const auto& f = kind == "item" ? item_name : place_name; if (kind == "person" || kind == "enemy") return person_name ? person_name(n, kind == "enemy") : ""; return f ? f(n) : ""; };
        s->shared_bag = [this] { return shared_bag && shared_bag(); };
        bool good = s->begin(); for (std::size_t i = 0; good && i < files.size(); ++i) good = s->run_file(utf8(files[i].filename()), file_text(files[i]));
        if (good) {
            a.scripts = int(s->scripts.size()); a.hooks = int(s->hooks.size()); hooks_ += a.hooks;
            for (auto& one : s->scripts) mod_scripts::all.push_back(std::move(one));
            s->scripts.clear(); if (a.hooks) impl_->all.push_back(std::move(s));
        } else { a.problem = s->error; s->note("switched off: " + s->error); }
        mods.push_back(a);
    }
    link(mods); impl_->check_calls();
}

void JsMods::forget() { impl_->seen = {}; impl_->used.clear(); mod_scripts::wanted_scene = 0; }
std::string JsMods::take_message() { if (impl_->messages.empty()) return {}; auto m = impl_->messages.front(); impl_->messages.erase(impl_->messages.begin()); return m; }
void JsMods::item_used(int item, int slot) { if (hooks_ && impl_->used.size() < 8) impl_->used.emplace_back(item, slot); }

// Calls the hooks of one event, mod after mod. `make` puts together what they are told.
void JsMods::Impl::fire(std::span<std::uint8_t> ram, int event, const Tell& make, const Tell& then) {
    const auto work = [&](int at) { return std::uint64_t(ram[memory::work(std::uint32_t(at))]); };
    // The same moment of the game always throws the same dice.
    const auto chance = (work(0x2249) | work(0x224A) << 8 | work(0x224B) << 16 | work(0x2635) << 24 | work(0x2636) << 32 | work(0x2068) << 40 | work(0x206A) << 48 | work(0x2241) << 56) * 0x9E3779B97F4A7C15u + std::uint64_t(event) + (++turn << 8);
    for (std::size_t i = 0; i < all.size(); ++i) {
        auto& s = *all[i]; if (!s.listens(event)) continue;
        JS_UpdateStackTop(s.runtime); s.ram = ram; s.chance = chance; s.may_write = event != damage;
        const auto about = JS_NewObject(s.js); if (make) make(s, about); const bool good = s.call(event, about); if (good && then) then(s, about);
        JS_FreeValue(s.js, about); s.ram = {};
        if (good) continue;
        switch_off(std::string(s.mod), std::string("on(\"") + events[std::size_t(event)] + "\") in " + s.error); --i;
    }
}

int JsMods::change_damage(std::span<std::uint8_t> ram, int attacker, int target, int amount, bool magic) {
    if (!hooks_) return amount;
    impl_->fire(ram, damage, [&](Sandbox& s, JSValueConst d) {
        s.give(d, "amount", JS_NewInt32(s.js, amount)); s.give(d, "magic", JS_NewBool(s.js, magic)); s.give(d, "attacker", s.somebody(attacker)); s.give(d, "target", s.somebody(target));
    }, [&](Sandbox& s, JSValueConst d) { const auto v = s.field(d, "amount"); double n = amount; if (JS_IsNumber(v)) JS_ToFloat64(s.js, &n, v); JS_FreeValue(s.js, v); if (n == n) amount = int(std::clamp(n, 0.0, 65535.0)); });
    return amount;
}

void JsMods::watch(std::span<std::uint8_t> ram) {
    if (!hooks_) return;
    impl_->turn = 0;
    const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); }; const auto of = [&](int column, int slot) { return ram[memory::stats(std::uint32_t(column + slot))]; };
    auto& seen = impl_->seen; auto now = seen; now.known = true;
    const int minutes = work(0x2635) | work(0x2636) << 8; if (minutes == 0xFFFF) { seen = {}; return; }                  // nobody plays yet
    now.fighting = work(0x2083) & 1; if (now.fighting && !seen.fighting) now.outcome = 0; if (now.fighting && work(0x35B6)) now.outcome = work(0x35B6);
    for (int i = 0; i < party_slots; ++i) { now.types[std::size_t(i)] = of(0xE80A, i); now.levels[std::size_t(i)] = of(0xE99D, i); }
    if (!seen.known) { now.outcome = 0; now.steady = 0; seen = now; seen.area = work(0x263A); seen.room = work(0x263B); return; }      // a game was just loaded: nothing has happened

    const auto tell = [&](int event) { impl_->fire(ram, event); };
    if (now.fighting && !seen.fighting) tell(fight_started);
    if (!now.fighting && seen.fighting) { const int how = now.outcome; now.outcome = 0; seen = now; if (how == 1) tell(fight_won); else if (how == 2) tell(fight_lost); else if (how == 3) tell(fight_left); }
    for (int i = 0; i < party_slots; ++i) if (const auto n = std::size_t(i); now.types[n] && now.types[n] == seen.types[n] && now.levels[n] > seen.levels[n] && seen.levels[n])
        impl_->fire(ram, level_up, [&](Sandbox& s, JSValueConst d) { s.give(d, "who", s.somebody(i)); s.give(d, "level", JS_NewInt32(s.js, now.levels[n])); });
    for (const auto& [item, slot] : std::exchange(impl_->used, {})) impl_->fire(ram, item_was_used, [&, item = item, slot = slot](Sandbox& s, JSValueConst d) { s.give(d, "item", JS_NewInt32(s.js, item)); s.give(d, "who", s.somebody(slot)); });
    // The room's number is there long before the room: wait until it can be seen.
    const int area = work(0x263A), room = work(0x263B); const bool shown = !now.fighting && (work(0x20F3) & 0xC0) == 0xC0 && !work(0x20AD) && work(0x2643) == area && room;
    if (area == seen.area && room == seen.room) now.steady = 0;
    else if (!shown) now.steady = 0;
    else if (++now.steady >= 4) { now.steady = 0; now.area = area; now.room = room; seen = now; impl_->fire(ram, area_entered, [&](Sandbox& s, JSValueConst d) { s.give(d, "area", JS_NewInt32(s.js, area)); s.give(d, "room", JS_NewInt32(s.js, room)); }); }
    if (!seen.known) return;                                         // a hook has loaded something
    seen = now; tell(frame);
}

} // namespace ed::modding
