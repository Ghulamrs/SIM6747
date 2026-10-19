// sim6747 --serve PORT: this CPU as a target of CORE6x's debug protocol (CORE6x Documents/DEBUG-PROTOCOL.md),
// on a TCP socket at 127.0.0.1:PORT - so the board's host tool, core6x-load, is built and tested against
// sim6747 before the board exists, and later talks to core6x-sim --serve and to the board with nothing changed
// but the transport (CORE6x DESIGN.md, SIM6747 change 5).
//
//   sim6747 --serve PORT
//
// The target is a bare machine: the C6747's memory map, the CPU halted at 0 after RESET with every register
// and all memory zero. The client loads the program (WRITE_MEM, WRITE_REG PC) and answers its host I/O at the
// C$$IO$$ breakpoint itself, as core6x-load does on the board; nothing here reads an image or runs CIO. One
// client is served; when it goes, the program ends.
//
// What the protocol leaves to the target, as this one answers it:
//   SALAM       version 1, 8 breakpoints, 1024-byte payloads, baud_max 0 (no serial line), and every region
//               of the C6747's map (C6xMem.cpp), the global aliases as regions of their own
//   STEP        one trace step, as --trace takes one: Cpu6x::step()
//   breakpoints fire before the packet at their address issues (Cpu6x::beforeIssue), so not while the
//               SPLOOP buffer runs; RESUME or STEP from one issues that packet once without firing
//   READ_REG    landed values (Cpu6x::landedReg, landedCtrl) - a halted debugger's view - moving nothing
//   READ_MEM, WRITE_MEM   stores still in flight are written to memory first (Cpu6x::flushStores), as the
//               host does before it reads a CIO request; an address outside the map is error 4
//   WRITE_REG   TSCL, TSCH, DNUM and PCE1 are read-only (error 6)
//   FAULT_INFO  kind 1 (the CPU stopped: a fault, IDLE), the PC, address 0; the reason is printed on stderr
//   SET_BAUD    accepted and ignored: a socket has no baud rate

#include "C6xServe.h"
#include "C6xCpu.h"
#include "C6xMem.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
typedef SOCKET Sock;
#define closeSock closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
#define INVALID_SOCKET (-1)
#define closeSock close
#endif

namespace c6x {

namespace {

enum Cmd : uint8_t {
    SALAM = 0x00, HALT = 0x01, RESUME = 0x02, STEP = 0x03, RESET = 0x04, SET_BAUD = 0x05,
    READ_REG = 0x10, WRITE_REG = 0x11, READ_MEM = 0x20, WRITE_MEM = 0x21, SET_BP = 0x30, CLEAR_BP = 0x31,
    STATUS = 0x40, FAULT_INFO = 0x41, HALTED = 0xE0, NAK = 0xFE, ERROR_REPLY = 0xFF
};
enum Error : uint8_t { BAD_COMMAND = 1, NOT_NOW = 2, BAD_INDEX = 3, UNMAPPED = 4, TOO_LONG = 5, READ_ONLY = 6 };
enum Reason : uint8_t { BY_REQUEST = 0, BY_STEP = 1, BY_BREAKPOINT = 2, BY_FAULT = 3 };

const unsigned kMaxLen = 1024;    // the largest payload either side sends
const int kSlots = 8;             // breakpoints
const int kRegs = 65 + Cpu6x::CR_count;    // A0-A31, B0-B31, PC, the control registers

// CRC-16/CCITT-FALSE: polynomial 0x1021, from 0xFFFF, no reflection, no final XOR.
uint16_t crc16(const uint8_t *p, size_t n) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c = uint16_t(c ^ (p[i] << 8));
        for (int k = 0; k < 8; k++) c = uint16_t((c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1);
    }
    return c;
}

void put16(std::string &s, uint32_t v) { s += char(v & 0xFF); s += char((v >> 8) & 0xFF); }
void put32(std::string &s, uint32_t v) { for (int i = 0; i < 4; i++) s += char((v >> (8 * i)) & 0xFF); }
uint32_t get32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
uint16_t get16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }

