#include "script_dump.hpp"
#include "script_words.hpp"
#include <algorithm>
#include <cstdio>
#include <set>

namespace ed::modding {
namespace {

std::string hex(int n, int digits = 2) { char text[16]; std::snprintf(text, sizeof text, "%0*x", digits, unsigned(n)); return text; }
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) { if (c == '\n') { out += "\\n"; continue; } if (c == '"' || c == '\\') out += '\\'; out += c; }
    return out + '"';
}
const Command* command_of(int code) { for (const auto& c : commands) if (c.code == code) return &c; return nullptr; }

// How long a command is, itself included; 0: there is none.
int length_of(int code) {
    if (const auto* c = command_of(code)) { int n = 1; for (const char* o = c->operands; *o; ++o) n += *o == 'w' ? 2 : 1; return n; }
    for (const auto& u : unnamed) if (u.code == code) return u.length;
    if (code == 0xB0 || code == 0xB5 || code == 0xB8 || code == 0xB9 || (code >= 0xC0 && code < 0xCE) || (code >= 0xE0 && code < 0xF2)) return 1;
    if (code == 0xB1 || code == 0xCF) return 3;
    if (code == 0xA1 || code == 0xA3 || (code >= 0xA4 && code <= 0xAF) || (code >= 0xB2 && code <= 0xB4) || code == 0xCE || (code >= 0xD0 && code < 0xE0)) return 2;
    return 0;
}
std::string variable_name(int number, bool wide) {
    for (const auto& v : variables) if (v.number == number && v.wide == wide) return v.name;
    if (const int own = number - (wide ? first_own_word : first_own_byte); own >= 0 && own < (wide ? own_words : own_bytes)) return (wide ? "tt" : "t") + std::to_string(own);
    return (wide ? "w" : "b") + std::to_string(number);
}
std::string number_text(int code, int n) {                       // with a note if it has more bytes than it needs
    if (code == 0xCE && n < 14) return "byte(" + std::to_string(n) + ")";
    if (code == 0xCF && n < 256) return "word(" + std::to_string(n) + ")";
    return std::to_string(n);
}

} // namespace

std::string id_of(int area, const Entry& e) { return hex(area) + "/" + hex(e.group) + "/" + hex(e.table) + "/" + hex(e.number); }

AreaScripts::AreaScripts(Bytes data) : data_(std::move(data)) {
    const auto& d = data_; if (d.size() < 0x4000 || d[0] != 0x4C || d[3] != 0x4C || d[6] != 0x4C) return;
    const auto at = [&](int i) { return d[std::size_t(i)] | d[std::size_t(i + 1)] << 8; };
    const int base = d[9] * 0x2000, list = at(10), texts = d[12] * 0x2000 + at(13); if (base + list <= 15 || texts <= base + list || texts >= 0x18000) return;
    base_ = base + 1; end_ = texts - base;
    std::vector<int> groups; int stop = list + 512;              // the list of groups ends where the first group begins
    for (int p = list; p < stop; p += 2) { const int g = word(p); groups.push_back(g); if (g) stop = std::min(stop, std::max(g, p + 2)); }
    std::set<int> seen;
    for (int g = 0; g < int(groups.size()); ++g) {
        std::vector<int> tables; int first = end_; if (!groups[std::size_t(g)]) continue;
        for (int p = groups[std::size_t(g)]; p < first && tables.size() < 128; p += 2) {
            const int t = word(p); if (t <= 0 || t >= end_ || std::find(tables.begin(), tables.end(), t) != tables.end()) break;
            tables.push_back(t); first = std::min(first, t);
        }
        for (int t = 0; t < int(tables.size()); ++t) if (const int here = tables[std::size_t(t)]; seen.insert(here).second)
            for (int i = 0; i < 85 && byte(here + 3 * i); ++i) entries.push_back({g, t, byte(here + 3 * i), word(here + 3 * i + 1), here});
    }
}

