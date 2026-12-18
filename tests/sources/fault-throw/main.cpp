// An exception nothing catches (the full-scale audit of 2026-12-16, debug finding 3): to stop with SIGABRT on the
// runtime's terminate path, the stack reaching risky() at line 9 and main at line 16.
#include <cstdio>
#include <stdexcept>

static int risky(int n)
{
    if (n > 5)
        throw std::runtime_error("too big");
    return n + 1;
}

int main()
{
    std::printf("%d\n", risky(2));
    std::printf("%d\n", risky(99));
    return 0;
}
