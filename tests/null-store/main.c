/* sim6747's debugger test null-store (the full-scale audit of 2026-12-16, debug finding 3): a store through a
   null pointer. The C6747 has no memory at 0: under --debug the run stops there, SIGSEGV, at put's line, the
   state kept - main under put in the backtrace, its locals readable. */
#include <stdio.h>

static void put(int *p, int v)
{
    *p = v;
}

int main(void)
{
    int *nowhere = 0;
    int seven = 7;

    printf("a store through a null pointer\n");
    put(nowhere, seven);
    printf("not reached\n");
    return 0;
}
