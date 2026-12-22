// sim6747 --run: a C6000 program as TI's tools built it - a cl6x/lnk6x .out, a hex6x image, a raw binary -
// loaded into the C6747's memory and run on the machine-code CPU from its entry point, as CCS 5.5's simulator
// runs it: TI's own boot code and rts6740 execute, and what they ask of the debugger is answered here.
//   C$$IO$$   CIO: the target's runtime has put a request in _CIOBUF_ (rts trgmsg.c's writemsg) - open, close,
//             read, write, lseek, unlink, rename, getenv, time, clock - and waits for the reply in the same buffer
//   C$$EXIT   exit and abort end there: the run stops, A4 is the status
//
//   sim6747 --run FILE [ARGS...] [--bin ADDR] [--entry ADDR] [-c] [--trace FILE] [--steps N] [--max-cycles N] [-- ARGS...]
//   ARGS        the program's arguments, written into its .args (lnk6x --args=N) as CCS's loader writes them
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
#include <set>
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
// A place for a fault's line: its source line where the image has a line table, else its label (1.13).
std::string whereIn(uint32_t a) {
    if (!gImage) return std::string();
    std::string s = sourcePlace(*gImage, a);
    return s.empty() ? gImage->where(a) : s;
}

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

// The program's arguments, laid out in its .args as CCS's loader lays them (the cl6x guide's "Passing arguments to
// main", lnk6x --args=N): argc, argv[0..argc-1], a null, then the strings; argv[0] is the program's own path. Both
// rts6740's args_main and RTS6x's boot read argc and argv from __c_args__. Without --args __c_args__ is the absolute
// -1 and the boot gives main no arguments. Arguments that cannot be given are said on stderr, and the program runs
// without them: a CCS project's own memory map, linked without --args, still runs from an outlook that hands over
// the project's arguments, as it ran before sim6747 1.6.
bool placeArguments(const Image &img, Memory &mem, const std::string &path, const std::vector<std::string> &progArgs, std::string &why) {
    uint32_t at = 0;
    const bool linked = findSymbol(img, { "__c_args__", "___c_args__" }, at) && at != 0xFFFFFFFFu;
    const Section *args = nullptr;
    for (const Section &s : img.sections) if (s.name == ".args") args = &s;
    if (!linked || !args || at < args->addr || at >= args->addr + args->size) {
        if (progArgs.empty()) return true;
        why = path + " has no room for its arguments (no .args section; link it with --args=N): it runs without them";
        return false;
    }
    std::vector<std::string> all(1, path);
    all.insert(all.end(), progArgs.begin(), progArgs.end());
    const uint32_t vectorBytes = 4 + 4 * uint32_t(all.size() + 1);
    uint32_t need = vectorBytes;
    for (const std::string &s : all) need += uint32_t(s.size()) + 1;
    const uint32_t room = args->addr + args->size - at;
    if (need > room) {
        why = "the arguments need " + std::to_string(need) + " bytes and " + path + "'s .args holds " + std::to_string(room) +
              " (link it with a larger --args): it runs without them";
        mem.write32(at, 0);              // argc 0 and argv's null: the boot's "no arguments" from a .args
        mem.write32(at + 4, 0);
        return false;
    }
    mem.write32(at, uint32_t(all.size()));
    uint32_t text = at + vectorBytes;
    for (size_t i = 0; i < all.size(); i++) {
        mem.write32(at + 4 + 4 * uint32_t(i), text);
        mem.writeBytes(text, reinterpret_cast<const uint8_t *>(all[i].c_str()), all[i].size() + 1);
        text += uint32_t(all[i].size()) + 1;
    }
    mem.write32(at + 4 + 4 * uint32_t(all.size()), 0);
    return true;
}

} // namespace

const char *runUsage() {
    return "usage: sim6747 --run [options] FILE [ARGS...] [-- ARGS...]\n"
           "  runs a C6000 program as TI's tools built it (a cl6x/lnk6x .out, a hex6x image, a raw binary)\n"
           "  ARGS    the program's arguments, after FILE: argv[0] is FILE; after --, even those that look like options\n"
           "          (a program has room for them when it was linked with --args=N; without, it runs without them)\n"
           "  --map c6747|core6x  the memory map: the C6747's (the default) or CORE6x's\n"
           "  -c      on exit, a line on stderr: the cycles and packets from main, and from the entry point\n"
           "  -p      on exit, the cycles from main spent in each function, on stderr (PROFILE lines, as for .s files)\n"
           "  --main-status       the exit status is main's return (TI's boot calls exit(1) after main)\n"
           "  --bin ADDR, --entry ADDR, --count-from ADDR   a raw image's load address, the entry point, where -c counts from\n"
           "  --watch NAME[:BYTES]  the loads and stores of a symbol    --trace FILE [--trace-view=issue]  every packet\n"
           "  --steps N, --max-cycles N   stop after so many packets or cycles    --debug   the debugger's session\n";
}