AreaScripts::Flow AreaScripts::follow(int start) const {
    Flow flow; std::map<int, Instruction> found; std::vector<int> todo{start};
    while (!todo.empty()) {
        int at = todo.back(); todo.pop_back();
        while (!found.contains(at)) {
            const int code = byte(at), size = length_of(code); if (!size || at <= 0 || at + size > end_) { flow.good = false; break; }
            Instruction i{at, code, size, -1, false};
            if (code == 0xB1) i.target = word(at + 1); else if (code >= 0xB2 && code <= 0xB4) i.target = at + std::int8_t(byte(at + 1));
            i.stops = code >= 0xB0 && code <= 0xB2; if (i.target >= 0) todo.push_back(i.target);
            found.emplace(at, i); if (i.stops) break; at += size;
        }
    }
    // From the beginning up to where nothing more follows without a gap, then the other parts.
    auto from = found.find(start); int next = start; auto to = from;
    while (to != found.end() && to->first == next) { flow.code.push_back(to->second); next += to->second.size; ++to; }
    for (auto i = found.begin(); i != from; ++i) flow.code.push_back(i->second);
    for (auto i = to; i != found.end(); ++i) flow.code.push_back(i->second);
    for (auto a = found.begin(), b = a; a != found.end() && ++b != found.end(); ++a) if (a->first + a->second.size > b->first) flow.good = false;      // read in two ways
    return flow;
}

namespace {

// Turns the stack machine back into sentences. Jumps become if, else and loops where they are laid out like
// that; all others get a label. Written several times, until every label that is jumped to is known.
class Writer {
public:
    Writer(const AreaScripts& a, const AreaScripts::Flow& flow, const Lines& lines, const std::function<std::string(int, int)>& script) : a(a), code(flow.code), lines(lines), script(script) {
        for (int i = 0; i < size(); ++i) index[code[std::size_t(i)].at] = i;
    }
    std::string write() {
        for (std::size_t known = 1; known;) {
            const auto before = needed.size(); out.clear(); loops_used.clear(); stack.clear(); wants_label.clear();
            for (int i = 0; i < size();) {                       // part by part
                int j = i + 1; while (j < size() && code[std::size_t(j)].at == code[std::size_t(j - 1)].at + code[std::size_t(j - 1)].size) ++j;
                range(i, j, 1); flush(1);
                if (const auto& last = code[std::size_t(j - 1)]; !last.stops) line(1, "s.goOnAt(" + label(last.at + last.size) + ");");
                i = j;
            }
            needed.insert(wants_label.begin(), wants_label.end()); known = needed.size() - before;
        }
        // The last end goes without saying.
        if (out.ends_with("    s.end();\n") && code.back().code == 0xB0) out.resize(out.size() - 13);
        return out;
    }
private:
    struct Item { std::string text; enum { plain, set, keep, command } kind = plain; std::string rest{}; };
    using Instruction = AreaScripts::Instruction;
    const AreaScripts& a; const std::vector<Instruction>& code; const Lines& lines; const std::function<std::string(int, int)>& script;
    std::map<int, int> index; std::set<int> needed, wants_label, loops_used; std::vector<Item> stack; std::string out;

    int size() const { return int(code.size()); }
    const Instruction& at(int i) const { return code[std::size_t(i)]; }
    int end_of(int i) const { return at(i).at + at(i).size; }
    void line(int deep, const std::string& text) { out.append(std::size_t(deep) * 4, ' '); out += text + "\n"; }
    std::string label(int to) { wants_label.insert(to); return "\"x" + hex(to, 4) + "\""; }
    Item pop() { if (stack.empty()) return {"popped"}; auto v = std::move(stack.back()); stack.pop_back(); return v; }
    void flush(int deep, std::size_t keep = 0) { for (std::size_t i = 0; i + keep < stack.size(); ++i) line(deep, "s.push(" + stack[i].text + ");"); if (keep < stack.size()) stack.erase(stack.begin(), stack.end() - std::ptrdiff_t(keep)); }

