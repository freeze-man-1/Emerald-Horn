// Runs the ORIGINAL code for telling messages beside the C++ on random texts,
// with names, numbers, choices and texts inside texts, in random windows. With
// a snapshot of a mini game, its own routines are tried on random moments too.
// (During a game the same comparison can be made with ED_BESIDE, see beside.hpp.)
#include "../src/port/glue_routines.hpp"
#include "beside.hpp"
#include <random>
using namespace ed;

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: verify_glue SNAPSHOT SYSTEM_CARD [cases] [seed]"); return 2; }
    const long cases = argc > 3 ? std::atol(argv[3]) : 2000; std::mt19937 g(argc > 4 ? unsigned(std::atoi(argv[4])) : 1994);
    const auto below = [&](unsigned n) { return unsigned(g() % n); }; const auto one_in = [&](unsigned n) { return !below(n); };
    pce::Bus clean, bus;
    for (auto* b : {&clean, &bus}) {
        for (int i = 0; i < 0x20; ++i) b->kind[std::size_t(i)] = pce::BankKind::rom;
        for (int i = 0x68; i < 0x88; ++i) b->kind[std::size_t(i)] = pce::BankKind::ram;
        b->kind[0xF8] = pce::BankKind::ram; b->enable_vdc(); b->vce.enabled = true;
    }
    std::ifstream file(argv[1], std::ios::binary); if (!file.read(reinterpret_cast<char*>(clean.bytes->data()), 0x200000)) { std::puts("cannot read the snapshot"); return 2; }
    std::ifstream card(argv[2], std::ios::binary); if (!card.read(reinterpret_cast<char*>(clean.bytes->data()), 0x40000)) { std::puts("cannot read the card"); return 2; }
    auto* ram = bus.bytes->data(); const auto put = [&](int at, unsigned v) { ram[memory::work(std::uint32_t(at))] = std::uint8_t(v); };
    const auto stat = [&](int at) -> std::uint8_t& { return ram[memory::stats(std::uint32_t(at))]; };
    Beside beside("-"); long here = 0;
    const auto text = [&](int length, bool inside) {
        std::string s;
        while (length-- > 0) switch (below(inside ? 14 : 30)) {
            case 0: s += '\x0D'; break;
            case 1: s += char(4 + below(4)); break;
            case 2: s += char(0x0E + below(2)); break;
            case 3: s += '\x15'; s += char(0x81 + below(7)); break;
            case 4: s += "?!-"[below(3)]; break;
            case 5: case 6: s += ' '; break;
            case 7: s += char(0x80 + below(0x50)); break;
            case 14: s += '\x13'; s += char(0x80 | (one_in(3) ? 0x7E + below(2) : below(0x10))); break;
            case 15: s += char(0x1A + below(3)); break;
            case 16: s += one_in(2) ? '\x1D' : '\x1E'; s += char(1 + below(4)); break;
            case 17: s += '\x01'; break;
            case 18: s += '\x10'; s += char(below(3) * 6); break;
            case 19: s += '\x12'; break;
            case 20: s += '\x11'; s += char(1 + below(60)); break;
            case 21: s += char(2 + below(2)); s += char(1 + below(8)); break;
            case 22: s += '\x14'; break;
            default: s += char('a' + below(26));
        }
        return s;
    };
    const auto write = [&](std::uint32_t at, const std::string& s) { for (std::size_t i = 0; i <= s.size(); ++i) ram[at + i] = i < s.size() ? std::uint8_t(s[i]) : 0; };
    const auto cpu = [&](const LiveRoutine& r) { pce::Cpu c{}; c.mpr = {0xFF, 0xF8, 0x68, std::uint8_t(r.bank == 0x68 ? 0x6D : r.bank), 0x73, 0x74, 0x75, 0x87}; c.sp = 0xDF; c.p = pce::I; c.pc = r.address; return c; };
    for (const auto& r : glue::live_table) here += code_matches(r, clean.bytes->data());
    std::printf("%ld of %zu routines are in this snapshot\n", here, std::size(glue::live_table));
    const auto& message = glue::message_table[0];
    if (code_matches(message, clean.bytes->data())) for (long n = 0; n < cases; ++n) {
        *bus.bytes = *clean.bytes; bus.vdc.vram->fill(0x100);
        ram[memory::in_code(0x68, 0x515A)] = 0x6D; ram[memory::in_code(0x68, 0x5E89)] = 0; ram[memory::only_measuring] = one_in(8);
        const int width = 6 + int(below(25)), height = 4 + int(below(12));
        put(0x2077, below(20)); put(0x2078, below(10)); put(0x2079, unsigned(width)); put(0x207A, unsigned(height)); put(0x311B, 2); put(0x311C, 2);
        put(0x2073, 1 + below(unsigned(width))); put(0x2074, 2 + below(4)); put(0x207C, 0x23); put(0x207D, 0x31);
        for (const int at : {0x2B56, 0x2B59, 0x2B5A, 0x2B5B, 0x2B5C, 0x2B7F, 0x2B80, 0x208C}) put(at, 0);
        put(0x2B57, below(3) * 5); put(0x2B58, 16); put(0x2B81, below(14)); put(0x2084, one_in(8) ? 8 : 0); put(0x2081, g() & 0x80); put(0x2088, g() & 1); put(0x323B, below(0x12)); put(0x2082, one_in(6) ? 0x40 : 0);
        write(memory::work(0x3123), text(1 + int(below(120)), false));
        for (int i = 0; i < 6; ++i) {
            stat(0xEDBA + i) = std::uint8_t(g()); stat(0xEDC3 + i) = std::uint8_t(one_in(2) ? 0 : g()); stat(0xEDCC + i) = 0; stat(0xEDD5 + i) = std::uint8_t(below(8));
            const int at = 0xE000 + 0x1C00 + i * 32; stat(0xEDDE + i) = std::uint8_t(at); stat(0xEDE4 + i) = std::uint8_t(at >> 8); write(memory::stats(std::uint32_t(at)), text(int(below(10)), true));
        }
        auto c = cpu(message); beside.check(message, {bus, c});
    }
    // Any routine of a mini game: the state of the snapshot, with its variables stirred.
    const auto game = [&](const auto& table, std::initializer_list<int> marks) {
        for (const auto& r : table) if (code_matches(r, clean.bytes->data())) for (long n = 0; n < std::min(cases, 300L); ++n) {
            *bus.bytes = *clean.bytes; bus.vdc.vram->fill(0);
            const int task = 3 + int(below(8)); put(0x2027, unsigned(task));
            put(0x222D, below(4) ? 0 : 1u << below(8)); put(0x2228, below(3) ? 0 : 1u << below(8)); for (const int m : marks) put(m, one_in(3) ? 0xFF : below(5));
            put(0x2CFA, below(6)); put(0x2D35, below(6)); put(0x2CE2, 1 + below(5));
            for (int column : {0x2716, 0x2736, 0x27B6, 0x27D6}) put(column + task, column == 0x27B6 ? below(5) : below(12));
            put(0x26F6 + task, below(3)); put(0x28F6 + task, below(6));
            put(0x2249, g()); put(0x224A, g()); put(0x224B, g()); for (int i = 0; i < 3; ++i) stat(0xFFD1 + i) = std::uint8_t(i == 2 && !one_in(4) ? 0 : g());
            auto c = cpu(r); pce::push(bus, c, 0x41); pce::push(bus, c, 0xA1);
            if (std::string_view(r.name) == "slot: celebrate") pce::push(bus, c, std::uint8_t(below(6)));
            beside.check(r, {bus, c});
        }
    };
    game(glue::minigame::slot_table, {0x2CF6, 0x2D0B}); game(glue::minigame::shooting_table, {0x2CDF});
    beside.write();
    return beside.wrong() != 0;
}
