// Host I/O at C$$IO$$ (C6xHostIo.h): the requests rts6740 and rts6x make, answered as CCS 5.5's simulator
// answers them - on the host's own files and streams - over whatever target memory the caller gives.

#include "C6xHostIo.h"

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

enum Cio : uint8_t {
    DTOPEN = 0xF0, DTCLOSE = 0xF1, DTREAD = 0xF2, DTWRITE = 0xF3, DTLSEEK = 0xF4, DTUNLINK = 0xF5,
    DTGETENV = 0xF6, DTRENAME = 0xF7, DTGETTIME = 0xF8, DTGETCLK = 0xF9, DTSYNC = 0xFF
};

// A host file by its own descriptor, as TI's host keeps one. On Windows CCS 5.5's host translates a file
// opened without O_BINARY as the Microsoft C runtime's text mode does (measured, see openFile); its Linux
// host translates nothing. Each build of sim6747 answers as TI's host on that system does.
#ifdef _WIN32
int openFile(const char *path, unsigned flags) {
    // A text file is the C runtime's _O_TEXT: LF written as CR LF, CR LF read as LF, a read ending at ^Z.
    int o = ((flags & 3) == 0 ? _O_RDONLY : (flags & 3) == 1 ? _O_WRONLY : _O_RDWR) | ((flags & 0x8000) ? _O_BINARY : _O_TEXT);
    if (flags & 8) o |= _O_APPEND;
    if (flags & 0x200) o |= _O_CREAT;
    if (flags & 0x400) o |= _O_TRUNC;
    return _open(path, o, _S_IREAD | _S_IWRITE);
}
int readFile(int h, char *b, unsigned n) { return _read(h, b, n); }
int writeFile(int h, const char *b, unsigned n) { return _write(h, b, n); }
long seekFile(int h, long off, int origin) { return _lseek(h, off, origin); }
int closeFile(int h) { return _close(h); }
#else
int openFile(const char *path, unsigned flags) {
    int o = (flags & 3) == 0 ? O_RDONLY : (flags & 3) == 1 ? O_WRONLY : O_RDWR;
    if (flags & 8) o |= O_APPEND;
    if (flags & 0x200) o |= O_CREAT;
    if (flags & 0x400) o |= O_TRUNC;
    return ::open(path, o, 0666);
}
int readFile(int h, char *b, unsigned n) { return int(::read(h, b, n)); }
int writeFile(int h, const char *b, unsigned n) { return int(::write(h, b, n)); }
long seekFile(int h, long off, int origin) { return long(::lseek(h, off, origin)); }
int closeFile(int h) { return ::close(h); }
#endif

// A path from the root, as CCS 5.5's Windows host reads it (measured): "/x" is x in the program's folder, so
// /tmp/x needs a tmp folder there and /dev/null opens nothing; "\\x", "C:/x" and a relative path are as written.
// Its Linux host takes every path as written, and so do the Linux and macOS builds.
#ifdef _WIN32
std::string hostPath(const std::string &path, const std::string &folder) {
    if (path.size() < 2 || path[0] != '/' || path[1] == '/') return path;
    return (folder.empty() ? std::string(".") : folder) + path;
}
#else
std::string hostPath(const std::string &path, const std::string &) { return path; }
#endif

uint16_t ld16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t ld32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
void st16(uint8_t *p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
void st32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

// stdin, stdout and stderr are the host's own streams; any other descriptor a file it opened, or -1.
FILE *streamOf(int fd) { return fd == 0 ? stdin : fd == 1 ? stdout : fd == 2 ? stderr : nullptr; }

} // namespace

// The folder of the image the host runs: what a path from the root is taken under on Windows.
std::string folderOf(const std::string &image) {
    std::string::size_type k = image.find_last_of("/\\");
    return k == std::string::npos ? std::string() : image.substr(0, k);
}

int Host::fileOf(int fd) {
    std::map<int, int>::iterator i = files.find(fd);
    return i == files.end() ? -1 : i->second;
}