    std::string somebody(int n) const { return n == 0xFF ? "me" : n == 0x80 ? "leader" : std::to_string(n); }
    std::string operands(const Command& c, int place) const {
        std::string text; ++place;
        for (const char* o = c.operands; *o; ++o) { if (!text.empty()) text += ", "; text += *o == 'w' ? std::to_string(a.word(place)) : *o == 'p' && c.code != 0xA2 ? somebody(a.byte(place)) : std::to_string(a.byte(place)); place += *o == 'w' ? 2 : 1; }
        return text;
    }
    // Commands that only work on values. False: it is something else.
    bool value(const Instruction& i) {
        const int c = i.code, n = a.byte(i.at + 1);
        if (c >= 0xC0 && c < 0xCE) stack.push_back({std::to_string(c & 15)});
        else if (c == 0xCE) stack.push_back({number_text(c, n)});
        else if (c == 0xCF) stack.push_back({number_text(c, a.word(i.at + 1))});
        else if (c >= 0xD0 && c < 0xE0) {
            static constexpr const char* what[] = {"get", "addOne", "thenAddOne", "takeOne", "thenTakeOne"}; const auto name = quoted(variable_name(n, c & 8));
            if ((c & 7) == 5) { auto v = pop(); stack.push_back({"assign(" + name + ", " + v.text + ")", Item::set, name + ", " + v.text}); }
            else if ((c & 7) < 5) stack.push_back({std::string(what[c & 7]) + "(" + name + ")"});
            else return false;
        }
        else if (c == 0xE1 || c == 0xE2) { auto v = pop(); stack.push_back({(c == 0xE1 ? "not(" : "negative(") + v.text + ")"}); }
        else if (c >= 0xE3 && c <= 0xF1) { const auto y = pop(), x = pop(); stack.push_back({std::string(operators[c - 0xE3].name) + "(" + x.text + ", " + y.text + ")"}); }
        else if (c >= 0xAC && c <= 0xAF) { static constexpr const char* sets[] = {"storyFlag", "areaFlag", "roomFlag", "resultFlag"}; stack.push_back({std::string(sets[c & 3]) + "(" + (c == 0xAF && !n ? "" : std::to_string(n)) + ")"}); }
        else if (c == 0xB8) stack.push_back({"result()"});
        else if (c == 0xB9) { auto v = pop(); stack.push_back({"keepResult(" + v.text + ")", Item::keep, v.text}); }
        else if (const auto* named = command_of(c); named && named->gives) { const auto call = std::string(named->name) + "(" + operands(*named, i.at) + ")"; stack.push_back({call, Item::command, call}); }
        else return false;
        return true;
    }
    void statement(const Instruction& i, int deep) {
        const int c = i.code, n = a.byte(i.at + 1);
        if (c == 0xE0) {
            const auto v = pop(); flush(deep);
            line(deep, v.kind == Item::set ? "s.set(" + v.rest + ");" : v.kind == Item::keep ? "s.setResult(" + v.rest + ");" : v.kind == Item::command ? "s." + v.rest + ";" : "s.drop(" + v.text + ");");
            return;
        }
        flush(deep);
        if (c == 0xB0) line(deep, "s.end();");
        else if (c == 0xB1 || c == 0xB2) line(deep, std::string(c == 0xB1 ? "s.jump(" : "s.shortJump(") + label(i.target) + ");");
        else if (c == 0xB5) line(deep, "s.caption();");
        else if (c == 0xA1 || c == 0xA3) line(deep, std::string(c == 0xA1 ? "s.say(" : "s.sayAndWait(") + std::to_string(n) + (n < int(lines.size()) ? ", " + quoted(lines[std::size_t(n)]) : "") + ");");
        else if (c >= 0xA4 && c <= 0xAB) { static constexpr const char* sets[] = {"StoryFlag(", "AreaFlag(", "RoomFlag(", "ResultFlag("}; line(deep, std::string(c < 0xA8 ? "s.set" : "s.clear") + sets[c & 3] + ((c & 3) == 3 && !n ? "" : std::to_string(n)) + ");"); }
        else if (c == 0x12) line(deep, (n & 0x80 ? "s.leaves(" : "s.joins(") + std::to_string(n & 0x7F) + ");");
        else if (c == 0x35 && n == 12) line(deep, "s.clear();");
        else if (const auto* named = command_of(c)) line(deep, "s." + std::string(named->name) + "(" + operands(*named, i.at) + ");" + (c == 0xA0 ? "    // " + script(a.word(i.at + 2), n) : ""));
        else { std::string text = "s.command(0x" + hex(c); for (int k = 1; k < i.size; ++k) text += ", " + std::to_string(a.byte(i.at + k)); line(deep, text + ");"); }
    }

