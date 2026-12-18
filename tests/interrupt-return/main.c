/* sim6747's debugger test interrupt-return (the review of WP1.5, R1 and R2): where an interrupt's frame goes.

   main's loop is calls and returns, and the routine calls helper() too. So interrupts come (a) on the packet a
   call returns to - one that falls due in the delay slots of a return is taken exactly there, with IRP equal to
   B3 - and (b) inside helper(), which the routine then runs through from its start, passing the address in IRP.
   The shell pops the interrupt's frame when the machine says the routine returned (B IRP), not when the program
   counter reaches IRP's address: sim6747 1.13 as first written kept the frame in (a), and a next ran to the end
   of the program; in (b) it dropped the frame early, and a step stopped inside the routine. */
#include <stdio.h>
#include <c6x.h>                            /* the control registers: ISTP, ICR, IER, CSR */

#define REG(address)  (*(volatile unsigned *)(address))

/* Timer64P0, as in the c6747-timer example */
#define TIMER0        0x01C20000u
#define TIM12         REG(TIMER0 + 0x10)
#define PRD12         REG(TIMER0 + 0x18)
#define TCR           REG(TIMER0 + 0x20)
#define TGCR          REG(TIMER0 + 0x24)
#define INTCTLSTAT    REG(TIMER0 + 0x44)

#define PERIOD  4001                        /* clocks between two interrupts: a little more than a turn of main's loop */
#define TICKS   60                          /* interrupts to count before the timer is stopped */

volatile int ticks;                         /* written by the routine */
volatile int work;

extern void vectors(void);                  /* vectors.asm: the interrupt vector table */

int leaf(int a)
{
    return a + 1;
}

int helper(int a)                           /* called by main and by the routine */
{
    int k, s = 0;

    for (k = 0; k < 6; k++)
        s += leaf(a * k) + work;
    return s;
}

interrupt void timer_isr(void)
{
    INTCTLSTAT = 3;
    work = helper(ticks);
    if (++ticks == TICKS) TCR = 0;
}

int main(void)
{
    int seen = 0, sum = 0;

    printf("Timer0 interrupts every %d clocks, %d times\n", PERIOD, TICKS);
    TCR = 0;
    TGCR = 0;
    TIM12 = 0;
    TGCR = 0x05;
    PRD12 = PERIOD - 1;
    INTCTLSTAT = 1;
    ISTP = (unsigned)vectors;
    ICR = 0xFFF0;
    IER |= 0x12;
    CSR |= 1;
    TCR = 0x80;

    while (ticks < TICKS) {
        sum += helper(seen);
        sum = leaf(sum);
        seen++;
    }

    printf("%d ticks counted in %d turns\n", ticks, seen);
    return 0;
}
