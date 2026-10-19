// sim6747 --run: a C6000 program as TI's tools built it - a cl6x/lnk6x .out, a hex6x image, a raw binary -
// loaded into the C6747's memory and run on the machine-code CPU from its entry point, as CCS 5.5's simulator
// runs it: TI's own boot code and rts6740 execute, and what they ask of the debugger is answered here.
//   C$$IO$$   CIO: the target's runtime has put a request in _CIOBUF_ (rts trgmsg.c's writemsg) - open, close,
//             read, write, lseek, unlink, rename, getenv, time, clock - and waits for the reply in the same buffer
//   C$$EXIT   exit and abort end there: the run stops, A4 is the status
//
//   sim6747 --run FILE [--bin ADDR] [--entry ADDR] [-c] [--trace FILE] [--steps N] [--max-cycles N]
//   -c          on exit, a line on stderr: the CPU cycles and packets from main (or --count-from ADDR), as TI's
//               simulator counts once its load has run to main, and the cycles from the entry point
//   --trace F   after every execute packet, the PC, A0-B31, the control registers and the cycle count - the
//               lines oracle/remote/trace.js writes from TI's simulator, so the two can be held line by line;
//               registers as a halted debugger shows them (results in flight landed), or with
//   --trace-view=issue  as the register file holds them at the end of the step

#include "C6xHost.h"
#include "DebugC6x.h"
#include "C6xCpu.h"
#include "C6xHostIo.h"
#include "C6xImage.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace c6x {

namespace {

const Image *gImage = nullptr;
std::string whereIn(uint32_t a) { return gImage ? gImage->where(a) : std::string(); }

// Host I/O over this CPU: its memory a byte at a time, its stores flushed, its cycles as the clock.
struct CpuMemory : HostMemory {
    Cpu6x &cpu;
    Memory &m;
    explicit CpuMemory(Cpu6x &c) : cpu(c), m(c.memory()) {}
    void flush() override { cpu.flushStores(); }
    void read(uint32_t addr, uint8_t *p, size_t n) override { for (size_t i = 0; i < n; i++) p[i] = m.read8(addr + uint32_t(i)); }
    void write(uint32_t addr, const uint8_t *p, size_t n) override { for (size_t i = 0; i < n; i++) m.write8(addr + uint32_t(i), p[i]); }
    uint32_t clock() override { return uint32_t(cpu.cycles()); }
};

bool findSymbol(const Image &img, std::initializer_list<const char *> names, uint32_t &a) {
    for (const char *n : names) {
        std::map<std::string, uint32_t>::const_iterator i = img.symbols.find(n);
        if (i != img.symbols.end()) { a = i->second; return true; }
    }
    return false;
}

void traceHeader(FILE *t) {
    std::fprintf(t, "# REGS PC");
    for (int r = 0; r < 64; r++) std::fprintf(t, " %s", regName(r).c_str());
    for (int c = 0; c < Cpu6x::CR_count; c++) std::fprintf(t, " %s", Cpu6x::ctrlName(c));
    std::fprintf(t, " CYC\n");
}
// landed: registers as a halted debugger shows them, results in flight landed (what trace.js reads from TI's
// simulator); otherwise as they stand in the register file at the end of the step.
void traceLine(FILE *t, uint64_t k, const Cpu6x &cpu, bool landed) {
    std::fprintf(t, "S %llu %08x", static_cast<unsigned long long>(k), cpu.pc());
    for (int r = 0; r < 64; r++) std::fprintf(t, " %08x", landed ? cpu.landedReg(r) : cpu.reg(r));
    for (int c = 0; c < Cpu6x::CR_count; c++) std::fprintf(t, " %08x", landed ? cpu.landedCtrl(c) : cpu.ctrl(c));
    std::fprintf(t, " %llu\n", static_cast<unsigned long long>(cpu.cycles()));
}

} // namespace