// One request: [length:4][command:1][parameters:8][data], answered as [length:4][parameters:8][data].
void Host::serve() {
    mem.flush();
    uint8_t head[13];
    mem.read(cioBuf, head, sizeof head);
    uint32_t len = ld32(head);
    uint8_t cmd = head[4];
    uint8_t parm[8];
    for (int i = 0; i < 8; i++) parm[i] = head[5 + i];
    std::string data(std::min<uint32_t>(len, 1u << 20), '\0');
    if (!data.empty()) mem.read(cioBuf + 13, reinterpret_cast<uint8_t *>(&data[0]), data.size());
    uint8_t out[8] = {};
    std::string reply;
    switch (cmd) {
    case DTOPEN: {
        // As CCS 5.5's simulator answers (measured): the file is kept under the descriptor the target
        // names at parameter 0, every later request uses that one, and the answer is the host's own
        // lowest free slot from 3, or -1 in 32 bits for a refusal.
        std::string path(data.c_str());
        int fd = int16_t(ld16(parm));
        unsigned flags = ld16(parm + 2);
        int answer = -1;
        if (path == "stdout") answer = 1; else if (path == "stderr") answer = 2; else if (path == "stdin") answer = 0;
        else {
            // rts file.h: O_RDONLY 0, O_WRONLY 1, O_RDWR 2, O_APPEND 8, O_CREAT 0x200, O_TRUNC 0x400, O_BINARY 0x8000
            int h = openFile(hostPath(path, folder).c_str(), flags);
            if (h >= 0) {
                std::map<int, int>::iterator old = files.find(fd);
                if (old != files.end()) closeFile(old->second);
                files[fd] = h;
                answer = 3;
                while (slots.count(answer)) answer++;
                slots[answer] = fd;
                slotOf[fd] = answer;
            }
        }
        st32(out, uint32_t(answer));
        break;
    }
    case DTCLOSE: {
        int fd = int16_t(ld16(parm));
        int r = 0;
        if (fd > 2) {
            int h = fileOf(fd);
            r = h >= 0 ? closeFile(h) : -1;
            files.erase(fd);
            std::map<int, int>::iterator s = slotOf.find(fd);
            if (s != slotOf.end()) { slots.erase(s->second); slotOf.erase(s); }
        }
        st32(out, uint32_t(r));
        break;
    }
    case DTWRITE: {
        int fd = int16_t(ld16(parm));
        unsigned count = ld16(parm + 2);
        unsigned n = unsigned(std::min<size_t>(count, data.size()));
        int w = -1;
        if (FILE *f = streamOf(fd)) { w = int(std::fwrite(data.data(), 1, n, f)); std::fflush(f); }
        else if (fileOf(fd) >= 0) w = writeFile(fileOf(fd), data.data(), n);
        st16(out, w < 0 ? 0xffffu : uint32_t(w));
        break;
    }
    case DTREAD: {
        int fd = int16_t(ld16(parm));
        unsigned count = ld16(parm + 2);
        FILE *f = streamOf(fd);
        std::string buf;
        int r = 0;
        if (f == stdin) {
            // A line at a time, as a terminal gives it: a conversation on stdin (Shalimar's debugger
            // session) sends one line and waits for the answer, so a read must not wait for count bytes.
            int c;
            while (buf.size() < count && (c = std::getc(f)) != EOF) {
                buf.push_back(char(c));
                if (c == '\n') break;
            }
        } else if (f) {
            r = 0;                          // stdout and stderr give nothing back, as they did
        } else if (fileOf(fd) < 0) {
            r = -1;
        } else {
            buf.assign(count + 1, '\0');
            r = readFile(fileOf(fd), &buf[0], count);
            buf.resize(r > 0 ? size_t(r) : 0);
        }
        reply = buf;
        st16(out, r < 0 ? 0xffffu : uint32_t(buf.size()));
        break;
    }
    case DTLSEEK: {
        int fd = int16_t(ld16(parm));
        int32_t off = int32_t(ld32(parm + 2));
        int origin = int16_t(ld16(parm + 6));
        int whence = origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END;
        long r = -1;
        if (FILE *f = streamOf(fd)) { if (std::fseek(f, off, whence) == 0) r = std::ftell(f); }
        else if (fileOf(fd) >= 0) r = seekFile(fileOf(fd), off, whence);
        st32(out, uint32_t(r));
        break;
    }
    case DTUNLINK: st16(out, uint32_t(std::remove(hostPath(data.c_str(), folder).c_str()))); break;
    case DTRENAME: {
        std::string from(data.c_str()), to(data.size() > from.size() + 1 ? data.c_str() + from.size() + 1 : "");
        st16(out, uint32_t(std::rename(hostPath(from, folder).c_str(), hostPath(to, folder).c_str())));
        break;
    }
    case DTGETENV: { const char *v = std::getenv(data.c_str()); reply = v ? std::string(v) + '\0' : std::string(1, '\0'); break; }
    case DTGETTIME: st32(out, uint32_t(std::time(nullptr))); break;
    case DTGETCLK: st32(out, mem.clock()); break;
    default: break;
    }
    std::string answer(12, '\0');
    st32(reinterpret_cast<uint8_t *>(&answer[0]), uint32_t(reply.size()));
    for (int i = 0; i < 8; i++) answer[4 + size_t(i)] = char(out[i]);
    answer += reply;
    mem.write(cioBuf, reinterpret_cast<const uint8_t *>(answer.data()), answer.size());
}

} // namespace c6x
