// The debugger session of Debug.h: gdb's commands in, gdb's answers out. Every stop is reported the
// way gdb reports it - "Breakpoint 1, main () at t.c:6" then "6\t<the line>", a step that stays in
// its function as the echo alone, a step that lands in another as "f () at t.c:3" first, the end as
// "[Inferior 1 (process 1) exited normally]" or "... with code 03" (octal, as gdb) - because that is
// what White's debugger.cpp parses for gdb, and one parser serving three engines is the whole point.
//
// A call stack the machine never keeps is kept here: a frame is pushed when the program counter
// reaches a function's first instruction, with B3 - the return address, landed by then - beside
// it, and popped when the program counter reaches that return address. That is what `next`
// (the same depth or less), `step` (any depth), `finish` (one less) and `backtrace` read. A target that
// runs to its breakpoints does not show the shell the calls on the way: at such a stop the frames are
// read from its stack instead (Machine::unwind), where the machine can.
//
// An interrupt (1.13) is a frame of its own, pushed when the machine says it took one (Machine::interruptTaken)
// and popped, with every frame above it, when the machine says its routine returned (Machine::interruptReturned:
// a B IRP landed) - by that word alone, never by the program counter reaching IRP's address: the routine may call
// the function it interrupted and pass that address, and an interrupt taken on the packet a call returns to has
// IRP equal to B3, the "return" of the routine's own frame. While an interrupt frame is on the stack the frames
// under it wait: only those above it are popped by their return addresses. The routine is entered by a branch
// from its vector, with the interrupted code's B3, so the frame under it is where the routine goes back to, and
// `backtrace` shows "<interrupt>" between them. The levels `next` and `finish` count leave interrupt frames
// out, and count c90's and cpp11's X / X$body pair as one; an interrupt taken during a next, a step or a finish
// is run through - they stop only outside it, as gdb steps over a signal's handler - and a breakpoint in the
// routine still stops. (A routine that leaves otherwise than by B IRP - none of the compilers' does - keeps its
// frame.)
//
// A fault (1.13) stops as gdb stops on a signal, the state kept:
//     (blank line)
//     Program received signal SIGSEGV, Segmentation fault: a 4-byte store at 0x00000000, where the C6747 has no memory.
//     0xc0001234 in main () at main.c:12            (or "main () at main.c:12" at a line's first instruction)
//     12	    *p = 0;
// When the innermost frame is not the program's - a PC on no code, the run-time's abort and terminate, a function
// of the program's with no lines (assembly) - the frame selected is the innermost one with a line that is not the
// run-time's, shown as `frame N` shows it:
//     Program received signal SIGABRT, Aborted: abort() was called.
//     #1  0xc0001234 in main () at main.c:12
//     12	    abort();
// So the frame line has two shapes, "[0x... in ]f () at file:line" for frame 0 and "#N  0x... in f () at file:line"
// for an outer one. The source line is there only when the frame shown has one: a program built without -g stops
// in three lines, the last "0xc0001234 in put ()".
// SIGSEGV for a load, a store or a PC where there is no memory; SIGILL for an instruction that cannot run;
// SIGTRAP for SWE, SWENR, SWBP and an IDLE nothing can wake; SIGABRT on reaching abort, or the run-time's own
// abort on its terminate path (an internal breakpoint, once a run; vm6747's run-time, whose abort and terminate
// are its own, stops there itself, as it does for its heap's faults); vm6747 also gives SIGBUS for an access that is not
// aligned. Going on from any of these stops - continue, next, step, finish - ends the session as gdb ends it, the
// program not run further, and the session's exit status is 70 for a fault and 134 for SIGABRT - the run's, but
// for vm6747's heap faults, which end a run without --debug with 70:
//     Program terminated with signal SIGSEGV, Segmentation fault.
//     The program no longer exists.
// "std::terminate was called" is said only with std::terminate or the run-time's terminate handler on the stack.
// On stderr sim6747 writes its fault line ("sim6747: at 0x..., cycle N: ... (main.c:8)") under --debug as under
// --run; vm6747 under --debug writes none - what happened is in the "Program received signal" line alone.
//
// Break All (sim6747 1.15, vm6747 1.10; the full-scale audit's D8): while continue, next, step or finish runs the
// program, stdin is looked at every 65,536 packets, without waiting and without taking anything (PeekNamedPipe -
// a pipe, as the outlooks give it; a console or a file is not looked at). An "interrupt" line there stops the run
// as gdb stops on Ctrl+C, at the packet it had reached, the state kept, shown as a signal is shown:
//     Program received signal SIGINT, Interrupt.
//     0xc0001234 in spin () at main.c:12            (or "#1  0x... in main () at main.c:20", as for SIGABRT)
//     12	        turns++;
// Going on from it goes on, as from a breakpoint. The line itself is read later, by the command loop, where it
// does nothing - as it does when it comes while the program is stopped.
//
// The target as a debugger sees it (sim6747 1.16, vm6747 1.11; the full-scale audit's D15 and D16):
//   - a C++ function is named as c++filt names it (Demangle.h), as gdb shows a function it has no lines for:
//     "#1  0xc0001234 in twice(int) () at main.cpp:14", "Rect::area() const () at main.cpp:11"; a C name as it is;
//   - `info registers` lists CSR, IER, IFR, ISTP, IRP, NRP, AMR and TSC (the 64-bit time-stamp counter) after pc,
//     `info registers NAME ...` those named, and $CSR ... $TSC are values for print, x and arithmetic (read only);
//   - x/NFU as gdb's: a count, a format (x z d u o t c a f s) and a unit (b h w g), eight bytes or halfwords, four
//     words, two giant words a line; x/16xb prints as before;
//   - cpp11's std::vector, std::initializer_list and std::string are shown by what they hold, from the members its
//     headers give them (items_/size_, first_/count_, heap_/len_/small_), as gride-dbg shows them on Windows:
//     {3, 8, 5}, "hello" - eight elements at most, then "...", and v[1] is an element; a C++ reference parameter is
//     shown as the value it refers to, whatis giving its type with &;
//   - a next, step or finish that returns out of main says "main returned N" and runs the program on to its end (a
//     breakpoint still stops it): it no longer stops in the run-time's start-up, whose source is the build
//     machine's.
//
// Expressions and conditions (sim6747 1.17, vm6747 1.12; the full-scale audit's D17): print, whatis, x and set var read
// C's expressions through the one evaluator gride-dbg reads its own with, common\debug\Expr.cpp - arithmetic, the
// comparisons and the logic (a == 25 was "There is no member named that"), casts to the basic types and to pointers
// ((char)x, (struct account *)p), sizeof (sizeof(struct account) is 32), members, indexes and *, & - over the selected
// frame's variables and the program's own objects, $A4 ... $CSR, and memory. A breakpoint may hold a condition:
//     break main.c:11 if i == 7          condition 1 i > 3          condition 1      (unconditional again)
// as gdb takes them: the condition's syntax is checked when it is given (an error sets nothing), it is evaluated in the
// frame the breakpoint stops in each time the program reaches it, and the program stops only where it is true -
// "info breakpoints" says "\tstop only if i == 7". A condition that cannot be evaluated there stops the program, as
// gdb stops it: "Error in testing condition for breakpoint 1:" and why, then the stop. Hit counts and data
// breakpoints are not part of it (the mending plan's section 5).

#include "Debug.h"

#include "Demangle.h"

#include "Expr.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>

namespace dbg {

namespace {

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// A UTF-8 byte-order mark at the start of the commands is taken away (1.15), as gride-dbg does: a .NET writer on the
// session's input begins with one when the writing process's console is set to UTF-8, and the first command was refused.
std::string withoutMark(const std::string &s) {
    return s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF
         ? s.substr(3) : s;
}

// Break All (1.15): an "interrupt" line among those waiting on stdin, looked at and left there
bool interruptWaiting() {
#ifdef _WIN32
    static const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    static const bool pipe = in != INVALID_HANDLE_VALUE && in != nullptr && GetFileType(in) == FILE_TYPE_PIPE;
    if (!pipe) return false;
    char buf[4096];
    DWORD got = 0, waiting = 0;
    if (!PeekNamedPipe(in, buf, sizeof buf, &got, &waiting, nullptr) || got == 0) return false;
    const std::string text = withoutMark(std::string(buf, got));
    for (size_t from = 0, nl; (nl = text.find('\n', from)) != std::string::npos; from = nl + 1)
        if (trim(text.substr(from, nl - from)) == "interrupt") return true;
#endif
    return false;
}

bool allDigits(const std::string &s) {
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

// A register's number from its name - A0..A31, B0..B31, pc, sp (B15), fp (A15) - or -1.
int registerNamed(const std::string &n) {
    if (n == "sp") return 32 + 15;
    if (n == "fp") return 15;
    if (n == "pc") return 64;
    if (n.size() < 2 || n.size() > 3 || (n[0] != 'A' && n[0] != 'B')) return -1;
    if (!allDigits(n.substr(1))) return -1;
    int k = std::atoi(n.c_str() + 1);
    if (k > 31) return -1;
    return (n[0] == 'A' ? 0 : 32) + k;
}

std::string registerName(int r) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "%c%d", r < 32 ? 'A' : 'B', r & 31);
    return buf;
}

// The control registers the shell shows (1.16), in the order info registers lists them after pc.
const char *const kControls[] = { "CSR", "IER", "IFR", "ISTP", "IRP", "NRP", "AMR", "TSC" };

// A control register's name in capitals ($csr is $CSR), or empty when n names none of them.
std::string controlNamed(const std::string &n) {
    std::string up;
    for (char c : n) up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const char *k : kControls) if (up == k) return up;
    return std::string();
}

struct Breakpoint { int id = 0; uint32_t addr = 0; std::string file; int line = 0; std::string function; std::string condition; };
// A function's frame, or an interrupt's: its return is IRP, irqB3 the B3 the routine is entered with - the
// interrupted code's, never a return of the routine's - and entryPos the step's entry position to put back.
struct Frame {
    uint32_t entry = 0, returnPc = 0;
    uint32_t callerA15 = 0;       // A15 as the frame was entered: the frame pointer of the code it returns to
    bool interrupt = false;
    uint32_t irqB3 = 0;
    Position entryPos;
    // of a function's frame, said once, when it is pushed (they do not change, and next reads them every packet):
    bool body = false;            // an X$body on its wrapper X: the two are one level
    bool vector = false;          // entered from an interrupt's vector by a branch: B3 is not its return
};
// A row of the stack as backtrace shows it, innermost first: the place, and that code's A15; or an interrupt.
struct StackRow { uint32_t pc = 0, a15 = 0; bool interrupt = false, exact = false; };

class Session {
public:
    explicit Session(Machine &m) : m_(m) {}
    int run();

private:
    Machine &m_;
    std::vector<Breakpoint> breaks_;
    int nextBreak_ = 1;
    std::vector<Frame> frames_;
    bool started_ = false, alive_ = true;
    int values_ = 0;
    size_t frame_ = 0;            // the frame `frame N` selected, 0 the innermost
    uint32_t lastEntry_ = 0;      // the function the last stop was in: a stop elsewhere names its function
    Position entryPos_;           // the position of the last function entered: its own line, which a step passes
    bool resumed_ = false;        // an interrupt's routine has just returned: the packet it lands on was tracked before
    uint32_t polled_ = 0;         // the packets run since stdin was last looked at for Break All's "interrupt" (1.15)

    // main's entry, and its frame popped by its return (1.16): a next, step or finish says so and runs on to the end
    uint32_t mainAt_ = 0;
    bool haveMain_ = false, mainReturned_ = false, mainSaid_ = false;

