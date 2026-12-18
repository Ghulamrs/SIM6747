/* The full-scale audit of 2026-12-16, debug finding 8: Break All did nothing - gride-dbg read no command while the
   program ran, and Black and Grey refused it. spin() goes round until its stop is set, which only a debugger does:
   a .break while it runs is to stop it in spin, lines 11 to 13, turns counted; ?? stop = 1 then lets it end. A Step
   Over of line 24, the call, never ends by itself either. */
#include <stdio.h>

static long spin(long n)
{
    volatile int stop = 0;
    long turns = 0;
    while (!stop) {
        turns++;
        n = n * 3 + 1;
    }
    return turns + (n & 1);
}

int main(void)
{
    long turns;
    printf("spinning\n");
    fflush(stdout);
    turns = 0;
    turns = spin(7);
    printf("stopped after %s turns\n", turns > 1000 ? "many" : "few");
    return 0;
}
