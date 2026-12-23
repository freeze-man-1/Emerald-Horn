// A rewritten routine that talks to the hardware (graphics, sound, disc) and so
// can't be described as a list of changed bytes, unlike those in
// rewritten_routines.hpp. It runs on the live machine and returns by itself.
#pragma once
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdint>

namespace ed {

struct Machine {
    pce::Bus& bus; pce::Cpu& cpu;
    std::uint8_t get(int at) { return bus.read(cpu, std::uint16_t(at)); }              // by the address the original uses
    void put(int at, int value) { bus.write(cpu, std::uint16_t(at), std::uint8_t(value)); }
    int word(int at) { return get(at) | get(at + 1) << 8; }
    void word(int at, int value) { put(at, value); put(at + 1, value >> 8); }
    void video(int port, int value) { bus.write_vdc(cpu, port ? unsigned(port) + 1 : 0, std::uint8_t(value)); }   // 0 picks a register, 1 and 2 are its low and high byte
    void video_word(int value) { video(1, value); video(2, value >> 8); }
    void flag(std::uint8_t mask, bool on) { cpu.p = std::uint8_t(on ? cpu.p | mask : cpu.p & ~mask); }
    void result(int value) { cpu.a = std::uint8_t(value); cpu.nz(cpu.a); }
    // Time passes and interrupts are noticed, as after an ordinary instruction.
    void spend(unsigned cycles) { cpu.cycles += cycles; cpu.ticks += std::uint64_t(cycles) * cpu.clock_divisor; bus.begin_instruction(cpu); }
    void go_back() { const int low = pce::pop(bus, cpu), high = pce::pop(bus, cpu); cpu.pc = std::uint16_t((low | high << 8) + 1); }
};

struct LiveRoutine {
    const char* name;
    std::uint8_t bank; std::uint16_t address; std::uint8_t code[8];                    // as in Routine
    // Does the whole routine, sets the program counter, and spends about as many
    // cycles as the original. False, with nothing changed: the original runs.
    bool (*run)(Machine);
    bool anywhere = false;                                                             // also while the System Card is mapped, as during interrupts
    int variable = -1;                                                                 // one of the bytes above that the game changes
};

inline bool code_matches(const LiveRoutine& r, const std::uint8_t* game) {
    const auto* here = game + (std::uint32_t(r.bank) << 13 | (r.address & 0x1FFF));
    for (int i = 0; i < 8; ++i) if (r.code[i] != here[i] && i != r.variable) return false;
    return true;
}

} // namespace ed