    // abort, and the run-time's own abort that its terminate calls (RTS6x's rts6x::Termination::abort): SIGABRT there,
    // once a run - abort goes on to the run-time's, which is not a second stop
    uint32_t abortAt_ = 0, rtsAbortAt_ = 0;
    bool haveAbort_ = false, haveRtsAbort_ = false, abortSaid_ = false;
    bool abortStop_ = false;               // stopped where abort begins: going on ends the program with SIGABRT

    enum Mode { Continue, Next, Step, Finish };
    void go(Mode mode);
    void track(uint32_t pc);
    void pushFunction(uint32_t pc);
    void pushInterrupt(uint32_t returnPc);
    void popInterrupt();
    const Breakpoint *breakAt(uint32_t pc) const;
    void stopped(const char *head, bool announceFunction);
    void exited();
    void signalStop(const std::string &signal, const std::string &what);
    void terminated(const std::string &signal);
    std::string place(uint32_t pc, bool withAddress);
    std::string functionName(uint32_t pc) const;
    size_t level() const;
    size_t interruptsOnStack() const;
    std::vector<StackRow> stack() const;
    uint32_t framePc(size_t k) const;
    void say(const std::string &s) { std::fputs(s.c_str(), stdout); }
    void line(const std::string &s) { std::fputs(s.c_str(), stdout); std::fputc('\n', stdout); }

    void cmdBreak(const std::string &arg);
    uint32_t pastPrologue(uint32_t addr) const;
    void cmdDelete(const std::string &arg);
    void cmdCondition(const std::string &arg);
    bool stopsAt(const Breakpoint &b);
    void cmdPrint(const std::string &arg, bool typeOnly);
    void cmdSet(const std::string &arg);
    void cmdBacktrace(const std::string &arg);
    void cmdFrame(const std::string &arg);
    void cmdRegisters(const std::string &arg);
    void cmdInfoBreak();
    void cmdInfoVariables(bool params);
    void cmdExamine(const std::string &verb, const std::string &arg);
    bool evaluate(const std::string &expr, uint32_t &value, bool &isRegister, int &reg);
    // the program as common\debug\Expr.h asks for it (1.17), and the evaluator's types made from the tags' names
    class Shell;
    std::map<std::string, gride::expr::TypeRef> exprTypes_;
    gride::expr::TypeRef typeOf(const std::string &name);
    std::string cString(uint32_t addr) const;
    // -g: the selected frame's variables, where one lives, and its value as gdb prints it
    const std::vector<Variable> *frameVariables() const;
    const Variable *variableNamed(const std::string &name) const;
    bool inScope(const Variable &v) const;
    bool addressOf(const Variable &v, uint32_t &addr) const;
    std::string valueOf(const Variable &v) const;
    std::string formatAt(const TypeInfo &t, uint32_t addr, int depth) const;
    bool lvalueOf(const std::string &expr, std::string &type, uint32_t &addr);
    uint32_t sizeOfType(const std::string &type) const;
    std::string scalarAt(const TypeInfo &t, uint32_t addr) const;
    uint32_t read32(uint32_t addr) const;
    // cpp11's containers (1.16): what one at addr holds - its elements' type, where the first is, how many
    enum class Holds { Nothing, Elements, Text };
    Holds container(const TypeInfo &t, uint32_t addr, std::string &element, uint32_t &first, uint32_t &count) const;
    std::string textAt(uint32_t addr, uint32_t count, uint32_t unit) const;
};

// The program as the evaluator (common\debug\Expr.h) asks for it (1.17): a name is a variable of the selected frame,
// then one of the program's own objects, then A0-B31 by their bare names (as print took them before); $A4, $pc, $sp,
// $fp and the control registers for $name; the types the compilers' tags describe, by the names the variables give
// them; memory as the program sees it, the C6747's sizes (4-byte pointers, long and size_t); cpp11's containers and
// Shalimar's runtime arrays indexed as their languages index them; an index past a C array's end refused.
class Session::Shell : public gride::expr::Host {
public:
    explicit Shell(Session &s) : s_(s) {}

    gride::expr::Model model() const override {
        gride::expr::Model m;
        m.pointerSize = 4; m.longSize = 4; m.longDoubleSize = 8; m.sizeTSize = 4; m.charSigned = true;
        return m;
    }

    bool variable(const std::string &name, gride::expr::Value &out) override {
        if (const Variable *var = s_.variableNamed(name)) {
            uint32_t at = 0;
            if (!s_.addressOf(*var, at)) { out.error = "\"" + name + "\" has no place here (<optimized out>)."; return false; }
            out.lvalue = true; out.address = at; out.type = s_.typeOf(var->type);
            return true;
        }
        const int reg = dbg::registerNamed(name);
        if (reg >= 0 && reg < 64) return registerValue(reg, out);
        out.error = "No symbol \"" + name + "\" in current context.";
        return false;
    }

    bool registerNamed(const std::string &name, gride::expr::Value &out) override {
        const int reg = dbg::registerNamed(name);
        if (reg >= 0 && reg < 64) return registerValue(reg, out);
        if (reg == 64) { out.type = gride::expr::basicType("unsigned int", model()); out.bits = s_.m_.pc(); return true; }
        const std::string control = controlNamed(name);
        uint64_t v = 0;
        if (control.empty() || !s_.m_.control(control, v)) return false;
        out.type = gride::expr::basicType(control == "TSC" ? "unsigned long long" : "unsigned int", model());
        out.bits = v;
        return true;
    }

    gride::expr::TypeRef typeNamed(const std::string &name) override {
        std::string n = trim(name);
        if (s_.m_.typeNamed(n) == nullptr) {
            // C's "struct account" for C++'s "account", and the other way round
            static const char *const tags[] = { "struct ", "class ", "union " };
            std::string found;
            for (const char *tag : tags) {
                if (n.compare(0, std::strlen(tag), tag) == 0 && s_.m_.typeNamed(n.substr(std::strlen(tag))) != nullptr) found = n.substr(std::strlen(tag));
                else if (s_.m_.typeNamed(tag + n) != nullptr) found = tag + n;
                if (!found.empty()) break;
            }
            if (found.empty()) return nullptr;
            n = found;
        }
        return s_.typeOf(n);
    }

    bool member(const gride::expr::Type &record, const std::string &name, uint64_t &offset, gride::expr::TypeRef &type) override {
        const TypeInfo *t = s_.m_.typeNamed(record.hostName);
        if (t == nullptr) return false;
        for (const TypeInfo::Member &m : t->members)
            if (m.name == name) { offset = static_cast<uint64_t>(m.offset); type = s_.typeOf(m.type); return true; }
        return false;
    }

    bool read(uint64_t address, void *to, size_t n) override {
        if (address > 0xffffffffull || address + n > 0x100000000ull) return false;
        return s_.m_.read(static_cast<uint32_t>(address), static_cast<uint8_t *>(to), n);
    }

    bool element(const gride::expr::Value &base, int64_t index, gride::expr::Value &out) override {
        if (!base.lvalue || !base.type || !base.type->hosted) return false;
        const TypeInfo *t = s_.m_.typeNamed(base.type->hostName);
        if (t == nullptr) return false;
        const uint32_t addr = static_cast<uint32_t>(base.address);
        if (t->kind == TypeInfo::RuntimeArray) {
            // Shalimar's {count, element size, data}, the variable a pointer to it
            const uint32_t record = s_.read32(addr);
            const long count = record == 0 ? 0 : static_cast<long>(static_cast<int32_t>(s_.read32(record)));
            if (index < 0 || index >= count) { out.error = "Index " + std::to_string(index) + " is out of range: the array has " + std::to_string(count) + " elements."; return false; }
            out.lvalue = true; out.type = s_.typeOf(t->element);
            out.address = s_.read32(record + 8) + static_cast<uint32_t>(index) * s_.sizeOfType(t->element);
            return true;
        }
        if (t->kind == TypeInfo::Struct) {
            // an element of cpp11's vector, initializer_list or string (1.16), as the language indexes them
            std::string held;
            uint32_t first = 0, count = 0;
            if (s_.container(*t, addr, held, first, count) == Holds::Nothing) return false;
            if (index < 0 || index >= static_cast<int64_t>(count)) { out.error = "Index " + std::to_string(index) + " is out of range: it holds " + std::to_string(count) + "."; return false; }
            out.lvalue = true; out.type = s_.typeOf(held);
            out.address = first + static_cast<uint32_t>(index) * s_.sizeOfType(held);
            return true;
        }
        return false;
    }

    bool checkBounds() const override { return true; }

private:
    Session &s_;

    bool registerValue(int reg, gride::expr::Value &out) {
        out.type = gride::expr::basicType("int", model());
        out.bits = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(s_.m_.reg(reg))));
        return true;
    }
};

const Breakpoint *Session::breakAt(uint32_t pc) const {
    for (const Breakpoint &b : breaks_) if (b.addr == pc) return &b;
    return nullptr;
}

// A function's first packet pushes a frame; the program counter reaching a frame's return address
// pops it, and every frame above it - a frame a tail call or a goto left behind goes with the return.
// Only the frames above the innermost interrupt are looked at - those under it wait for its routine to return,
// which the machine says (popInterrupt) - and never a frame entered from the vector, whose B3 is the interrupted
// code's. An interrupt's return lands on the packet it took the place of, which was tracked before the interrupt:
// a function's first packet is not pushed again.
void Session::track(uint32_t pc) {
    if (resumed_) { resumed_ = false; return; }
    for (size_t k = frames_.size(); k-- > 0;) {
        if (frames_[k].interrupt) break;
        if (!frames_[k].vector && frames_[k].returnPc == pc) {
            for (size_t j = k; j < frames_.size(); j++) if (haveMain_ && frames_[j].entry == mainAt_) mainReturned_ = true;
            frames_.resize(k);
            break;
        }
    }
    if (m_.isFunctionEntry(pc)) {
        pushFunction(pc);
        if (!m_.positionAt(pc, entryPos_)) entryPos_ = Position();
    }
}

// A function's frame, entered at pc with B3 its return. c90 and cpp11 write an interrupt routine X as X, which
// saves every register and calls X$body, the routine's own code: the two are one frame. A frame entered from an
// interrupt's vector, by a branch, has the interrupted code's B3, not a return of its own.
void Session::pushFunction(uint32_t pc) {
    Frame f; f.entry = pc; f.returnPc = m_.reg(32 + 3); f.callerA15 = m_.reg(15);
    if (!frames_.empty() && !frames_.back().interrupt) {
        const std::string body = functionName(pc), wrapper = functionName(frames_.back().entry);
        f.body = !wrapper.empty() && body == wrapper + "$body";
    }
    for (size_t j = frames_.size(); j-- > 0;)
        if (frames_[j].interrupt) { f.vector = f.returnPc == frames_[j].irqB3; break; }
    frames_.push_back(f);
}

void Session::pushInterrupt(uint32_t returnPc) {
    Frame f;
    f.entry = m_.pc(); f.returnPc = returnPc; f.callerA15 = m_.reg(15);
    f.interrupt = true; f.irqB3 = m_.reg(32 + 3); f.entryPos = entryPos_;
    frames_.push_back(f);
}

// The machine said a routine returned (B IRP landed): the innermost interrupt's frame goes, and all above it.
void Session::popInterrupt() {
    for (size_t k = frames_.size(); k-- > 0;)
        if (frames_[k].interrupt) {
            entryPos_ = frames_[k].entryPos;
            frames_.resize(k);
            resumed_ = true;
            return;
        }
}

std::string Session::functionName(uint32_t pc) const {
    std::string fn;
    uint32_t entry = 0;
    return m_.functionAt(pc, fn, entry) ? fn : std::string();
}

// The depth next, step and finish compare: the frames of functions, an X$body with its X one.
size_t Session::level() const {
    size_t n = 0;
    for (const Frame &f : frames_) if (!f.interrupt && !f.body) n++;
    return n;
}

size_t Session::interruptsOnStack() const {
    size_t n = 0;
    for (const Frame &f : frames_) if (f.interrupt) n++;
    return n;
}

