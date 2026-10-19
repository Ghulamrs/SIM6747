#pragma once

// Host I/O: what a C6000 program's runtime asks of its debugger at C$$IO$$, answered over the target's memory.
// The runtime (rts trgmsg.c's writemsg) puts a request in _CIOBUF_ - [length:4][command:1][parameters:8][data] -
// and waits; the host reads it, does it on the host's own files and streams, and puts the answer back in the
// same buffer as [length:4][parameters:8][data]. sim6747 --run answers it over its own CPU (C6xHost.cpp); a
// program that drives another target - core6x-load over the debug protocol - answers it over that target's
// memory, through the same Host, by giving it its own HostMemory.

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace c6x {

// The target as host I/O needs it: its memory, read and written in runs of bytes, and its clock.
class HostMemory {
public:
    virtual ~HostMemory() {}
    // Stores the CPU still has in flight reach memory, before the request is read (a halted debugger's view).
    virtual void flush() = 0;
    virtual void read(uint32_t addr, uint8_t *p, size_t n) = 0;
    virtual void write(uint32_t addr, const uint8_t *p, size_t n) = 0;
    // DTGETCLK's answer: the CPU's cycle count, or 0 where the target cannot tell it.
    virtual uint32_t clock() = 0;
};

// The host side of CIO: one request served each time serve() is called, the host's files kept between them.
class Host {
public:
    explicit Host(HostMemory &m) : mem(m) {}
    std::string folder;                // the program's folder: where a path from the root goes on Windows
    uint32_t cioBuf = 0;               // _CIOBUF_
    void serve();

private:
    HostMemory &mem;
    std::map<int, int> files;          // the host's file descriptor, by the target's
    std::map<int, int> slots, slotOf;  // the host's own slot numbers, which open answers, and back
    int fileOf(int fd);
};

// The folder of the image the host runs: what a path from the root is taken under on Windows.
std::string folderOf(const std::string &image);

} // namespace c6x
