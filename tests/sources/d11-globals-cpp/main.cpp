// WP2.6's reproducer for the full-scale audit's debug finding 11 (the audit's t1), in cpp11: objects at namespace
// scope, in a namespace (geo::depth), a file static and a static data member, which the debugger is to print as on
// Windows. It prints "51 8 2.5 gride 3 -4 30 12 5".
#include <cstdio>

struct point { int x, y; };

int counter = 7;
static int hidden = 42;
double ratio = 2.5;
const char *name = "gride";
point origin = { 3, -4 };
int table[4] = { 10, 20, 30, 40 };
namespace geo { int depth = 12; }

struct Shape { virtual ~Shape() {} virtual int sides() const { return 0; } static int made; };
int Shape::made = 5;

static int bump(int by)
{
    static int calls;
    calls++;
    counter += by;
    return counter + hidden + calls;
}

int main()
{
    Shape s;
    int r = bump(1);
    std::printf("%d %d %g %s %d %d %d %d %d\n", r, counter, ratio, name, origin.x, origin.y, table[2], geo::depth, s.sides() + Shape::made);
    return 0;
}
