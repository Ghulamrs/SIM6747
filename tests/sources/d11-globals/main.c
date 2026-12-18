/* WP2.6's reproducer for the full-scale audit's debug finding 11 (the audit's t1), in c90: the program's own
   objects - extern, static, of every kind - which the debugger is to print, take the address of and set, as on
   Windows. It prints "51 8 2.5 gride 3 -4 30 0". */
#include <stdio.h>

struct point { int x, y; };

int counter = 7;
static int hidden = 42;
double ratio = 2.5;
const char *name = "gride";
struct point origin = { 3, -4 };
int table[4] = { 10, 20, 30, 40 };
int zeroed;

static int bump(int by)
{
    static int calls;
    calls++;
    counter += by;
    return counter + hidden + calls;
}

int main(void)
{
    int r = bump(1);
    printf("%d %d %g %s %d %d %d %d\n", r, counter, ratio, name, origin.x, origin.y, table[2], zeroed);
    return 0;
}
