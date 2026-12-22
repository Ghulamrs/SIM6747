/* WP3.3's reproducer for the full-scale audit's debug finding 17, in c90: the expressions a Watch is given -
   alice.balance + 1, a == 25, sizeof(struct account), (char)x - and a breakpoint on the loop's line with the
   condition i == 7, which stops there once. It prints "25 321 45 100.5". */
#include <stdio.h>

struct account {
    char name[16];
    double balance;
    int id;
};

struct account alice = { "Alice", 100.5, 7 };

int main(void)
{
    int a = 25;
    int x = 321;
    int i;
    int total = 0;
    struct account *p = &alice;
    for (i = 0; i < 10; i++) {
        total += i;
    }
    printf("%d %d %d %g\n", a, x, total, p->balance);
    return 0;
}
