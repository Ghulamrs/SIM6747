/* abort() (the full-scale audit of 2026-12-16, debug finding 3): to stop with SIGABRT, the stack showing main at
   line 12, not end "with code 206". */
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    int left = 3;
    printf("left %d\n", left);
    left = 0;
    if (left == 0)
        abort();
    printf("not here\n");
    return 0;
}
