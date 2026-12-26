#include "system_card.hpp"
#include "../rules/letters.hpp"
#include "music_routines.hpp"
#include "pce/sector.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ed::card {
namespace {

// Zero page parameters, by the names the card's documentation uses.
enum : std::uint16_t { ax = 0x20F8, bx = 0x20FA, cx = 0x20FC, dx = 0x20FE };
constexpr std::uint32_t vectors = 0x1FF6, sound = 2 * 0x2000;
constexpr int waves = 45, envelopes = 16;

struct Guest {
    pce::Bus& bus; pce::Cpu& cpu;
    std::uint8_t get(int at) { return bus.read(cpu, std::uint16_t(at)); }
    void put(int at, int value) { bus.write(cpu, std::uint16_t(at), std::uint8_t(value)); }
    int word(int at) { return get(at) | get(at + 1) << 8; }
    void word(int at, int value) { put(at, value); put(at + 1, value >> 8); }
    void flag(std::uint8_t mask, bool on) { cpu.p = std::uint8_t(on ? cpu.p | mask : cpu.p & ~mask); }
    void result(int value) { cpu.a = std::uint8_t(value); cpu.nz(cpu.a); }
    // Time passes and interrupts are noticed, as after an ordinary instruction.
    void spend(unsigned cycles) { cpu.cycles += cycles; cpu.ticks += std::uint64_t(cycles) * cpu.clock_divisor; bus.begin_instruction(cpu); }
    void go_back() { const int low = pce::pop(bus, cpu), high = pce::pop(bus, cpu); cpu.pc = std::uint16_t((low | high << 8) + 1); spend(7); }
};

// The routines, and places inside those that take long. An interrupt can come
// between any two steps, so the place has to be an address.
enum Place : std::uint16_t {
    voice_write = 0xE039, voice_play = 0xE03C, backup_format = 0xE048, get_letter = 0xE060,
    multiply_words = 0xE0C3, has_memory = 0xE0DE,
    voice_write_bytes = 0xFE00, voice_write_picture = 0xFE01, voice_write_banks = 0xFE02, voice_write_stored = 0xFE03,
};

// ad_write: copies memory into the voice chip's own memory.
void begin_voice_write(Guest& g) {
    g.result(g.get(0x180B) & 3);
    if (g.cpu.a) return g.go_back();                                 // busy with the disc
    if (g.word(cx) != 0xFFFF) {                                      // $ffff: go on where the last one ended
        g.cpu.x = g.get(cx); g.cpu.y = g.get(cx + 1); g.put(0x1808, g.cpu.x); g.put(0x1809, g.cpu.y);
        g.put(0x180D, g.get(0x180D) | 3); g.put(0x180D, g.get(0x180D) & ~1); g.put(0x180D, g.get(0x180D) & ~2);
    }
    const int from = g.get(dx + 1);
    if (from == 0) g.cpu.pc = voice_write_bytes;
    else if (from == 0xFF) {
        g.put(0x20F7, 1); g.bus.write_vdc(g.cpu, 0, 1); g.bus.write_vdc(g.cpu, 2, g.get(bx)); g.bus.write_vdc(g.cpu, 3, g.get(bx + 1));
        g.put(0x20F7, 2); g.bus.write_vdc(g.cpu, 0, 2); g.word(bx, 2);
        g.cpu.pc = voice_write_picture;
    } else if (from > 6) { g.result(0x22); return g.go_back(); }
    else {                                                           // a page of memory to look through, and a bank
        g.put(0x2268, g.cpu.mpr[std::size_t(from)]); g.put(dx, g.get(bx)); g.cpu.mpr[std::size_t(from)] = g.get(bx); g.word(bx, from << 13);
        g.cpu.pc = voice_write_banks;
    }
    g.spend(60);
}
void one_voice_byte(Guest& g) {
    const auto place = g.cpu.pc; if (place != voice_write_bytes && g.get(0x180C) & 4) return g.spend(12);       // still storing the last one
    const int page = g.get(dx + 1), at = g.word(bx), left = (g.word(ax) - 1) & 0xFFFF;
    g.put(0x180A, g.get(at)); g.word(ax, left);
    if (place == voice_write_picture) g.put(bx, g.get(bx) ^ 1); else g.word(bx, at + 1);
    if (place == voice_write_banks && left && !((at + 1) & 0x1FFF)) {
        g.put(dx, g.get(dx) + 1); g.cpu.mpr[std::size_t(page)] = g.get(dx); g.word(bx, page << 13);
    }
    if (place == voice_write_bytes) { g.cpu.pc = voice_write_stored; return g.spend(25); }     // this way every one is stored before it goes on
    if (left) return g.spend(45);
    if (place == voice_write_picture) g.put(0x2272, 0);
    if (place == voice_write_banks) g.cpu.mpr[std::size_t(page)] = g.get(0x2268);
    g.cpu.a = 0; g.go_back();
}
void voice_byte_stored(Guest& g) {
    if (g.get(0x180C) & 4) return g.spend(12);
    if (g.word(ax)) { g.cpu.pc = voice_write_bytes; return g.spend(20); }
    g.cpu.a = 0; g.go_back();
}
// ad_play: plays from the voice chip's memory. _dl: bit 7 repeat, the rest nonzero to play the same again.
void play_voice(Guest& g) {
    // Bit 0 of $180c only says that the last one is over (or nearly, $1803): the caller finds that in X. It is no reason to refuse.
    const int ended = g.get(0x180C) & 1; g.cpu.x = std::uint8_t(ended ? ended : g.get(0x1803) & 4);
    const int asked = g.get(0x180D) & 0x20, playing = asked ? asked : g.get(0x180C) & 8;
    if (playing) { g.result(playing); return g.go_back(); }
    const int mode = g.get(dx); g.put(0x22A5, mode & 0x80);
    if (!(mode & 0x7F)) {
        g.word(0x22A8, g.word(bx)); g.word(0x22A6, g.word(ax));
        const int rate = g.get(dx + 1);
        if (rate >= 16) { g.result(rate); g.cpu.nz(std::uint8_t(rate - 16)); g.flag(pce::C, true); return g.go_back(); }
        g.put(0x22AA, rate);
        g.put(0x1808, g.get(0x22A8)); g.put(0x1809, g.get(0x22A9)); g.put(0x180D, g.get(0x180D) | 8); g.get(0x180A); g.put(0x180D, g.get(0x180D) & ~8);
        g.put(0x1808, g.get(0x22A6)); g.put(0x1809, g.get(0x22A7)); g.put(0x180D, g.get(0x180D) | 0x10); g.put(0x180D, g.get(0x180D) & ~0x10);
        g.put(0x180E, g.get(0x22AA)); g.cpu.x = g.get(0x22A6); g.cpu.y = g.get(0x22A7); g.flag(pce::C, false);
    }
    g.put(0x1802, g.get(0x1802) | 8); g.put(0x180D, 0x60);
    g.spend(250); g.result(0x60); g.cpu.a = 0; g.go_back();
}
// An empty backup memory: name, its end, its first free place, and no files.
constexpr std::array<std::uint8_t, 18> empty_backup{'H', 'U', 'B', 'M', 0x00, 0x88, 0x10, 0x80};
void format_backup(Guest& g) {
    constexpr char spell[] = "!BM FORMAT!"; const int text = g.word(ax); bool asked = true;   // the caller has to spell out what it wants
    for (int i = 0; i < 11; ++i) asked &= g.get(text + i) == spell[i];
    if (asked) { std::array<std::uint8_t, 0x800> memory{}; std::copy(empty_backup.begin(), empty_backup.end(), memory.begin()); g.bus.load(0xF7u << 13, memory.data(), memory.size()); }
    g.result(asked ? 0 : 1); g.spend(20000); g.go_back();
}
// The twelve rows of a Japanese letter, or nothing if there is no such letter.
constexpr char kanji[] =
#include "kanji.inc"
    ;
std::array<int, 12> kanji_rows(int code) {
    const int high = code >> 8, low = code & 0xFF, lead = high - (high < 0xA0 ? 0x81 : 0xC1);
    if (lead < 0 || lead > 0x2E || low < 0x40 || low == 0x7F || low > 0xFC) return {};
    const int cell = low - (low < 0x7F ? 0x40 : 0x41), row = lead * 2 + (cell >= 94) + 1;      // Shift-JIS puts two rows of 94 letters into one
    if ((row > 8 && row < 16) || row > 84) return {};
    const auto bits = [](char c) { return c >= 'a' ? c - 'a' + 26 : c >= 'A' ? c - 'A' : c >= '0' ? c - '0' + 52 : c == '+' ? 62 : 63; };
    const int at = ((row < 9 ? row - 1 : row - 8) * 94 + cell % 94) * 24; std::array<int, 12> rows{};
    for (int i = 0; i < 12; ++i) rows[std::size_t(i)] = bits(kanji[at + i * 2]) << 6 | bits(kanji[at + i * 2 + 1]);
    return rows;
}
// ex_getfnt: a Japanese letter as a picture. Letters that don't exist are an empty frame.
void letter(Guest& g) {
    const int at = g.word(bx), code = g.word(ax), high = g.get(dx + 1) & 1 ? 12 : 16; const auto rows = kanji_rows(code);
    const bool known = code == 0x8140 || std::ranges::any_of(rows, [](int row) { return row != 0; });
    for (int row = 0; row < 16; ++row) {
        const int in = row - (high - 12) / 2, frame = in == 1 || in == 10 ? 0x3FF : in > 1 && in < 10 ? 0x201 : 0;
        const int line = in < 0 || in > 11 ? 0 : (known ? rows[std::size_t(in)] : frame) << (high == 12 ? 4 : 2);
        g.put(at + row * 2, line >> 8); g.put(at + row * 2 + 1, line);
    }
    if (known && high == 12) { std::array<std::uint16_t, 12> dots{}; std::copy(rows.begin(), rows.end(), dots.begin()); letter_finder.learn(std::uint16_t(code), dots); }      // for the outlines
    g.spend(1500); g.result(0); g.go_back();
}

// One full wave of the given loudnesses of the note and its overtones.
Wave mix(std::initializer_list<int> loudness) {
    std::array<double, 32> sum{}; int overtone = 1;
    for (const int part : loudness) { for (int i = 0; i < 32; ++i) sum[std::size_t(i)] += part * std::sin(2 * std::numbers::pi * overtone * i / 32); ++overtone; }
    const auto [low, high] = std::minmax_element(sum.begin(), sum.end()); const double bottom = *low, range = *high - *low; Wave out{};
    for (int i = 0; i < 32; ++i) out[std::size_t(i)] = std::uint8_t(std::lround((sum[std::size_t(i)] - bottom) / range * 31));
    return out;
}
} // namespace

