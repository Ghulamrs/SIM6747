#!/usr/bin/env python3
"""c6x-serve.py SIM6747 - sim6747 --serve PORT over CORE6x's debug protocol (Documents/DEBUG-PROTOCOL.md), as
core6x-load drives it: SALAM, the protocol's errors and a NAKed frame, then TI's cl6x-g.out (tests/debug)
loaded with RESET, WRITE_MEM and WRITE_REG PC, and
  - run to C$$EXIT by breakpoints: A4 is the status `sim6747 --run` gives;
  - main's own return value by the breakpoints --main-status uses (main, then main's return address), the
    RESUME from main's breakpoint issuing that packet once without firing it again;
  - stepped by STEP from the entry to C$$EXIT (231 steps), all 94 registers read after each: every line equals
    `sim6747 --run --trace` (the landed view) but for the cycle count, which the protocol does not carry; the
    packet at C$$EXIT is not stepped, as --run never issues it.
"""
import os, socket, struct, subprocess, sys, tempfile, time

SIM = sys.argv[1] if len(sys.argv) > 1 else './sim6747.exe'
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'debug', 'cl6x-g.out')


def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


class Target:
    def __init__(self, port):
        for i in range(300):
            try:
                self.s = socket.create_connection(('127.0.0.1', port))
                break
            except OSError:
                time.sleep(0.1)
        else:
            raise SystemExit('c6x-serve: no server on port %d' % port)
        self.buf, self.seq, self.events, self.naks = b'', 0, [], 0

    def send(self, cmd, payload=b'', corrupt=False):
        body = bytes([self.seq, cmd]) + struct.pack('<H', len(payload)) + payload
        self.s.sendall(b'\xa5' + body + struct.pack('<H', crc16(body) ^ (1 if corrupt else 0)))

    def read(self):
        while True:
            i = self.buf.find(b'\xa5')
            if i >= 0 and len(self.buf) >= i + 5:
                n = struct.unpack_from('<H', self.buf, i + 3)[0]
                if len(self.buf) >= i + 7 + n:
                    f = self.buf[i:i + 7 + n]
                    self.buf = self.buf[i + 7 + n:]
                    if crc16(f[1:5 + n]) == struct.unpack_from('<H', f, 5 + n)[0]:
                        return f[1], f[2], f[5:5 + n]
                    continue
            d = self.s.recv(65536)
            if not d:
                raise EOFError('the server has gone')
            self.buf += d

    def cmd(self, cmd, payload=b'', corrupt=False):
        self.seq = self.seq % 255 + 1
        self.send(cmd, payload, corrupt)
        while True:
            seq, c, p = self.read()
            if c == 0xE0 and seq == 0:
                self.events.append((p[0], struct.unpack_from('<I', p, 1)[0]))
            elif c == 0xFE:
                self.naks += 1
                self.send(cmd, payload)
            elif c == 0xFF:
                return ('error', p[1])
            else:
                assert seq == self.seq and c == cmd | 0x80, (seq, c)
                return p

    def halted(self):
        while not self.events:
            seq, c, p = self.read()
            if c == 0xE0:
                self.events.append((p[0], struct.unpack_from('<I', p, 1)[0]))
        return self.events.pop(0)

    def reg(self, i):
        return struct.unpack('<I', self.cmd(0x10, bytes([i])))[0]


