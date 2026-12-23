// Runs the ORIGINAL film player beside the C++: every command of the film's own
// script and animations in random situations, random commands, moving, fades and
// colours, picture memory, unpacking and sprites.
// The snapshot is taken during a film and holds a System Card in banks 0-1f.
// With the data track of the disc, the other films' copies are checked too.
#include "../src/port/film_routines.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
using namespace ed;

namespace {
constexpr std::uint32_t touched[] = {0x68, 0x69, 0x87, 0xF8};                        // banks the player writes to
std::vector<std::uint8_t> clean(0x200000), disc;                                      // the disc's data track, if there is one
std::mt19937 g; long wrong = 0;
struct Tally { long compared = 0, left = 0, bad = 0; long timed = 0; double cycles = 0, ours = 0; };
std::map<std::string, Tally> tally;
unsigned below(unsigned n) { return unsigned(g() % n); }
bool one_in(unsigned n) { return !below(n); }

struct Side {
    std::unique_ptr<pce::Bus> bus = std::make_unique<pce::Bus>(); pce::Cpu cpu{};
    explicit Side(bool everything = false) {
        for (int b = 0; b < 0x20; ++b) bus->kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus->kind[b] = pce::BankKind::ram;
        bus->kind[0xF8] = pce::BankKind::ram; bus->kind[0xFF] = pce::BankKind::io; if (everything) { bus->enable_video(); bus->enable_psg(); } else bus->enable_vdc();
    }
    std::uint8_t* ram() { return bus->bytes->data(); }
    void load_all() { std::copy(clean.begin(), clean.end(), ram()); }
    void load() { for (const auto b : touched) std::copy_n(clean.data() + (b << 13), 0x2000, ram() + (b << 13)); }
    void prepare(std::uint16_t pc, Registers in) {
        const auto ticks = cpu.ticks; cpu = {}; cpu.ticks = ticks; cpu.mpr = {0xFF, 0xF8, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x87}; cpu.clock_divisor = 1; cpu.a = in.a; cpu.x = in.x; cpu.y = in.y; cpu.sp = 0xEF; cpu.p = pce::I;
        pce::push(*bus, cpu, 0x12); pce::push(*bus, cpu, 0x33); cpu.pc = pc;
    }
    // Reading from the disc and moving data into and out of the voice chip's memory.
    std::vector<std::uint8_t> voice = std::vector<std::uint8_t>(0x10000);
    bool disc_drive() {
        if (cpu.mpr[7] || disc.empty() || (cpu.pc != 0xE009 && cpu.pc != 0xE033 && cpu.pc != 0xE036 && cpu.pc != 0xE039)) return false;
        const auto p = [&](int at) { return int(ram()[memory::work(std::uint32_t(0x2000 + at))]); };
        const auto from = std::size_t(p(0xFC) << 16 | p(0xFD) << 8 | p(0xFE)) * 2048; const int sectors = p(0xF8), bank = p(0xFA) << 13, length = p(0xF8) | p(0xF9) << 8, inside = p(0xFC) | p(0xFD) << 8;
        if (cpu.pc == 0xE009) for (int i = 0; i < sectors * 2048; ++i) ram()[(bank + i) & 0x1FFFFF] = disc.at(from + std::size_t(i));
        if (cpu.pc == 0xE033) for (int i = 0; i < sectors * 2048; ++i) voice[std::size_t(i & 0xFFFF)] = disc.at(from + std::size_t(i));
        if (cpu.pc == 0xE036) for (int i = 0; i < length; ++i) bus->write(cpu, std::uint16_t((p(0xFA) | p(0xFB) << 8) + i), voice[std::size_t((inside + i) & 0xFFFF)]);
        if (cpu.pc == 0xE039) for (int i = 0; i < length; ++i) voice[std::size_t((inside + i) & 0xFFFF)] = ram()[(bank + i) & 0x1FFFFF];
        cpu.a = 0; Machine{*bus, cpu}.go_back();
        return true;
    }
    // Until it returns, or comes to `stop` again.
    bool run(int stop = -1) {
        try { for (long i = 0; i < 4000000; ++i) { cpu.p |= pce::I; if (!disc_drive() && pce::interpret_step(*bus, cpu, ~0ULL) != pce::Exit::executed) return false; if (cpu.pc == 0x1234 || cpu.pc == stop) return true; } } catch (const pce::Fault& e) { std::printf("fault at %04x: %s\n", cpu.pc, e.what()); }
        return false;
    }
};

// Working space of the replaced code that is always filled again before it is used.
bool scratch(std::uint32_t at, const std::string& name, bool returned) {
    const auto bank = at >> 13; const int a = at & 0x1FFF;
    if (bank == 0x68) return a == 0x16A;                                            // an instruction's operand, written before it is used
    if (bank != 0xF8) return false;
    if ((a >= 0xEC && a <= 0xEF) || (a >= 0xF8 && a <= 0xFF) || a == 0x33 || a == 0x34 || a == 0x2BB || a == 0x1D26 || a == 0x1D27) return true;      // the console's working space
    if (a >= 0x100 && a < 0x200) return true;                                       // stack
    if (a < 0x1A || (a >= 0x23 && a <= 0x26) || a == 0x28 || (a >= 0x38 && a <= 0x43)) return true;
    if (a >= 0xAD8 && a <= 0xADA) return true;                                      // looking for memory
    if (name == "film: figure") return false;
    if (name == "film: sprite") return (a >= 0x217 && a <= 0x21E) || a == 0x1D26 || a == 0x1D27;       // the last sprite, the last call
    if (returned && name == "film: script" && (a == 0x8A || a == 0x8B)) return true;  // read again next time
    if (returned && name == "film: animation" && (a == 0x51 || a == 0x52)) return true;
    return name == "film: script" ? a == 0x51 || a == 0x52 || a == 0x7E || a == 0x7F || (a >= 0x80 && a <= 0x85) || a == 0x8C || a == 0x8D : a == 0x7E || a == 0x7F;
}
void report(const std::string& name, const std::string& problem) { auto& t = tally[name]; ++t.compared; if (problem.empty()) return; ++wrong; if (++t.bad <= 6) std::printf("MISMATCH %s: %s\n", name.c_str(), problem.c_str()); }
std::string at_text(std::uint32_t at, int a, int b) { char t[80]; std::snprintf(t, sizeof t, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, a, b); return t; }

// A plausible crowd of tasks, with random contents.
void random_tasks(std::uint8_t* ram) {
    auto film = memory::read_film({ram, 0x200000});
    std::array<int, film_tasks> order; for (int i = 0; i < film_tasks; ++i) order[i] = i;
    std::shuffle(order.begin(), order.end(), g);
    const int count = one_in(12) ? film_tasks : 1 + int(below(26));
    for (auto& t : film.tasks) { t.priority = 0; t.next = std::uint8_t(g()); }
    int priority = 1; auto* link = &film.first;
    for (int i = 0; i < count; ++i) {
        auto& t = film.tasks[order[i]]; priority = std::min(priority + int(below(12)), 254);
        *link = std::uint8_t(order[i]); link = &t.next; t.priority = std::uint8_t(priority); t.bank = 0x69; t.rest = 0;
        for (auto& b : t.own) b = std::uint8_t(one_in(3) ? 0 : one_in(3) ? below(4) : g());
    }
    *link = film_tasks + 1;
    const auto any = [&] { return std::uint8_t(order[below(unsigned(count))]); };
    film.current = any(); film.scroll = any(); film.scrolled = std::uint8_t(below(3)); film.slot = std::uint8_t(below(16));
    int used = 0; for (int i = 0; i < film_slots; ++i) { film.figures[i] = film.animations[i] = 0; for (auto* list : {&film.figures, &film.animations}) if (one_in(2) && used < count) { const int who = order[used++]; if (who != film.current && who) (*list)[i] = std::uint8_t(who); } }
    if (one_in(2)) for (int i = 0; i < used; ++i) if (order[i] != film.current && order[i]) { film.figures[film.slot] = std::uint8_t(order[i]); for (int k = 0; k < film_slots; ++k) { if (k != film.slot && film.figures[k] == order[i]) film.figures[k] = 0; if (film.animations[k] == order[i]) film.animations[k] = 0; } break; }
    for (auto* v : {&film.scroll_x, &film.scroll_y, &film.shown_x, &film.shown_y, &film.moved_x, &film.moved_y}) *v = std::uint16_t(g());
    for (auto* v : {&film.figure_count, &film.animation_count, &film.both_count, &film.fades, &film.pictures, &film.look, &film.block, &film.with_background, &film.new_size}) *v = std::uint8_t(below(40));
    film.pictures_loading = std::uint8_t(below(2));
    // Picture memory in order, sometimes full, sometimes in many pieces.
    film.memory = {}; int at = 0x10; const int pieces = one_in(10) ? 48 : int(below(14));
    for (int i = 0; i < pieces && at < 0x80; ++i) { if (one_in(2)) at += int(below(6)); const int size = pieces == 48 ? int(below(3)) : 1 + int(below(16)); film.memory.start[i] = std::uint8_t(std::min(at, 0x7F)); film.memory.end[i] = std::uint8_t(std::min(at + size, 0x80)); at += size; }
    memory::each_film_byte(std::as_const(film), memory::Writer{[&](std::uint32_t where, std::uint8_t value) { ram[where] = value; }});
}

struct Checker {
    Side original, ours; const FilmLayout* layout = nullptr; std::vector<int> commands, animations;

