/* main.c - sim6747's unaligned test (the full-scale audit of 2026-12-16, compilers finding 5). The functions under
   test were built by TI's cl6x (ti-src\build.cmd): unaligned-ti.c at -O2 by each of the three cl6x, and forms.asm,
   which holds the 16-bit forms of LDNW, STNW, LDNDW and STNDW (all but the register-indexed doubleword one, which
   TI's assembler writes in 32 bits). Each is run on addresses 1, 2 and 3 past a word and
   checked against this file's own byte-by-byte reading of memory. sim6747 1.11 rounded the 16-bit forms of LDNW,
   STNW and two of LDNDW down to a word: dot16 gave 120, not 136, and bench.c's fir and dot16 other sums. */
#include <stdio.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned int u32;

#define DECLARE(P) \
    extern int P##dot16(const short *, const short *, int); \
    extern int P##fir(const short *, const short *, int, int); \
    extern int P##sumw(const u8 *, int); \
    extern int P##sumw_down(const u8 *, int); \
    extern int P##ldw_off(const u8 *); \
    extern int P##ldw_ind(const u8 *, int); \
    extern void P##fillw(u8 *, int); \
    extern void P##fillw_down(u8 *, int); \
    extern void P##stw_off(u8 *, int); \
    extern void P##stw_ind(u8 *, int, int); \
    extern long long P##sumd(const u8 *, int); \
    extern long long P##sumd_down(const u8 *, int); \
    extern long long P##ldd_off(const u8 *); \
    extern long long P##ldd_ind(const u8 *, int); \
    extern void P##filld(u8 *, int); \
    extern void P##filld_down(u8 *, int);
DECLARE(t822_)
DECLARE(t8313_)
DECLARE(t850_)

extern void ldnw_forms(const u8 *p, u32 *out);
extern int stnw_forms(u8 *p, int v);
extern void ldndw_forms(const u8 *p, u32 *out);
extern int stndw_forms(u8 *p, int v);

struct build {
    const char *name;
    int (*dot16)(const short *, const short *, int);
    int (*fir)(const short *, const short *, int, int);
    int (*sumw)(const u8 *, int);
    int (*sumw_down)(const u8 *, int);
    int (*ldw_off)(const u8 *);
    int (*ldw_ind)(const u8 *, int);
    void (*fillw)(u8 *, int);
    void (*fillw_down)(u8 *, int);
    void (*stw_off)(u8 *, int);
    void (*stw_ind)(u8 *, int, int);
    long long (*sumd)(const u8 *, int);
    long long (*sumd_down)(const u8 *, int);
    long long (*ldd_off)(const u8 *);
    long long (*ldd_ind)(const u8 *, int);
    void (*filld)(u8 *, int);
    void (*filld_down)(u8 *, int);
};
#define BUILD(N, P) { N, P##dot16, P##fir, P##sumw, P##sumw_down, P##ldw_off, P##ldw_ind, P##fillw, P##fillw_down, \
    P##stw_off, P##stw_ind, P##sumd, P##sumd_down, P##ldd_off, P##ldd_ind, P##filld, P##filld_down }
static struct build builds[3] = { BUILD("cl6x 8.2.2", t822_), BUILD("cl6x 8.3.13", t8313_), BUILD("cl6x 8.5.0", t850_) };

#define N 1024
static short xs[N], hs[32];
static u32 words[64], copy[64];           /* word-aligned; the tests use addresses 1, 2 and 3 past their start */
static int wrong;

