// WP3.1's reproducer for the full-scale audit's debug finding 16 (sim6747 1.16, vm6747 1.11): C++ under the C6747's
// debugger - functions named as c++filt names them (twice(int), bump(int&), Rect::area() const), a reference parameter
// shown as the int it refers to, cpp11's std::vector and std::string by what they hold, and a step out of main that
// says "main returned 7". It prints "6 12 9 hello 3".
#include <cstdio>
#include <string>
#include <vector>

struct Rect {
    int id;
    double w, h;
    double area() const { return w * h; }
};

static int twice(int v) { return v * 2; }

static void bump(int &r) { r += 1; }

int main()
{
    std::vector<int> v;
    v.push_back(3);
    v.push_back(8);
    v.push_back(5);
    std::string s("hello");
    Rect box = { 1, 4.5, 2.0 };
    int n = 5;
    bump(n);
    int t = twice(n);
    std::printf("%d %d %g %s %d\n", n, t, box.area(), s.c_str(), static_cast<int>(v.size()));
    return 7;
}
