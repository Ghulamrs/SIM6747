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
    bool read(uint32_t addr, uint8_t *buf, size_t n) const override {
        cpu_.flushStores();   // a store still in flight is part of what a halted debugger shows
        for (size_t k = 0; k < n; k++) {
            const uint32_t a = addr + static_cast<uint32_t>(k);
            if (!cpu_.memory().mapped(a)) return false;
            buf[k] = cpu_.memory().read8(a);
        }
        return true;
    }
    bool write(uint32_t addr, const uint8_t *buf, size_t n) override {
        cpu_.flushStores();
        for (size_t k = 0; k < n; k++) if (!cpu_.memory().mapped(addr + static_cast<uint32_t>(k))) return false;
        for (size_t k = 0; k < n; k++) cpu_.memory().write8(addr + static_cast<uint32_t>(k), buf[k]);
        return true;
    }
    uint32_t pc() const override { return cpu_.pc(); }
    void step() override { cpu_.step(); }
    bool ended() const override { return ends_.ended(); }
    int status() const override { return ends_.status(); }
    void finish() override {}
    uint32_t reg(int r) const override { return cpu_.landedReg(r); }
    void setReg(int r, uint32_t v) override { cpu_.setReg(r, v); }

private:
    Cpu6x &cpu_;
    DebugEnds ends_;
};

} // namespace

int debugRun(Cpu6x &cpu, const Image &img, const std::string &path, const DebugEnds &ends) {
    C6xMachine m(cpu, img, path, ends);
    return dbg::shell(m);
}

} // namespace c6x