// The stack as backtrace shows it: the PC, then each frame's return - an X$body's into its X left out, and a
// routine's from its vector left out for the interrupt's own row and the packet it returns to. The outermost
// frame's return, which no code made, is not shown. A row's A15 is the one its code had when it made the call
// (or was interrupted), as the frame above it recorded it.
std::vector<StackRow> Session::stack() const {
    std::vector<StackRow> rows;
    StackRow top; top.pc = m_.pc(); top.a15 = m_.reg(15); top.exact = true;
    rows.push_back(top);
    for (size_t k = frames_.size(); k-- > 1;) {
        const Frame &f = frames_[k];
        if (f.interrupt) {
            StackRow i; i.interrupt = true;
            rows.push_back(i);
            StackRow r; r.pc = f.returnPc; r.a15 = f.callerA15; r.exact = true;
            rows.push_back(r);
            continue;
        }
        if (f.body || f.vector) continue;
        StackRow r; r.pc = f.returnPc; r.a15 = f.callerA15;
        rows.push_back(r);
    }
    return rows;
}

uint32_t Session::framePc(size_t k) const {
    std::vector<StackRow> rows = stack();
    return k < rows.size() ? rows[k].pc : 0;
}

// An interrupt service routine's code is under <name>$body, its entry under the name the program wrote (c90 1.10,
// cpp11 1.93): a stop inside it is told by that name.
static std::string written(std::string fn) {
    if (fn.size() > 5 && fn.compare(fn.size() - 5, 5, "$body") == 0) fn.erase(fn.size() - 5);
    return fn;
}

// "main () at t.c:6", or with the address in front as gdb writes a stop that is not at a line's start. A C++
// function by its demangled name (1.16), as gdb names one it has no lines for: "Rect::area() const () at r.cpp:11".
std::string Session::place(uint32_t pc, bool withAddress) {
    std::string fn, out;
    uint32_t entry = 0;
    if (!m_.functionAt(pc, fn, entry)) fn = "??";
    fn = demangle(written(fn));
    char buf[32];
    if (withAddress) { std::snprintf(buf, sizeof buf, "0x%08x in ", pc); out += buf; }
    out += fn + " ()";
    Position p;
    if (m_.positionAt(pc, p) && p.known()) out += " at " + p.file + ":" + std::to_string(p.line);
    return out;
}

void Session::stopped(const char *head, bool announceFunction) {
    uint32_t pc = m_.pc();
    std::string fn;
    uint32_t entry = 0;
    m_.functionAt(pc, fn, entry);
    Position p;
    bool here = m_.positionAt(pc, p) && p.known();
    if (head != nullptr && std::strcmp(head, "Run till exit done: ") == 0) line(place(pc, true));
    else if (head != nullptr) line(std::string(head) + place(pc, false));
    else if (announceFunction || entry != lastEntry_ || !here) line(place(pc, !here));
    if (here) line(std::to_string(p.line) + "\t" + m_.sourceLine(p.file, p.line));
    lastEntry_ = entry;
    frame_ = 0;
}

void Session::exited() {
    m_.finish();
    alive_ = false;
    int st = m_.status() & 0xff;
    char buf[64];
    if (st == 0) std::snprintf(buf, sizeof buf, "[Inferior 1 (process 1) exited normally]");
    else std::snprintf(buf, sizeof buf, "[Inferior 1 (process 1) exited with code %02o]", st);
    line(buf);
}

static std::string signalMeaning(const std::string &signal) {
    if (signal == "SIGSEGV") return "Segmentation fault";
    if (signal == "SIGILL") return "Illegal instruction";
    if (signal == "SIGTRAP") return "Trace/breakpoint trap";
    if (signal == "SIGABRT") return "Aborted";
    if (signal == "SIGBUS") return "Bus error";
    if (signal == "SIGFPE") return "Arithmetic exception";
    if (signal == "SIGINT") return "Interrupt";
    return "Unknown signal";
}

// The run-time's own code, which a SIGABRT stop looks past for the program's line: abort, terminate, the
// exception machinery, RTS6x's rts6x:: and the C6000 ABI's helpers.
static bool runtimeFunction(const std::string &fn) {
    static const char *const names[] = { "abort", "_abort", "raise", "exit", "_exit", "__rts6x_halt", "C$$EXIT" };
    for (const char *n : names) if (fn == n) return true;
    static const char *const prefixes[] = { "_ZN5rts6x", "_ZSt9terminate", "_ZSt10unexpected", "__cxa_", "_Unwind_",
                                            "__c6xabi_", "__gxx_", "_ZN10__cxxabiv1", "__rts6x_" };
    for (const char *p : prefixes) if (fn.compare(0, std::strlen(p), p) == 0) return true;
    return false;
}

void Session::signalStop(const std::string &signal, const std::string &what) {
    uint32_t pc = m_.pc();
    Position p;
    // a PC on no code - a call through a bad pointer - is a frame of its own, entered with the caller's B3
    if (!m_.positionAt(pc, p)) pushFunction(pc);
    std::string said = what;
    while (!said.empty() && (said.back() == '.' || said.back() == ' ')) said.pop_back();
    line("");
    line("Program received signal " + signal + ", " + signalMeaning(signal) + (said.empty() ? "." : ": " + said + "."));
    // the frame shown: the innermost of the program's own with a line
    std::vector<StackRow> rows = stack();
    size_t pick = 0;
    for (size_t k = 0; k < rows.size(); k++) {
        if (rows[k].interrupt || (k > 0 && rows[k].pc == 0)) continue;
        Position q;
        if (m_.positionAt(rows[k].pc, q) && q.known() && !runtimeFunction(functionName(rows[k].pc))) { pick = k; break; }
    }
    std::string fn;
    uint32_t entry = 0;
    m_.functionAt(pc, fn, entry);
    lastEntry_ = entry;
    frame_ = pick;
    Position at;
    const uint32_t shown = rows[pick].pc;
    bool here = m_.positionAt(shown, at) && at.known();
    if (pick == 0) line(place(pc, !m_.startsRow(pc)));
    else line("#" + std::to_string(pick) + "  " + place(shown, true));
    if (here) line(std::to_string(at.line) + "\t" + m_.sourceLine(at.file, at.line));
}

void Session::terminated(const std::string &signal) {
    line("");
    line("Program terminated with signal " + signal + ", " + signalMeaning(signal) + ".");
    line("The program no longer exists.");
    alive_ = false;
}

void Session::go(Mode mode) {
    std::string signal, what;
    if (m_.faulted(signal, what)) { terminated(signal); return; }
    if (abortStop_) { terminated("SIGABRT"); return; }
    // A target that runs to its breakpoints (Machine::runsToBreakpoints): continue stops at a breakpoint, and,
    // where the frames cannot be read from the stack, at each known frame's return address only to pop it.
    if (mode == Continue && m_.runsToBreakpoints()) {
        // Where the machine reads the frames from the stack (E7), it will again at the breakpoint: no stop at
        // the return addresses then, which would only spend the target's few breakpoints.
        std::vector<std::pair<uint32_t, uint32_t> > here;
        const bool fromStack = m_.unwind(here);
        for (;;) {
            std::set<uint32_t> stops;
            for (const Breakpoint &b : breaks_) stops.insert(b.addr);
            if (!fromStack)
                for (const Frame &f : frames_) if (f.returnPc != 0) stops.insert(f.returnPc);
            const bool at = m_.runUntil(stops);
            std::fflush(stdout);
            if (!at || m_.ended()) { exited(); return; }
            const uint32_t pc = m_.pc();
            if (const Breakpoint *b = breakAt(pc)) {
                // The calls made on the way were not seen: the frames come from the target's stack (E7), or,
                // where it cannot be read, from the ones known before, as tracked.
                std::vector<std::pair<uint32_t, uint32_t> > chain;
                if (m_.unwind(chain) && !chain.empty()) {
                    frames_.clear();
                    for (size_t k = chain.size(); k-- > 0;) {
                        Frame f; f.entry = chain[k].first; f.returnPc = chain[k].second; frames_.push_back(f);
                    }
                    if (!m_.positionAt(frames_.back().entry, entryPos_)) entryPos_ = Position();
                } else track(pc);
                stopped(("\nBreakpoint " + std::to_string(b->id) + ", ").c_str(), true);
                return;
            }
            track(pc);
        }
    }
    const size_t depth0 = level();
    const size_t interrupts0 = interruptsOnStack();
    Position pos0;
    m_.positionAt(m_.pc(), pos0);
    bool first = true;
    for (;;) {
        uint32_t pc = m_.pc();
        if (!first) {
            track(pc);
            if (!abortSaid_ && ((haveAbort_ && pc == abortAt_) || (haveRtsAbort_ && pc == rtsAbortAt_))) {
                abortSaid_ = abortStop_ = true;
                // std::terminate, or the run-time's handler that it and an uncaught throw call - not any name with the word
                bool viaTerminate = false;
                for (const Frame &f : frames_) {
                    if (f.interrupt) continue;
                    const std::string fn = functionName(f.entry);
                    if (fn == "_ZSt9terminatev" || fn == "_ZN5rts6x8Handlers9terminateEv" || fn == "__cxa_call_terminate") viaTerminate = true;
                }
                signalStop("SIGABRT", viaTerminate ? "std::terminate was called"
                                      : haveAbort_ && pc == abortAt_ ? "abort() was called" : "the run-time ended the program as abort does");
                return;
            }
            // main has returned (1.16): a next, step or finish out of it says so and goes on as a continue - what runs
            // now is the run-time's, whose source is the build machine's: exit, the atexit handlers, the destructors
            if (mainReturned_ && !mainSaid_) {
                mainSaid_ = true;
                if (mode != Continue) { line("main returned " + std::to_string(static_cast<int32_t>(m_.reg(4)))); mode = Continue; }
            }
            // a breakpoint with a condition (1.17) stops only where it is true; elsewhere the move goes on as if it were not there
            if (const Breakpoint *b = breakAt(pc)) {
                if (stopsAt(*b)) {
                    stopped(("\nBreakpoint " + std::to_string(b->id) + ", ").c_str(), true);
                    return;
                }
            }
            // Break All (1.15): here, where the packet is tracked and a breakpoint would have stopped
            if ((++polled_ & 0xffffu) == 0 && interruptWaiting()) { signalStop("SIGINT", ""); return; }
        }
        // an interrupt taken since this command began is run through: only a breakpoint stops in it. A continue
        // stops at none of what follows, and is not made to work the place and the level out at every packet.
        if (!first && mode != Continue && interruptsOnStack() <= interrupts0) {
            Position p;
            bool here = m_.positionAt(pc, p) && p.known();
            size_t depth = level();
            if (mode == Next && ((here && depth <= depth0 && p != pos0) || depth < depth0)) { stopped(nullptr, false); return; }
            // A step into a callee passes its entry position - the function's own line, over the prologue - and
            // stops on its first statement, where gdb stops; one that returns stops in the caller wherever it lands.
            // A function written on one line has its first statement on that same line: a new row there, after
            // the entry, is the statement, and the step stops on it.
            const bool prologue = depth > depth0 && p == entryPos_ &&
                                  !(m_.startsRow(pc) && !frames_.empty() && pc != frames_.back().entry);
            if (mode == Step && ((here && p != pos0 && !prologue) || depth < depth0)) { stopped(nullptr, false); return; }
            if (mode == Finish && depth < depth0) { stopped("Run till exit done: ", false); return; }
        }
        first = false;
        m_.step();
        uint32_t irp = 0;
        if (m_.interruptReturned()) popInterrupt();
        if (m_.interruptTaken(irp)) pushInterrupt(irp);
        std::fflush(stdout);
        if (m_.faulted(signal, what)) { signalStop(signal, what); return; }
        if (m_.ended()) { exited(); return; }
    }
}