Wave wave(int number) {
    switch (number) {
#include "card_sounds.inc"
    }
    // Shapes the game's songs don't use still get a sound of their own.
    return mix({9, number % 7, number * 3 % 5, number * 5 % 4, number % 3});
}

std::vector<std::uint8_t> build() {
    std::vector<std::uint8_t> rom(size, 0xFF);
    const auto word = [&](std::uint32_t at, int value) { rom[at] = std::uint8_t(value); rom[at + 1] = std::uint8_t(value >> 8); };
    for (std::uint32_t at = 0; at < 0xF3; at += 3) rom[at] = 0x4C;   // where routines are entered, for the toolkit's reports
    // Interrupts go straight to the replacements. Software interrupts aren't used.
    const auto entry = [](pce::FirmwareService service) { return int(pce::firmware_service_info(service).entry); };
    word(vectors, entry(pce::FirmwareService::irq_cd)); word(vectors + 2, entry(pce::FirmwareService::irq_vdc));
    word(vectors + 4, entry(pce::FirmwareService::irq_timer)); word(vectors + 6, 0xFFF0); word(vectors + 8, 0xE0F3);
    rom[0x1FF4] = 0x68; rom[0x1FF5] = 0x80;                          // first bank of the card's own memory and of the CD unit's
    rom[0x1EDB] = 3; rom[0x1EDC] = 1;                                // version
    for (int pad = 0; pad < 5; ++pad) rom[0x51D + std::uint32_t(pad)] = std::uint8_t(1 << pad);
    constexpr std::uint8_t read_colours[] = {0xF3, 0x04, 0x04}; std::copy(std::begin(read_colours), std::end(read_colours), rom.begin() + 0x5F0);   // TAI $0404,...

    // The small letters of menus, one bank further on.
    constexpr std::uint8_t small_letters[] = {
#include "small_letters.inc"
    };
    std::fill_n(rom.begin() + 0x2000, 0x800, 0); std::copy(std::begin(small_letters), std::end(small_letters), rom.begin() + 0x2000 + 0x20 * 8);

    // The sound driver's tables.
    const auto put = [&](std::uint32_t at, std::initializer_list<int> list) { for (const int v : list) rom[sound + at++] = std::uint8_t(v); };
    put(0x0C7, {0xD3, 0, 0, 0x06, 0x08, 0x20, 0, 0x60});             // TIN ....,$0806,32; RTS
    put(0x0CF, {0, 0, 0, 1, 3, 4}); put(0x0D5, {38, 38, 38, 77, 155}); // ticks and tempo for each clock
    for (std::uint32_t channel = 0; channel < 6; ++channel) {
        rom[sound + 0x4F7 + channel] = rom[sound + 0xF06 + channel] = std::uint8_t(24 * channel);
        const int main = 0x240E + 12 * int(channel), effects = 0x25AB + 9 * int(channel);
        rom[sound + 0x84E + channel] = std::uint8_t(main); rom[sound + 0x854 + channel] = std::uint8_t(main >> 8);
        rom[sound + 0x124B + channel] = std::uint8_t(effects); rom[sound + 0x1251 + channel] = std::uint8_t(effects >> 8);
    }
    for (int note = 0; note < 88; ++note) word(sound + 0x1714 + 2 * std::uint32_t(note), int(std::lround(3579545.0 / 32 / (27.5 * std::exp2(note / 12.0)))));   // piano keys
    for (int tempo = 35; tempo < 256; ++tempo) rom[sound + 0x17A1 + std::uint32_t(tempo)] = std::uint8_t(std::lround(4369.0 / tempo));   // timer steps per tick
    // How a note's loudness goes: {ticks, change} pairs. $fb starts, $fc sets, $ff ends.
    int at = 0x18C1;
    for (int number = 0; number < envelopes; ++number) {
        word(sound + 0x18A1 + 2 * std::uint32_t(number), 0xC000 + at);
        const int fall = number == 0 ? 0 : number < 4 ? 14 : number < 7 ? 32 : 8, step = number < 4 ? 0xFE00 : number < 7 ? 0xFF00 : 0xF800;
        const int release = number == 0 ? 0x84 : 0xFA + number % 4;
        put(std::uint32_t(at), {0xFB, 0, release, 0xFC, 0, 0x7C}); at += 6;
        if (fall) { put(std::uint32_t(at), {fall, step & 0xFF, step >> 8}); at += 3; }
        if (number >= 7) { put(std::uint32_t(at), {0, 0x40, 0xFF}); at += 3; }
        else { put(std::uint32_t(at), {0, 0, 0}); at += 3; }
        rom[sound + std::uint32_t(at++)] = 0xFF;
    }
    for (int number = 0; number < waves; ++number) { const auto shape = wave(number); std::copy(shape.begin(), shape.end(), rom.begin() + sound + 0x19A6 + 32 * number); }
    return rom;
}

