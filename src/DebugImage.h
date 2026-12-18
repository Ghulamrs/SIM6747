#pragma once

// The image half of Debug.h's Machine for a linked C6000 image: source lines from the image's DWARF
// .debug_line, functions from its symbols, variables and types from its .gride.dwtag, and the source text.
// Everything a target's CPU is asked for - pc, step, registers, memory, the end - is left to the class that
// derives from it: sim6747's own CPU (DebugC6x.cpp), or a target over CORE6x's debug protocol
// (core6x-load's BoardMachine). One copy, shared by both (CORE6x DESIGN.md, SIM6747 change 3).

#include "C6xImage.h"
#include "Debug.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace c6x {

// A row of the line table: the address, the file (an index into LineTable::files, -1 for none), the line,
// whether a statement begins there, and the end of the sequence it belongs to.
struct LineRow { uint32_t addr; int file; int line; bool stmt; uint32_t seqEnd; };

// The line table read out of .debug_line: rows by address (the last row at an address wins), and the
// file names each row's file index names, one list across every unit.
struct LineTable {
    std::map<uint32_t, LineRow> rows;
    std::vector<std::string> files;
    bool read(const std::vector<uint8_t> &d);
};

class ImageMachine : public dbg::Machine {
public:
    ImageMachine(const Image &img, const std::string &path);
    const dbg::TypeInfo *typeNamed(const std::string &name) const override;
    const std::vector<dbg::Variable> *variablesAt(uint32_t entry) const override;
    std::string programName() const override;
    bool hasLines() const override;
    std::string noLinesWhy() const override;
    bool startsRow(uint32_t pc) const override;
    bool nextRow(uint32_t pc, uint32_t &next) const override;
    const std::vector<dbg::Variable> *globals() const override;
    bool positionAt(uint32_t pc, dbg::Position &p) const override;
    bool addressOfLine(const std::string &file, int line, uint32_t &addr, int &lineUsed) const override;
    bool functionAt(uint32_t pc, std::string &name, uint32_t &entry) const override;
    bool addressOfFunction(const std::string &name, uint32_t &addr) const override;
    bool isFunctionEntry(uint32_t pc) const override;
    std::string sourceLine(const std::string &file, int line) override;
    // The frames the compilers' prologue keeps (STW A15,*B15; MV B15,A15; STW B3,*-A15(n)): a chain of A15s,
    // each with the caller's A15 at its word and the return address n bytes below. False where the code at a
    // frame is not that shape (cl6x's, hand-written start-up) or the chain does not hold together.
    bool unwind(std::vector<std::pair<uint32_t, uint32_t> > &chain) const override;

protected:
    const Image &img_;
    std::string path_;
    bool inCode(uint32_t a) const;
    // A function's frame-keeping instructions, found in its own code (unwind).
    struct Prologue { bool ok = false; uint32_t setFp = 0, saveB3 = 0, b3Offset = 0, restoreFp = 0; };
    Prologue prologueOf(uint32_t entry) const;
    bool word32(uint32_t addr, uint32_t &w) const;

private:
    LineTable table_;
    bool lines_ = false;
    std::set<uint32_t> functions_;
    std::map<uint32_t, std::vector<dbg::Variable> > variables_;
    std::map<std::string, dbg::TypeInfo> types_;
    std::vector<dbg::Variable> globals_;          // the program's own objects (GRIDE's sim6747 1.14)
    std::map<std::string, std::vector<std::string> > sources_;
};

} // namespace c6x
