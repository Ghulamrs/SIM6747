#pragma once

// --run --debug: the machine-code CPU under Debug.h's shell. The source positions come from the
// image's DWARF .debug_line (cl6x -g writes one; what ASM6x and LNK6x leave out is said by name),
// the functions from its STT_FUNC symbols, and the end and the status from the host's C$$EXIT.

#include "C6xCpu.h"
#include "C6xImage.h"

#include <functional>
#include <string>

namespace c6x {

struct DebugEnds {
    std::function<bool()> ended;    // the program reached C$$EXIT (a fault is not an end: the machine says it, 1.13)
    std::function<int()> status;    // its exit status, as --run reports it
};

// The source line of an address, "main.c:12", from the image's .debug_line - or empty, where it has none (1.13:
// a fault's line on stderr names it, not a label).
std::string sourcePlace(const Image &img, uint32_t pc);

// Run the session over cpu and img; the exit status to return.
int debugRun(Cpu6x &cpu, const Image &img, const std::string &path, const DebugEnds &ends);

} // namespace c6x