// The machine the client drives: memory, CPU, breakpoints, and whether it runs.
struct Target {
    std::unique_ptr<Memory> mem;
    std::unique_ptr<Cpu6x> cpu;
    bool running = false;
    bool bpOn[kSlots] = {};
    uint32_t bpAt[kSlots] = {};
    bool skipArmed = false;        // the packet at skipPc issues once without its breakpoint firing
    uint32_t skipPc = 0;
    bool hit = false;              // a breakpoint held the CPU in the last step

    void reset() {
        cpu.reset();
        mem.reset(new Memory);
        cpu.reset(new Cpu6x(*mem));
        running = false;
        for (int i = 0; i < kSlots; i++) { bpOn[i] = false; bpAt[i] = 0; }
        skipArmed = hit = false;
        cpu->beforeIssue = [this](uint32_t pc) -> bool {
            if (skipArmed) {
                skipArmed = false;
                if (pc == skipPc) return true;
            }
            for (int i = 0; i < kSlots; i++)
                if (bpOn[i] && bpAt[i] == pc) { hit = true; return false; }
            return true;
        };
    }
    // Every byte of [addr, addr + n) in the map.
    bool mapped(uint32_t addr, size_t n) const {
        for (size_t i = 0; i < n; i++) if (!mem->mapped(addr + uint32_t(i))) return false;
        return true;
    }
    // One step from a halt: the packet at the PC issues even if a breakpoint is set there. The reason the
    // CPU then halts for: a step, a breakpoint held it, or it stopped.
    Reason step() {
        skipArmed = true;
        skipPc = cpu->pc();
        hit = false;
        bool ok = cpu->step();
        skipArmed = false;
        if (cpu->stopped()) return BY_FAULT;
        return !ok && hit ? BY_BREAKPOINT : BY_STEP;
    }
};

struct Server {
    Sock s;
    Target t;
    std::vector<uint8_t> in;       // bytes received and not yet taken as frames
    std::string out;               // bytes to send
    bool open = true;

    explicit Server(Sock sock) : s(sock) { t.reset(); }

    void frame(uint8_t seq, uint8_t cmd, const std::string &payload) {
        std::string f;
        f += char(seq);
        f += char(cmd);
        put16(f, uint32_t(payload.size()));
        f += payload;
        uint16_t c = crc16(reinterpret_cast<const uint8_t *>(f.data()), f.size());
        out += char(0xA5);
        out += f;
        put16(out, c);
    }
    void reply(uint8_t seq, uint8_t cmd, const std::string &payload = std::string()) { frame(seq, uint8_t(cmd | 0x80), payload); }
    void error(uint8_t seq, uint8_t cmd, Error code) {
        std::string p;
        p += char(cmd);
        p += char(code);
        frame(seq, ERROR_REPLY, p);
    }
    void halted(Reason why) {
        t.running = false;
        if (why == BY_FAULT) std::fprintf(stderr, "sim6747: %s\n", t.cpu->stopReason().c_str());
        std::string p;
        p += char(why);
        put32(p, t.cpu->pc());
        frame(0, HALTED, p);
    }

