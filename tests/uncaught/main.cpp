// sim6747's debugger test uncaught (the full-scale audit of 2026-12-16, debug finding 3): an exception
// nothing catches. std::terminate runs, then the run-time's abort: under --debug the run stops there, SIGABRT,
// the frame shown the line of the throw.
#include <cstdio>

static int parse(int v)
{
    if (v < 0)
        throw v;
    return v * 2;
}

int main()
{
    std::printf("an exception nothing catches\n");
    int r = parse(4);
    r += parse(-1);
    std::printf("not reached: %d\n", r);
    return 0;
}
