#pragma once

// --debug: a debugger session over stdin and stdout, in gdb's words - the subset the IDE's Debug session
// speaks to gdb (break FILE:LINE, run, continue, next, step, finish, backtrace, frame, print, delete,
// echo, quit; whatis, x/NFU, info registers) answered in gdb's shapes, so that an editor built to read gdb reads
// this unchanged - C++'s names demangled (Demangle.h) as gdb shows a function it has no lines for - a fault
// as gdb's "Program received signal ..." stop, an interrupt as a frame of its own (Debug.cpp). One
// shell, written once, over the Machine below: vm6747 runs the assembly text under it, sim6747 the
// linked image (its src/Debug.* is this file, copied).

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dbg {

// How many names two paths share counted from their ends, whatever the case and the slashes, "." left out
// and ".." taking its parent: 0 where the files' own names differ, 1 for the name alone, more for each
// folder above it that is the same.
int sharedTail(const std::string &a, const std::string &b);

// A function's parameter or local, as the compilers name it with .dwtag (-g): the C spelling of its
// type, and where it is - offset bytes from the frame's A15, or a symbol's address; deref when that
// place holds the variable's address (a Shalimar by-reference parameter, a C++ reference parameter).
// reference (1.16): a C++ reference parameter, which the tags give as a pointer - the function's mangled name says
// which parameters are references (Demangle.h); type is then the type referred to, and the value shown is that.
struct Variable {
    std::string name, type, symbol;
    int offset = 0;
    bool param = false, deref = false, global = false, reference = false;
    // a variable of an inner block (DW_TAG_lexical_block): the block's begin and end labels, and once the
    // machine has placed them, the code [lo, hi) it is listed for; unscoped, the whole function
    std::string blockLow, blockHigh;
    uint32_t lo = 0, hi = 0;
    bool scoped = false;
};

// Each inner-block variable's labels made addresses by the machine's own lookup; one that does not
// resolve stays unscoped, listed for the whole function as before.
template <class Lookup> void placeBlocks(std::vector<Variable> &vs, Lookup addressOf) {
    for (Variable &v : vs) {
        if (v.blockLow.empty() || v.blockHigh.empty()) continue;
        uint32_t lo = 0, hi = 0;
        if (addressOf(v.blockLow, lo) && addressOf(v.blockHigh, hi) && lo < hi) { v.lo = lo; v.hi = hi; v.scoped = true; }
    }
}

// A type as the compilers describe it with .dwtag (-g), by the name the variables' DW_AT_type give it:
// a base type's size and encoding, a pointer, a C array (element and count), a struct or union with its
// members, or Shalimar's runtime array - a pointer to {count, element size, data}.
struct TypeInfo {
    enum Kind { Base, Pointer, Array, Struct, Union, RuntimeArray } kind = Base;
    std::string name, element, encoding;   // element: an array's or a pointer's; encoding: DW_ATE_signed, _float ...
    int size = 0;
    long count = 0;
    struct Member { std::string name, type; int offset = 0; };
    std::vector<Member> members;
};

// The .dwtag / .dwendtag lines, one to a line, read into each function's variables by its label
// (DW_AT_low_pc), and into the types by name. A line it does not understand is passed over. A variable
// tagged outside any subprogram (1.14: c90 1.24 and cpp11 2.8 write one for each file-scope, namespace-scope
// and static member object) is a global, at its symbol: into globals, where one is given.
void readTags(const std::string &text, std::map<std::string, std::vector<Variable> > &byLabel);
void readTags(const std::string &text, std::map<std::string, std::vector<Variable> > &byLabel,
              std::map<std::string, TypeInfo> &types, std::vector<Variable> *globals = nullptr);

// Where an instruction came from: a file as the compiler named it, a line, or no line at all (0).
struct Position {
    std::string file;
    int line = 0;
    bool known() const { return line > 0; }
    bool operator==(const Position &o) const { return line == o.line && file == o.file; }
    bool operator!=(const Position &o) const { return !(*this == o); }
};

// What the shell asks of a target. Registers are numbered 0-31 A0-A31, 32-63 B0-B31; a value read is
// the one a halted debugger shows, every result in flight landed, and reading moves nothing.
class Machine {
public:
    virtual ~Machine() {}
    virtual std::string programName() const = 0;
    virtual uint32_t pc() const = 0;
    virtual void step() = 0;                  // one execute packet, or one native library call
    // Run until the program counter reaches one of stops - before the packet there issues - or the program
    // ends: true when it stopped at one. It moves at least one packet. The default steps; a target with
    // hardware breakpoints (core6x-load's BoardMachine, on the board) runs to them instead.
    virtual bool runUntil(const std::set<uint32_t> &stops) {
        do step(); while (!ended() && stops.count(pc()) == 0);
        return !ended();
    }
    // Whether run and continue go by runUntil - to the breakpoints and to the return addresses of the frames
    // the shell knows - instead of a packet at a time. A function entered on the way and not yet left is then
    // not on the shell's stack unless unwind() reads it there. False here: every packet stepped, every frame kept.
    virtual bool runsToBreakpoints() const { return false; }
    // The call chain read from the target's stack where it stopped, innermost first: each function's entry and
    // the address it returns to (0 for the outermost). For a target that runs to its breakpoints: the shell
    // has not seen the calls made on the way, and takes its frames from here at such a stop (E7). False when
    // the chain cannot be read - code that keeps no frame the machine knows - and the shell keeps its own.
    virtual bool unwind(std::vector<std::pair<uint32_t, uint32_t> > &chain) const { (void)chain; return false; }
    virtual bool ended() const = 0;           // the program has exited
    virtual int status() const = 0;           // its exit status, once ended
    virtual void finish() = 0;                // once ended: what runs after main (atexit handlers)
    virtual bool hasLines() const = 0;        // -g: any instruction with a source position
    virtual std::string noLinesWhy() const = 0;
    virtual bool positionAt(uint32_t pc, Position &p) const = 0;
    // A line-table row begins at pc (a .dwpsn put it there) - a statement starts, even on the line before it.
    virtual bool startsRow(uint32_t pc) const { (void)pc; return false; }
    // The first row that begins after pc, in pc's run of code (1.14): where a function's code goes on past its entry.
    virtual bool nextRow(uint32_t pc, uint32_t &next) const { (void)pc; (void)next; return false; }
    // The first address of LINE in the file, or of the nearest line after it that has code; lineUsed says
    // which. The file is a name alone - any source of that name - or a path: then the sources that share
    // the most of it (sharedTail), so two sources of one name in two folders are two files.
    virtual bool addressOfLine(const std::string &file, int line, uint32_t &addr, int &lineUsed) const = 0;
    virtual bool functionAt(uint32_t pc, std::string &name, uint32_t &entry) const = 0;
    virtual bool addressOfFunction(const std::string &name, uint32_t &addr) const = 0;
    virtual bool isFunctionEntry(uint32_t pc) const = 0;
    virtual uint32_t reg(int r) const = 0;
    virtual void setReg(int r, uint32_t v) = 0;
    // A control register by its name in capitals - CSR, IER, IFR, ISTP, IRP, NRP, AMR, or TSC, the time-stamp
    // counter's 64 bits (TSCH:TSCL) - as a halted debugger shows it (1.16); false for a name the machine has not.
    virtual bool control(const std::string &name, uint64_t &value) const { (void)name; (void)value; return false; }
    // The text of a source line, for the echo gdb prints after a stop - or empty.
    virtual std::string sourceLine(const std::string &file, int line) = 0;
    // -g: the variables of the function entered at entry, or null when the program names none.
    virtual const std::vector<Variable> *variablesAt(uint32_t entry) const { (void)entry; return nullptr; }
    // -g: a type the compilers described, by name, or null.
    virtual const TypeInfo *typeNamed(const std::string &name) const { (void)name; return nullptr; }
    // -g: the program's file-scope, namespace-scope and static member objects (1.14), or null when it names none.
    virtual const std::vector<Variable> *globals() const { return nullptr; }
    // Memory as the program sees it; false where there is none.
    virtual bool read(uint32_t addr, uint8_t *buf, size_t n) const { (void)addr; (void)buf; (void)n; return false; }
    // And written, for set variable; false where there is none.
    virtual bool write(uint32_t addr, const uint8_t *buf, size_t n) { (void)addr; (void)buf; (void)n; return false; }
    // The last step() took an interrupt (1.13): the PC is at its vector, and returnPc is the packet the interrupted
    // code resumes at - IRP, which the routine's B IRP goes back to.
    virtual bool interruptTaken(uint32_t &returnPc) const { (void)returnPc; return false; }
    // The last step() landed the branch that ends an interrupt's routine - B IRP (or B NRP): the PC is back on the
    // packet the interrupt took the place of. The shell pops the interrupt's frame on this word, not on an address.
    virtual bool interruptReturned() const { return false; }
    // The machine has stopped by itself (1.13): a fault - a load or store where there is no memory, a PC on no
    // instruction, an instruction it cannot run, SWE - or the run-time's terminate. signal is the one gdb would name
    // (SIGSEGV, SIGILL, SIGTRAP, SIGABRT), what says what happened; pc() is the instruction that faulted, and the
    // registers and memory stay as they were, for backtrace and info locals. It cannot go on from there.
    virtual bool faulted(std::string &signal, std::string &what) const { (void)signal; (void)what; return false; }
};

// Run the session: commands from stdin until quit or end of input. The exit status to return.
int shell(Machine &m);

}  // namespace dbg