    void command(uint8_t seq, uint8_t cmd, const uint8_t *p, size_t n) {
        const bool halted_ = !t.running;
        switch (cmd) {
        case SALAM: {
            std::string r;
            r += char(1);
            r += char(kSlots);
            put16(r, kMaxLen);
            put32(r, 0);
            const std::vector<Memory::Region> &regions = Memory::regions();
            r += char(regions.size());
            for (const Memory::Region &g : regions) { put32(r, g.base); put32(r, g.size); }
            reply(seq, cmd, r);
            return;
        }
        case HALT:
            if (halted_) { error(seq, cmd, NOT_NOW); return; }
            reply(seq, cmd);
            halted(BY_REQUEST);
            return;
        case RESUME:
            if (!halted_) { error(seq, cmd, NOT_NOW); return; }
            reply(seq, cmd);
            t.running = true;
            t.skipArmed = true;
            t.skipPc = t.cpu->pc();
            return;
        case STEP:
            if (!halted_) { error(seq, cmd, NOT_NOW); return; }
            reply(seq, cmd);
            halted(t.step());
            return;
        case RESET:
            t.reset();
            reply(seq, cmd);
            return;
        case STATUS: {
            std::string r;
            r += char(halted_ ? 1 : 0);
            put32(r, t.cpu->pc());
            reply(seq, cmd, r);
            return;
        }
        default: break;
        }
        // Everything else is for a halted target only.
        const bool known = cmd == SET_BAUD || cmd == READ_REG || cmd == WRITE_REG || cmd == READ_MEM ||
                           cmd == WRITE_MEM || cmd == SET_BP || cmd == CLEAR_BP || cmd == FAULT_INFO;
        if (!known) { error(seq, cmd, BAD_COMMAND); return; }
        if (!halted_) { error(seq, cmd, NOT_NOW); return; }
        switch (cmd) {
        case SET_BAUD:
            if (n != 4) { error(seq, cmd, BAD_COMMAND); return; }
            reply(seq, cmd);
            return;
        case READ_REG: {
            if (n != 1) { error(seq, cmd, BAD_COMMAND); return; }
            int r = p[0];
            if (r >= kRegs) { error(seq, cmd, BAD_INDEX); return; }
            uint32_t v = r < 64 ? t.cpu->landedReg(r) : r == 64 ? t.cpu->pc() : t.cpu->landedCtrl(r - 65);
            std::string a;
            put32(a, v);
            reply(seq, cmd, a);
            return;
        }
        case WRITE_REG: {
            if (n != 5) { error(seq, cmd, BAD_COMMAND); return; }
            int r = p[0];
            uint32_t v = get32(p + 1);
            if (r >= kRegs) { error(seq, cmd, BAD_INDEX); return; }
            if (r < 64) t.cpu->setReg(r, v);
            else if (r == 64) t.cpu->setPc(v);
            else {
                int c = r - 65;
                if (c == Cpu6x::CR_TSCL || c == Cpu6x::CR_TSCH || c == Cpu6x::CR_DNUM || c == Cpu6x::CR_PCE1) {
                    error(seq, cmd, READ_ONLY);
                    return;
                }
                t.cpu->setCtrl(c, v);
            }
            reply(seq, cmd);
            return;
        }
        case READ_MEM: {
            if (n != 6) { error(seq, cmd, BAD_COMMAND); return; }
            uint32_t a = get32(p);
            unsigned k = get16(p + 4);
            if (k > kMaxLen) { error(seq, cmd, TOO_LONG); return; }
            if (!t.mapped(a, k)) { error(seq, cmd, UNMAPPED); return; }
            t.cpu->flushStores();
            std::string r;
            for (unsigned i = 0; i < k; i++) r += char(t.mem->read8(a + i));
            reply(seq, cmd, r);
            return;
        }
        case WRITE_MEM: {
            if (n < 4) { error(seq, cmd, BAD_COMMAND); return; }
            uint32_t a = get32(p);
            if (!t.mapped(a, n - 4)) { error(seq, cmd, UNMAPPED); return; }
            t.cpu->flushStores();
            t.mem->writeBytes(a, p + 4, n - 4);
            reply(seq, cmd);
            return;
        }
        case SET_BP: {
            if (n != 5) { error(seq, cmd, BAD_COMMAND); return; }
            if (p[0] >= kSlots) { error(seq, cmd, BAD_INDEX); return; }
            t.bpOn[p[0]] = true;
            t.bpAt[p[0]] = get32(p + 1);
            reply(seq, cmd);
            return;
        }
        case CLEAR_BP:
            if (n != 1) { error(seq, cmd, BAD_COMMAND); return; }
            if (p[0] >= kSlots) { error(seq, cmd, BAD_INDEX); return; }
            t.bpOn[p[0]] = false;
            reply(seq, cmd);
            return;
        case FAULT_INFO: {
            std::string r;
            r += char(t.cpu->stopped() ? 1 : 0);
            put32(r, t.cpu->pc());
            put32(r, 0);
            reply(seq, cmd, r);
            return;
        }
        default: break;
        }
    }