def image(path):
    d = open(path, 'rb').read()
    entry, shoff = struct.unpack_from('<I', d, 24)[0], struct.unpack_from('<I', d, 32)[0]
    shentsize, shnum = struct.unpack_from('<HH', d, 46)
    sh = [struct.unpack_from('<IIIIIIIIII', d, shoff + i * shentsize) for i in range(shnum)]
    sections, symbols = [], {}
    for name, typ, flags, addr, off, size, link, info, align, entsize in sh:
        if typ == 2:
            strs = sh[link][4]
            for k in range(size // 16):
                nm, val = struct.unpack_from('<II', d, off + 16 * k)
                symbols[d[strs + nm:d.index(b'\0', strs + nm)].decode()] = val
        if flags & 2 and size and typ != 8:
            sections.append((addr, d[off:off + size]))
    return entry, sections, symbols


def load(t, entry, sections):
    t.cmd(0x04)
    for a, data in sections:
        for i in range(0, len(data), 1020):
            t.cmd(0x21, struct.pack('<I', a + i) + data[i:i + 1020])
    t.cmd(0x11, bytes([64]) + struct.pack('<I', entry))


def main():
    port = 20000 + os.getpid() % 20000
    srv = subprocess.Popen([SIM, '--serve', str(port)], stderr=subprocess.DEVNULL)
    bad = []

    def check(what, ok):
        if not ok:
            bad.append(what)
    try:
        t = Target(port)
        s = t.cmd(0x00)
        check('SALAM', s[0] == 1 and s[1] == 8 and struct.unpack_from('<H', s, 2)[0] == 1024 and s[8] == 16)
        check('unknown command', t.cmd(0x77) == ('error', 1))
        check('HALT while halted', t.cmd(0x01) == ('error', 2))
        check('register 94', t.cmd(0x10, bytes([94])) == ('error', 3))
        check('unmapped READ_MEM', t.cmd(0x20, struct.pack('<IH', 0x01000000, 4)) == ('error', 4))
        check('READ_MEM of 1025', t.cmd(0x20, struct.pack('<IH', 0xC0000000, 1025)) == ('error', 5))
        check('WRITE_REG TSCL', t.cmd(0x11, bytes([65 + 9]) + struct.pack('<I', 1)) == ('error', 6))
        t.cmd(0x21, struct.pack('<I', 0x11800010) + b'\xab', corrupt=True)
        check('NAK and resend', t.naks == 1 and t.cmd(0x20, struct.pack('<IH', 0x00800010, 1)) == b'\xab')

        entry, sections, sym = image(OUT)
        want = subprocess.run([SIM, '--run', OUT], capture_output=True).returncode
        want_main = subprocess.run([SIM, '--run', OUT, '--main-status'], capture_output=True).returncode
        # to C$$EXIT
        load(t, entry, sections)
        t.cmd(0x30, bytes([0]) + struct.pack('<I', sym['C$$EXIT']))
        t.cmd(0x02)
        why, pc = t.halted()
        check('run to C$$EXIT: status %d' % want, why == 2 and pc == sym['C$$EXIT'] and t.reg(4) & 0xFF == want)
        # main's return value, by the breakpoints at main and at its return address
        load(t, entry, sections)
        t.cmd(0x30, bytes([0]) + struct.pack('<I', sym['main']))
        t.cmd(0x02)
        why, pc = t.halted()
        back = t.reg(32 + 3)
        t.cmd(0x30, bytes([1]) + struct.pack('<I', back))
        t.cmd(0x02)                                  # main's breakpoint stays: RESUME leaves it without firing
        why, pc = t.halted()
        check('main returns %d' % want_main, why == 2 and pc == back and t.reg(4) & 0xFF == want_main)
        # STEP, every register after every step, against --trace
        with tempfile.TemporaryDirectory() as d:
            ref = os.path.join(d, 'ref.trace')
            subprocess.run([SIM, '--run', OUT, '--trace', ref], capture_output=True)
            lines = [l.split()[:-1] for l in open(ref) if l.startswith('S ')]
        load(t, entry, sections)
        got = []
        k, pc = 0, entry
        while True:
            got.append(['S', str(k), '%08x' % t.reg(64)] + ['%08x' % t.reg(i) for i in list(range(64)) + list(range(65, 94))])
            if pc == sym['C$$EXIT'] or k > 100000:
                break
            t.cmd(0x03)
            why, pc = t.halted()
            k += 1
            if why != 1:
                break
        first = next((k for k in range(min(len(got), len(lines))) if got[k] != lines[k]), None)
        check('STEP trace = --trace, %d steps%s' % (len(lines) - 1, '' if first is None else ', first difference at %d' % first),
              first is None and len(got) == len(lines) > 100)
    finally:
        try:
            t.s.close()
        except Exception:
            pass
        srv.wait(timeout=30)
    if bad:
        print('c6x-serve: FAILED - ' + '; '.join(bad))
        return 1
    print('c6x-serve: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
