#pragma once

// What a timer-driven interrupt needs of the C6747 beyond its core: Timer64P0 (SPRUFM5) at 0x01C20000 and the DSP
// interrupt controller (SPRUFK5 chapter on the INTC) at 0x01800000, as memory-mapped registers. A load or a store of
// a word at one of their addresses reaches read() or write() here in place of memory; clock() is one CPU cycle, and
// what it returns are the CPU interrupts - bits 4 to 15, as in IFR - the cycle raised.
//
// The timer's clock is the CPU's cycle. On the part it is the PLL's auxiliary clock, a fixed fraction of the CPU's:
// a period here is counted in cycles, and a program that wants seconds scales by what its board divides by.
//
// Modelled: the dual 32-bit unchained mode (TGCR.TIMMODE 1), TIM12 against PRD12 raising TINT12 and TIM34 behind its
// prescaler (PSC34 up to TDDR34) against PRD34 raising TINT34; the 64-bit general purpose mode (TIMMODE 0),
// TIM34:TIM12 against PRD34:PRD12 raising TINT12; one-shot, continuous and continuous with reload (REL12, REL34);
// INTCTLSTAT's period enables and status. Not modelled, and said once on stderr: the watchdog and chained modes,
// capture, external clocks. The controller: EVTFLAG, EVTSET, EVTCLR, EVTMASK, MEVTFLAG, the event combiner into
// events 0 to 3, INTMUX1 to 3. Timer64P0's events are 4 (TINT12) and 64 (TINT34); INTMUX's reset values route
// event 4 to CPU interrupt 4.

#include <cstdint>
#include <cstdio>

class C6747Devices {
public:
    static const uint32_t IntcBase = 0x01800000u, IntcSize = 0x200u;
    static const uint32_t Timer0Base = 0x01C20000u, TimerSize = 0x80u;
    static const int EventTint12 = 4, EventTint34 = 64;

    static bool owns(uint32_t a) {
        return (a >= IntcBase && a < IntcBase + IntcSize) || (a >= Timer0Base && a < Timer0Base + TimerSize);
    }
    // True once a program has touched a device: until then nothing here costs a cycle anything.
    bool used() const { return used_; }
    // True while a clock can still raise something: a timer counting towards a period.
    bool counting() const { return running12() || running34(); }

    uint32_t read(uint32_t a) {
        used_ = true;
        return peek(a);
    }

    // What a read gives, without the read (sim6747 1.16): no register here changes when it is read, but a program's read
    // marks the devices in use (from then on each cycle clocks them); a debugger's look leaves that as it was.
    uint32_t peek(uint32_t a) const {
        if (a >= Timer0Base) {
            switch (a - Timer0Base) {
            case 0x00: return 0x44720211u;                 // REVID
            case 0x04: return emumgt_;
            case 0x10: return tim12_;
            case 0x14: return tim34_;
            case 0x18: return prd12_;
            case 0x1C: return prd34_;
            case 0x20: return tcr_;
            case 0x24: return tgcr_;
            case 0x28: return wdtcr_;
            case 0x34: return rel12_;
            case 0x38: return rel34_;
            case 0x44: return intctl_;
            default:   return 0;
            }
        }
        const uint32_t o = a - IntcBase;
        if (o < 0x10) return evtFlag_[o / 4];
        if (o >= 0x80 && o < 0x90) return evtMask_[(o - 0x80) / 4];
        if (o >= 0xA0 && o < 0xB0) { const uint32_t g = (o - 0xA0) / 4; return evtFlag_[g] & ~evtMask_[g]; }
        if (o >= 0x104 && o <= 0x10C) return intMux_[(o - 0x104) / 4];
        return 0;
    }

    // Returns the CPU interrupts the store raised at once (EVTSET), as clock() does.
    uint32_t write(uint32_t a, uint32_t v) {
        used_ = true;
        raised_ = 0;
        if (a >= Timer0Base) {
            switch (a - Timer0Base) {
            case 0x04: emumgt_ = v; break;
            case 0x10: tim12_ = v; break;
            case 0x14: tim34_ = v; break;
            case 0x18: prd12_ = v; break;
            case 0x1C: prd34_ = v; break;
            case 0x20:
                tcr_ = v;
                stopped12_ = stopped34_ = false;           // writing the enable mode starts a one-shot again
                break;
            case 0x24: {
                tgcr_ = v;
                const uint32_t mode = (v >> 2) & 3;
                if ((mode == 2 || mode == 3) && !warned_) {
                    warned_ = true;
                    std::fprintf(stderr, "Timer0: the %s mode (TGCR.TIMMODE %u) is not modelled - the timer does not count\n",
                                 mode == 2 ? "watchdog" : "chained", mode);
                }
                if (!(v & 1)) tim12_ = 0;                  // held in reset
                if (!(v & 2)) { tim34_ = 0; psc34_ = 0; }
                break;
            }
            case 0x28: wdtcr_ = v; break;
            case 0x34: rel12_ = v; break;
            case 0x38: rel34_ = v; break;
            case 0x44:
                // the enables are written; a status bit is cleared by writing 1 to it
                intctl_ = (v & 0x00050005u) | ((intctl_ & 0x000A000Au) & ~(v & 0x000A000Au));
                break;
            default: break;
            }
            return 0;
        }
        const uint32_t o = a - IntcBase;
        if (o >= 0x20 && o < 0x30) { const uint32_t g = (o - 0x20) / 4; for (int b = 0; b < 32; b++) if (v & (1u << b)) raise(static_cast<int>(g * 32 + b)); }
        else if (o >= 0x40 && o < 0x50) evtFlag_[(o - 0x40) / 4] &= ~v;
        else if (o >= 0x80 && o < 0x90) evtMask_[(o - 0x80) / 4] = v;
        else if (o >= 0x104 && o <= 0x10C) intMux_[(o - 0x104) / 4] = v & 0x7F7F7F7Fu;
        return raised_;
    }

