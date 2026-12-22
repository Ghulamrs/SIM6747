// The linked image under Debug.h's shell, on sim6747's own CPU: the image half - lines, functions,
// variables, source text - is ImageMachine (DebugImage.h); the CPU half is here. The end and the status
// come from the host's C$$EXIT (DebugEnds).

#include "DebugC6x.h"

#include "DebugImage.h"

namespace c6x {

namespace {

class C6xMachine : public ImageMachine {
public:
    C6xMachine(Cpu6x &cpu, const Image &img, const std::string &path, const DebugEnds &ends)
        : ImageMachine(img, path), cpu_(cpu), ends_(ends) {}
    // 1.16 (the full-scale audit's D15): a register of Timer0 or the interrupt controller is read from the device, as
    // the program would read it - TIM12 counting - without what a read does to it; the rest of memory as it is.
    bool read(uint32_t addr, uint8_t *buf, size_t n) const override {
        cpu_.flushStores();   // a store still in flight is part of what a halted debugger shows
        for (size_t k = 0; k < n; k++) {
            const uint32_t a = addr + static_cast<uint32_t>(k);
            if (!cpu_.memory().mapped(a)) return false;
            if (::C6747Devices::owns(a & ~3u)) buf[k] = static_cast<uint8_t>(cpu_.peekDevice(a & ~3u) >> (8 * (a & 3u)));
            else buf[k] = cpu_.memory().read8(a);
        }
        return true;
    }
    bool control(const std::string &name, uint64_t &value) const override {
        if (name == "TSC") {
            value = (static_cast<uint64_t>(cpu_.landedCtrl(Cpu6x::CR_TSCH)) << 32) | cpu_.landedCtrl(Cpu6x::CR_TSCL);
            return true;
        }
        for (int c = 0; c < Cpu6x::CR_count; c++)
            if (name == Cpu6x::ctrlName(c)) { value = cpu_.landedCtrl(c); return true; }
        return false;
    }
    bool write(uint32_t addr, const uint8_t *buf, size_t n) override {
        cpu_.flushStores();
        for (size_t k = 0; k < n; k++) if (!cpu_.memory().mapped(addr + static_cast<uint32_t>(k))) return false;
        for (size_t k = 0; k < n; k++) cpu_.memory().write8(addr + static_cast<uint32_t>(k), buf[k]);
        return true;
    }
    // stopped by a fault: the instruction that faulted, which the PC has moved past
    uint32_t pc() const override { return cpu_.stopped() ? cpu_.stopPc() : cpu_.pc(); }
    void step() override {
        const uint64_t n = cpu_.interrupts(), r = cpu_.interruptReturns();
        cpu_.step();
        interrupted_ = cpu_.interrupts() != n; returned_ = cpu_.interruptReturns() != r;
    }
    bool interruptReturned() const override { return returned_; }
    bool interruptTaken(uint32_t &returnPc) const override {
        if (!interrupted_) return false;
        returnPc = cpu_.ctrl(Cpu6x::CR_IRP);
        return true;
    }
    bool faulted(std::string &signal, std::string &what) const override {
        if (!cpu_.stopped()) return false;
        signal = Cpu6x::signalName(cpu_.stopSignal());
        what = cpu_.stopWhat();
        return true;
    }
    bool ended() const override { return ends_.ended(); }
    int status() const override { return ends_.status(); }
    void finish() override {}
    uint32_t reg(int r) const override { return cpu_.landedReg(r); }
    void setReg(int r, uint32_t v) override { cpu_.setReg(r, v); }

private:
    Cpu6x &cpu_;
    DebugEnds ends_;
    bool interrupted_ = false, returned_ = false;
};

} // namespace

std::string sourcePlace(const Image &img, uint32_t pc) {
    static const Image *read = nullptr;
    static LineTable table;
    static bool have = false;
    if (read != &img) { read = &img; table = LineTable(); have = !img.debugLine.empty() && table.read(img.debugLine); }
    if (!have) return std::string();
    std::map<uint32_t, LineRow>::const_iterator r = table.rows.upper_bound(pc);
    if (r == table.rows.begin()) return std::string();
    --r;
    if (pc >= r->second.seqEnd || r->second.file < 0) return std::string();
    return table.files[static_cast<size_t>(r->second.file)] + ":" + std::to_string(r->second.line);
}

int debugRun(Cpu6x &cpu, const Image &img, const std::string &path, const DebugEnds &ends) {
    C6xMachine m(cpu, img, path, ends);
    return dbg::shell(m);
}

} // namespace c6x
