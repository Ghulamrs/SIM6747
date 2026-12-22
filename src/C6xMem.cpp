#include "C6xMem.h"

#include <cstring>

namespace c6x {

namespace {

const std::vector<Memory::Region> &c6747Map() {
    static const std::vector<Memory::Region> r = {
        { "DSP L2 ROM", 0x00700000u, 0x00100000u, 0x11700000u },
        { "DSP L2 RAM", 0x00800000u, 0x00040000u, 0x11800000u },
        { "DSP L1P RAM", 0x00E00000u, 0x00008000u, 0x11E00000u },
        { "DSP L1D RAM", 0x00F00000u, 0x00008000u, 0x11F00000u },
        { "megamodule configuration", 0x01800000u, 0x00400000u, 0x01800000u },
        { "peripheral configuration", 0x01C00000u, 0x00400000u, 0x01C00000u },
        { "DSP L2 ROM (global)", 0x11700000u, 0x00100000u, 0x11700000u },
        { "DSP L2 RAM (global)", 0x11800000u, 0x00040000u, 0x11800000u },
        { "DSP L1P RAM (global)", 0x11E00000u, 0x00008000u, 0x11E00000u },
        { "DSP L1D RAM (global)", 0x11F00000u, 0x00008000u, 0x11F00000u },
        { "EMIFA SDRAM", 0x40000000u, 0x08000000u, 0x40000000u },
        { "EMIFA CS2-CS5", 0x60000000u, 0x08000000u, 0x60000000u },
        { "EMIFA/EMIFB control", 0x68000000u, 0x00008000u, 0x68000000u },
        { "Shared RAM", 0x80000000u, 0x00020000u, 0x80000000u },
        { "EMIFB control", 0xB0000000u, 0x00008000u, 0xB0000000u },
        { "EMIFB SDRAM", 0xC0000000u, 0x10000000u, 0xC0000000u },
    };
    return r;
}

// CORE6x's map: the rows of CORE6x's tools/c6x-map.txt, as its tools/gen-map.py prints them (and checks
// with --check-sim6747): a boot ROM, L2 and its alias, a flash window and one RAM block to 4 GB.
const std::vector<Memory::Region> &core6xMap() {
    static const std::vector<Memory::Region> r = {
        { "boot loader ROM; the reset PC on the board", 0x00700000u, 0x00100000u, 0x00700000u },
        { "L2 RAM", 0x00800000u, 0x00040000u, 0x00800000u },
        { "L2 RAM, global alias", 0x11800000u, 0x00040000u, 0x00800000u },
        { "flash window: program images", 0x60000000u, 0x08000000u, 0x60000000u },
        { "RAM for programs, 2,432 MB", 0x68000000u, 0x98000000u, 0x68000000u },
    };
    return r;
}

bool gCore6x = false;

} // namespace

const std::vector<Memory::Region> &Memory::regions() { return gCore6x ? core6xMap() : c6747Map(); }

bool Memory::useMap(const std::string &name) {
    if (name == "c6747" || name == "C6747") gCore6x = false;
    else if (name == "core6x" || name == "CORE6x") gCore6x = true;
    else return false;
    return true;
}

const char *Memory::mapName() { return gCore6x ? "CORE6x" : "C6747"; }

bool Memory::configuration(uint32_t addr) {
    return addr - 0x01800000u < 0x00800000u || addr - 0x68000000u < 0x00008000u || addr - 0xB0000000u < 0x00008000u;
}

const char *Memory::peripheralAt(uint32_t addr, uint32_t &base) {
    struct Block { const char *name; uint32_t base, size; };
    static const Block blocks[] = {
        { "INTC", 0x01800000u, 0x10000u },
        { "the powerdown controller (PDC)", 0x01810000u, 0x1000u },
        { "the security ID registers", 0x01811000u, 0x1000u },
        { "the revision ID register", 0x01812000u, 0x1000u },
        { "IDMA and the EMC", 0x01820000u, 0x10000u },
        { "the cache controller (L1P, L1D, L2 and MAR)", 0x01840000u, 0x10000u },
        { "EDMA3 CC", 0x01C00000u, 0x8000u },
        { "EDMA3 TC0", 0x01C08000u, 0x400u },
        { "EDMA3 TC1", 0x01C08400u, 0x400u },
        { "PSC0", 0x01C10000u, 0x1000u },
        { "PLL0", 0x01C11000u, 0x1000u },
        { "SYSCFG", 0x01C14000u, 0x1000u },
        { "Timer64P0", 0x01C20000u, 0x1000u },
        { "Timer64P1", 0x01C21000u, 0x1000u },
        { "I2C0", 0x01C22000u, 0x1000u },
        { "RTC", 0x01C23000u, 0x1000u },
        { "MMC/SD0", 0x01C40000u, 0x1000u },
        { "SPI0", 0x01C41000u, 0x1000u },
        { "UART0", 0x01C42000u, 0x1000u },
        { "McASP0", 0x01D00000u, 0x3000u },
        { "McASP1", 0x01D04000u, 0x3000u },
        { "McASP2", 0x01D08000u, 0x3000u },
        { "UART1", 0x01D0C000u, 0x1000u },
        { "UART2", 0x01D0D000u, 0x1000u },
        { "USB0", 0x01E00000u, 0x10000u },
        { "UHPI", 0x01E10000u, 0x1000u },
        { "SPI1", 0x01E12000u, 0x1000u },
        { "LCDC", 0x01E13000u, 0x1000u },
        { "the EMAC control module RAM", 0x01E20000u, 0x2000u },
        { "the EMAC control module", 0x01E22000u, 0x1000u },
        { "EMAC", 0x01E23000u, 0x1000u },
        { "MDIO", 0x01E24000u, 0x1000u },
        { "USB1", 0x01E25000u, 0x1000u },
        { "GPIO", 0x01E26000u, 0x1000u },
        { "PSC1", 0x01E27000u, 0x1000u },
        { "I2C1", 0x01E28000u, 0x1000u },
        { "eHRPWM0", 0x01F00000u, 0x2000u },
        { "eHRPWM1", 0x01F02000u, 0x2000u },
        { "eHRPWM2", 0x01F04000u, 0x2000u },
        { "eCAP0", 0x01F06000u, 0x1000u },
        { "eCAP1", 0x01F07000u, 0x1000u },
        { "eCAP2", 0x01F08000u, 0x1000u },
        { "eQEP0", 0x01F09000u, 0x1000u },
        { "eQEP1", 0x01F0A000u, 0x1000u },
        { "EMIFA's control registers", 0x68000000u, 0x8000u },
        { "EMIFB's control registers", 0xB0000000u, 0x8000u },
    };
    for (const Block &b : blocks)
        if (addr - b.base < b.size) { base = b.base; return b.name; }
    return nullptr;
}

Memory::Memory() : pages_(size_t(1) << (32 - kPageBits)) {}

bool Memory::translate(uint32_t addr, uint32_t &phys) const {
    for (const Region &r : regions())
        if (addr - r.base < r.size) { phys = r.alias + (addr - r.base); return true; }
    return false;
}
std::string Memory::regionOf(uint32_t addr) const {
    for (const Region &r : regions()) if (addr - r.base < r.size) return r.name;
    return "no region";
}

uint8_t *Memory::page(uint32_t phys, bool create) const {
    std::unique_ptr<uint8_t[]> &p = pages_[phys >> kPageBits];
    if (!p && create) {
        p.reset(new uint8_t[size_t(1) << kPageBits]);
        std::memset(p.get(), 0, size_t(1) << kPageBits);
    }
    return p.get();
}

uint8_t Memory::read8(uint32_t addr) const {
    uint32_t phys;
    if (!translate(addr, phys)) return 0;
    const uint8_t *p = page(phys, false);
    return p ? p[phys & ((1u << kPageBits) - 1)] : 0;
}
void Memory::write8(uint32_t addr, uint8_t v) {
    uint32_t phys;
    if (!translate(addr, phys)) return;
    page(phys, true)[phys & ((1u << kPageBits) - 1)] = v;
}
uint32_t Memory::read32(uint32_t addr) const {
    uint32_t phys;
    if ((addr & 3) == 0 && translate(addr, phys)) {
        const uint8_t *p = page(phys, false);
        if (!p) return 0;
        const uint8_t *b = p + (phys & ((1u << kPageBits) - 1));
        return b[0] | (b[1] << 8) | (b[2] << 16) | (uint32_t(b[3]) << 24);
    }
    return read8(addr) | (read8(addr + 1) << 8) | (read8(addr + 2) << 16) | (uint32_t(read8(addr + 3)) << 24);
}
void Memory::write32(uint32_t addr, uint32_t v) {
    uint32_t phys;
    if ((addr & 3) == 0 && translate(addr, phys)) {
        uint8_t *b = page(phys, true) + (phys & ((1u << kPageBits) - 1));
        b[0] = uint8_t(v); b[1] = uint8_t(v >> 8); b[2] = uint8_t(v >> 16); b[3] = uint8_t(v >> 24);
        return;
    }
    for (int i = 0; i < 4; i++) write8(addr + uint32_t(i), uint8_t(v >> (8 * i)));
}

} // namespace c6x
