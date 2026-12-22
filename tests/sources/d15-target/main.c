/* WP3.1's reproducer for the full-scale audit's debug finding 15 (sim6747 1.16): a program that writes to UART2's
   transmit register, which sim6747 does not model - said once on standard error, however many bytes go there - and a
   table of words for x/4xw, x/4dw, x/2dh and x/s to show. It prints "table 10 -2 300 70000" and "sent 3". */
#include <stdio.h>

#define UART2_THR (*(volatile unsigned int *)0x01D0D000u)

int table[4] = { 10, -2, 300, 70000 };
char greeting[] = "hi there";

int main(void)
{
    int sent = 0;
    printf("table %d %d %d %d\n", table[0], table[1], table[2], table[3]);
    UART2_THR = 'a';
    sent++;
    UART2_THR = 'b';
    sent++;
    UART2_THR = 'c';
    sent++;
    printf("sent %d\n", sent);
    return 0;
}
