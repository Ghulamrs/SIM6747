// CORE6x's large map (tools/c6x-map.txt): 1.5 GB from the heap in three blocks of 500 MB, a word written in
// every megabyte and read back. The heap starts at 0x6800_0000 and the code lies above 0xD000_0000, both
// outside the C6747's DDR window: under the C6747's map the image does not load at all.
#include <cstdio>
#include <cstdlib>

int main() {
    const unsigned block = 500u << 20, step = 1u << 18;     // words: one a megabyte
    unsigned *p[3];
    for (int b = 0; b < 3; b++) {
        p[b] = static_cast<unsigned *>(std::malloc(block));
        if (!p[b]) { std::printf("malloc of block %d failed\n", b); return 1; }
        for (unsigned i = 0; i < block / 4; i += step) p[b][i] = unsigned(b + 1) * 0x01000000u + i;
    }
    unsigned sum = 0, n = 0;
    for (int b = 0; b < 3; b++)
        for (unsigned i = 0; i < block / 4; i += step) { sum = sum * 31u + p[b][i]; n++; }
    for (int b = 0; b < 3; b++) std::printf("block %d at 0x%08x\n", b, reinterpret_cast<unsigned>(p[b]));
    std::printf("%u words, sum 0x%08x\n", n, sum);
    return reinterpret_cast<unsigned>(p[0]) < 0xC0000000u ? 0 : 2;   // below the C6747's DDR window
}