void use_all(pce::FirmwareServices& services) {
    using enum pce::FirmwareService;
    for (unsigned i = 0; i < pce::firmware_service_count; ++i)
        if (const auto service = static_cast<pce::FirmwareService>(i); service != ex_getfnt && service != irq_timer && service != psg_bios) services.enable(service);
}

void start_disc(pce::Bus& bus, pce::Cpu& cpu, pce::SectorProvider& disc) {
    const auto& toc = disc.toc();
    const auto* data = std::find_if(toc.tracks.begin(), toc.tracks.begin() + toc.track_count, [](const auto& t) { return t.type == 4; });
    if (data == toc.tracks.begin() + toc.track_count) throw pce::Fault("the disc has no data track");
    const int first = int(data->index1_lba); std::array<std::uint8_t, 4096> head{};
    for (int i = 0; i < 2; ++i) { const auto sector = disc.read(std::uint32_t(first + i)); std::copy(sector.begin(), sector.end(), head.begin() + i * 2048); }
    // The disc's own program compares its label with the card's copy of it.
    const auto label = head.begin() + 0x820;
    if (!std::equal(label, label + 23, "PC Engine " "CD-ROM SYSTEM")) throw pce::Fault("this isn't a PC Engine CD-ROM");
    bus.load(0x1F * 0x2000 + 0x1FB6, &*label, 0x4A);

    bus.power_on_cpu(cpu);
    constexpr std::uint32_t work = 0xF8u << 13; std::array<std::uint8_t, 0x1100> memory{};
    const auto word = [&](int at, int value) { memory[std::size_t(at - 0x2000)] = std::uint8_t(value); memory[std::size_t(at - 0x1FFF)] = std::uint8_t(value >> 8); };
    word(0x20E7, 0x80); memory[0xF3] = 0x88;                         // the sound driver is off; the screen is off, frames are counted
    for (int hook = 0x2200; hook < 0x220C; hook += 2) word(hook, 0xE8FB);
    word(0x2214, 0x1000); word(0x2220, 0xC800); memory[0x222] = 0x04; word(0x2223, 0xC800); memory[0x225] = 0x04; memory[0x227] = 0x1F;
    memory[0x245] = 0x20; memory[0x246] = 0x1E; word(0x2284, 0xE0F3);
    memory[0x24B] = 8;
    for (int base : {0x2274, 0x2277}) { memory[std::size_t(base - 0x2000)] = std::uint8_t(first >> 16); memory[std::size_t(base - 0x1FFF)] = std::uint8_t(first >> 8); memory[std::size_t(base - 0x1FFE)] = std::uint8_t(first); }
    std::copy(head.begin(), head.begin() + 0x800, memory.begin() + 0x800);
    std::copy(head.begin() + 0x800, head.begin() + 0x900, memory.begin() + 0x1000);
    bus.load(work, memory.data(), memory.size());
    if (!std::equal(empty_backup.begin(), empty_backup.begin() + 4, bus.bytes->begin() + (0xF7u << 13))) bus.load(0xF7u << 13, empty_backup.data(), empty_backup.size());

    cpu.mpr = {0xFF, 0xF8, 0x80, 0x81, 0x82, 0x83, 0x1F, 0x00}; cpu.sp = 0xFB; cpu.clock_divisor = 3; cpu.p = pce::C; cpu.x = 1; cpu.a = 0; cpu.y = 0xFF;
    Guest g{bus, cpu};
    constexpr std::pair<int, int> screen[] = {{5, 0x88}, {6, 0}, {7, 0}, {8, 0}, {9, 0}, {10, 0x0202}, {11, 0x041F}, {12, 0x0F02}, {13, 0xEF}, {14, 0xF6}, {15, 0}, {19, 0x1000}};
    for (const auto& [number, value] : screen) { bus.write_vdc(cpu, 0, std::uint8_t(number)); bus.write_vdc(cpu, 2, std::uint8_t(value)); bus.write_vdc(cpu, 3, std::uint8_t(value >> 8)); }
    g.put(0x0400, 0); g.put(0x1402, 0);
    cpu.pc = 0x2B26;
}

