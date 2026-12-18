/* WP2.6's reproducer for the full-scale audit's debug finding 6 on the C6747, in c90 (WP2.5's debuginfo-c, line for line):
   twice() and area() are one-line functions, whose parameters a stop on their line is to read where they are stored. It prints "18 9". */
#include <stdio.h>

struct Rect { int id; double w, h; };

static int twice(int v) { return v * 2; }
static double area(const struct Rect *r) { return r->w * r->h; }

int main(void)
{
    struct Rect r;
    int t;
    r.id = 1; r.w = 4.5; r.h = 2.0;
    t = twice(9);
    printf("%d %g\n", t, area(&r));
    return 0;
}
