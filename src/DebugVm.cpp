// The emulator under Debug.h's shell: the program's instructions carry the `.dwpsn` position the
// assembler stamped on them (Program.h), a function is any label that is not one of the compilers'
// own (L$f$n, L.f.n, $C$L1 ...), and the stack is the shell's. --debug in main.cpp.

#include "DebugVm.h"

#include "Debug.h"

#include "Cpu.h"
#include "Runtime.h"

#include <fstream>
#include <map>

namespace {

std::string leafOf(const std::string &path) {
    size_t k = path.find_last_of("/\\");
    return k == std::string::npos ? path : path.substr(k + 1);
}

bool functionName(const std::string &n) {
    if (n.empty()) return false;
    if (n[0] == '$' || n[0] == '.') return false;
    if (n.compare(0, 2, "L$") == 0 || n.compare(0, 2, "L.") == 0) return false;
    return true;
}

class VmMachine : public dbg::Machine {
public:
    VmMachine(Cpu &cpu, Program &prog, Runtime &rt, const std::string &name) : cpu_(cpu), prog_(prog), rt_(rt), name_(name) {
        for (std::map<uint32_t, std::string>::const_iterator n = prog_.names.begin(); n != prog_.names.end(); ++n)
            if (functionName(n->second) && prog_.code.count(n->first)) functions_[n->first] = n->second;
        // the run-time's natives, by their stubs: a stop in one (abort, terminate) names it
        for (std::map<std::string, uint32_t>::const_iterator n = prog_.natives.begin(); n != prog_.natives.end(); ++n)
            natives_[n->second] = n->first;
        // -g: each function's variables, by the address its label names
        std::map<std::string, std::vector<dbg::Variable> > byLabel;
        dbg::readTags(prog_.dwTags, byLabel, types_, &globals_);
        for (std::map<uint32_t, std::string>::const_iterator f = functions_.begin(); f != functions_.end(); ++f) {
            std::map<std::string, std::vector<dbg::Variable> >::const_iterator t = byLabel.find(f->second);
            if (t == byLabel.end()) continue;
            variables_[f->first] = t->second;
            dbg::placeBlocks(variables_[f->first], [this](const std::string &n, uint32_t &a) { return addressOfFunction(n, a); });
        }
        for (std::map<uint32_t, Instr>::const_iterator i = prog_.code.begin(); i != prog_.code.end(); ++i)
            if (i->second.srcLine > 0) { lines_ = true; break; }
    }
    std::string programName() const override { return name_; }
    uint32_t pc() const override { return cpu_.pc(); }
    void step() override {
        const uint64_t n = cpu_.interrupts(), r = cpu_.interruptReturns();
        cpu_.debugStep();
        interrupted_ = cpu_.interrupts() != n; returned_ = cpu_.interruptReturns() != r;
    }
    bool interruptReturned() const override { return returned_; }
    bool interruptTaken(uint32_t &returnPc) const override {
        if (!interrupted_) return false;
        returnPc = cpu_.landedReg(Cpu::IRP);
        return true;
    }
    bool faulted(std::string &signal, std::string &what) const override { return cpu_.debugStopped(signal, what); }
    bool ended() const override { return !cpu_.running(); }
    int status() const override { return cpu_.exitCode(); }
    void finish() override { if (!finished_) { finished_ = true; rt_.runAtExit(cpu_); } }
    bool hasLines() const override { return lines_; }
    std::string noLinesWhy() const override { return "the assembly carries no .dwpsn - compile with -g"; }
    bool startsRow(uint32_t pc) const override {
        std::map<uint32_t, Instr>::const_iterator i = prog_.code.find(pc);
        return i != prog_.code.end() && i->second.rowStart;
    }
    bool nextRow(uint32_t pc, uint32_t &next) const override {
        for (std::map<uint32_t, Instr>::const_iterator i = prog_.code.upper_bound(pc); i != prog_.code.end(); ++i)
            if (i->second.rowStart) { next = i->first; return true; }
        return false;
    }
    const std::vector<dbg::Variable> *globals() const override { return globals_.empty() ? nullptr : &globals_; }
    bool positionAt(uint32_t pc, dbg::Position &p) const override {
        std::map<uint32_t, Instr>::const_iterator i = prog_.code.find(pc);
        if (i == prog_.code.end()) return false;
        p.file = i->second.srcFile; p.line = i->second.srcLine;
        return true;
    }
    bool addressOfLine(const std::string &file, int line, uint32_t &addr, int &lineUsed) const override {
        // the sources the file names: of those of its name, the ones that share the most of its path
        std::map<std::string, int> shared;
        int best = 0;
        for (std::map<uint32_t, Instr>::const_iterator i = prog_.code.begin(); i != prog_.code.end(); ++i) {
            const std::string &s = i->second.srcFile;
            if (s.empty() || shared.count(s)) continue;
            int n = dbg::sharedTail(s, file);
            shared[s] = n;
            if (n > best) best = n;
        }
        if (best == 0) return false;
        bool found = false;
        for (std::map<uint32_t, Instr>::const_iterator i = prog_.code.begin(); i != prog_.code.end(); ++i) {
            const Instr &in = i->second;
            if (in.srcLine < line || in.srcFile.empty() || shared[in.srcFile] != best) continue;
            if (!found || in.srcLine < lineUsed) { found = true; lineUsed = in.srcLine; addr = i->first; }
        }
        return found;
    }
    bool functionAt(uint32_t pc, std::string &name, uint32_t &entry) const override {
        std::map<uint32_t, std::string>::const_iterator s = natives_.find(pc);
        if (s != natives_.end()) { name = s->second; entry = pc; return true; }
        std::map<uint32_t, std::string>::const_iterator f = functions_.upper_bound(pc);
        if (f == functions_.begin()) return false;
        --f;
        name = f->second; entry = f->first;
        return true;
    }
    bool addressOfFunction(const std::string &name, uint32_t &addr) const override {
        for (std::map<uint32_t, std::string>::const_iterator f = functions_.begin(); f != functions_.end(); ++f)
            if (f->second == name) { addr = f->first; return true; }
        // any other symbol the assembly defined - a static local's L.s.1, a global's data - for DW_OP_addr;
        // breakpoints still land only on functions, which functionAt and isFunctionEntry keep to
        for (std::map<uint32_t, std::string>::const_iterator n = prog_.names.begin(); n != prog_.names.end(); ++n)
            if (n->second == name) { addr = n->first; return true; }
        return false;
    }
    bool isFunctionEntry(uint32_t pc) const override { return functions_.count(pc) != 0; }
    uint32_t reg(int r) const override { return cpu_.landedReg(r); }
    void setReg(int r, uint32_t v) override { cpu_.setReg(r, v); }
    // vm6747 1.11: the control registers as MVC would read them, the time-stamp counter the cycles since the start
    bool control(const std::string &name, uint64_t &value) const override {
        if (name == "TSC") { value = cpu_.cycle(); return true; }
        const int r = Cpu::controlRegister(name);
        if (r < 0) return false;
        value = r == Cpu::TSCL ? static_cast<uint32_t>(cpu_.cycle()) : r == Cpu::TSCH ? static_cast<uint32_t>(cpu_.cycle() >> 32) : cpu_.landedReg(r);
        return true;
    }
    std::string sourceLine(const std::string &file, int line) override {
        std::map<std::string, std::vector<std::string> >::iterator f = sources_.find(file);
        if (f == sources_.end()) {
            std::vector<std::string> text;
            std::ifstream in(file.c_str());
            if (!in) in.open(leafOf(file).c_str());
            std::string l;
            while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); text.push_back(l); }
            f = sources_.insert(std::make_pair(file, text)).first;
        }
        if (line < 1 || static_cast<size_t>(line) > f->second.size()) return std::string();
        return f->second[static_cast<size_t>(line) - 1];
    }
    const dbg::TypeInfo *typeNamed(const std::string &name) const override {
        std::map<std::string, dbg::TypeInfo>::const_iterator t = types_.find(name);
        return t == types_.end() ? nullptr : &t->second;
    }
    const std::vector<dbg::Variable> *variablesAt(uint32_t entry) const override {
        std::map<uint32_t, std::vector<dbg::Variable> >::const_iterator v = variables_.find(entry);
        return v == variables_.end() ? nullptr : &v->second;
    }
    bool read(uint32_t addr, uint8_t *buf, size_t n) const override {
        if (uint64_t(addr) + n > prog_.memory.size()) return false;
        for (size_t k = 0; k < n; k++) buf[k] = prog_.memory[addr + k];
        return true;
    }
    bool write(uint32_t addr, const uint8_t *buf, size_t n) override {
        if (uint64_t(addr) + n > prog_.memory.size()) return false;
        for (size_t k = 0; k < n; k++) prog_.memory[addr + k] = buf[k];
        return true;
    }

private:
    std::map<uint32_t, std::vector<dbg::Variable> > variables_;
    std::map<std::string, dbg::TypeInfo> types_;
    std::vector<dbg::Variable> globals_;          // the program's own objects (1.14)
    Cpu &cpu_;
    Program &prog_;
    Runtime &rt_;
    std::string name_;
    std::map<uint32_t, std::string> functions_;
    std::map<uint32_t, std::string> natives_;          // stub address -> the native it calls
    std::map<std::string, std::vector<std::string> > sources_;
    bool lines_ = false, finished_ = false, interrupted_ = false, returned_ = false;
};

}  // namespace

int debugRun(Cpu &cpu, Program &prog, Runtime &rt, uint32_t entry, const std::string &name) {
    rt.withNoInput();
    cpu.startAt(entry);
    VmMachine m(cpu, prog, rt, name);
    return dbg::shell(m);
}