// A line breakpoint whose first row is a function's entry (1.14, the full-scale audit's D6): there the prologue
// has not run - A15 is still the caller's and the parameters are not yet stored, so `this` and the parameters
// read as garbage. A function written on one line has a second row on that line where its body starts, after the
// parameters are stored (c90, cpp11 and cl6x alike write the body's first statement there); the breakpoint goes
// on that row, as gdb's goes after the prologue. Only for a function with a frame - a parameter or a local of
// its own - whose entry row is then the function's line; and only the very next row, on the same line, inside the
// function: a line that holds the entry alone keeps it.
uint32_t Session::pastPrologue(uint32_t addr) const {
    if (!m_.isFunctionEntry(addr)) return addr;
    const std::vector<Variable> *vs = m_.variablesAt(addr);
    bool frame = false;
    if (vs != nullptr) for (const Variable &v : *vs) if (!v.global) frame = true;
    if (!frame) return addr;
    uint32_t next = 0, entry = 0, nextEntry = 0;
    std::string fn, nextFn;
    Position at, there;
    if (!m_.nextRow(addr, next) || !m_.positionAt(addr, at) || !at.known() || !m_.positionAt(next, there) || there != at) return addr;
    if (!m_.functionAt(addr, fn, entry) || !m_.functionAt(next, nextFn, nextEntry) || nextEntry != entry) return addr;
    return next;
}

// break FILE:LINE, break LINE (the file the program counter is in), break FUNCTION. FILE is a name alone or
// a path (a drive's colon is no line's: the last colon is taken). Any of them may end "if CONDITION" (1.17): the
// condition's syntax is checked now, and a breakpoint whose condition does not parse is not set, as gdb refuses it.
void Session::cmdBreak(const std::string &arg) {
    std::string a = trim(arg);
    if (a.empty()) { line("No default breakpoint address now."); return; }
    Breakpoint b;
    // where the place ends and the condition begins: after FILE:LINE's number (a path may hold " if "), or at the
    // first " if " after a line number or a function's name
    {
        size_t cut = std::string::npos;
        for (size_t at = a.find(':'); at != std::string::npos && cut == std::string::npos; at = a.find(':', at + 1)) {
            size_t d = at + 1;
            while (d < a.size() && a[d] >= '0' && a[d] <= '9') d++;
            if (d > at + 1 && d + 3 < a.size() && (a[d] == ' ' || a[d] == '\t') && trim(a.substr(d)).compare(0, 3, "if ") == 0) cut = d;
        }
        if (cut == std::string::npos) {
            size_t first = a.find_first_of(" \t");
            if (first != std::string::npos && a.substr(0, first).find(':') == std::string::npos && trim(a.substr(first)).compare(0, 3, "if ") == 0) cut = first;
        }
        if (cut == std::string::npos && (a.compare(0, 3, "if ") == 0)) { line("No default breakpoint address now."); return; }
        if (cut != std::string::npos) {
            b.condition = trim(trim(a.substr(cut)).substr(3));
            a = trim(a.substr(0, cut));
            const std::string bad = gride::expr::syntaxError(b.condition);
            if (!bad.empty()) { line(bad); return; }
        }
    }
    b.id = nextBreak_;
    size_t colon = a.find_last_of(':');
    std::string file = colon == std::string::npos ? std::string() : a.substr(0, colon);
    std::string tail = colon == std::string::npos ? a : a.substr(colon + 1);
    if (allDigits(tail)) {
        if (file.empty()) {
            Position p;
            if (m_.positionAt(m_.pc(), p) && p.known()) file = p.file;
        }
        if (!m_.hasLines()) { line("No line " + tail + " in file \"" + file + "\": " + m_.noLinesWhy()); return; }
        int used = 0;
        if (file.empty() || !m_.addressOfLine(file, std::atoi(tail.c_str()), b.addr, used)) {
            line("No line " + tail + " in file \"" + file + "\".");
            return;
        }
        b.addr = pastPrologue(b.addr);
        b.file = file; b.line = used;
    } else {
        if (!m_.addressOfFunction(a, b.addr)) { line("Function \"" + a + "\" not defined."); return; }
        // an interrupt routine of c90's and cpp11's: the wrapper X has no lines, X$body has the routine's
        uint32_t body = 0;
        if (m_.addressOfFunction(a + "$body", body)) b.addr = body;
        b.function = a;
        Position p;
        if (m_.positionAt(b.addr, p) && p.known()) { b.file = p.file; b.line = p.line; }
    }
    nextBreak_++;
    breaks_.push_back(b);
    char buf[48];
    std::snprintf(buf, sizeof buf, "Breakpoint %d at 0x%x", b.id, b.addr);
    std::string said = buf;
    if (b.line > 0) said += ": file " + b.file + ", line " + std::to_string(b.line) + ".";
    else said += ".";
    line(said);
}

void Session::cmdDelete(const std::string &arg) {
    std::string a = trim(arg);
    if (a.empty()) { breaks_.clear(); return; }
    int id = std::atoi(a.c_str());
    for (size_t k = 0; k < breaks_.size(); k++)
        if (breaks_[k].id == id) { breaks_.erase(breaks_.begin() + static_cast<long>(k)); return; }
    line("No breakpoint number " + a + ".");
}

void Session::cmdInfoBreak() {
    if (breaks_.empty()) { line("No breakpoints or watchpoints."); return; }
    line("Num     Type           Disp Enb Address    What");
    for (const Breakpoint &b : breaks_) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "%-7d breakpoint     keep y   0x%08x in ", b.id, b.addr);
        std::string fn; uint32_t entry = 0;
        if (!m_.functionAt(b.addr, fn, entry)) fn = "??";
        line(buf + demangle(written(fn)) + " at " + b.file + ":" + std::to_string(b.line));
        if (!b.condition.empty()) line("\tstop only if " + b.condition);
    }
}

// condition N [EXPRESSION] (1.17, gdb's): breakpoint N's condition given, changed, or - with none - taken away.
void Session::cmdCondition(const std::string &arg) {
    const std::string a = trim(arg);
    if (a.empty()) { line("Argument required (breakpoint number)."); return; }
    const size_t sp = a.find_first_of(" \t");
    const std::string number = a.substr(0, sp);
    const std::string cond = sp == std::string::npos ? std::string() : trim(a.substr(sp));
    if (!allDigits(number)) { line("Bad breakpoint argument: '" + a + "'"); return; }
    for (Breakpoint &b : breaks_) {
        if (b.id != std::atoi(number.c_str())) continue;
        if (cond.empty()) {
            if (!b.condition.empty()) line("Breakpoint " + number + " now unconditional.");
            b.condition.clear();
            return;
        }
        const std::string bad = gride::expr::syntaxError(cond);
        if (!bad.empty()) { line(bad); return; }
        b.condition = cond;
        return;
    }
    line("No breakpoint number " + number + ".");
}

// Whether the program stops at breakpoint b, reached now: always, for one with no condition; else where its condition,
// evaluated in the frame the breakpoint is in, is true - or cannot be evaluated, which is said first, as gdb says it.
bool Session::stopsAt(const Breakpoint &b) {
    if (b.condition.empty()) return true;
    frame_ = 0;
    Shell host(*this);
    bool yes = false;
    std::string why;
    const gride::expr::Value v = gride::expr::evaluate(b.condition, host);
    if (gride::expr::truth(v, host, yes, why)) return yes;
    line("Error in testing condition for breakpoint " + std::to_string(b.id) + ":");
    line(v.ok ? why : v.error);
    return true;
}

// A register ($A4, $pc, $sp), a number (decimal or 0x), or nothing this machine knows a name for.
bool Session::evaluate(const std::string &expr, uint32_t &value, bool &isRegister, int &reg) {
    std::string e = trim(expr);
    isRegister = false; reg = -1;
    if (e.empty()) return false;
    if (e[0] == '$') {
        reg = registerNamed(e.substr(1));
        uint64_t c = 0;
        // a control register (1.16): its low 32 bits, as register 65 - read, never set
        if (reg < 0 && !controlNamed(e.substr(1)).empty() && m_.control(controlNamed(e.substr(1)), c)) {
            isRegister = true; reg = 65; value = static_cast<uint32_t>(c);
            return true;
        }
        if (reg < 0) return false;
        isRegister = true;
        value = reg == 64 ? m_.pc() : m_.reg(reg);
        return true;
    }
    char *end = nullptr;
    long long v = std::strtoll(e.c_str(), &end, 0);
    if (end != nullptr && *end == '\0') { value = static_cast<uint32_t>(v); return true; }
    return false;
}

// The evaluator's type for a type the variables and members name (1.17): the tags' description where there is one - a
// base type by its encoding and size, a pointer, a C array, a struct or union (whose members the evaluator asks by its
// name), Shalimar's runtime array (which the shell indexes) - else C's basic type of that name, or a pointer to one.
// Made once a name; one being made when a member names it again (struct node's next) is the one returned.
gride::expr::TypeRef Session::typeOf(const std::string &name) {
    using gride::expr::Type;
    const std::string n = trim(name);
    std::map<std::string, gride::expr::TypeRef>::const_iterator known = exprTypes_.find(n);
    if (known != exprTypes_.end()) return known->second;
    gride::expr::Model model;
    model.pointerSize = 4; model.longSize = 4; model.longDoubleSize = 8; model.sizeTSize = 4; model.charSigned = true;
    std::shared_ptr<Type> t = std::make_shared<Type>();
    t->name = n;
    exprTypes_[n] = t;
    std::string plain = n;
    for (const char *q : { "const ", "volatile " })
        for (size_t at; (at = plain.find(q)) != std::string::npos;) plain.erase(at, std::strlen(q));
    plain = trim(plain);
    std::string key = n;
    const TypeInfo *ti = m_.typeNamed(n);
    if (ti == nullptr && plain != n) { ti = m_.typeNamed(plain); key = plain; }
    if (ti != nullptr) {
        switch (ti->kind) {
        case TypeInfo::Base:
            t->size = static_cast<uint64_t>(ti->size > 0 ? ti->size : 4);
            if (ti->encoding == "DW_ATE_float") { t->kind = Type::Real; t->isSigned = true; }
            else if (ti->encoding == "DW_ATE_boolean") t->kind = Type::Bool;
            else {
                t->kind = Type::Integer;
                t->isSigned = ti->encoding == "DW_ATE_signed" || ti->encoding == "DW_ATE_signed_char";
                t->isChar = ti->encoding.find("char") != std::string::npos && t->size == 1;
            }
            break;
        case TypeInfo::Pointer:
            t->kind = Type::Pointer; t->size = 4; t->target = typeOf(ti->element);
            break;
        case TypeInfo::Array:
            t->kind = Type::Array; t->target = typeOf(ti->element);
            t->count = ti->count > 0 ? static_cast<uint64_t>(ti->count) : 0;
            t->size = t->count * sizeOfType(ti->element);
            break;
        case TypeInfo::Struct:
        case TypeInfo::Union:
            t->kind = Type::Record; t->size = static_cast<uint64_t>(ti->size > 0 ? ti->size : 0);
            t->hosted = true; t->hostName = key;
            break;
        case TypeInfo::RuntimeArray:
            t->kind = Type::Other; t->size = 4; t->hosted = true; t->hostName = key;
            break;
        }
        return t;
    }
    // Shalimar's real is C's double
    if (gride::expr::TypeRef b = gride::expr::basicType(plain == "real" ? "double" : plain, model)) {
        *t = *b;
        t->name = n;
        return t;
    }
    if (!plain.empty() && plain.back() == '*') {
        t->kind = Type::Pointer; t->size = 4; t->target = typeOf(trim(plain.substr(0, plain.size() - 1)));
        return t;
    }
    t->kind = Type::Other;
    return t;
}