int runMain(int argc, char **argv) {
    std::string path, tracePath;
    bool bin = false, counts = false, haveEntry = false, landedView = true, haveCountFrom = false, mainStatus = false, debug = false;
    uint32_t countFrom = 0;
    uint32_t base = 0, entry = 0;
    uint64_t steps = ~uint64_t(0), maxCycles = ~uint64_t(0);
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--bin" && i + 1 < argc) { bin = true; base = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a == "--entry" && i + 1 < argc) { haveEntry = true; entry = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a == "--trace" && i + 1 < argc) tracePath = argv[++i];
        else if (a == "--steps" && i + 1 < argc) steps = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--max-cycles" && i + 1 < argc) maxCycles = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "-c") counts = true;
        else if (a == "--main-status") mainStatus = true;
        else if (a == "--debug") { debug = true; mainStatus = true; }   // a debugger reports main's return, as gdb does
        else if (a == "--count-from" && i + 1 < argc) { haveCountFrom = true; countFrom = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a.compare(0, 13, "--trace-view=") == 0) landedView = a.substr(13) != "issue";
        else path = a;
    }
    if (path.empty()) { std::fprintf(stderr, "usage: sim6747 --run FILE [--map c6747|core6x] [--bin ADDR] [--entry ADDR] [-c] [--main-status] [--count-from ADDR] [--trace FILE] [--trace-view=issue] [--steps N] [--max-cycles N] [--debug]\n"); return 2; }
    Image img;
    std::string why;
    if (!loadImage(path, img, why, bin, base)) { std::fprintf(stderr, "sim6747: %s\n", why.c_str()); return 1; }
    gImage = &img;
    Memory mem;
    for (const Section &s : img.sections) {
        if (!mem.mapped(s.addr) || (s.size && !mem.mapped(s.addr + s.size - 1))) {
            std::fprintf(stderr, "sim6747: section %s at 0x%08x (%u bytes) is not in the %s's memory\n", s.name.c_str(), s.addr, s.size, Memory::mapName());
            return 1;
        }
        mem.writeBytes(s.addr, s.bytes.data(), s.bytes.size());
    }
    Cpu6x cpu(mem);
    cpu.whereFn = whereIn;
    if (!haveEntry) {
        if (!img.hasEntry) { std::fprintf(stderr, "sim6747: %s has no entry point: give one with --entry ADDR\n", path.c_str()); return 1; }
        entry = img.entry;
    }
    cpu.setPc(entry);

    CpuMemory hostMemory(cpu);
    Host host(hostMemory);
    host.folder = folderOf(path);
    uint32_t cioAt = 0, exitAt = 0;
    bool haveCio = findSymbol(img, { "C$$IO$$" }, cioAt);
    bool haveExit = findSymbol(img, { "C$$EXIT" }, exitAt);
    findSymbol(img, { "_CIOBUF_", "__CIOBUF_" }, host.cioBuf);
    bool exited = false;
    // TI's simulator counts from main: its loadProgram runs the boot to main before the clock is reset.
    uint32_t mainAt = 0;
    bool haveMain = haveCountFrom ? true : findSymbol(img, { "main", "_main" }, mainAt);
    if (haveCountFrom) mainAt = countFrom;
    bool atMain = false;
    uint64_t mainCycle = 0, mainPackets = 0;
    // --main-status: TI's boot calls exit(1) whatever main returned, and exit's cleanup calls reuse A4 before
    // C$$EXIT; so the status is main's A4 where it returns, else exit's argument where it is entered.
    uint32_t mainReturn = 0, mainFn = 0, exitFn = 0;
    bool haveMainFn = findSymbol(img, { "main", "_main" }, mainFn), inMain = false, mainReturned = false;
    bool haveExitFn = findSymbol(img, { "exit", "_exit" }, exitFn), exitCalled = false;
    int mainValue = 0, exitValue = 0;
    cpu.beforeIssue = [&](uint32_t pc) -> bool {
        if (haveMain && !atMain && pc == mainAt) {
            atMain = true; mainCycle = cpu.cycles(); mainPackets = cpu.packets();
        }
        if (mainStatus && !inMain && haveMainFn && pc == mainFn) { inMain = true; mainReturn = cpu.landedReg(32 + 3); }
        else if (mainStatus && inMain && !mainReturned && pc == mainReturn) {
            mainReturned = true; mainValue = int(cpu.landedReg(4));
        }
        if (mainStatus && haveExitFn && !exitCalled && pc == exitFn) { exitCalled = true; exitValue = int(cpu.landedReg(4)); }
        if (haveExit && pc == exitAt) { exited = true; return false; }
        if (haveCio && pc == cioAt && host.cioBuf) host.serve();
        return true;
    };

    // --debug: the session of Debug.h over this CPU, the status as below (main's with --main-status).
    if (debug) {
        DebugEnds ends;
        ends.ended = [&]() -> bool { return exited || cpu.stopped(); };
        ends.status = [&]() -> int {
            if (exited) return mainReturned ? mainValue : exitCalled ? exitValue : int(cpu.reg(4));
            return cpu.stopped() ? 70 : 0;
        };
        int st = debugRun(cpu, img, path, ends);
        std::fflush(stdout);
        if (cpu.stopped()) std::fprintf(stderr, "sim6747: %s\n", cpu.stopReason().c_str());
        return st & 0xff;
    }

    FILE *trace = nullptr;
    if (!tracePath.empty()) {
        trace = std::fopen(tracePath.c_str(), "w");
        if (!trace) { std::fprintf(stderr, "sim6747: cannot write %s\n", tracePath.c_str()); return 1; }
        traceHeader(trace);
        std::fprintf(trace, "# EXIT %08x\n", haveExit ? exitAt : 0xffffffffu);
        traceLine(trace, 0, cpu, landedView);
    }
    uint64_t k = 0;
    while (k < steps && cpu.cycles() < maxCycles) {
        if (!cpu.step()) break;
        k++;
        if (trace) traceLine(trace, k, cpu, landedView);
    }
    std::fflush(stdout);
    if (trace) { std::fprintf(trace, "# END steps=%llu\n", static_cast<unsigned long long>(k)); std::fclose(trace); }
    int status = 0;
    if (exited) status = mainReturned ? mainValue : exitCalled ? exitValue : int(cpu.reg(4));
    else if (cpu.stopped()) { std::fprintf(stderr, "sim6747: %s\n", cpu.stopReason().c_str()); status = 70; }
    else if (k >= steps || cpu.cycles() >= maxCycles) { std::fprintf(stderr, "sim6747: stopped after %llu steps, %llu cycles, at 0x%08x (%s)\n",
        static_cast<unsigned long long>(k), static_cast<unsigned long long>(cpu.cycles()), cpu.pc(), img.where(cpu.pc()).c_str()); status = 71; }
    // count: from main, as cycle.CPU reads after TI's loadProgram; entry: from the entry point, the boot included
    if (counts)
        std::fprintf(stderr, "CYCLES count=%llu packets=%llu entry=%llu exit=%s status=%d\n",
                     static_cast<unsigned long long>(atMain ? cpu.cycles() - mainCycle : 0),
                     static_cast<unsigned long long>(atMain ? cpu.packets() - mainPackets : 0),
                     static_cast<unsigned long long>(cpu.cycles()), exited ? "C$$EXIT" : "none", status);
    return status & 0xff;
}

} // namespace c6x
