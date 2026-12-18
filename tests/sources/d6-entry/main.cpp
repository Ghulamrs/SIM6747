// WP2.6's reproducer for the full-scale audit's debug finding 6 on the C6747 (the C++ file WP2.5 kept for Windows,
// toolchain\Windows\DBG\tests\sources\debuginfo, line for line): twice() and Rect::area() are one-line functions, whose
// parameters and this a stop on their line is to read where they are stored. It prints "18 8 2 1 9" and "caught too big".
#include <cstdio>
#include <stdexcept>
#include <vector>

struct Rect {
    int id;
    double w, h;
    double area() const { return w * h; }
};

static inline int twice(int v) { return v * 2; }

template <typename T>
T biggest(const std::vector<T> &v)
{
    T best = v[0];
    for (std::size_t i = 1; i < v.size(); i++)
        if (v[i] > best)
            best = v[i];
    return best;
}

static void swapInts(int *a, int *b)
{
    int keep = *a;
    *a = *b;
    *b = keep;
}

static int risky(int n)
{
    if (n > 5)
        throw std::runtime_error("too big");
    return n + 1;
}

int main()
{
    Rect r = { 1, 4.5, 2.0 };
    std::vector<int> v;
    v.push_back(3);
    v.push_back(8);
    v.push_back(5);
    int t = twice(9);
    int big = biggest(v);
    int x = 1, y = 2;
    swapInts(&x, &y);
    std::printf("%d %d %d %d %g\n", t, big, x, y, r.area());
    try {
        risky(7);
    } catch (const std::exception &e) {
        std::printf("caught %s\n", e.what());
    }
    return 0;
}
