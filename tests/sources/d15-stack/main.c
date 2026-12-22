/* WP3.1's reproducer for the full-scale audit's debug finding 15 (sim6747 1.16): a recursion with no end. GRIDE's
   ti-link.cmd puts .stack at the bottom of the C6747's SDRAM, so the stack runs off the memory and the program stops
   with "stack overflow below RAM" - before, it ran down through the sections under it. */
#include <stdio.h>

static int deeper(int n)
{
    volatile int pad[64];
    pad[0] = n;
    pad[63] = n;
    return deeper(n + 1) + pad[0] + pad[63];
}

int main(void)
{
    printf("going down\n");
    printf("%d\n", deeper(0));
    return 0;
}
