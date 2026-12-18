/* sim6747's debugger test abort-call (the full-scale audit of 2026-12-16, debug finding 3): abort(). Under
   --debug the run stops where abort begins, SIGABRT, the frame shown the caller's line; going on ends the
   program as gdb says it. */
#include <stdio.h>
#include <stdlib.h>

static int checked(int v)
{
    if (v < 0)
        abort();
    return v;
}

int main(void)
{
    int sum = checked(2);

    printf("abort() called\n");
    sum += checked(-1);
    printf("not reached: %d\n", sum);
    return 0;
}