    int byte(int at) const { return clean[routines::film_place(at, 0x69)]; }
    int word(int at) const { return byte(at) | byte(at + 1) << 8; }
    // Follows a script through all its branches.
    static bool ends(bool animation, int c) { return c >= (animation ? 0xFE : 0xFF); }
    std::set<int> walk(int start, bool animation, std::set<int>* found) {
        std::set<int> done; std::vector<int> todo{start};
        while (!todo.empty()) {
            int at = todo.back(); todo.pop_back();
            while (at >= 0x4000 && at < 0x7FF0 && !done.count(at)) {
                const int c = byte(at); const auto* known = animation ? animation_command(c) : film_command(c);
                if (!known) { std::printf("  unknown command %02x at %04x\n", c, at); ++wrong; break; }
                done.insert(at);
                if (ends(animation, c)) break;
                if (!animation && c == 0x16 && found) found->insert(word(at + 1));
                if (c == (animation ? 0x10 : 0x0C)) { at = word(at + 1); continue; }
                if (c == (animation ? 0x06 : 0x0A) || (animation && c == 0x1A)) todo.push_back(word(at + 2));
                at += 1 + known->operands;
            }
        }
        return done;
    }
    bool begin(const char* what) {
        original.load_all(); ours.load_all(); *ours.bus->vdc.vram = *original.bus->vdc.vram; layout = routines::film_layout(clean);
        if (!layout) { std::printf("%s: no film in memory\n", what); return false; }
        int start = 0;                                                              // LDA #low, STA $e66e, LDA #high, STA $e66f
        for (int at = 0x4000; at < 0x4100 && !start; ++at) if (byte(at) == 0xA9 && word(at + 2) == 0x6E8D && byte(at + 4) == 0xE6 && byte(at + 5) == 0xA9) start = byte(at + 1) | byte(at + 6) << 8;
        std::set<int> found; const auto places = walk(start, false, &found); commands.assign(places.begin(), places.end());
        std::set<int> parts; for (const int a : found) { const auto p = walk(a, true, nullptr); parts.insert(p.begin(), p.end()); } animations.assign(parts.begin(), parts.end());
        std::printf("%s: script at %04x, %zu commands, %zu animations with %zu\n", what, unsigned(start), commands.size(), found.size(), animations.size());
        return true;
    }
    void random_case() {
        original.load(); auto* ram = original.ram(); random_tasks(ram);
        const auto work = [&](int at) -> std::uint8_t& { return ram[memory::work(std::uint32_t(at))]; };
        const auto put_script = [&](int pointer, int at) { work(pointer) = std::uint8_t(at); work(pointer + 1) = std::uint8_t(at >> 8); };
        // Scripts: a real place, or one we write ourselves.
        for (const bool animation : {false, true}) {
            const auto& real = animation ? animations : commands; const int pointer = animation ? 0x2051 : 0x208A;
            if (!real.empty() && one_in(2)) { put_script(pointer, real[below(unsigned(real.size()))]); continue; }
            const int at = 0x7C00 + (animation ? 0x80 : 0); put_script(pointer, at);
            auto* p = ram + memory::in_code(0x69, std::uint32_t(at)); for (int i = 0; i < 16; ++i) p[i] = std::uint8_t(one_in(3) ? 0 : one_in(3) ? 0xFF : below(16));
            const int c = animation ? int(below(17)) * 2 : int(below(34)) * 2; p[0] = std::uint8_t(animation && c >= 0x1E ? 0xFE + below(2) : c == 0x42 ? 0xFF : c);
            const auto address = [&](int i) { const int where = one_in(2) ? 0x3000 + int(below(0x300)) : 0xE680 + int(below(0x40)); p[i] = std::uint8_t(where); p[i + 1] = std::uint8_t(where >> 8); };
            if (!animation && (p[0] == 0x02 || p[0] == 0x1A || p[0] == 0x1E || p[0] == 0x20 || p[0] == 0x3A)) address(1);
            if (!animation && p[0] == 0x1E && one_in(2)) ram[routines::film_place(p[1] | p[2] << 8, 0x69)] = ram[memory::work(0x2A78 + below(6))];
            if (!animation && p[0] == 0x02) p[5] = std::uint8_t(below(2));           // the first two lists of pictures always exist
            if (!animation && p[0] == 0x18) p[1] = std::uint8_t(below(9) * 2);
            if (!animation && p[0] == 0x04 && one_in(2)) p[1] = std::uint8_t(1 + below(254));
        }
        ram[memory::stats(0xE666)] = std::uint8_t(below(2));
        for (int i = 0; i < 1024; ++i) { const int v = int(g()); ram[memory::shown_colours + i] = std::uint8_t(i & 1 ? v & 1 : v); ram[memory::wanted_colours + i] = std::uint8_t(i & 1 ? (v >> 8) & 1 : one_in(4) ? ram[memory::shown_colours + i] : v >> 8); }
    }
    void routine(const Routine& r) {
        random_case(); auto* ram = original.ram(); const std::string name = r.name; const std::span<const std::uint8_t> view{ram, 0x200000};
        Registers in{std::uint8_t(one_in(6) ? g() : below(24)), std::uint8_t(below(film_tasks)), std::uint8_t(g())};
        const auto own = [&](int column) -> std::uint8_t& { return ram[memory::work(std::uint32_t(0x2716 + column * 0x20 + in.x))]; };
        if (name.find("fade") != std::string::npos) own(fade_task::step) = std::uint8_t(below(8));
        if (name == "film: figure" && one_in(2)) own(figure_task::with_background) = 0;
        if (name == "film: figure" && one_in(4)) own(0) = own(1) = 0;
        if (name == "film: scrolling" && !one_in(4)) own(0) = 1;
        if (name == "film: scrolling" && layout->shakes) ram[memory::in_code(0x68, layout->scroll + 0x63u)] = std::uint8_t(below(2));
        if (name == "film: scrolling" && one_in(3)) { own(1) = std::uint8_t(below(2)); own(2) = std::uint8_t(below(2)); }
        if (name == "film: free picture memory" && one_in(2)) in.a = ram[memory::work(0x2A78 + below(8))];
        if (name.find("fade") != std::string::npos || name == "film: figure" || name == "film: scrolling") ram[memory::work(0x2027)] = in.x;
        // The figure's position is copied before our part begins.
        if (name == "film: figure") for (int i = 0; i < 6; ++i) ram[memory::work(std::uint32_t(0x2080 + i))] = own(figure_task::x + i);
        const auto want = r.run(view, in, {}); auto& t = tally[name];
        if (!want) { ++t.left; return; }
        std::vector<std::uint8_t> before; for (const auto b : touched) before.insert(before.end(), ram + (b << 13), ram + ((b + 1) << 13));
        original.prepare(r.address, in); std::string problem; char text[80];
        if (!original.run(want->go_on ? want->go_on : -1)) problem = "original did not return";
        const bool returned = original.cpu.pc == 0x1234;
        if (problem.empty() && returned == (want->go_on != 0)) problem = "went on elsewhere";
        if (problem.empty() && want->carry && *want->carry != bool(original.cpu.p & pce::C)) problem = "carry";
        if (problem.empty() && want->a && *want->a != original.cpu.a) problem = "a";
        std::size_t start = 0;
        for (const auto b : touched) {
            for (const auto& w : want->writes) if (w.address >> 13 == b) before[start + (w.address & 0x1FFF)] = w.value;
            for (std::uint32_t i = 0; i < 0x2000 && problem.empty(); ++i) if (ram[b << 13 | i] != before[start + i] && !scratch(b << 13 | i, name, returned)) problem = at_text(b << 13 | i, ram[b << 13 | i], before[start + i]);
            start += 0x2000;
        }
        for (const auto& w : want->writes) if (problem.empty() && std::find(std::begin(touched), std::end(touched), w.address >> 13) == std::end(touched)) problem = "writes elsewhere";
        if (!problem.empty()) { std::snprintf(text, sizeof text, " (at %04X, script %02X %02X %02X, animation %02X)", r.address, clean[0], ram[memory::work(0x208B)], ram[memory::work(0x208A)], ram[memory::work(0x2051)]); problem += text; }
        report(name, problem);
    }

