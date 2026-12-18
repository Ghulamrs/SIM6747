/* A store through a null pointer (the full-scale audit of 2026-12-16, debug finding 3): under the debugger the
   program is to stop at line 14 with SIGSEGV, its stack and locals kept, not end "with code 106". */
#include <stdio.h>

static int *where(int n)
{
    return n > 2 ? 0 : (int *)&n;
}

int main(void)
{
    int *p = where(5);
    printf("storing\n");
    *p = 42;
    printf("stored\n");
    return 0;
}
