/* The caller, built by c90: the two arrays of shorts start at an address that is 2 mod 4, a[i] = i + 1, b[i] = 1, so
   dot16 is n(n + 1)/2 - 136 for n = 16. */
#include <stdio.h>
int dot16(const short *a, const short *b, int n);
int al[200];
int main(void)
{
    int i, n;
    short *xs = (short *)al + 1, *ys = xs + 100;
    for (i = 0; i < 64; i++) { xs[i] = (short)(i + 1); ys[i] = 1; }
    for (n = 12; n <= 40; n += 4) printf("n=%d %d\n", n, dot16(xs, ys, n));
    return 0;
}