    void live(const LiveRoutine& r) {
        random_case(); auto* ram = original.ram(); const std::string name = r.name; Registers in{std::uint8_t(g()), std::uint8_t(g()), std::uint8_t(below(40) * 6)};
        const auto work = [&](int at) -> std::uint8_t& { return ram[memory::work(std::uint32_t(at))]; };
        if (name == "film: sprite") {
            for (int i = 0x74; i < 0x7C; ++i) work(i) = std::uint8_t(g());
            work(0x2074) = std::uint8_t(g()); work(0x2075) = std::uint8_t(0x40 + below(0x20)); work(0x2077) = std::uint8_t(one_in(4) ? below(3) : 0); work(0x2079) = std::uint8_t(one_in(4) ? below(3) : 0); work(0x207D) = std::uint8_t(below(4)); work(0x207C) = std::uint8_t(g() & 0xF8);
            work(0x2045) = std::uint8_t(28 + below(5)); work(0x2216) = std::uint8_t(one_in(6) ? 60 + below(5) : below(60)); work(0x2214) = 0; work(0x2215) = 0x7F; work(0x2020) = std::uint8_t(work(0x2020) & ~0x84);
        } else {
            const auto code = [&](int at) -> std::uint8_t& { return ram[memory::in_code(0x68, std::uint32_t(at))]; };
            code(0x4342) = std::uint8_t(one_in(3) ? below(18) : 0); code(0x4377) = std::uint8_t(g()); code(0x4380) = std::uint8_t(g()); code(0x430C) = std::uint8_t(below(2)); code(0x4324) = std::uint8_t(g());
            work(0x202D) = std::uint8_t(1 << below(8)); work(0x202B) = std::uint8_t(g()); work(0x2029) = std::uint8_t(g()); work(0x202A) = std::uint8_t(0x80 + below(0x5C)); for (int i = 0; i < 256; ++i) ram[memory::stats(0xE000 + std::uint32_t(i))] = std::uint8_t(g());
        }
        for (const auto b : touched) std::copy_n(ram + (b << 13), 0x2000, ours.ram() + (b << 13));
        const auto count = work(0x2216);
        original.prepare(r.address, in); ours.prepare(r.address, in); auto& t = tally[name];
        const auto first = original.cpu.cycles, second = ours.cpu.cycles;
        if (!r.run(Machine{*ours.bus, ours.cpu})) { ++t.left; return; }
        std::string problem; if (!original.run(r.address)) problem = "original did not return";
        { auto& c = name == "film: sprite" && work(0x2216) != count ? tally["film: sprite, shown"] : t; c.cycles += double(original.cpu.cycles - first); c.ours += double(ours.cpu.cycles - second); ++c.timed; }
        if (problem.empty() && ours.cpu.pc != original.cpu.pc) problem = "went elsewhere";
        if (problem.empty() && ours.cpu.y != original.cpu.y) problem = "y";
        if (problem.empty() && ours.cpu.sp != original.cpu.sp) problem = "stack";
        if (problem.empty() && ours.cpu.pc == 0x1234 && ours.cpu.a != original.cpu.a) problem = "a";
        if (problem.empty() && *ours.bus->vdc.vram != *original.bus->vdc.vram) problem = "video memory";
        for (const auto b : touched) for (std::uint32_t i = 0; i < 0x2000 && problem.empty(); ++i) if (ram[b << 13 | i] != ours.ram()[b << 13 | i] && !scratch(b << 13 | i, name, true)) problem = at_text(b << 13 | i, ram[b << 13 | i], ours.ram()[b << 13 | i]);
        report(name, problem);
        if (name == "film: sprite" && work(0x2216) != count) ++shown;
        ours.load(); if (name == "film: sprite") *ours.bus->vdc.vram = *original.bus->vdc.vram;
    }
    long shown = 0;

