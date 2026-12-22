#pragma once

// A C6000 program image as TI's tools leave it: an ELF (EABI) or COFF (COFF ABI) .out or .obj from
// cl6x/lnk6x, a hex6x image (TI-TXT, Intel, Motorola-S), or a raw binary at a given address. What is kept
// is what a loader needs - the bytes at their addresses, which ranges hold code, the entry point and the
// symbols - and nothing of the file format beyond that.

#include "C6xDecode.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace c6x {

struct Section {
    std::string name;
    uint32_t addr = 0;
    bool apart = false;            // loaded apart from where it runs (the command file's load = , run = ):
    uint32_t load = 0;             //   then its bytes are loaded here, and the program copies them to addr
    std::vector<uint8_t> bytes;    // empty for an uninitialised one (.bss, .stack, .sysmem)
    uint32_t size = 0;             // in bytes, initialised or not
    bool code = false;
};

class Image : public CodeReader {
public:
    std::vector<Section> sections;
    std::map<uint32_t, std::string> symbolsAt;     // address -> name, for listings and traces
    std::map<uint32_t, int> rankAt;                // how much that name is wanted (C6xImage.cpp, nameRank)
    std::map<std::string, uint32_t> symbols;       // name -> address
    std::set<uint32_t> functions;                  // the addresses of the ELF's STT_FUNC symbols
    std::vector<uint8_t> debugLine;                // the DWARF .debug_line, when the image carries one (cl6x -g)
    std::string dwTags;                            // .gride.dwtag: the compilers' .dwtag lines (asm6x keeps them, lnk6x carries them)
    uint32_t entry = 0;
    bool hasEntry = false;
    std::string format;                            // "elf", "coff", "ti-txt", "intel", "srec", "bin"

    bool read32(uint32_t addr, uint32_t &w) const override;
    bool read8(uint32_t addr, uint8_t &b) const;
    // The symbol that names addr, or the nearest one before it, with the distance: "main+12".
    std::string where(uint32_t addr) const;
};

// Load path into img. The format is told by the file's first bytes; a raw binary is taken only when
// binBase is given (it has no header to tell it by). False, with why, if the file cannot be read.
bool loadImage(const std::string &path, Image &img, std::string &why, bool rawBinary = false, uint32_t binBase = 0);

} // namespace c6x
