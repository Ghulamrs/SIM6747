#include <stdio.h>
int dot16(const short *a, const short *b, int n);
int al[200];
int main(void) { int i; short *xs, *ys; xs = (short *)al + 1; ys = xs + 100; for (i = 0; i < 64; i++) { xs[i] = (short)(i + 1); ys[i] = 1; } return dot16(xs, ys, 16); }