    // A condition with its jump. The original writes one that goes far as a short jump over a long one.
    struct Branch { bool when_false, far; int target, next; };
    std::optional<Branch> branch(int i, int j) const {
        const int c = at(i).code; if (c != 0xB3 && c != 0xB4) return std::nullopt;
        const bool far = i + 1 < j && at(i + 1).code == 0xB1 && at(i).target == end_of(i + 1) && !needed.contains(at(i + 1).at);
        return Branch{(c == 0xB3) != far, far, far ? at(i + 1).target : at(i).target, i + (far ? 2 : 1)};
    }
    static std::string with(const Item& v, bool far) { return far ? "far(" + v.text + ")" : v.text; }
    // Does a condition begin at i, with nothing else before its jump? Where that is, and the condition.
    std::optional<std::pair<int, Item>> condition(int i, int j) {
        auto kept = std::move(stack); stack.clear(); std::optional<std::pair<int, Item>> found; const int first = i;
        for (; i < j && (i == first || !needed.contains(at(i).at)); ++i) { if ((at(i).code == 0xB3 || at(i).code == 0xB4) && stack.size() == 1) { found.emplace(i, stack.back()); break; } if (!value(at(i))) break; }
        stack = std::move(kept); return found;
    }
    // The instruction at `target`, if it is among these or comes right after them.
    int place_of(int target, int from, int to) const {
        const auto found = index.find(target); if (found == index.end()) return -1;
        const int p = found->second; return p >= from && (p < to || (p == to && at(p).at == end_of(p - 1))) ? p : -1;
    }
    // The jump that leaves a branch, over the "else" that begins at `t`: where it goes, or -1.
    int skip(int body, int t, int j) const {
        const int last = t - 1; if (last < body || (at(last).code != 0xB1 && at(last).code != 0xB2) || at(last).target <= at(t).at) return -1;
        if (last > 0 && (at(last - 1).code == 0xB3 || at(last - 1).code == 0xB4) && at(last - 1).target == at(t).at) return -1;      // belongs to a condition
        return place_of(at(last).target, t + 1, j);
    }
    void body(int i, int j, int deep, bool leaves) {             // `leaves`: the last one is the jump over the rest
        range(i, leaves ? j - 1 : j, deep); flush(deep);
        if (leaves) { if (needed.contains(at(j - 1).at)) line(deep, "s.label(" + label(at(j - 1).at) + ");"); if (at(j - 1).code == 0xB2) line(deep, "s.short();"); }
    }
    bool loop(int& i, int j, int deep) {
        int k = -1; for (int n = i; n < j; ++n) if (at(n).code == 0xB1 && at(n).target == at(i).at && !loops_used.contains(n)) k = n;
        if (k < 0) return false;
        const int after = end_of(k);
        for (int n = i; n < k; ++n) if (at(n).target > after) return false;                                       // something leaves it for elsewhere: labels say that better
        loops_used.insert(k);
        if (k > i && at(k - 1).code == 0xB3 && at(k - 1).target == after && !needed.contains(at(k).at)) {
            line(deep, "s.doWhile(() => {"); range(i, k - 1, deep + 1);
            if (stack.empty()) stack.push_back({"popped"});
            flush(deep + 1, 1); line(deep + 1, "return " + pop().text + ";"); line(deep, "});"); i = k + 1; return true;
        }
        if (k > i && (at(k - 1).code == 0xB3 || at(k - 1).code == 0xB4) && at(k - 1).target == after) return false;
        if (const auto c = condition(i, k)) if (const auto b = branch(c->first, k); b && b->when_false && b->target == after) {
            line(deep, "s.while(" + with(c->second, b->far) + ", () => {"); body(b->next, k, deep + 1, false); if (needed.contains(at(k).at)) line(deep + 1, "s.label(" + label(at(k).at) + ");"); line(deep, "});"); i = k + 1; return true;
        }
        line(deep, "s.loop(() => {"); body(i, k, deep + 1, false); if (needed.contains(at(k).at) && k != i) line(deep + 1, "s.label(" + label(at(k).at) + ");"); line(deep, "});"); i = k + 1; return true;
    }
    void range(int i, int j, int deep) {
        while (i < j) {
            const auto& now = at(i);
            if (needed.contains(now.at) && !labels_here(i)) { flush(deep); line(deep, "s.label(" + label(now.at) + ");"); }
            labelled = -1;
            if (stack.empty()) { labelled = i; if (loop(i, j, deep)) { labelled = -1; continue; } labelled = -1; }
            if (value(now)) { ++i; continue; }
            const auto b = branch(i, j);
            if (!b) { statement(now, deep); ++i; continue; }
            auto v = pop(); flush(deep);
            int t = place_of(b->target, b->next, j);
            if (t < 0) { line(deep, std::string(b->when_false ? "s.jumpUnless(" : "s.jumpIf(") + with(v, b->far) + ", " + label(b->target) + ");"); i = b->next; continue; }
            line(deep, std::string(b->when_false ? "s.if(" : "s.unless(") + with(v, b->far) + ", () => {");
            int from = b->next, end = skip(from, t, j); body(from, t, deep + 1, end >= 0); i = end >= 0 ? end : t;
            while (end >= 0) {                                   // "else", or "else if" as long as they all end at the same place
                std::optional<Branch> also; int t2 = -1, end2 = -1; std::optional<std::pair<int, Item>> c;
                if (!needed.contains(at(t).at) && !begins_loop(t, end)) c = condition(t, end);
                if (c) also = branch(c->first, end);
                if (also && also->when_false) { t2 = place_of(also->target, also->next, end); if (t2 >= 0) { end2 = skip(also->next, t2, end); if (end2 >= 0 ? end2 != end : t2 != end) t2 = -1; } }
                if (!also || t2 < 0) { line(deep, "}, () => {"); body(t, end, deep + 1, false); break; }
                line(deep, "}, " + with(c->second, also->far) + ", () => {"); body(also->next, t2, deep + 1, end2 >= 0);
                if (end2 < 0) break; t = t2;
            }
            line(deep, "});");
        }
    }
    bool begins_loop(int i, int j) const { for (int n = i; n < j; ++n) if (at(n).code == 0xB1 && at(n).target == at(i).at) return true; return false; }
    int labelled = -1;                                           // a loop's body begins where the loop does: one label is enough
    bool labels_here(int i) const { return labelled == i; }
};

const char* what_for(const Entry& e) {
    if (e.group < 0x13) switch (e.group) {
        case 0x06: return "decides which form of an area comes at this point of the story"; case 0x07: return "decides which hint is given";
        case 0x08: case 0x09: case 0x0C: return "the party talks about where to go"; case 0x0D: return "what an item is, when it is looked at";
        case 0x0F: return "which room an entrance leads to"; case 0x12: return "an enemy: strength, pictures, rewards"; default: return "for the whole area";
    }
    if (!e.table && e.number < 0x26) return "arriving at this entrance";
    if (!e.table && e.number == 0x26) return "when the room is there";
    if (!e.table && e.number == 0x27) return "at every step";
    if (e.number == 0x28) return e.table ? "puts them into the room" : "sets the room up";
    if (e.number == 0x29) return "takes them away";
    if (e.number == 0x2A) return "looked at or spoken to";
    if (e.number == 0x2C) return "pushed";
    if (e.number == 0x2D) return "talked to";
    if (e.number == 0x39) return "the usual";
    return "run by other scripts";
}

} // namespace

