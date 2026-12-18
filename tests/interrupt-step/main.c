/* sim6747's interrupt-step test: the c6747-timer example, its interrupt every 700 clocks. A timer-driven interrupt.

   Timer0 counts the CPU's clock; each time it reaches its period it raises interrupt 4, the CPU leaves
   main() where it is, runs timer_isr() and comes back. main() only watches the count the routine keeps.

   timer_isr is declared `interrupt`, TI's word: the compiler writes the routine so that every register
   is as it was when it returns, and returns through IRP. The control registers that let the interrupt
   in - ISTP, IER, CSR - are written here by name: <c6x.h> declares them `__cregister`, TI's word again.
   Only the vector table that sends interrupt 4 to the routine is assembly: vectors.asm. */
#include <stdio.h>
#include <c6x.h>                            /* the control registers: ISTP, ICR, IER, CSR */

#define REG(address)  (*(volatile unsigned *)(address))

/* Timer64P0, the first of the C6747's two timers */
#define TIMER0        0x01C20000u
#define TIM12         REG(TIMER0 + 0x10)    /* the count */
#define PRD12         REG(TIMER0 + 0x18)    /* the period */
#define TCR           REG(TIMER0 + 0x20)    /* 0 stopped, 0x80 counting, period after period */
#define TGCR          REG(TIMER0 + 0x24)    /* 0x05: two 32-bit timers, this one out of reset */
#define INTCTLSTAT    REG(TIMER0 + 0x44)    /* bit 0 enables the period's interrupt, bit 1 says it came */

#define PERIOD  700                         /* clocks between two interrupts: a few lines of main */
#define TICKS   10                          /* interrupts to count before the timer is stopped */

volatile int ticks;                         /* written by the routine, read by main: volatile */

extern void vectors(void);                  /* vectors.asm: the interrupt vector table */

interrupt void timer_isr(void)
{
    INTCTLSTAT = 3;                         /* the interrupt stays enabled; its status bit is cleared */
    if (++ticks == TICKS) TCR = 0;          /* the last one stops the timer */
}

int main(void)
{
    int seen = 0;

    printf("Timer0 interrupts every %d clocks, %d times\n", PERIOD, TICKS);
    TCR = 0;
    TGCR = 0;
    TIM12 = 0;
    TGCR = 0x05;
    PRD12 = PERIOD - 1;
    INTCTLSTAT = 1;
    ISTP = (unsigned)vectors;               /* where the table is */
    ICR = 0xFFF0;                           /* no interrupt left over from before */
    IER |= 0x12;                            /* interrupt 4, and NMIE, without which none is taken */
    CSR |= 1;                               /* GIE: interrupts on */
    TCR = 0x80;

    while (seen < TICKS)
        if (ticks != seen) {
            seen++;
            printf("tick %d\n", seen);
        }

    seen = (int)TIM12;                      /* a stopped timer holds its count */
    printf("%d ticks counted, and the timer %s\n", ticks, (int)TIM12 == seen ? "has stopped" : "is still counting");
    return 0;
}