// The text a char pointer points to, as gdb shows it after the address: " \"Alice\"" (200 characters at most).
std::string Session::cString(uint32_t addr) const {
    std::string s;
    for (uint32_t k = 0; k < 200; k++) {
        uint8_t c = 0;
        if (!m_.read(addr + k, &c, 1) || c == 0) break;
        s += c >= 32 && c < 127 ? static_cast<char>(c) : '?';
    }
    return " \"" + s + "\"";
}

void Session::cmdPrint(const std::string &arg, bool typeOnly) {
    uint32_t v = 0; bool isReg = false; int reg = -1;
    std::string e = trim(arg);
    if (!evaluate(e, v, isReg, reg)) {
        std::string name = e;
        bool address = !name.empty() && name[0] == '&';
        if (address) name = trim(name.substr(1));
        if (name.size() > 1 && name[0] == '(' && name[name.size() - 1] == ')') name = trim(name.substr(1, name.size() - 2));
        // -g: a variable of the selected frame - print n, print &(n), whatis n
        if (const Variable *var = variableNamed(name)) {
            if (typeOnly) { line("type = " + var->type + (address ? " *" : var->reference ? " &" : "")); return; }
            values_++;
            if (address) {
                uint32_t at = 0;
                if (!addressOf(*var, at)) { line("Can't take address of \"" + name + "\" which isn't an lvalue."); return; }
                char buf[96];
                std::snprintf(buf, sizeof buf, "$%d = (%s *) 0x%x", values_, var->type.c_str(), at);
                line(buf);
            } else line("$" + std::to_string(values_) + " = " + valueOf(*var));
            return;
        }
        // anything else (1.17) is an expression of C's, by common\debug\Expr.cpp: alice.balance + 1, a == 25,
        // sizeof(struct account), (char)x, p->next->v, primes[2] * 2, *name. An object the tags describe is shown as
        // they describe it - {x = 1, y = 2}, (struct node *) 0x..., "text" - any other value as gdb prints a number.
        Shell host(*this);
        const gride::expr::Value ev = gride::expr::evaluate(e, host);
        if (!ev.ok) { line(ev.error); return; }
        if (typeOnly) { line("type = " + ev.type->name); return; }
        std::string shown;
        const TypeInfo *ti = ev.lvalue && !ev.held ? m_.typeNamed(ev.type->name) : nullptr;
        if (ti != nullptr) {
            const uint32_t at = static_cast<uint32_t>(ev.address);
            shown = ti->kind == TypeInfo::Pointer ? "(" + ev.type->name + ") " + scalarAt(*ti, at) : formatAt(*ti, at, 0);
        } else {
            const gride::expr::Value r = gride::expr::load(ev, host);
            if (!r.ok) { line(r.error); return; }
            if (r.lvalue) { line("$" + std::to_string(values_ + 1) + " = {...}"); values_++; return; }
            shown = gride::expr::text(r);
            if (r.type->kind == gride::expr::Type::Pointer) {
                shown = "(" + r.type->name + ") " + shown;
                const gride::expr::TypeRef to = r.type->target;
                if (to && to->kind == gride::expr::Type::Integer && to->size == 1 && to->isChar && r.bits != 0) shown += cString(static_cast<uint32_t>(r.bits));
            }
        }
        values_++;
        line("$" + std::to_string(values_) + " = " + shown);
        return;
    }
    // a control register (1.16) unsigned, TSC all 64 bits
    const std::string control = reg == 65 ? controlNamed(e.substr(1)) : std::string();
    if (typeOnly) { line(reg == 64 ? "type = void (*)()" : control == "TSC" ? "type = unsigned long long" : reg == 65 ? "type = unsigned int" : "type = int"); return; }
    values_++;
    char buf[64];
    uint64_t c = 0;
    if (reg == 64) std::snprintf(buf, sizeof buf, "$%d = (void (*)()) 0x%x", values_, v);
    else if (reg == 65 && m_.control(control, c)) std::snprintf(buf, sizeof buf, "$%d = %llu", values_, static_cast<unsigned long long>(c));
    else std::snprintf(buf, sizeof buf, "$%d = %d", values_, static_cast<int>(v));
    line(buf);
}

// set variable $A4 = 5 / set var ...; any other `set` (confirm, pagination, width ...) is taken silently.
void Session::cmdSet(const std::string &arg) {
    std::string a = trim(arg);
    bool var = a.compare(0, 9, "variable ") == 0 || a.compare(0, 4, "var ") == 0;
    if (!var) return;
    a = trim(a.substr(a.find(' ') + 1));
    size_t eq = a.find('=');
    if (eq == std::string::npos) { line("A syntax error in expression, near `'."); return; }
    std::string lhs = trim(a.substr(0, eq)), rhs = trim(a.substr(eq + 1));
    // -g: a variable of the selected frame, or a member or element of one (p.x = 5, a[2] = 7) - its bytes written
    // as its type stores them
    std::string ltype; uint32_t laddr = 0;
    if (lvalueOf(lhs, ltype, laddr)) {
        std::string t = ltype;
        for (const char *q : { "const ", "volatile " })
            for (size_t at; (at = t.find(q)) != std::string::npos;) t.erase(at, std::strlen(q));
        t = trim(t);
        // the value an expression (1.17) - p.x = q.x + 1, a[2] = 'A', d = n / 2.0 - converted to the object's type as C
        // converts it, and its bytes written as the type stores them
        if (t.empty() || t.find('[') != std::string::npos || t.compare(0, 7, "struct ") == 0 ||
            t.compare(0, 6, "class ") == 0 || t.compare(0, 6, "union ") == 0) { line("Invalid cast."); return; }
        Shell host(*this);
        const gride::expr::Value rv = gride::expr::evaluate(rhs, host);
        if (!rv.ok) { line(rv.error); return; }
        const gride::expr::TypeRef to = typeOf(ltype);
        const gride::expr::Value cv = gride::expr::convert(rv, to, host);
        if (!cv.ok) { line(cv.error); return; }
        uint8_t b[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        const size_t size = to->size > 0 && to->size <= 8 ? static_cast<size_t>(to->size) : 4;
        if (to->kind == gride::expr::Type::Real && size == 4) { const float f = static_cast<float>(cv.real); std::memcpy(b, &f, 4); }
        else if (to->kind == gride::expr::Type::Real) std::memcpy(b, &cv.real, 8);
        else for (size_t k = 0; k < size; k++) b[k] = static_cast<uint8_t>(cv.bits >> (8 * k));
        if (!m_.write(laddr, b, size)) line("Cannot access memory at address " + std::to_string(laddr));
        return;
    }

    uint32_t v = 0; bool isReg = false; int reg = -1;
    if (evaluate(lhs, v, isReg, reg) && reg == 65) { line("$" + controlNamed(lhs.substr(1)) + " is read only here: set var sets A0-A31 and B0-B31."); return; }
    if (!evaluate(lhs, v, isReg, reg) || !isReg || reg == 64) {
        line("No symbol \"" + (lhs.empty() || lhs[0] != '$' ? lhs : lhs.substr(1)) + "\" in current context.");
        return;
    }
    // the value an expression (1.17): $A4 = $A4 + 1, $B5 = sum * 2
    Shell host(*this);
    const gride::expr::Value rv = gride::expr::evaluate(rhs, host);
    int64_t value = 0;
    if (!rv.ok) { line(rv.error); return; }
    if (!gride::expr::integer(rv, host, value)) { line("Invalid cast."); return; }
    m_.setReg(reg, static_cast<uint32_t>(value));
}

// backtrace [N]: the innermost N frames only, as gdb's, with its line when more follow.
void Session::cmdBacktrace(const std::string &arg) {
    if (!alive_ || !started_) { line("No stack."); return; }
    std::vector<StackRow> rows = stack();
    const size_t most = allDigits(trim(arg)) ? static_cast<size_t>(std::atoi(trim(arg).c_str())) : rows.size();
    for (size_t k = 0; k < rows.size(); k++) {
        uint32_t pc = rows[k].pc;
        if (k > 0 && pc == 0 && !rows[k].interrupt) break;      // the outermost frame's return address, never set
        if (k == most) { line("(More stack frames follow...)"); break; }
        if (rows[k].interrupt) { line("#" + std::to_string(k) + "  <interrupt>"); continue; }
        Position p;
        line("#" + std::to_string(k) + "  " + place(pc, k > 0 || !m_.positionAt(pc, p)));      // a PC on no code: its address
    }
}

void Session::cmdFrame(const std::string &arg) {
    std::string a = trim(arg);
    if (!alive_ || !started_) { line("No stack."); return; }
    size_t k = a.empty() ? frame_ : static_cast<size_t>(std::atoi(a.c_str()));
    std::vector<StackRow> rows = stack();
    if (k >= rows.size()) { line("No frame at level " + a + "."); return; }
    frame_ = k;
    if (rows[k].interrupt) { line("#" + std::to_string(k) + "  <interrupt>"); return; }
    uint32_t pc = rows[k].pc;
    line("#" + std::to_string(k) + "  " + place(pc, k > 0));
    Position p;
    if (m_.positionAt(pc, p) && p.known()) line(std::to_string(p.line) + "\t" + m_.sourceLine(p.file, p.line));
}

uint32_t Session::read32(uint32_t addr) const {
    uint8_t b[4] = { 0, 0, 0, 0 };
    if (!m_.read(addr, b, 4)) return 0;
    return b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24);
}

// The selected frame's function's variables, from the tags the compilers wrote (-g).
const std::vector<Variable> *Session::frameVariables() const {
    if (!alive_ || !started_) return nullptr;
    std::vector<StackRow> rows = stack();
    if (frame_ >= rows.size() || rows[frame_].interrupt) return nullptr;
    std::string fn;
    uint32_t entry = 0;
    if (!m_.functionAt(rows[frame_].pc, fn, entry)) return nullptr;
    return m_.variablesAt(entry);
}

// A variable of an inner block is there only while the selected frame is inside the block's code: frame 0 at
// its pc, an outer frame at the call it made (the return address less one, which is still the call's) - or, a
// frame an interrupt stopped, at the packet it returns to.
bool Session::inScope(const Variable &v) const {
    if (!v.scoped) return true;
    std::vector<StackRow> rows = stack();
    if (frame_ >= rows.size()) return false;
    uint32_t pc = rows[frame_].pc;
    if (!rows[frame_].exact && pc > 0) pc -= 1;
    return pc >= v.lo && pc < v.hi;
}

const Variable *Session::variableNamed(const std::string &name) const {
    // of the ones in scope, the last of that name: a block's own variable is declared after the one it hides
    const Variable *found = nullptr;
    if (const std::vector<Variable> *vs = frameVariables())
        for (const Variable &v : *vs) if (v.name == name && inScope(v)) found = &v;
    if (found != nullptr) return found;
    // then the program's own objects (1.14), which a local of the name hides, as in C
    if (const std::vector<Variable> *gs = m_.globals())
        for (const Variable &v : *gs) if (v.name == name) return &v;
    return nullptr;
}

// A frame variable is at the frame's A15 plus its offset. An outer frame's A15 is the one its code had when
// it made the call, which the callee's frame recorded on entry (1.13; until then it was read down the chain of
// A15s the prologues save, which a callee stopped at its first packet, or an interrupt routine, had not begun).
bool Session::addressOf(const Variable &v, uint32_t &addr) const {
    if (v.global) {
        if (!m_.addressOfFunction(v.symbol, addr)) return false;
    } else {
        std::vector<StackRow> rows = stack();
        if (frame_ >= rows.size() || rows[frame_].interrupt) return false;
        addr = rows[frame_].a15 + static_cast<uint32_t>(v.offset);
    }
    if (v.deref) addr = read32(addr);
    return true;
}

