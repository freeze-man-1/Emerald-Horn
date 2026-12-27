// A rewritten routine that talks to the hardware (graphics, sound, disc) and so
// can't be described as a list of changed bytes, unlike those in
// rewritten_routines.hpp. It runs on the live machine and returns by itself.
#pragma once
#include "language.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ed {

struct Machine {
    pce::Bus& bus; pce::Cpu& cpu;
    unsigned* owed = nullptr;                                                           // if set, the time is only noted here, see WorkTime
    bool spaced = false;                                                                // the original does so much between two words that the chip keeps it waiting half as long; measured with whole films
    static constexpr unsigned write_time = 22;                                          // with the usual wait for the graphics chip; keeps films in step with the voices
    std::uint8_t get(int at) {                                                          // by the address the original uses
        const auto bank = cpu.mpr[std::size_t(at >> 13 & 7)];
        if (bank >= 0x90 && bank < 0xF0) return (*bus.bytes)[std::size_t(bank) << 13 | std::size_t(at & 0x1FFF)];      // where scripts of mods lie (mod_scripts.hpp): the console has nothing there
        return bus.read(cpu, std::uint16_t(at));
    }
    void put(int at, int value) { bus.write(cpu, std::uint16_t(at), std::uint8_t(value)); }
    int word(int at) { return get(at) | get(at + 1) << 8; }
    void word(int at, int value) { put(at, value); put(at + 1, value >> 8); }
    void video(int port, int value) { if (owed) *owed += spaced ? write_time / 2 : write_time; bus.write_vdc(cpu, port ? unsigned(port) + 1 : 0, std::uint8_t(value)); }   // 0 picks a register, 1 and 2 are its low and high byte
    void video_word(int value) { video(1, value); video(2, value >> 8); }
    void flag(std::uint8_t mask, bool on) { cpu.p = std::uint8_t(on ? cpu.p | mask : cpu.p & ~mask); }
    void result(int value) { cpu.a = std::uint8_t(value); cpu.nz(cpu.a); }
    // Time passes and interrupts are noticed, as after an ordinary instruction.
    void spend(unsigned cycles) { if (owed) { *owed += cycles; return; } cpu.cycles += cycles; cpu.ticks += std::uint64_t(cycles) * cpu.clock_divisor; bus.begin_instruction(cpu); }
    void go_back() { const int low = pce::pop(bus, cpu), high = pce::pop(bus, cpu); cpu.pc = std::uint16_t((low | high << 8) + 1); }
};

// A C++ routine does all its work at one moment, the original took a while, up to
// more than a frame. The game must not go on before that time has passed, but the
// frame interrupt has to come punctually in between: it sets the scrolling, and
// late means that the background jumps for one frame. So the time a routine owes
// is paid a line of the picture at a time, before the instruction that follows it.
class WorkTime {
public:
    static constexpr unsigned line = 455, moment = 30;                                 // cycles
    void owe(const pce::Cpu& cpu, unsigned cycles) { if (cycles) owed_.push_back({cpu.pc, cpu.sp, cycles}); }
    // Pays a part if the program is where a routine left it. Returns whether it did.
    bool pay(pce::Bus& bus, pce::Cpu& cpu) {
        while (!owed_.empty()) {
            auto& o = owed_.back();
            if (cpu.pc == o.pc && cpu.sp == o.sp) {
                const bool line_effects = (*bus.bytes)[0xF8u << 13 | 0xF3] & 4;              // the picture changes at certain lines: those interrupts have to be exact
                const auto now = std::min(o.cycles, line_effects ? moment : line);
                if (!(o.cycles -= now)) owed_.pop_back();
                Machine{bus, cpu}.spend(now); return true;
            }
            if (cpu.sp < o.sp) return false;                                           // an interrupt is being served; it comes back
            owed_.pop_back();                                                          // the program went somewhere else
        }
        return false;
    }
    bool waiting(const pce::Cpu& cpu) const { return !owed_.empty() && owed_.back().pc == cpu.pc && owed_.back().sp == cpu.sp; }
    void clear() { owed_.clear(); }
private:
    struct Owed { std::uint16_t pc; std::uint8_t sp; unsigned cycles; };
    std::vector<Owed> owed_;
};

// While a routine works, what it writes into picture memory is there at once. The
// console makes each write wait for a free moment of the graphics chip; over a
// whole portrait that adds up to a good part of a frame.
class DirectPicture {
public:
    DirectPicture(pce::Bus& bus, pce::Cpu& cpu) : vdc_(bus.vdc), before_(bus.vdc.queued_cpu_accesses) {
        for (int i = 0; i < 100000 && vdc_.has_pending_vram(); ++i) { cpu.ticks += 3; bus.sync_now(cpu); }
        if (!vdc_.has_pending_vram()) vdc_.queued_cpu_accesses = false;
    }
    ~DirectPicture() { vdc_.queued_cpu_accesses = before_; }
    DirectPicture(const DirectPicture&) = delete;
private:
    pce::Vdc& vdc_; bool before_;
};

// The last bytes sent to the picture memory may still be under way; the original
// waits for them by itself. False if a whole block is being copied.
inline bool picture_memory_ready(Machine m) {
    auto& vdc = m.bus.vdc; if (vdc.vram_dma_pending) return false;
    for (int i = 0; i < 100000 && vdc.has_pending_vram(); ++i) { m.cpu.ticks += 3; m.bus.sync_now(m.cpu); }
    return !vdc.has_pending_vram() && !vdc.vram_dma_pending;
}

struct LiveRoutine {
    const char* name;
    std::uint8_t bank; std::uint16_t address; std::uint8_t code[8];                    // as in Routine
    // Does the whole routine, sets the program counter, and spends about as many
    // cycles as the original. False, with nothing changed: the original runs.
    bool (*run)(Machine);
    bool anywhere = false;                                                             // also while the System Card is mapped, as during interrupts
    int variable = -1, variable_2 = -1;                                                // bytes above that the game changes
    int known = 8;                                                                     // how many of them are code; data may follow
};

inline bool code_matches(const LiveRoutine& r, const std::uint8_t* game) {
    const auto* here = game + (std::uint32_t(r.bank) << 13 | (r.address & 0x1FFF));
    for (int i = 0; i < r.known; ++i) if (r.code[i] != here[i] && i != r.variable && i != r.variable_2) return false;
    return true;
}

} // namespace ed