int runMain(int argc, char **argv) {
    std::string path, tracePath;
    std::vector<std::string> progArgs;
    bool rest = false;
    bool profile = false;
    bool bin = false, counts = false, haveEntry = false, landedView = true, haveCountFrom = false, mainStatus = false, debug = false;
    uint32_t countFrom = 0;
    uint32_t base = 0, entry = 0;
    uint64_t steps = ~uint64_t(0), maxCycles = ~uint64_t(0);
    std::vector<std::string> watchNames;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (rest) { progArgs.push_back(a); continue; }
        if (a == "--") { rest = true; continue; }
        if (a == "-h" || a == "--help") { std::printf("%s", runUsage()); return 0; }
        if (a == "--watch" && i + 1 < argc) { watchNames.push_back(argv[++i]); continue; }
        if (a == "--bin" && i + 1 < argc) { bin = true; base = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a == "--entry" && i + 1 < argc) { haveEntry = true; entry = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a == "--trace" && i + 1 < argc) tracePath = argv[++i];
        else if (a == "--steps" && i + 1 < argc) steps = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--max-cycles" && i + 1 < argc) maxCycles = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "-c") counts = true;
        else if (a == "-p") profile = true;
        else if (a == "--main-status") mainStatus = true;
        else if (a == "--debug") { debug = true; mainStatus = true; }   // a debugger reports main's return, as gdb does
        else if (a == "--count-from" && i + 1 < argc) { haveCountFrom = true; countFrom = uint32_t(std::strtoul(argv[++i], nullptr, 16)); }
        else if (a.compare(0, 13, "--trace-view=") == 0) landedView = a.substr(13) != "issue";
        // Before the program, a word that starts with '-' and is none of these is a mistake, not the file to open
        // (1.7: "cannot open -p" for `sim6747 --run -p prog.out`; the electrical engineer's trial of cpp11 1.83).
        else if (path.empty() && a.size() > 1 && a[0] == '-') {
            std::fprintf(stderr, "sim6747: %s is not an option of --run (sim6747 --run --help lists them)\n", a.c_str());
            return 2;
        }
        else if (path.empty()) path = a;
        else progArgs.push_back(a);      // after the program, what is not sim6747's own is the program's
    }
    if (path.empty()) { std::fprintf(stderr, "%s", runUsage()); return 2; }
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
        if (s.apart && !s.bytes.empty() && !(mem.mapped(s.load) && mem.mapped(s.load + s.size - 1))) {
            std::fprintf(stderr, "sim6747: section %s is loaded at 0x%08x (%u bytes), which is not in the %s's memory\n", s.name.c_str(), s.load, s.size, Memory::mapName());
            return 1;
        }
        mem.writeBytes(s.apart ? s.load : s.addr, s.bytes.data(), s.bytes.size());
    }
    if (!placeArguments(img, mem, path, progArgs, why)) { std::fprintf(stderr, "sim6747: %s\n", why.c_str()); std::fflush(stderr); }
    Cpu6x cpu(mem);
    cpu.whereFn = whereIn;
    // the stack's bottom (1.16): a fault just under it is said as the stack overflowing
    for (const Section &s : img.sections)
        if (s.name == ".stack" && s.size != 0) { cpu.haveStack = true; cpu.stackLow = s.addr; cpu.stackSize = s.size; }
    // --watch NAME[:BYTES]: a symbol of the image, four bytes of it unless it says how many.
    for (const std::string &spec : watchNames) {
        Cpu6x::Watch w;
        const std::size_t colon = spec.rfind(':');
        w.name = colon == std::string::npos ? spec : spec.substr(0, colon);
        if (colon != std::string::npos) w.size = uint32_t(std::strtoul(spec.c_str() + colon + 1, nullptr, 0));
        std::map<std::string, uint32_t>::const_iterator s = img.symbols.find(w.name);
        if (s == img.symbols.end() || w.size == 0) { std::fprintf(stderr, "sim6747: --watch %s: no such symbol in %s\n", spec.c_str(), path.c_str()); return 1; }
        w.addr = s->second;
        cpu.watches.push_back(w);
    }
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
    cpu.watching = !haveMain;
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
            cpu.watching = true;                         // --watch counts the program's accesses, not the start-up's zeroing and copying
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
        ends.ended = [&]() -> bool { return exited; };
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
    // -p: each packet's cycles to the function its address is in - the nearest ELF function symbol at or below it -
    // from main, as -c counts; a function's entries are the packets issued at its first address.
    struct Prof { uint64_t cycles = 0, packets = 0, entries = 0; };
    std::map<uint32_t, Prof> prof;
    // A function's own name starts its row: the assembler's block labels the ELF also marks as functions (RTS6x's
    // L$name$ret19, $C$L1, .L1) stay inside the function they are in.
    std::set<uint32_t> fns;
    for (uint32_t a : img.functions) {
        std::map<uint32_t, std::string>::const_iterator n = img.symbolsAt.find(a);
        const std::string name = n == img.symbolsAt.end() ? std::string() : n->second;
        if (name.empty() || name[0] == '$' || name.compare(0, 2, "L$") == 0 || name.compare(0, 2, ".L") == 0) continue;
        fns.insert(a);
    }
    auto fnOf = [&](uint32_t pc) -> uint32_t {
        std::set<uint32_t>::const_iterator f = fns.upper_bound(pc);
        return f == fns.begin() ? 0xffffffffu : *--f;
    };
    uint64_t k = 0;
    while (k < steps && cpu.cycles() < maxCycles) {
        const uint32_t pc = cpu.pc();
        const uint64_t before = cpu.cycles();
        if (!cpu.step()) break;
        k++;
        if (profile && atMain) {
            Prof &p = prof[fnOf(pc)];
            p.cycles += cpu.cycles() - before;
            p.packets++;
            if (fns.count(pc)) p.entries++;
        }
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
    cpu.flushStores();
    for (const Cpu6x::Watch &w : cpu.watches)
        std::fprintf(stderr, "WATCH %s loads=%llu stores=%llu order=%s%s\n", w.name.c_str(), static_cast<unsigned long long>(w.loads),
                     static_cast<unsigned long long>(w.stores), w.order.c_str(), w.listed > 64 ? " ..." : "");
    if (profile) {
        std::vector<std::pair<uint32_t, Prof> > rows(prof.begin(), prof.end());
        std::sort(rows.begin(), rows.end(), [](const std::pair<uint32_t, Prof> &a, const std::pair<uint32_t, Prof> &b) {
            return a.second.cycles != b.second.cycles ? a.second.cycles > b.second.cycles : a.first < b.first;
        });
        const uint64_t total = atMain ? cpu.cycles() - mainCycle : 0;
        std::fprintf(stderr, "PROFILE %14s %6s %12s %10s  %s\n", "cycles", "%", "packets", "entries", "function");
        for (const std::pair<uint32_t, Prof> &r : rows) {
            std::map<uint32_t, std::string>::const_iterator n = img.symbolsAt.find(r.first);
            char at[16];
            std::snprintf(at, sizeof at, "0x%08x", r.first);
            std::fprintf(stderr, "PROFILE %14llu %6.2f %12llu %10llu  %s\n", static_cast<unsigned long long>(r.second.cycles),
                         total ? 100.0 * r.second.cycles / total : 0.0, static_cast<unsigned long long>(r.second.packets),
                         static_cast<unsigned long long>(r.second.entries),
                         r.first == 0xffffffffu ? "?" : n != img.symbolsAt.end() ? n->second.c_str() : at);
        }
    }
    if (counts)
        std::fprintf(stderr, "CYCLES count=%llu packets=%llu entry=%llu exit=%s status=%d\n",
                     static_cast<unsigned long long>(atMain ? cpu.cycles() - mainCycle : 0),
                     static_cast<unsigned long long>(atMain ? cpu.packets() - mainPackets : 0),
                     static_cast<unsigned long long>(cpu.cycles()), exited ? "C$$EXIT" : "none", status);
    return status & 0xff;
}

} // namespace c6x