// The value as gdb prints it: an integer in decimal, a real as %g, a pointer in hex, an aggregate as {...}.
// A base type's or a pointer's value at addr, as gdb prints it; a char pointer with the string it points to.
std::string Session::scalarAt(const TypeInfo &t, uint32_t addr) const {
    char buf[64];
    uint8_t b[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    const size_t size = t.size > 0 && t.size <= 8 ? static_cast<size_t>(t.size) : 4;
    if (!m_.read(addr, b, size)) return "<unreadable>";
    uint64_t u = 0;
    for (size_t k = size; k-- > 0;) u = (u << 8) | b[k];
    if (t.kind == TypeInfo::Pointer) {
        std::snprintf(buf, sizeof buf, "0x%x", static_cast<uint32_t>(u));
        std::string out = buf;
        const TypeInfo *to = m_.typeNamed(t.element);
        if (to != nullptr && to->size == 1 && to->encoding.find("char") != std::string::npos && u != 0) {
            std::string s;
            for (uint32_t k = 0; k < 200; k++) {
                uint8_t c = 0;
                if (!m_.read(static_cast<uint32_t>(u) + k, &c, 1) || c == 0) break;
                s += c >= 32 && c < 127 ? static_cast<char>(c) : '?';
            }
            out += " \"" + s + "\"";
        }
        return out;
    }
    if (t.encoding == "DW_ATE_float") {
        if (size == 8) { double d; std::memcpy(&d, b, 8); std::snprintf(buf, sizeof buf, "%g", d); }
        else { float f; std::memcpy(&f, b, 4); std::snprintf(buf, sizeof buf, "%g", f); }
        return buf;
    }
    if (t.encoding == "DW_ATE_boolean") return u ? "true" : "false";
    const bool isSigned = t.encoding == "DW_ATE_signed" || t.encoding == "DW_ATE_signed_char";
    long long s = isSigned && size < 8 ? static_cast<long long>(u << (64 - 8 * size)) >> (64 - 8 * size) : static_cast<long long>(u);
    if (isSigned) std::snprintf(buf, sizeof buf, "%lld", s);
    else std::snprintf(buf, sizeof buf, "%llu", static_cast<unsigned long long>(u));
    std::string out = buf;
    if (t.encoding.find("char") != std::string::npos) {   // gdb: 65 'A'
        unsigned char c = static_cast<unsigned char>(u);
        if (c >= 32 && c < 127) out += std::string(" '") + static_cast<char>(c) + "'";
    }
    return out;
}

// gdb's shape for a value: {1, 2, 3} for an array, "text" for a char array, {x = 1, y = 2} for a struct;
// at most 100 elements an array, nested four deep.
std::string Session::formatAt(const TypeInfo &t, uint32_t addr, int depth) const {
    if (depth > 4) return "{...}";
    if (t.kind == TypeInfo::Base || t.kind == TypeInfo::Pointer) return scalarAt(t, addr);
    std::string held;
    uint32_t first = 0, many = 0;
    const Holds holds = t.kind == TypeInfo::Struct ? container(t, addr, held, first, many) : Holds::Nothing;
    if (holds != Holds::Nothing) {
        const TypeInfo *et = m_.typeNamed(held);
        const uint32_t size = static_cast<uint32_t>(et->size > 0 ? et->size : 4);
        if (holds == Holds::Text) return textAt(first, many, size);
        std::string out = "{";
        for (uint32_t k = 0; k < many && k < 8; k++) out += (k ? ", " : "") + formatAt(*et, first + k * size, depth + 1);
        if (many > 8) out += ", ...";
        return out + "}";
    }
    if (t.kind == TypeInfo::Struct || t.kind == TypeInfo::Union) {
        std::string out = "{";
        for (size_t k = 0; k < t.members.size(); k++) {
            const TypeInfo *mt = m_.typeNamed(t.members[k].type);
            out += (k ? ", " : "") + t.members[k].name + " = " +
                   (mt ? formatAt(*mt, addr + static_cast<uint32_t>(t.members[k].offset), depth + 1) : std::string("{...}"));
        }
        return out + "}";
    }
    const TypeInfo *et = m_.typeNamed(t.element);
    if (et == nullptr) return "{...}";
    uint32_t data = addr;
    long count = t.count;
    if (t.kind == TypeInfo::RuntimeArray) {
        // the variable holds a pointer to Shalimar's {count, element size, data}
        const uint32_t array = read32(addr);
        if (array == 0) return "0x0";
        count = static_cast<long>(static_cast<int32_t>(read32(array)));
        data = read32(array + 8);
    }
    if (count < 0) count = 0;
    const uint32_t step = et->kind == TypeInfo::RuntimeArray ? 4u : static_cast<uint32_t>(et->size > 0 ? et->size : 4);
    if (et->kind == TypeInfo::Base && et->size == 1 && et->encoding.find("char") != std::string::npos) {
        std::string s;
        for (long k = 0; k < count && k < 200; k++) {
            uint8_t c = 0;
            if (!m_.read(data + static_cast<uint32_t>(k), &c, 1) || c == 0) break;
            s += c >= 32 && c < 127 ? static_cast<char>(c) : '?';
        }
        return "\"" + s + "\"";
    }
    std::string out = "{";
    for (long k = 0; k < count && k < 100; k++) out += (k ? ", " : "") + formatAt(*et, data + step * static_cast<uint32_t>(k), depth + 1);
    if (count > 100) out += "...";
    return out + "}";
}

// cpp11's containers by the names of its headers - the tags give "class vector<int,class allocator<int>>" - and the
// members they keep (1.16): vector<T> {items_, size_}, initializer_list<T> {first_, count_}, basic_string<C> {heap_,
// len_, small_}, the text in small_ while heap_ is null. element: the type of what it holds, which the tags describe.
Session::Holds Session::container(const TypeInfo &t, uint32_t addr, std::string &element, uint32_t &first, uint32_t &count) const {
    std::string n = t.name;
    for (bool again = true; again;) {
        again = false;
        for (const char *p : { "const ", "volatile ", "class ", "struct ", "std::" })
            if (n.compare(0, std::strlen(p), p) == 0) { n.erase(0, std::strlen(p)); again = true; }
    }
    auto member = [&t](const char *name, const TypeInfo::Member *&m) {
        for (const TypeInfo::Member &x : t.members) if (x.name == name) { m = &x; return true; }
        return false;
    };
    auto pointee = [this](const TypeInfo::Member *m, std::string &to) {
        const TypeInfo *p = m_.typeNamed(m->type);
        if (p == nullptr || p->kind != TypeInfo::Pointer || m_.typeNamed(p->element) == nullptr) return false;
        to = p->element;
        return true;
    };
    const TypeInfo::Member *a = nullptr, *b = nullptr, *c = nullptr;
    if ((n.compare(0, 7, "vector<") == 0 && member("items_", a) && member("size_", b)) ||
        (n.compare(0, 17, "initializer_list<") == 0 && member("first_", a) && member("count_", b))) {
        if (!pointee(a, element)) return Holds::Nothing;
        first = read32(addr + static_cast<uint32_t>(a->offset));
        count = read32(addr + static_cast<uint32_t>(b->offset));
        return Holds::Elements;
    }
    if (n.compare(0, 13, "basic_string<") == 0 && member("heap_", a) && member("len_", b) && member("small_", c)) {
        if (!pointee(a, element)) return Holds::Nothing;
        const uint32_t heap = read32(addr + static_cast<uint32_t>(a->offset));
        first = heap ? heap : addr + static_cast<uint32_t>(c->offset);
        count = read32(addr + static_cast<uint32_t>(b->offset));
        return Holds::Text;
    }
    return Holds::Nothing;
}

// count units of text at addr, one byte each or two or four, quoted as gride-dbg quotes them: \n and \" escaped, any
// other control character a '.', 256 at most and then "..."
std::string Session::textAt(uint32_t addr, uint32_t count, uint32_t unit) const {
    const uint32_t most = count < 256 ? count : 256;
    std::string s;
    for (uint32_t k = 0; k < most; k++) {
        uint8_t b[4] = { 0, 0, 0, 0 };
        if (!m_.read(addr + k * unit, b, unit > 4 ? 4 : unit)) return "<unreadable>";
        const uint32_t v = b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24);
        if (v == '\n') s += "\\n";
        else if (v == '"') s += "\\\"";
        else if (v < 32) s += '.';
        else if (v < 127) s += static_cast<char>(v);
        else s += unit == 1 ? static_cast<char>(v) : '?';
    }
    if (count > most) s += "...";
    return "\"" + s + "\"";
}

uint32_t Session::sizeOfType(const std::string &type) const {
    const TypeInfo *t = m_.typeNamed(type);
    if (t == nullptr) return 4;
    if (t->kind == TypeInfo::RuntimeArray) return 4;   // a variable of it holds a pointer
    return t->size > 0 ? static_cast<uint32_t>(t->size) : 4;
}

// An lvalue over the frame's variables, the program's objects and memory: name, name.member, ptr->member, a[i] (i any
// expression), *ptr, *(int *)0x80001000, and any chain of them - b.corner[1].y; by common\debug\Expr.cpp since 1.17.
// Its type's name, as the tags name it, and its address; false for anything else, and for a register's.
bool Session::lvalueOf(const std::string &expr, std::string &type, uint32_t &addr) {
    Shell host(*this);
    const gride::expr::Value v = gride::expr::evaluate(expr, host);
    if (!v.ok || !v.lvalue || v.held || !v.type) return false;
    type = v.type->name;
    addr = static_cast<uint32_t>(v.address);
    return true;
}