    // Whole pictures, unpacked by the original into the graphics chip.
    void pictures() {
        const std::string name = "whole pictures"; std::uint32_t at = 0x6Au << 13;
        original.load_all(); const int moved = routines::film_layout(clean)->fades - 0x4A7A;
        for (int number = 0; number < 200; ++number) {
            const int size = clean[at] | clean[at + 1] << 8; const auto start = at + 2;
            if (size < 8 || at + std::uint32_t(size) > (0x87u << 13)) break;
            const int pieces = clean[start + 1] | clean[start + 2] << 8, kind = clean[start];
            if (kind & ~0x43 || (kind & 3) == 3 || !pieces || pieces * (kind & 0x40 ? 64 : 16) > 0x6000) break;
            std::uint32_t from = start; const auto picture = unpack_picture([&] { return clean[from++]; });
            original.load(); original.prepare(0x432B, {}); auto& cpu = original.cpu; auto& bus = *original.bus; const auto packed = start + 3;
            for (int i = 0; i < 3; ++i) cpu.mpr[std::size_t(4 + i)] = std::uint8_t((packed >> 13) + unsigned(i));
            cpu.x = std::uint8_t(packed); cpu.a = std::uint8_t(0x80 | (packed >> 8 & 0x1F)); original.ram()[memory::work(0x201F)] = std::uint8_t(kind & 3);
            bool fine = original.run(); bus.write_vdc(cpu, 0, 0); bus.write_vdc(cpu, 2, 0); bus.write_vdc(cpu, 3, 0x10); bus.write_vdc(cpu, 0, 2);
            const auto call = [&](std::uint16_t pc) { cpu.sp = 0xEF; pce::push(bus, cpu, 0x12); pce::push(bus, cpu, 0x33); cpu.pc = pc; return original.run(); };
            for (int i = 0; i < pieces && fine; ++i) fine = call(std::uint16_t(0x47A6 + moved)) && call(std::uint16_t((picture.figure ? 0x473D : 0x46DA) + moved));
            long bad = 0; for (std::size_t i = 0; i < picture.bytes.size(); ++i) { const auto w = (*bus.vdc.vram)[0x1000 + i / 2]; bad += std::uint8_t(i & 1 ? w >> 8 : w) != picture.bytes[i]; }
            ++kinds[kind]; bytes += long(picture.bytes.size());
            report(name, !fine ? "original did not return" : bad ? "picture " + std::to_string(number) + ": " + std::to_string(bad) + " bytes" : "");
            at += std::uint32_t(size);
        }
    }
    std::map<int, long> kinds; long bytes = 0;

