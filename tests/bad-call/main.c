/* sim6747's debugger test bad-call (the full-scale audit of 2026-12-16, debug finding 3): a call through a
   pointer to where the C6747 has no memory. Under --debug the run stops at the fetch, SIGSEGV; the PC is on no
   code, so the frame shown is main's, at the call. */
#include <stdio.h>

typedef int (*Handler)(int);

int main(void)
{
    Handler h = (Handler)0x00000040;

    printf("a call through a bad pointer\n");
    return h(3);
}