std::string Session::valueOf(const Variable &v) const {
    uint32_t addr = 0;
    if (!addressOf(v, addr)) return "<optimized out>";
    if (const TypeInfo *ti = m_.typeNamed(v.type)) {
        if (ti->kind == TypeInfo::Pointer) return "(" + v.type + ") " + scalarAt(*ti, addr);
        return formatAt(*ti, addr, 0);
    }
    std::string t = v.type;
    for (const char *q : { "const ", "volatile " })
        for (size_t at; (at = t.find(q)) != std::string::npos;) t.erase(at, std::strlen(q));
    t = trim(t);
    char buf[64];
    if (!t.empty() && (t.back() == '*' || t.find("(*") != std::string::npos)) {
        std::snprintf(buf, sizeof buf, "(%s) 0x%x", v.type.c_str(), read32(addr));
        return buf;
    }
    if (t.empty() || t.find('[') != std::string::npos || t.compare(0, 7, "struct ") == 0 || t.compare(0, 6, "class ") == 0 ||
        t.compare(0, 6, "union ") == 0)
        return "{...}";
    uint8_t b[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    if (t == "double" || t == "long double" || t == "real") {
        if (!m_.read(addr, b, 8)) return "<unreadable>";
        double d; std::memcpy(&d, b, 8);
        std::snprintf(buf, sizeof buf, "%g", d);
        return buf;
    }
    if (t == "float") {
        if (!m_.read(addr, b, 4)) return "<unreadable>";
        float f; std::memcpy(&f, b, 4);
        std::snprintf(buf, sizeof buf, "%g", f);
        return buf;
    }
    bool isUnsigned = t.compare(0, 9, "unsigned ") == 0 || t == "unsigned" || t == "bool" || t == "_Bool";
    size_t size = 4;
    if (t.find("char") != std::string::npos || t == "bool" || t == "_Bool") size = 1;
    else if (t.find("short") != std::string::npos) size = 2;
    else if (t.find("long long") != std::string::npos) size = 8;
    if (!m_.read(addr, b, size)) return "<unreadable>";
    uint64_t u = 0;
    for (size_t k = size; k-- > 0;) u = (u << 8) | b[k];
    if (t == "bool" || t == "_Bool") return u ? "true" : "false";
    if (isUnsigned) { std::snprintf(buf, sizeof buf, "%llu", static_cast<unsigned long long>(u)); return buf; }
    long long s = size == 8 ? static_cast<long long>(u) : static_cast<long long>(u << (64 - 8 * size)) >> (64 - 8 * size);
    std::snprintf(buf, sizeof buf, "%lld", s);
    return buf;
}

// info args / info locals: "name = value" a line, as gdb answers. Only the blocks the stop is inside: a name an
// inner block reuses is listed twice there, each with its own value, as gdb lists them; the same variable named
// twice (two loops' i in one slot) once.
void Session::cmdInfoVariables(bool params) {
    if (!alive_ || !started_) { line("No frame selected."); return; }
    const std::vector<Variable> *vs = frameVariables();
    if (vs == nullptr) { line("No symbol table info available."); return; }
    std::vector<const Variable *> shown;
    for (const Variable &v : *vs) {
        if (v.param != params || !inScope(v)) continue;
        bool again = false;
        for (const Variable *s : shown)
            if (s->name == v.name && s->offset == v.offset && s->global == v.global && s->symbol == v.symbol) again = true;
        if (again) continue;
        shown.push_back(&v);
        line(v.name + " = " + valueOf(v));
    }
    if (shown.empty()) line(params ? "No arguments." : "No locals.");
}

// x/NFU ADDR (1.16, gdb's): N units from ADDR (a number, a register, &variable or a variable's name for its address)
// in format F - x hex (z the same), d signed, u unsigned, o octal, t binary, c a character, a an address, f a real, s
// a string - of unit U - b bytes, h halfwords, w words, g giant (8-byte) words; eight bytes or halfwords to a line,
// four words, two giants, as gdb prints them: "0xc0013b6c:\t0x00000003\t0x00000008 ...". The count first, the letters
// in any order; without a unit, bytes - c bytes, a words, f giants; x ADDR alone is x/1xb. Until 1.16 every x printed
// bytes in hex, whatever it asked.
void Session::cmdExamine(const std::string &verb, const std::string &arg) {
    if (!alive_ || !started_) { line("The program has no registers now."); return; }
    const std::string spec = verb.size() > 2 ? verb.substr(2) : std::string();
    size_t at = 0;
    long count = 1;
    if (at < spec.size() && spec[at] >= '0' && spec[at] <= '9') {
        count = std::strtol(spec.c_str(), nullptr, 10);
        while (at < spec.size() && spec[at] >= '0' && spec[at] <= '9') at++;
    }
    char format = 'x';
    uint32_t unit = 0;
    for (; at < spec.size(); at++) {
        const char c = spec[at];
        if (c == 'b' || c == 'h' || c == 'w' || c == 'g') unit = c == 'b' ? 1 : c == 'h' ? 2 : c == 'w' ? 4 : 8;
        else if (std::strchr("xzduotcafs", c) != nullptr) format = c;
        else if (c == 'i') { line("x/i is not supported here: sim6747 --dis FILE lists an image's instructions."); return; }
        else if (c >= 'a' && c <= 'z') { line(std::string("Undefined output format \"") + c + "\"."); return; }
        else { line("Invalid number \"" + spec + "\"."); return; }
    }
    if (format == 'c') unit = 1;
    else if (format == 'a') unit = 4;
    else if (unit == 0) unit = format == 'f' ? 8 : 1;
    if (count <= 0) count = 1;
    if (count > 4096) count = 4096;
    std::string e = trim(arg);
    if (!e.empty() && e[0] == '&') e = trim(e.substr(1));
    if (e.size() > 1 && e[0] == '(' && e[e.size() - 1] == ')') e = trim(e.substr(1, e.size() - 2));
    uint32_t addr = 0; bool isReg = false; int reg = -1;
    std::string ltype;
    if (lvalueOf(e, ltype, addr)) { }   // a variable, a member or an element: from where it lives
    else if (!evaluate(e, addr, isReg, reg)) {
        // an expression's value (1.17): x/4xw p + 1, x/s names[2], x $sp + 8
        Shell host(*this);
        const gride::expr::Value v = gride::expr::evaluate(e, host);
        int64_t where = 0;
        if (!v.ok) { line(v.error); return; }
        if (!gride::expr::integer(v, host, where)) { line("Attempt to take address of value not located in memory."); return; }
        addr = static_cast<uint32_t>(where);
    }
    char buf[96];
    if (format == 's') {                       // count strings, one a line
        for (long k = 0; k < count; k++) {
            std::string s;
            uint32_t n = 0;
            uint8_t c = 0;
            for (; n < 200 && m_.read(addr + n, &c, 1) && c != 0; n++) s += c == '\n' ? "\\n" : c == '"' ? "\\\"" : c < 32 || c >= 127 ? "." : std::string(1, static_cast<char>(c));
            if (n == 0 && !m_.read(addr, &c, 1)) { std::snprintf(buf, sizeof buf, "Cannot access memory at address 0x%x", addr); line(buf); return; }
            std::snprintf(buf, sizeof buf, "0x%08x:\t", addr);
            line(buf + ("\"" + s + "\"" + (n == 200 ? "..." : "")));
            addr += n + 1;
        }
        return;
    }
    std::vector<uint8_t> b(static_cast<size_t>(count) * unit);
    if (!m_.read(addr, b.data(), b.size())) {
        std::snprintf(buf, sizeof buf, "Cannot access memory at address 0x%x", addr); line(buf); return;
    }
    const long perLine = unit == 8 ? 2 : unit == 4 ? 4 : 8;
    for (long k = 0; k < count; k += perLine) {
        std::snprintf(buf, sizeof buf, "0x%08x:", addr + static_cast<uint32_t>(k) * unit);
        std::string out = buf;
        for (long j = k; j < k + perLine && j < count; j++) {
            uint64_t u = 0;
            for (uint32_t i = unit; i-- > 0;) u = (u << 8) | b[static_cast<size_t>(j) * unit + i];
            const int bits = static_cast<int>(8 * unit);
            const long long s = bits < 64 ? static_cast<long long>(u << (64 - bits)) >> (64 - bits) : static_cast<long long>(u);
            switch (format) {
            case 'd': std::snprintf(buf, sizeof buf, "%lld", s); break;
            case 'u': std::snprintf(buf, sizeof buf, "%llu", static_cast<unsigned long long>(u)); break;
            case 'o': std::snprintf(buf, sizeof buf, u ? "0%llo" : "0", static_cast<unsigned long long>(u)); break;
            case 't': {
                std::string t;
                for (int i = bits; i-- > 0;) t += (u >> i) & 1 ? '1' : '0';
                std::snprintf(buf, sizeof buf, "%s", t.c_str());
                break;
            }
            case 'c':
                if (u >= 32 && u < 127) std::snprintf(buf, sizeof buf, "%lld '%c'", s, static_cast<char>(u));
                else std::snprintf(buf, sizeof buf, "%lld '\\%03llo'", s, static_cast<unsigned long long>(u));
                break;
            case 'a': std::snprintf(buf, sizeof buf, "0x%llx", static_cast<unsigned long long>(u)); break;
            case 'f':
                if (unit == 8) { double d; std::memcpy(&d, &u, 8); std::snprintf(buf, sizeof buf, "%g", d); }
                else if (unit == 4) { const uint32_t w = static_cast<uint32_t>(u); float f; std::memcpy(&f, &w, 4); std::snprintf(buf, sizeof buf, "%g", f); }
                else std::snprintf(buf, sizeof buf, "%lld", s);       // a real of one or two bytes is no real: gdb gives the integer
                break;
            default: std::snprintf(buf, sizeof buf, "0x%0*llx", static_cast<int>(2 * unit), static_cast<unsigned long long>(u)); break;
            }
            out += "\t";
            out += buf;
        }
        line(out);
    }
}

// info registers: A0-A31, B0-B31, pc, then the control registers (1.16) - each "name  0x<hex>  <value>" as gdb lists
// them; info registers NAME ... those named, in that order.
void Session::cmdRegisters(const std::string &arg) {
    auto general = [this](int r) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%-15s0x%-18x%d", registerName(r).c_str(), m_.reg(r), static_cast<int>(m_.reg(r)));
        line(buf);
    };
    auto pc = [this]() {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%-15s0x%-18x0x%x", "pc", m_.pc(), m_.pc());
        line(buf);
    };
    auto control = [this](const std::string &name) {
        uint64_t v = 0;
        if (!m_.control(name, v)) return false;
        char buf[80];
        if (name == "TSC") std::snprintf(buf, sizeof buf, "%-15s0x%-18llx%llu", name.c_str(), static_cast<unsigned long long>(v), static_cast<unsigned long long>(v));
        else std::snprintf(buf, sizeof buf, "%-15s0x%-18x%u", name.c_str(), static_cast<uint32_t>(v), static_cast<uint32_t>(v));
        line(buf);
        return true;
    };
    if (arg.empty()) {
        for (int r = 0; r < 64; r++) general(r);
        pc();
        for (const char *c : kControls) control(c);
        return;
    }
    size_t from = 0;
    while (from < arg.size()) {
        size_t end = arg.find_first_of(" \t", from);
        std::string n = arg.substr(from, end == std::string::npos ? std::string::npos : end - from);
        from = end == std::string::npos ? arg.size() : arg.find_first_not_of(" \t", end);
        if (from == std::string::npos) from = arg.size();
        if (!n.empty() && n[0] == '$') n = n.substr(1);
        const int r = registerNamed(n);
        if (r == 64) pc();
        else if (r >= 0) general(r);
        else if (controlNamed(n).empty() || !control(controlNamed(n))) { line("Invalid register `" + n + "'"); return; }
    }
}

int Session::run() {
    haveAbort_ = m_.addressOfFunction("abort", abortAt_) && m_.isFunctionEntry(abortAt_);
    haveRtsAbort_ = m_.addressOfFunction("_ZN5rts6x11Termination5abortEv", rtsAbortAt_) && m_.isFunctionEntry(rtsAbortAt_);
    haveMain_ = m_.addressOfFunction("main", mainAt_) && m_.isFunctionEntry(mainAt_);
    std::string input;
    bool first = true;
    while (std::getline(std::cin, input)) {
        if (first) { input = withoutMark(input); first = false; }
        std::string c = trim(input);
        if (c.empty()) { std::fflush(stdout); continue; }
        size_t sp = c.find_first_of(" \t");
        std::string verb = sp == std::string::npos ? c : c.substr(0, sp);
        std::string arg = sp == std::string::npos ? std::string() : trim(c.substr(sp + 1));
        if (verb == "quit" || verb == "q") break;
        else if (verb == "echo") {
            std::string out;
            for (size_t i = 0; i < arg.size(); i++) {
                if (arg[i] == '\\' && i + 1 < arg.size()) { i++; out += arg[i] == 'n' ? '\n' : arg[i] == 't' ? '\t' : arg[i]; }
                else out += arg[i];
            }
            say(out);
        }
        else if (verb == "set") cmdSet(arg);
        else if (verb == "break" || verb == "b" || verb == "tbreak") cmdBreak(arg);
        else if (verb == "delete" || verb == "d") cmdDelete(arg);
        else if (verb == "condition") cmdCondition(arg);
        else if (verb == "run" || verb == "r") {
            if (!alive_) line("The program is not being run.");
            else {
                line("Starting program: " + m_.programName());
                started_ = true;
                // The entry is a function's first packet: its frame is pushed by the first track().
                track(m_.pc());
                const Breakpoint *b = breakAt(m_.pc());
                if (b != nullptr && stopsAt(*b)) stopped(("\nBreakpoint " + std::to_string(b->id) + ", ").c_str(), true);
                else go(Continue);
            }
        }
        else if (verb == "continue" || verb == "c") {
            if (!alive_ || !started_) line("The program is not being run.");
            else { line("Continuing."); go(Continue); }
        }
        else if (verb == "next" || verb == "n") { if (!alive_ || !started_) line("The program is not being run."); else go(Next); }
        else if (verb == "step" || verb == "s") { if (!alive_ || !started_) line("The program is not being run."); else go(Step); }
        else if (verb == "finish" || verb == "fin") {
            if (!alive_ || !started_) line("The program is not being run.");
            else if (level() <= 1) line("\"finish\" not meaningful in the outermost frame.");
            else { line("Run till exit from #0  " + place(m_.pc(), false)); go(Finish); }
        }
        else if (verb == "interrupt") { }        // Break All's line, read after the stop it made, or while stopped (1.15)
        else if (verb == "backtrace" || verb == "bt" || verb == "where") cmdBacktrace(arg);
        else if (verb == "frame" || verb == "f") cmdFrame(arg);
        else if (verb == "print" || verb == "p") cmdPrint(arg, false);
        else if (verb == "whatis") cmdPrint(arg, true);
        else if (verb.compare(0, 2, "x/") == 0 || verb == "x") cmdExamine(verb, arg);
        else if (verb == "info") {
            if (arg == "args" || arg == "locals") cmdInfoVariables(arg == "args");
            else if (arg == "registers" || arg == "reg" || arg.compare(0, 10, "registers ") == 0 || arg.compare(0, 4, "reg ") == 0)
                cmdRegisters(arg.find(' ') == std::string::npos ? std::string() : trim(arg.substr(arg.find(' ') + 1)));
            else if (arg == "breakpoints" || arg == "break" || arg == "b") cmdInfoBreak();
            else if (arg == "line" || arg == "source") line(place(m_.pc(), false));
            else line("Undefined info command: \"" + arg + "\".  Try \"help info\".");
        }
        else line("Undefined command: \"" + verb + "\".  Try \"help\".");
        std::fflush(stdout);
    }
    std::fflush(stdout);
    // a session left at a fault ends as the run would have ended there
    std::string signal, what;
    if (abortStop_) return 134;
    return alive_ && !m_.faulted(signal, what) ? 0 : (m_.status() & 0xff);
}

}  // namespace