    // One CPU cycle: the timers count, and the CPU interrupts their periods raise come back.
    uint32_t clock() {
        raised_ = 0;
        const uint32_t mode = (tgcr_ >> 2) & 3;
        if (mode == 0) {                                   // 64 bits: TIM34:TIM12 against PRD34:PRD12
            if (running12()) {
                if (tim12_ == prd12_ && tim34_ == prd34_) {
                    tim12_ = tim34_ = 0;
                    period(0);
                } else if (++tim12_ == 0) tim34_++;
            }
            return raised_;
        }
        if (mode != 1) return 0;
        if (running12()) {
            if (tim12_ == prd12_) { tim12_ = 0; period(0); } else tim12_++;
        }
        if (running34()) {
            const uint32_t tddr = (tgcr_ >> 12) & 15;
            if (psc34_ < tddr) psc34_++;
            else {
                psc34_ = 0;
                if (tim34_ == prd34_) { tim34_ = 0; period(1); } else tim34_++;
            }
        }
        return raised_;
    }

private:
    bool used_ = false, warned_ = false, stopped12_ = false, stopped34_ = false;
    uint32_t emumgt_ = 0, tim12_ = 0, tim34_ = 0, prd12_ = 0, prd34_ = 0, tcr_ = 0, tgcr_ = 0, wdtcr_ = 0;
    uint32_t rel12_ = 0, rel34_ = 0, intctl_ = 0, psc34_ = 0;
    uint32_t evtFlag_[4] = { 0, 0, 0, 0 }, evtMask_[4] = { 0, 0, 0, 0 };
    uint32_t intMux_[3] = { 0x07060504u, 0x0B0A0908u, 0x0F0E0D0Cu };
    uint32_t raised_ = 0;

    uint32_t mode12() const { return (tcr_ >> 6) & 3; }
    uint32_t mode34() const { return (tcr_ >> 22) & 3; }
    // A period of 0 counts nothing: the timer would match on every clock.
    bool running12() const {
        const uint32_t mode = (tgcr_ >> 2) & 3;
        if (mode == 0) return (tgcr_ & 3) == 3 && mode12() != 0 && !stopped12_ && (prd12_ != 0 || prd34_ != 0);
        return mode == 1 && (tgcr_ & 1) && mode12() != 0 && !stopped12_ && prd12_ != 0;
    }
    bool running34() const {
        return ((tgcr_ >> 2) & 3) == 1 && (tgcr_ & 2) && mode34() != 0 && !stopped34_ && prd34_ != 0;
    }
    // A period reached: the one-shot stops, the reload mode takes its next period, and - where INTCTLSTAT enables
    // it - the status bit is set and the event raised.
    void period(int half) {
        const uint32_t mode = half == 0 ? mode12() : mode34();
        if (mode == 1) (half == 0 ? stopped12_ : stopped34_) = true;
        if (mode == 3) {
            if (half == 0) { if (rel12_ != 0) prd12_ = rel12_; if (((tgcr_ >> 2) & 3) == 0 && rel34_ != 0) prd34_ = rel34_; }
            else if (rel34_ != 0) prd34_ = rel34_;
        }
        const uint32_t enable = half == 0 ? 1u : 1u << 16;
        if (intctl_ & enable) {
            intctl_ |= enable << 1;
            raise(half == 0 ? EventTint12 : EventTint34);
        }
    }
    // An event: its flag, the combined event of its group unless masked out of it, and every CPU interrupt
    // INTMUX routes it to.
    void raise(int event) {
        if (event < 0 || event > 127) return;
        const uint32_t g = static_cast<uint32_t>(event) / 32, bit = 1u << (event % 32);
        evtFlag_[g] |= bit;
        route(event);
        if (event >= 4 && !(evtMask_[g] & bit)) { evtFlag_[0] |= 1u << g; route(static_cast<int>(g)); }
    }
    void route(int event) {
        for (int n = 4; n < 16; n++)
            if (static_cast<int>((intMux_[(n - 4) / 4] >> (8 * ((n - 4) % 4))) & 0x7F) == event) raised_ |= 1u << n;
    }
};