    // The frames in what has come in: [0xA5][seq][cmd][len:2][payload][crc:2]. A frame whose CRC fails is
    // NAKed and dropped whole; a 0xA5 that starts no frame (its length over 1024) is passed over, the next
    // one hunted for.
    void frames() {
        size_t at = 0;
        for (;;) {
            while (at < in.size() && in[at] != 0xA5) at++;
            if (in.size() - at < 5) break;
            const uint8_t *f = &in[at];
            unsigned len = get16(f + 3);
            if (len > kMaxLen) { at++; continue; }
            if (in.size() - at < 7 + size_t(len)) break;
            if (crc16(f + 1, 4 + size_t(len)) == get16(f + 5 + len)) {
                std::vector<uint8_t> payload(f + 5, f + 5 + len);
                uint8_t seq = f[1], cmd = f[2];
                at += 7 + size_t(len);
                command(seq, cmd, payload.data(), payload.size());
            } else {
                std::string p;
                p += char(f[1]);
                frame(f[1], NAK, p);
                at += 7 + size_t(len);
            }
        }
        in.erase(in.begin(), in.begin() + long(at));
    }

    // Wait up to ms for bytes; false once the client has gone.
    bool pull(int ms) {
        fd_set r;
        FD_ZERO(&r);
        FD_SET(s, &r);
        timeval tv;
        tv.tv_sec = ms / 1000;
        tv.tv_usec = (ms % 1000) * 1000;
        if (select(int(s) + 1, &r, nullptr, nullptr, &tv) <= 0) return true;
        char b[65536];
        int n = int(recv(s, b, int(sizeof b), 0));
        if (n <= 0) return false;
        in.insert(in.end(), reinterpret_cast<uint8_t *>(b), reinterpret_cast<uint8_t *>(b) + n);
        return true;
    }
    bool push() {
        size_t at = 0;
        while (at < out.size()) {
            int n = int(send(s, out.data() + at, int(out.size() - at), 0));
            if (n <= 0) return false;
            at += size_t(n);
        }
        out.clear();
        return true;
    }

    void run() {
        while (open) {
            // Halted: sleep on the socket. Running: a batch of steps, then a look at it.
            if (!pull(t.running ? 0 : 200)) break;
            frames();
            if (!push()) break;
            for (int k = 0; t.running && k < 20000; k++) {
                bool ok = t.cpu->step();
                t.skipArmed = false;
                if (t.cpu->stopped()) halted(BY_FAULT);
                else if (!ok && t.hit) { t.hit = false; halted(BY_BREAKPOINT); }
            }
            if (!out.empty() && !push()) break;
        }
    }
};

} // namespace

int serveMain(int argc, char **argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: sim6747 --serve PORT\n"); return 2; }
    int port = std::atoi(argv[1]);
    if (port <= 0 || port > 65535) { std::fprintf(stderr, "sim6747: --serve wants a port, 1 to 65535\n"); return 2; }
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { std::fprintf(stderr, "sim6747: no sockets\n"); return 1; }
#endif
    Sock ls = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&yes), sizeof yes);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (ls == INVALID_SOCKET || bind(ls, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || listen(ls, 1) != 0) {
        std::fprintf(stderr, "sim6747: cannot listen on 127.0.0.1:%d\n", port);
        return 1;
    }
    std::fprintf(stderr, "sim6747: serving on 127.0.0.1:%d\n", port);
    std::fflush(stderr);
    Sock s = accept(ls, nullptr, nullptr);
    closeSock(ls);
    if (s == INVALID_SOCKET) { std::fprintf(stderr, "sim6747: accept failed\n"); return 1; }
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&yes), sizeof yes);
    {
        Server server(s);
        server.run();
    }
    closeSock(s);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}

} // namespace c6x