namespace {

std::vector<std::string> pathParts(const std::string &path) {
    std::vector<std::string> parts;
    std::string part;
    for (size_t i = 0; i <= path.size(); i++) {
        char ch = i < path.size() ? path[i] : '/';
        if (ch != '\\' && ch != '/') { part += static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); continue; }
        if (part == "..") { if (!parts.empty()) parts.pop_back(); }
        else if (!part.empty() && part != ".") parts.push_back(part);
        part.clear();
    }
    return parts;
}

}  // namespace

int sharedTail(const std::string &a, const std::string &b) {
    std::vector<std::string> x = pathParts(a), y = pathParts(b);
    size_t n = 0;
    while (n < x.size() && n < y.size() && x[x.size() - 1 - n] == y[y.size() - 1 - n]) n++;
    return static_cast<int>(n);
}

int shell(Machine &m) { return Session(m).run(); }

namespace {

// The text of an attribute - DW_AT_name("n") gives n, DW_AT_low_pc(greet) greet - or empty.
std::string attribute(const std::string &line, const char *key) {
    size_t at = line.find(key);
    if (at == std::string::npos) return std::string();
    at += std::strlen(key);
    if (at < line.size() && line[at] == '"') {
        size_t end = line.find('"', at + 1);
        return end == std::string::npos ? std::string() : line.substr(at + 1, end - at - 1);
    }
    size_t end = line.find(')', at);
    return end == std::string::npos ? std::string() : trim(line.substr(at, end - at));
}

}  // namespace

// The lines the compilers write, as the assembler kept them - spaced as written, or rebuilt from asm6x's
// tokens with no space after a comma:
//   .dwtag DW_TAG_subprogram, DW_AT_name("greet"), DW_AT_low_pc(greet)
//   .dwtag DW_TAG_formal_parameter, DW_AT_name("n"), DW_AT_type("int"), DW_AT_location[DW_OP_breg15 -44]
//   .dwtag DW_TAG_variable, ..., DW_AT_location[DW_OP_addr L.s.1]
//   .dwendtag
// DW_OP_breg15 is A15 (TI numbers A0-A15 0-15); a location in another register is passed over.
void readTags(const std::string &text, std::map<std::string, std::vector<Variable> > &byLabel) {
    std::map<std::string, TypeInfo> types;
    readTags(text, byLabel, types);
}

// The types (-g), after the functions, each closed by .dwendtag:
//   .dwtag DW_TAG_base_type, DW_AT_name("int"), DW_AT_byte_size(4), DW_AT_encoding(DW_ATE_signed)
//   .dwtag DW_TAG_pointer_type, DW_AT_name("char *"), DW_AT_type("char"), DW_AT_byte_size(4)
//   .dwtag DW_TAG_array_type, DW_AT_name("int [5]"), DW_AT_type("int"), DW_AT_upper_bound(4), DW_AT_byte_size(20)
//   .dwtag DW_TAG_structure_type, DW_AT_name("struct pt"), DW_AT_byte_size(8)
//   .dwtag DW_TAG_member, DW_AT_name("x"), DW_AT_type("int"), DW_AT_data_member_location(0)
//   .dwtag DW_TAG_array_type, DW_AT_name("real[][]"), DW_AT_type("real[]"), DW_AT_GRIDE_runtime_array, DW_AT_byte_size(4)
// And the program's own objects (1.14), after the functions, outside any subprogram:
//   .dwtag DW_TAG_variable, DW_AT_name("geo::depth"), DW_AT_type("int"), DW_AT_location[DW_OP_addr _ZN3geo5depthE]
// A symbol in TI's escape for a register's name, ||a4||, is that name.
void readTags(const std::string &text, std::map<std::string, std::vector<Variable> > &byLabel,
              std::map<std::string, TypeInfo> &types, std::vector<Variable> *globals) {
    std::string label;
    TypeInfo *open = nullptr;   // the struct or union whose members follow
    // the lexical blocks open inside the function, innermost last: a variable belongs to the innermost
    //   .dwtag DW_TAG_lexical_block, DW_AT_low_pc(L$sum$blk$b2), DW_AT_high_pc(L$sum$blk$e2)
    std::vector<std::pair<std::string, std::string> > blocks;
    size_t from = 0;
    while (from < text.size()) {
        size_t nl = text.find('\n', from);
        std::string line = trim(text.substr(from, nl == std::string::npos ? std::string::npos : nl - from));
        from = nl == std::string::npos ? text.size() : nl + 1;
        if (line.compare(0, 9, ".dwendtag") == 0) {
            if (!label.empty() && !blocks.empty()) { blocks.pop_back(); continue; }   // a block's end, not the function's
            label.clear(); open = nullptr; continue;
        }
        if (line.compare(0, 6, ".dwtag") != 0) continue;
        if (line.find("DW_TAG_lexical_block") != std::string::npos) {
            if (!label.empty()) blocks.push_back(std::make_pair(attribute(line, "DW_AT_low_pc("), attribute(line, "DW_AT_high_pc(")));
            continue;
        }
        const bool base = line.find("DW_TAG_base_type") != std::string::npos, ptr = line.find("DW_TAG_pointer_type") != std::string::npos,
                   arr = line.find("DW_TAG_array_type") != std::string::npos, str = line.find("DW_TAG_structure_type") != std::string::npos ||
                   line.find("DW_TAG_class_type") != std::string::npos, uni = line.find("DW_TAG_union_type") != std::string::npos;
        if (base || ptr || arr || str || uni) {
            TypeInfo t;
            t.name = attribute(line, "DW_AT_name(");
            t.element = attribute(line, "DW_AT_type(");
            t.encoding = attribute(line, "DW_AT_encoding(");
            t.size = std::atoi(attribute(line, "DW_AT_byte_size(").c_str());
            t.kind = base ? TypeInfo::Base : ptr ? TypeInfo::Pointer : str ? TypeInfo::Struct : uni ? TypeInfo::Union
                   : line.find("DW_AT_GRIDE_runtime_array") != std::string::npos ? TypeInfo::RuntimeArray : TypeInfo::Array;
            if (t.kind == TypeInfo::Array) t.count = std::atol(attribute(line, "DW_AT_upper_bound(").c_str()) + 1;
            if (t.name.empty()) continue;
            open = &(types[t.name] = t);
            if (open->kind != TypeInfo::Struct && open->kind != TypeInfo::Union) open = nullptr;
            continue;
        }
        if (line.find("DW_TAG_member") != std::string::npos) {
            if (open == nullptr) continue;
            TypeInfo::Member m;
            m.name = attribute(line, "DW_AT_name(");
            m.type = attribute(line, "DW_AT_type(");
            m.offset = std::atoi(attribute(line, "DW_AT_data_member_location(").c_str());
            if (!m.name.empty()) open->members.push_back(m);
            continue;
        }
        if (line.find("DW_TAG_subprogram") != std::string::npos) {
            label = attribute(line, "DW_AT_low_pc(");
            blocks.clear();
            if (!label.empty()) byLabel[label];
            continue;
        }
        bool param = line.find("DW_TAG_formal_parameter") != std::string::npos;
        if (!param && line.find("DW_TAG_variable") == std::string::npos) continue;
        if (label.empty() && (param || globals == nullptr)) continue;
        Variable v;
        v.name = attribute(line, "DW_AT_name(");
        v.type = attribute(line, "DW_AT_type(");
        v.param = param;
        size_t loc = line.find("DW_AT_location[");
        if (v.name.empty() || loc == std::string::npos) continue;
        size_t end = line.find(']', loc);
        std::string where = line.substr(loc + 15, end == std::string::npos ? std::string::npos : end - loc - 15);
        v.deref = where.find("DW_OP_deref") != std::string::npos;
        size_t breg = where.find("DW_OP_breg"), addr = where.find("DW_OP_addr");
        if (breg != std::string::npos) {
            const char *p = where.c_str() + breg + 10;
            char *after = nullptr;
            long reg = std::strtol(p, &after, 10);
            if (reg != 15 || after == p) continue;
            v.offset = static_cast<int>(std::strtol(after, nullptr, 10));
        } else if (addr != std::string::npos) {
            std::string s = trim(where.substr(addr + 10));
            size_t stop = s.find_first_of(", \t");
            v.symbol = stop == std::string::npos ? s : s.substr(0, stop);
            if (v.symbol.size() > 4 && v.symbol.compare(0, 2, "||") == 0 && v.symbol.compare(v.symbol.size() - 2, 2, "||") == 0)
                v.symbol = v.symbol.substr(2, v.symbol.size() - 4);
            v.global = !v.symbol.empty();
            if (!v.global) continue;
        } else continue;
        if (label.empty()) {                       // a global: at its symbol, or not at all
            if (v.global) globals->push_back(v);
            continue;
        }
        if (!blocks.empty()) { v.blockLow = blocks.back().first; v.blockHigh = blocks.back().second; }
        byLabel[label].push_back(v);
    }
    // C++ reference parameters (1.16): the tags give one as a pointer to what it refers to; the function's mangled name
    // says which parameters are references - those other than `this`, in their order. Where the counts differ (a
    // parameter with no name has no tag) nothing is changed.
    for (std::map<std::string, std::vector<Variable> >::iterator f = byLabel.begin(); f != byLabel.end(); ++f) {
        std::vector<bool> refs;
        if (!referenceParameters(f->first, refs)) continue;
        std::vector<Variable *> ps;
        for (Variable &v : f->second) if (v.param && v.name != "this") ps.push_back(&v);
        if (ps.size() != refs.size()) continue;
        for (size_t k = 0; k < ps.size(); k++) {
            if (!refs[k] || ps[k]->deref) continue;
            std::string t = ps[k]->type;
            std::map<std::string, TypeInfo>::const_iterator p = types.find(t);
            if (p != types.end() && p->second.kind == TypeInfo::Pointer && !p->second.element.empty()) t = p->second.element;
            else if (t.size() > 1 && t.back() == '*') t = trim(t.substr(0, t.size() - 1));
            else continue;
            ps[k]->type = t; ps[k]->deref = true; ps[k]->reference = true;
        }
    }
}

}  // namespace dbg