std::string script_body(const AreaScripts& a, const AreaScripts::Flow& flow, const Lines& lines, const std::function<std::string(int, int)>& script) { return Writer(a, flow, lines, script).write(); }

std::string dump_area(int area, const AreaScripts& a, const std::map<int, Lines>& texts, const std::function<std::string(int)>& place) {
    std::map<int, const Entry*> first; std::map<const Entry*, std::vector<std::string>> same; std::map<int, std::vector<std::string>> names;
    std::map<std::pair<int, int>, std::string> ids; std::map<int, AreaScripts::Flow> flows;
    for (const auto& e : a.entries) {
        ids.emplace(std::pair(e.list, e.number), id_of(area, e)); const auto [known, fresh] = first.emplace(e.start, &e);
        if (!fresh) { same[known->second].push_back(id_of(area, e)); continue; }
        auto& flow = flows[e.start] = a.follow(e.start);
        for (const auto& i : flow.code) if (i.code == 0x5F && e.group >= 0x13) if (const auto name = place(a.byte(i.at + 1)); !name.empty()) { auto& n = names[e.group]; if (std::find(n.begin(), n.end(), name) == n.end()) n.push_back(name); }
    }
    const auto script = [&](int list, int number) { const auto found = ids.find({list, number}); return found == ids.end() ? "not in the lists of this area" : found->second; };
    const auto joined = [](const std::vector<std::string>& all) { std::string s; for (const auto& one : all) { if (!s.empty()) s += ", "; s += one; } return s; };
    std::string out = "// Area " + hex(area); { std::vector<std::string> all; for (const auto& [group, list] : names) for (const auto& n : list) if (std::find(all.begin(), all.end(), n) == all.end()) all.push_back(n); if (!all.empty()) out += ": " + joined(all); }
    out += "\n// Written from your own disc. This belongs to the makers of the game: keep it for yourself, and share only what you\n// have written. How to use it: README.txt in this folder.\n";
    int group = -1, table = -1; static const Lines none;
    for (const auto& e : a.entries) {
        if (first[e.start] != &e) continue;
        if (e.group != group) { group = e.group; table = -1; out += "\n\n// ======== " + std::string(group < 0x13 ? "list " : "room ") + hex(area) + "/" + hex(group) + (names[group].empty() ? "" : ": " + joined(names[group])) + "\n"; }
        const auto found = texts.find(group); const auto& lines = found == texts.end() ? none : found->second; const auto& flow = flows[e.start];
        if (e.table != table) { table = e.table; if (group >= 0x13) out += table ? "\n// ---- person or thing " + std::to_string(table) + "\n" : "\n// ---- the room itself\n"; }
        std::vector<std::string> speakers;                       // names stand in yellow in front of what is said
        for (const auto& i : flow.code) if (i.code == 0xA1 && a.byte(i.at + 1) < int(lines.size())) {
            const auto& text = lines[a.byte(i.at + 1)]; const auto from = text.find("{c2}"), to = text.find("{/c}\n");
            if (from != std::string::npos && to != std::string::npos && from < to && from < 12) if (const auto name = text.substr(from + 4, to - from - 4); name.find('\n') == name.npos && std::find(speakers.begin(), speakers.end(), name) == speakers.end()) speakers.push_back(name);
        }
        out += "\n// " + std::string(what_for(e)) + (speakers.empty() ? "" : ". Speaking: " + joined(speakers)) + "\n";
        if (const auto s = same.find(&e); s != same.end()) out += "// The same script: " + joined(s->second) + "\n";
        if (!flow.good) { out += "// " + id_of(area, e) + " could not be read\n"; continue; }
        out += "replace(\"" + id_of(area, e) + "\", s => {\n" + script_body(a, flow, lines, script) + "});\n";
    }
    return out;
}

const char* const dump_readme = R"(THE GAME'S SCRIPTS
==================

These files are written from your own disc by F1 > Mods > "Write out the game's scripts".
There is one for each area. They are here to be read and copied from: nothing in this
folder is ever loaded by the game, and it can be deleted or written again at any time.

They contain the game's story and texts, which belong to its makers. Please don't share
these files. A mod that you share should hold only what you have written or changed.

To change something:

1. Make a folder for your mod in "mods", and in it a folder "scripts".
2. Make a file in there, "my-scene.js" for example, and copy the script that you want to
   change into it: from replace("03/14/01/2a", s => {   to its   });
3. Change it. Then F1 > Mods: switch your mod on, or choose "Reload mods".

The number says where the script belongs: area, room, person (0 is the room itself), and
what for. A comment above each script says it in words. An error is shown on the page
Mods with the file and the line.

All calls, more examples and the rules for hooks: MODDING.md in the folder "mods"
(docs/modding.md in the source).
)";

} // namespace ed::modding
