/* The full-scale audit of 2026-12-16, C5: built by TI's cl6x at -O2 (-mv6740 --abi=eabi). For n >= 16 cl6x writes a
   software-pipelined loop that loads two shorts at a time with the compact LDNW, which sim6747 1.11 aligned down to
   a word: with the arrays at an address 2 mod 4 the sums came out wrong (120 for 136). */
int dot16(const short *a, const short *b, int n) { int i, s = 0; for (i = 0; i < n; i++) s += a[i] * b[i]; return s; }