std::optional<std::array<std::uint16_t, 12>> twelve_dots(const pce::Bus& bus, int code, bool& unknown) {
    const auto& memory = *bus.bytes; std::array<std::uint16_t, 12> out{}, plain{};
    if (bus.card_data_only) {
        plain = [&] { std::array<std::uint16_t, 12> r{}; const auto rows = kanji_rows(code); std::copy(rows.begin(), rows.end(), r.begin()); return r; }();
        if (code != 0x8140 && std::ranges::all_of(plain, [](int row) { return row == 0; })) for (int i = 1; i < 11; ++i) plain[std::size_t(i)] = i == 1 || i == 10 ? 0x3FF : 0x201;
    } else {
        // The card has the letters one after the other, nine bytes for six rows, and a table of where each row of the standard starts.
        constexpr std::uint32_t starts = 0x1297, letters = 0x30000; constexpr std::uint8_t in_front[] = {0x18, 0x79, 0x97, 0xF2};      // ADC the table
        if (!std::equal(std::begin(in_front), std::end(in_front), memory.begin() + 0x1288)) { unknown = true; return std::nullopt; }
        const int high = code >> 8, low = code & 0xFF, lead = high - (high < 0xA0 ? 0x81 : 0xC1);
        if (lead < 0 || lead > 0x2E || (high >= 0xA0 && high < 0xE0) || low < 0x40 || low == 0x7F || low > 0xFC) return std::nullopt;
        const int cell = low - (low < 0x7F ? 0x40 : 0x41), row = lead * 2 + (cell >= 94) + 1; int place = cell % 94;                    // from 0
        if ((row > 7 && row < 16) || row > 47) return std::nullopt;
        // Rows with holes are kept without them.
        if (row == 3) place -= 15 + (place + 0x21 >= 0x41 ? 7 : 0) + (place + 0x21 >= 0x61 ? 6 : 0); else if (row == 6 && place + 0x21 >= 0x41) place -= 8; else if (row == 7 && place + 0x21 >= 0x51) place -= 15;
        const auto entry = starts + std::uint32_t(row < 8 ? row - 1 : row - 9) * 2; const int number = place + memory[entry] + memory[entry + 1] * 256;
        const auto at = letters + std::uint32_t(number) * 18; if (number < 0 || at + 18 > size) return std::nullopt;
        for (std::uint32_t i = 0; i < 6; ++i) { const int a = memory[at + i * 3], b = memory[at + i * 3 + 1], c = memory[at + i * 3 + 2]; plain[i * 2] = std::uint16_t(a << 4 | b >> 4); plain[i * 2 + 1] = std::uint16_t((b & 15) << 8 | c); }
    }
    letter_finder.learn(std::uint16_t(code), plain);                 // for the outlines
    for (std::size_t i = 0; i < 12; ++i) out[i] = std::uint16_t(plain[i] << 4);
    return out;
}

bool run(pce::Bus& bus, pce::Cpu& cpu) {
    if (cpu.mpr[7] != 0 || cpu.pc < 0xE000) return false;
    if (music_port::run_music({bus, cpu}) || music_port::run_music_function({bus, cpu})) return true;
    Guest g{bus, cpu};
    switch (cpu.pc) {
    case voice_write: begin_voice_write(g); return true;
    case voice_write_bytes: case voice_write_picture: case voice_write_banks: one_voice_byte(g); return true;
    case voice_write_stored: voice_byte_stored(g); return true;
    case voice_play: play_voice(g); return true;
    case backup_format: format_backup(g); return true;
    case get_letter: if (!bus.card_data_only) return false; letter(g); return true;   // a real card has the letters
    case multiply_words: {
        const std::uint32_t product = std::uint32_t(g.word(ax)) * std::uint32_t(g.word(bx));
        g.word(cx, int(product & 0xFFFF)); g.word(dx, int(product >> 16)); g.spend(700); g.go_back(); return true;
    }
    case has_memory: cpu.x = 3; g.result(0x68); g.flag(pce::C, false); g.go_back(); return true;
    }
    return false;
}

} // namespace ed::card
