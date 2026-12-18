/* unaligned-ti.c - the C half of sim6747's unaligned test, built by TI's cl6x at -O2, once by each of the three
   compilers, each with its own prefix (build.cmd). At -O2 cl6x writes these loops with the 16-bit forms of LDNW and
   STNW and LDNDW (dis6x shows them); dot16 and fir are bench.c's, whose sums sim6747 1.11 got wrong. */
#include <c6x.h>
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define F(n) CAT(PFX, n)

int F(dot16)(const short *a, const short *b, int n) { int i, s = 0; for (i = 0; i < n; i++) s += a[i] * b[i]; return s; }
int F(fir)(const short *x, const short *h, int n, int taps)
{ int i, j, acc = 0; for (i = 0; i + taps <= n; i++) { int s = 0; for (j = 0; j < taps; j++) s += x[i + j] * h[j]; acc += s >> 8; } return acc; }

int F(sumw)(const unsigned char *p, int n) { int i, s = 0; for (i = 0; i < n; i++) { s += _mem4_const(p); p += 4; } return s; }
int F(sumw_down)(const unsigned char *p, int n) { int i, s = 0; for (i = 0; i < n; i++) { s += _mem4_const(p); p -= 4; } return s; }
int F(ldw_off)(const unsigned char *p) { return _mem4_const(p + 4) + _mem4_const(p + 12) * 3; }
int F(ldw_ind)(const unsigned char *p, int k) { return _mem4_const(p + 4 * k); }
void F(fillw)(unsigned char *p, int n) { int i; for (i = 0; i < n; i++) { _mem4(p) = i * 0x01010101; p += 4; } }
void F(fillw_down)(unsigned char *p, int n) { int i; for (i = 0; i < n; i++) { _mem4(p) = i + 7; p -= 4; } }
void F(stw_off)(unsigned char *p, int v) { _mem4(p + 8) = v; _mem4(p + 16) = v + 1; }
void F(stw_ind)(unsigned char *p, int k, int v) { _mem4(p + 4 * k) = v; }

long long F(sumd)(const unsigned char *p, int n) { int i; long long s = 0; for (i = 0; i < n; i++) { s += _mem8_const(p); p += 8; } return s; }
long long F(sumd_down)(const unsigned char *p, int n) { int i; long long s = 0; for (i = 0; i < n; i++) { s += _mem8_const(p); p -= 8; } return s; }
long long F(ldd_off)(const unsigned char *p) { return _mem8_const(p + 8); }
long long F(ldd_ind)(const unsigned char *p, int k) { return _mem8_const(p + 8 * k); }
void F(filld)(unsigned char *p, int n) { int i; for (i = 0; i < n; i++) { _mem8(p) = (long long)i << 33 | i; p += 8; } }
void F(filld_down)(unsigned char *p, int n) { int i; for (i = 0; i < n; i++) { _mem8(p) = (long long)i * 3; p -= 8; } }
