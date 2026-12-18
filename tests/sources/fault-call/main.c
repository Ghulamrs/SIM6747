/* A call to an address where no code is (the full-scale audit of 2026-12-16, debug finding 3): to stop with SIGSEGV
   (or SIGILL) at line 14, not end the session. */
#include <stdio.h>

typedef int (*handler)(int);

static int twice(int v) { return v * 2; }

int main(void)
{
    handler h = twice;
    printf("%d\n", h(4));
    h = (handler)0x10;
    printf("%d\n", h(4));
    return 0;
}
