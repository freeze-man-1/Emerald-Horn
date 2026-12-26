// Starts the game without a System Card file.
//
// The toolkit already has replacements for almost every System Card routine.
// This adds the rest that this game calls, the tables those replacements read,
// and the start-up. Nothing here is copied from the card: the tables are
// calculated, and the sounds are our own. Instruments that the game borrows
// from the card therefore sound a little different than with the real one.
#pragma once
#include "pce/runtime.hpp"
#include "pce/firmware_services.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ed::card {

inline constexpr std::size_t size = 0x40000;
using Wave = std::array<std::uint8_t, 32>;

// The 45 instrument shapes that songs can pick by number.
Wave wave(int number);
// Everything a run reads from the card, at the places it is read from.
std::vector<std::uint8_t> build();

// Switches on the toolkit's replacements, except those for sound: run() has its own.
void use_all(pce::FirmwareServices& services);
// Puts the machine in the state in which the card starts a disc: its first two
// sectors loaded, and the program they contain about to run.
void start_disc(pce::Bus& bus, pce::Cpu& cpu, pce::SectorProvider& disc);
// Runs one step of a routine the toolkit has no replacement for. False when
// there is none here either.
bool run(pce::Bus& bus, pce::Cpu& cpu);

// A Japanese letter by its Shift-JIS code: twelve rows, the highest of 16 bits is the
// leftmost dot. From the card, or our own if there is none. Nothing if the letter
// doesn't exist, or if this card keeps its letters elsewhere (`unknown` is set then).
std::optional<std::array<std::uint16_t, 12>> twelve_dots(const pce::Bus& bus, int code, bool& unknown);

} // namespace ed::card