    // As the original's own beginning does it, without the disc.
    std::vector<std::uint8_t> first_voice;
    bool start_film() {
        original.load_all(); int from = 0; for (int at = 0x4000; at < 0x4060 && !from; ++at) if (byte(at) == 0x20 && word(at + 1) == 0x4179) from = at;
        int to = from; while (to < 0x4070 && !(byte(to) == 0x64 && byte(to + 1) == 0x2E)) ++to;
        original.prepare(std::uint16_t(from), {}); original.cpu.mpr[4] = 0x7E;
        original.ram()[memory::in_code(0x68, 0x4155)] = 0x60;                       // no waiting for the next frame, no interrupts
        auto* added = original.ram() + memory::stats(0xF000); for (int i = 0; i < 0xFF0; ++i) if (added[i] == 0xEE && added[i + 3] == 0x58 && added[i + 4] == 0x60) added[i + 3] = 0xEA;
        if (!from || to == 0x4070 || !original.run(to)) return false;
        original.ram()[memory::work(0x20F3)] &= std::uint8_t(~4);                   // no effects by line yet
        for (const auto b : touched) std::copy_n(original.ram() + (b << 13), 0x2000, clean.data() + (b << 13));
        return true;
    }
    // Working space during whole films, more than in a single call.
    std::map<std::string, long> answered;
    bool passing(std::uint32_t at) const {
        const int a = at & 0x1FFF, bank = int(at >> 13);
        if (bank == 0xF8) return scratch(at, "film: script", true) || scratch(at, "film: animation", true) || scratch(at, "film: sprite", true) || (a >= 0x74 && a <= 0x7F);
        // Operands inside the subtitles' own code, written just before they are used.
        static const std::set<int> operands{0xEAE9, 0xEBCF, 0xEBD0, 0xEBF8, 0xEBF9, 0xECFE, 0xED07, 0xED09, 0xED0D, 0xED0E, 0xED11, 0xED12, 0xED7D, 0xED7F, 0xEECA, 0xEF66, 0xEFD1, 0xEFD3, 0xF161, 0xF162, 0xF18E, 0xF219, 0xF21A, 0xF949, 0xF94A};
        for (const auto& mouth : routines::film_mouths) if (bank == mouth.bank && layout && byte(mouth.start) == 0xBD && word(mouth.start + 1) == 0x26F6)
            for (const int i : {14, 17, 23, 26}) if ((word(mouth.start + i) & 0x1FFF) == a) return true;
        return bank == 0x68 ? scratch(at, "", true) : bank == 0x87 && operands.count((a | 0xE000) - subtitles_moved);
    }
    int subtitles_moved = 0;
    // The film goes on from the snapshot, once with the original's code alone and
    // once with all the C++ in place, and has to stay the same in every frame.
    // The disc answers at once; sound and waiting are left out.
    void go_on(int frames) {
        Side original(true), ours(true), probe(true); long tried = 0; if (!disc.empty()) original.voice = ours.voice = first_voice;
        original.load_all(); ours.load_all(); *ours.bus->vdc.vram = *original.bus->vdc.vram; long commands_done = 0; int frame = 0; std::string problem;
        const auto replaced = [&]() -> const char* {
            auto& cpu = ours.cpu; auto* ram = ours.ram(); if ((cpu.pc >> 14) != 1) return nullptr;
            const auto bank = cpu.mpr[cpu.pc >> 13];
            for (const auto& r : film_live_table) if (r.address == cpu.pc && r.bank == bank && code_matches(r, ram)) {
                // Now and then the original does the same beside it, to compare the time.
                auto& t = tally[r.name]; const bool timed = t.timed < 40 || !(++tried % (std::getenv("FILM_TIMES") ? 41 : 997)); const auto before = cpu;
                if (timed) { std::copy_n(ram, 0x200000, probe.ram()); *probe.bus->vdc.vram = *ours.bus->vdc.vram; probe.voice = ours.voice; }
                if (!r.run(Machine{*ours.bus, cpu})) continue;
                if (timed) {
                    probe.cpu = before; probe.cpu.ticks = std::max(probe.cpu.ticks, probe.bus->vdc.raster.master_ticks); bool there = false;
                    try { for (long i = 0; i < 100000 && !there; ++i) { probe.cpu.p |= pce::I; if (!probe.disc_drive()) pce::interpret_step(*probe.bus, probe.cpu, ~0ULL); there = probe.cpu.pc == cpu.pc && probe.cpu.sp == cpu.sp; } } catch (const pce::Fault&) {}
                    if (there) { ++t.timed; t.cycles += double(probe.cpu.cycles - before.cycles); t.ours += double(cpu.cycles - before.cycles);
                        if (std::getenv("FILM_TIMES")) std::printf("T %s %llu %llu\n", r.name, (unsigned long long)(cpu.cycles - before.cycles), (unsigned long long)(probe.cpu.cycles - before.cycles)); }
                }
                return r.name;
            }
            for (const auto& r : film_table) if (r.address == cpu.pc && r.bank == bank && code_matches(r, std::span<const std::uint8_t>{ram, 0x200000})) if (const auto e = r.run({ram, 0x200000}, {cpu.a, cpu.x, cpu.y}, {})) {
                for (const auto& w : e->writes) ram[w.address] = w.value;
                if (e->a) cpu.a = *e->a;
                if (e->carry) cpu.p = std::uint8_t(*e->carry ? cpu.p | pce::C : cpu.p & ~pce::C);
                if (e->go_on) cpu.pc = e->go_on; else Machine{*ours.bus, cpu}.go_back();
                return r.name;
            }
            return nullptr;
        };
        // What the console does in every frame, as far as the film sees it: the
        // subtitles, last frame's sprites, all tasks, the scrolling.
        struct Part { int pc, stop; }; std::vector<Part> parts;
        for (int at = 0x6000; at < 0x7FF0; ++at) if (byte(at) == 0x43 && byte(at + 1) == 0x80 && byte(at + 2) == 0x48 && byte(at + 3) == 0xA9 && byte(at + 4) == 0x1F && byte(at + 9) == 0x80) { parts.push_back({at, -1}); for (const auto& f : routines::film_subtitles) if (f.hook == at) subtitles_moved = f.moved; }
        parts.push_back({0x4061, 0x4068}); parts.push_back({0x4190, -1}); parts.push_back({layout->scroll + (layout->shakes ? 0xE5 : 0x81), -1});
        // Runs until it is back. The disc takes a while, and the subtitles go on in
        // the meantime; the English version relies on that.
        const std::function<bool(Side&, bool, int)> finish = [&](Side& side, bool cpp, int stop) {
            auto& cpu = side.cpu;
            try { for (long i = 0; i < 4000000; ++i) {
                cpu.p |= pce::I;
                if (cpu.pc == 0xE009 && !cpu.mpr[7] && parts.size() > 3) {
                    const auto before = cpu;
                    for (int k = 0; k < 90; ++k) { cpu.mpr[7] = 0x87; cpu.mpr[3] = 0x69; cpu.pc = std::uint16_t(parts[0].pc); pce::push(*side.bus, cpu, 0x12); pce::push(*side.bus, cpu, 0x33); if (!finish(side, cpp, -1)) return false; }
                    const auto ticks = cpu.ticks; cpu = before; cpu.ticks = ticks;
                }
                if (const auto* name = cpp ? replaced() : nullptr) { ++commands_done; ++answered[name]; }
                else if (!side.disc_drive() && pce::interpret_step(*side.bus, cpu, ~0ULL) != pce::Exit::executed) return false;
                if (cpu.pc == 0x1234 || cpu.pc == stop) return true;
            } } catch (const pce::Fault& e) { std::printf("fault at %04x: %s\n", cpu.pc, e.what()); }
            return false;
        };
        for (; frame < frames && problem.empty() && original.ram()[memory::stats(0xE66D)] != 4; ++frame) {
            for (const auto part : parts) {
                for (auto* side : {&original, &ours}) { side->prepare(std::uint16_t(part.pc), {}); side->cpu.mpr[3] = 0x69; }
                if (!finish(original, false, part.stop)) { std::printf("  stopped at %04x\n", original.cpu.pc); goto over; }
                const bool back = finish(ours, true, part.stop);
                if (!back && problem.empty()) problem = "did not return";
                if (problem.empty() && ours.cpu.sp != original.cpu.sp) problem = "stack";
                if (!problem.empty()) { char text[60]; std::snprintf(text, sizeof text, " (part %04x, frame %d, at %04x)", unsigned(part.pc), frame, ours.cpu.pc); problem += text; break; }
            }
            for (auto* side : {&original, &ours}) { side->cpu.ticks += 5000; side->bus->sync(side->cpu); }      // the last words reach video memory
            for (std::uint32_t at = 0; at < 0x200000 && problem.empty(); ++at) {
                if (original.ram()[at] == ours.ram()[at] || at >> 13 == 0xFF || passing(at)) continue;
                problem = "frame " + std::to_string(frame) + ": " + at_text(at, original.ram()[at], ours.ram()[at]);
            }
            if (problem.empty() && *ours.bus->vdc.vram != *original.bus->vdc.vram) problem = "frame " + std::to_string(frame) + ": video memory";
            if (problem.empty() && ours.bus->vce.palette != original.bus->vce.palette) problem = "frame " + std::to_string(frame) + ": colours";
        }
    over:
        tally["frames in a row"].compared += frame - 1; report("frames in a row", problem);
        std::printf("  %d frames%s, %ld calls answered by C++\n", frame, original.ram()[memory::stats(0xE66D)] == 4 ? ", to the end" : "", commands_done);
    }
};
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: verify_film SNAPSHOT [cases] [seed] [data track] [frames per film]"); return 2; }
    std::ifstream f(argv[1], std::ios::binary); if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); return 2; }
    if (argc > 4) { std::ifstream track(argv[4], std::ios::binary); disc.assign(std::istreambuf_iterator<char>(track), {}); if (disc.size() < 0x4F * 0x40000) { std::puts("cannot read the data track"); return 2; } }
    const long cases = argc > 2 ? std::atol(argv[2]) : 2000; g.seed(unsigned(argc > 3 ? std::atoi(argv[3]) : 1994));
    const int frames = argc > 5 ? std::atoi(argv[5]) : 3000;
    auto checker = std::make_unique<Checker>();
    const auto check = [&](const char* what, long times) {
        if (!checker->begin(what)) { ++wrong; return; }
        const auto* l = checker->layout; std::set<int> mine{0x4257, 0x42B9, l->fades, l->fades - 0x0D, l->fades + 0x0D, l->fades + 0x1C, l->fades + 0x2B, l->fades + 0x2D8, l->fades + 0x2F8, l->scroll, l->figure + 3, l->animation + 0x1A, l->script, l->scroll + (l->shakes ? 0xE5 : 0x81)};
        for (const int at : mine) if (std::none_of(film_table.begin(), film_table.end(), [&](const auto& r) { return r.address == at && code_matches(r, clean); })) { std::printf("%s: %04x isn't the original's code\n", what, unsigned(at)); ++wrong; }
        for (const auto& r : film_table) if (mine.count(r.address) && code_matches(r, clean)) for (long n = 0; n < times * (r.address == l->script || r.address == l->animation + 0x1A ? 4 : 1); ++n) checker->routine(r);
        for (const auto& r : film_live_table) if (std::string(r.name) == "film: picture byte" || (std::string(r.name) == "film: sprite" && r.address == l->figure + 0x15C)) {
            const auto unpacking = memory::in_code(0x68, 0x4342); auto look = std::vector<std::uint8_t>(clean.begin() + (0x68 << 13), clean.begin() + (0x69 << 13)); look[unpacking & 0x1FFF] = 0;
            if (!std::equal(std::begin(r.code), std::end(r.code), look.begin() + (r.address & 0x1FFF))) { std::printf("%s: %04x isn't the original's code\n", what, unsigned(r.address)); ++wrong; continue; }
            for (long n = 0; n < times * 2; ++n) checker->live(r);
        }
    };
    // The card's routines for the disc, the voice chip and the screen's shape: "done".
    for (int at = 0; at < 0xDB; at += 3) if (at < 0x8A || (at > 0x9A && at < 0xA0) || at > 0xC6) { clean[std::size_t(at)] = 0xA9; clean[std::size_t(at + 1)] = 0; clean[std::size_t(at + 2)] = 0x60; }
    check(argv[1], cases); checker->go_on(1200); checker->pictures();
    if (argc > 4) {
        // The pictures of all films, each time with the first film's player.
        for (int number = 0x21; number < 0x4F; ++number) {
            const std::span<const std::uint8_t> data(disc.data() + number * 0x40000 + 0x1000, 0x3A000);
            if (data[0] == 0x64 && data[1] == 0x2E) continue;                       // a program
            std::copy(data.begin(), data.end(), clean.begin() + (0x6A << 13)); const long before = tally["whole pictures"].compared; checker->pictures();
            if (const long count = tally["whole pictures"].compared - before) std::printf("pictures %02x: %ld\n", unsigned(number), count);
        }
        for (int number = 0x20; number < 0x4F; ++number) {
            const std::span<const std::uint8_t> program(disc.data() + number * 0x40000 + 0x1000, 0x3E000);
            if (program[0] != 0x64 || program[1] != 0x2E || program[2] != 0xA9 || program[3] != 0x16) continue;
            if (const char* only = std::getenv("FILM_ONLY"); only && std::strtol(only, nullptr, 16) != number) continue;
            std::copy(program.begin(), program.end(), clean.begin() + (0x68 << 13)); std::copy_n(program.begin() + 0x2C20D, 0x1800, clean.begin() + (0x87 << 13) + 0x800);
            char name[32]; std::snprintf(name, sizeof name, "program %02x", unsigned(number)); check(name, std::max(cases / 20, 20L));
            checker->first_voice.assign(program.begin() + 0x2E000, program.end());
            if (checker->start_film()) checker->go_on(frames); else { std::puts("  did not start"); ++wrong; }
        }
    }
    std::printf("answered by C++ in whole films:"); for (const auto& [name, count] : checker->answered) std::printf(" %s %ld,", name.c_str() + 6, count); std::puts("");
    long all = 0; for (const auto& [name, t] : tally) { std::printf("%-26s %8ld compared, %7ld left to the original, %ld mismatches", name.c_str(), t.compared, t.left, t.bad); if (t.cycles > 0) std::printf("  (cycles %.0f, ours %.0f)", t.cycles / double(t.timed), t.ours / double(t.timed)); std::puts(""); all += t.compared; }
    std::printf("%ld bytes of pictures; %ld sprites shown\n%ld comparisons, %ld mismatches\n", checker->bytes, checker->shown, all, wrong);
    return wrong != 0;
}