/* memory as the C6747 holds it, little-endian, read and written a byte at a time */
static u32 rd32(const u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static void fill(void) { int i; u8 *b = (u8 *)words; for (i = 0; i < (int)sizeof words; i++) b[i] = (u8)(i * 37 + 11 + (i >> 3)); }

static void check(const char *build, const char *what, int off, u32 got_hi, u32 got, u32 want_hi, u32 want)
{
    if (got == want && got_hi == want_hi) return;
    wrong++;
    printf("  WRONG: %s %s at +%d: %08x:%08x, where %08x:%08x was wanted\n", build, what, off, got_hi, got, want_hi, want);
}
static void check32(const char *b, const char *what, int off, u32 got, u32 want) { check(b, what, off, 0, got, 0, want); }
static void check64(const char *b, const char *what, int off, long long got, u32 want_hi, u32 want)
{ check(b, what, off, (u32)((unsigned long long)got >> 32), (u32)got, want_hi, want); }
static void same(const char *b, const char *what, int off)
{
    if (memcmp(words, copy, sizeof words) == 0) return;
    wrong++;
    printf("  WRONG: %s %s at +%d: memory differs\n", b, what, off);
}

/* the reference sums, as bench.c's own C gives them */
static int dot16_ref(const short *a, const short *b, int n) { int i, s = 0; for (i = 0; i < n; i++) s += a[i] * b[i]; return s; }
static int fir_ref(const short *x, const short *h, int n, int taps)
{ int i, j, acc = 0; for (i = 0; i + taps <= n; i++) { int s = 0; for (j = 0; j < taps; j++) s += x[i + j] * h[j]; acc += s >> 8; } return acc; }

static void words_of(struct build *t, int off)
{
    const char *b = t->name;
    u8 *p = (u8 *)words + off, *q = (u8 *)copy + off;
    u32 s, lo, hi, c;
    int i;
    fill();
    for (s = 0, i = 0; i < 9; i++) s += rd32(p + 4 * i);
    check32(b, "sumw", off, (u32)t->sumw(p, 9), s);
    for (s = 0, i = 0; i < 9; i++) s += rd32(p + 40 - 4 * i);
    check32(b, "sumw_down", off, (u32)t->sumw_down(p + 40, 9), s);
    check32(b, "ldw_off", off, (u32)t->ldw_off(p), rd32(p + 4) + rd32(p + 12) * 3);
    check32(b, "ldw_ind", off, (u32)t->ldw_ind(p, 5), rd32(p + 20));
    for (lo = hi = 0, i = 0; i < 7; i++) {
        u32 l = rd32(p + 8 * i), h = rd32(p + 8 * i + 4);
        c = lo + l < lo; lo += l; hi += h + c;
    }
    check64(b, "sumd", off, t->sumd(p, 7), hi, lo);
    for (lo = hi = 0, i = 0; i < 7; i++) {
        u32 l = rd32(p + 48 - 8 * i), h = rd32(p + 52 - 8 * i);
        c = lo + l < lo; lo += l; hi += h + c;
    }
    check64(b, "sumd_down", off, t->sumd_down(p + 48, 7), hi, lo);
    check64(b, "ldd_off", off, t->ldd_off(p), rd32(p + 12), rd32(p + 8));
    check64(b, "ldd_ind", off, t->ldd_ind(p, 3), rd32(p + 28), rd32(p + 24));

    fill(); memcpy(copy, words, sizeof words);
    t->fillw(p, 11); for (i = 0; i < 11; i++) wr32(q + 4 * i, (u32)i * 0x01010101u);
    same(b, "fillw", off);
    t->fillw_down(p + 44, 11); for (i = 0; i < 11; i++) wr32(q + 44 - 4 * i, (u32)i + 7);
    same(b, "fillw_down", off);
    t->stw_off(p, 0x5a5a1234); wr32(q + 8, 0x5a5a1234); wr32(q + 16, 0x5a5a1235);
    same(b, "stw_off", off);
    t->stw_ind(p, 6, 0x0badf00d); wr32(q + 24, 0x0badf00d);
    same(b, "stw_ind", off);
    t->filld(p, 6); for (i = 0; i < 6; i++) { wr32(q + 8 * i, (u32)i); wr32(q + 8 * i + 4, (u32)i * 2); }
    same(b, "filld", off);
    t->filld_down(p + 48, 6); for (i = 0; i < 6; i++) { wr32(q + 48 - 8 * i, (u32)i * 3); wr32(q + 52 - 8 * i, 0); }
    same(b, "filld_down", off);
}

static void forms(int off)
{
    const char *b = "forms.asm";
    u8 *p = (u8 *)words + off, *q = (u8 *)copy + off;
    u32 out[10];
    fill();
    ldnw_forms(p, out);
    check32(b, "LDNW *ptr[ucst]", off, out[0], rd32(p + 4));
    check32(b, "LDNW *ptr[src1]", off, out[1], rd32(p + 8));
    check32(b, "LDNW *ptr++[ucst]", off, out[2], rd32(p));
    check32(b, "LDNW *ptr after ++", off, out[3], rd32(p + 4));
    check32(b, "LDNW *--ptr[ucst]", off, out[4], rd32(p + 12));
    check32(b, "LDNW --ptr's step", off, out[5], 12);
    ldndw_forms(p, out);
    check(b, "LDNDW *ptr(ucst)", off, out[1], out[0], rd32(p + 12), rd32(p + 8));
    check(b, "LDNDW *ptr++[ucst]", off, out[3], out[2], rd32(p + 4), rd32(p));
    check(b, "LDNDW *ptr after ++", off, out[5], out[4], rd32(p + 12), rd32(p + 8));
    check(b, "LDNDW *--ptr[ucst]", off, out[7], out[6], rd32(p + 20), rd32(p + 16));
    check32(b, "LDNDW --ptr's step", off, out[8], 16);
    memcpy(copy, words, sizeof words);
    check32(b, "STNW --ptr's step", off, (u32)stnw_forms(p, 1000), 12);
    wr32(q + 8, 1001); wr32(q + 4, 1000); wr32(q, 1002); wr32(q + 12, 1003);
    same(b, "STNW, its four forms,", off);
    fill(); memcpy(copy, words, sizeof words);
    check32(b, "STNDW --ptr's step", off, (u32)stndw_forms(p, 2000), 16);
    wr32(q + 8, 2000); wr32(q + 12, 2001); wr32(q, 2002); wr32(q + 4, 2003); wr32(q + 16, 2004); wr32(q + 20, 2005);
    same(b, "STNDW, its three forms,", off);
}

int main(void)
{
    int i, k, off;
    u32 r = 1;
    short *x2 = (short *)words + 1, *y2 = (short *)copy + 1;     /* 2 past a word, as d16n.c's */
    for (i = 0; i < N; i++) { r = r * 1103515245u + 12345u; xs[i] = (short)(r >> 16); }
    for (i = 0; i < 32; i++) hs[i] = (short)(i * 37 - 500);
    for (k = 0; k < 3; k++) {
        struct build *t = &builds[k];
        for (i = 0; i < 16; i++) { x2[i] = (short)(i + 1); y2[i] = 1; }
        printf("%s: dot16 %d", t->name, t->dot16(x2, y2, 16));
        printf(", bench's fir %d and dot16 %d\n", t->fir(xs, hs, N, 32), t->dot16(xs, xs + 1, N - 1));
        check32(t->name, "dot16 of 16", 2, (u32)t->dot16(x2, y2, 16), 136);
        check32(t->name, "fir", 0, (u32)t->fir(xs, hs, N, 32), (u32)fir_ref(xs, hs, N, 32));
        check32(t->name, "dot16", 2, (u32)t->dot16(xs, xs + 1, N - 1), (u32)dot16_ref(xs, xs + 1, N - 1));
        check32(t->name, "fir", 2, (u32)t->fir(xs + 1, hs, N - 1, 32), (u32)fir_ref(xs + 1, hs, N - 1, 32));
        for (off = 1; off < 4; off++) words_of(t, off);
    }
    for (off = 1; off < 4; off++) forms(off);
    printf("the reference: fir %d, dot16 %d\n", fir_ref(xs, hs, N, 32), dot16_ref(xs, xs + 1, N - 1));
    if (wrong) printf("%d wrong\n", wrong);
    else printf("every unaligned load and store as wanted\n");
    return wrong;
}
