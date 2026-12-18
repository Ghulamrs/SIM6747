/* WP2.6's reproducer for the full-scale audit's debug finding 10 (the audit's t7): a step over an if that is not taken
   is to go on to the loop's closing brace - 9, 10, 11, 15, as on Windows - not to the if body's last line, 13; a
   loop of one statement goes back to its own line (16); a do loop's condition is its } while line (24); the
   function's closing brace has a line (28). It prints "3 0 6 8". */
#include <stdio.h>
int main(void)
{
    int i = 0, hits = 0, k = 0;
    while (i < 3) {
        i++;
        if (i == 5) {
            hits++;
            printf("five\n");
        }
    }
    while (i < 6)
        if (i++ == 9)
            hits++;
    do {
        k++;
        if (k == 9)
            hits++;
        k++;
    } while (k < 7);
    for (; i < 3;)
        hits++;
    printf("%d %d %d %d\n", 3, hits, i, k);
}
