// Runs the ORIGINAL code of the core loop beside the C++ on random states of the
// whole machine: memory, stack, registers, picture memory and the video chip's
// registers are compared (live_check.hpp, which does the same during a game).
#include "../src/port/kernel_routines.hpp"
#include "../src/port/live_check.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
using namespace ed;

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: verify_kernel SNAPSHOT SYSTEM_CARD [cases] [seed]"); return 2; }
    std::vector<std::uint8_t> clean(0x200000), card(0x40000);
    const auto read = [](const char* name, std::vector<std::uint8_t>& to) { std::ifstream f(name, std::ios::binary); return bool(f.read(reinterpret_cast<char*>(to.data()), std::streamsize(to.size()))); };
    if (!read(argv[1], clean) || !read(argv[2], card)) { std::puts("cannot read the files"); return 2; }
    std::copy(card.begin(), card.end(), clean.begin());
    pce::Bus bus;
    for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
    for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
    bus.kind[0xF8] = pce::BankKind::ram; bus.enable_continuous_video(); bus.enable_interrupts(); bus.enable_joypad(false, true);
    auto* ram = bus.bytes->data(); auto& video = *bus.vdc.vram;
    const long cases = argc > 3 ? std::atol(argv[3]) : 300; std::mt19937 g(argc > 4 ? unsigned(std::atoi(argv[4])) : 1994);
    const auto below = [&](unsigned n) { return unsigned(g() % n); };
    const auto set = [&](std::uint32_t at, unsigned v) { ram[at] = std::uint8_t(v); };
    const auto work = [](int at) { return memory::work(std::uint32_t(at)); };
    LiveCheck check("all");
    for (const auto& r : kernel::live_table) if (!code_matches(r, clean.data())) std::printf("%s: this isn't the original's code here\n", r.name);
    std::uint64_t ticks = 1000; long senseless = 0;                    // states in which the original would read where nothing is
    for (long n = 0; n < cases; ++n) for (const auto& r : kernel::live_table) {
        const std::string name = r.name; const auto is = [&](const char* part) { return name.find(part) != std::string::npos; };
        if (!code_matches(r, clean.data())) continue;
        std::copy(clean.begin(), clean.end(), ram); for (auto& w : video) w = std::uint16_t(g());
        for (const int at : {0x2000, 0x2001, 0x2002, 0x220C, 0x220D, 0x2210, 0x2211, 0x2B57, 0x2B5B, 0x2228, 0x222D, 0x2232, 0x20B0, 0x20BA, 0x2633, 0x2634, 0x2635, 0x2077, 0x2078}) if (below(2)) set(work(at), g());
        for (int i = 0; i < 128; ++i) set(work(0x2EA6 + i), g());
        for (int i = 0; i < 256; ++i) set(0x87u << 13 | (0xC54 + i), g());
        const int cell = int(below(0x800)); set(work(0x203A), unsigned(cell)); set(work(0x203B), unsigned(cell >> 8));
        set(work(0x203C), 3 + below(20)); set(work(0x202C), below(38)); set(work(0x208C), 4 + below(40)); set(work(0x3251), below(100));
        set(memory::in_code(0x68, 0x41A8), below(4) ? 0 : below(29)); set(memory::in_code(0x68, 0x52BE), 1 + below(3)); set(memory::in_code(0x68, 0x52BF), 1 + below(3)); set(memory::in_code(0x68, 0x4157), below(2));
        // Free places in the tables, and tasks that rest.
        for (int i = 0; i < 38; ++i) if (!below(3)) set(work(0x2706 + i), below(3) ? below(20) : 0xFF);
        pce::Cpu cpu{}; cpu.mpr = {0xFF, 0xF8, 0x68, 0x6C, 0x73, 0x74, 0x75, 0x87}; cpu.mpr[std::size_t(r.address >> 13)] = r.bank; cpu.sp = std::uint8_t(0xC0 + below(0x20)); cpu.p = pce::I; cpu.pc = r.address; cpu.ticks = ticks += 5000;
        if (r.anywhere) cpu.mpr[7] = 0;
        cpu.a = std::uint8_t(g()); cpu.x = std::uint8_t(g()); cpu.y = std::uint8_t(g());
        if (is("two cells") || is("row") || is("column")) cpu.a = std::uint8_t(1 + below(is("column") ? 32 : 64));
        if (is("write words") || is("read words")) { cpu.x = std::uint8_t(1 + below(40)); cpu.y = std::uint8_t(2 * below(20)); bus.vdc.selected = 2; }
        if (is("figure at choice")) cpu.y = std::uint8_t(below(32));
        if (is("digits")) cpu.y = std::uint8_t(1 + below(8));
        if (is("choice")) cpu.a = std::uint8_t(below(20));
        // Texts and colours: somewhere in a page of our own.
        const int page = 0x3700; for (int i = 0; i < 0x300; ++i) set(work(page + i), below(12) ? (below(3) ? '0' + below(12) : g()) : 0);
        for (const int at : {0x207C, 0x207E, 0x2010}) { const int to = page + int(below(200)) + (at == 0x207E ? 0x200 : 0); set(work(at), unsigned(to)); set(work(at + 1), unsigned(to >> 8)); if (at == 0x2010) set(work(to), 1 + below(4)); }
        if (is("skip texts")) { const int to = page + int(below(100)); cpu.x = std::uint8_t(to); cpu.y = std::uint8_t(to >> 8); cpu.a = std::uint8_t(below(9)); set(work(page + 0x2FF), 0); }
        if (is("colours")) cpu.a = std::uint8_t(is("take") ? 1 + below(3) : is("give") ? 0x80 | g() : below(32));
        if (is("start") && !is("text")) { int task = 0; for (int i = 0; i < 38; ++i) if (ram[work(0x266C + i)]) task = i; set(work(0x202C), unsigned(task)); if (r.address == 0x547C) cpu.a = std::uint8_t(1 + below(254)); }
        if (is("disc interrupt") || is("timer interrupt") || is("frame interrupt begins")) { pce::push(bus, cpu, 0x41); pce::push(bus, cpu, 0x9B); pce::push(bus, cpu, 0); }
        else { const int from = page + 0x280; for (int i = 0; i < 3; ++i) for (const auto v : {0x2C, 0x00, 0x60}) set(work(from + 1 + i * 3 + (v == 0x2C ? 0 : v ? 2 : 1)), unsigned(v)); 
            if (is("start task here")) for (const auto& [i, v] : {std::pair{1, 0x93u}, std::pair{2, 1 + below(254)}, std::pair{3, 0x34u}, std::pair{4, 0x60u}}) set(work(from + i), v);
            if (is("back")) { pce::push(bus, cpu, 0x68); pce::push(bus, cpu, 0x69); pce::push(bus, cpu, 0x6A); pce::push(bus, cpu, 0x6B); }
            pce::push(bus, cpu, std::uint8_t(from >> 8)); pce::push(bus, cpu, std::uint8_t(from)); }
        if (is("interrupt ends") || is("interrupt, pads")) for (const auto v : {0x41, 0x9B, 0, 1, 2, 3}) pce::push(bus, cpu, std::uint8_t(v));
        bus.quiet_until = 0; try { check(r, bus, cpu); } catch (const pce::Fault&) { ++senseless; } ticks = std::max(ticks, cpu.ticks);
    }
    std::printf("%s\n%ld states made no sense\n", check.report().c_str() + 1, senseless);
    return check.wrong() ? 1 : 0;
}
