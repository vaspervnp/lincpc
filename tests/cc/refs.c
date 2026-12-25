// references: arguments, locals, results, fields
#include <stdio.h>

struct Point {
    int x, y;
};

int total;
int cells[10];
char letters[] = "abc";

void swap(int &a, int &b) { int t = a; a = b; b = t; }
void addto(int &sum, const int &what, int times) { while (times--) sum += what; }
void up(char &c) { c = c - 32; }
void move(Point &p, int dx, int dy) { p.x += dx; p.y = p.y + dy; }
int dist(const Point &p) { return p.x + p.y; }
int &cell(int i) { return cells[i]; }
const char *&hold(const char *&p) { p++; return p; }
int fact(const int &n) { return n < 2 ? 1 : n * fact(n - 1); }
void shift(const char *&p, int by) { p += by; }
void both(Point &a, Point &b) { Point t; t = a; a = b; b = t; }
bool longer(const char *a, const int &n) { return a[n] != 0; }
void three(int &a, int &b, int &c) { a = b + c; b++; --c; }

class Meter {
    int &at;
    int step;
public:
    Meter(int &a, const int &s) : at(a), step(s) { }
    void tick() { at += step; }
    int &value() { return at; }
    Meter &twice() { tick(); tick(); return *this; }
};

class Big {
public:
    char fill[150];
    int n;
    int &get() { return n; }
    void set(const int &v) { n = v; }
};

int far(int k)
{
    char room[200];
    int z = k;
    int &r = z;
    room[0] = 1;
    r += 5;
    addto(r, 3, 2);
    addto(z, k * 2, 1);
    return z + room[0];
}

int main()
{
    int a = 3, b = 4;
    swap(a, b);
    printf("%d %d\n", a, b);
    int &r = a;
    r++;
    r = r * 2;
    printf("%d %d %d\n", a, r, sizeof(r) == sizeof(int));
    addto(a, 5, 3);
    addto(a, b, 2);
    addto(total, a + b, 2);
    printf("%d %d\n", a, total);
    up(letters[1]);
    printf("%s\n", letters);
    Point p;
    p.x = 1;
    p.y = 2;
    move(p, 10, 20);
    Point *q = &p;
    move(*q, 1, 1);
    Point &same = p;
    same.x = same.x + 100;
    printf("%d %d %d %d\n", p.x, p.y, dist(p), dist(*q));
    cell(3) = 7;
    cell(4) = cell(3) + 1;
    cell(4)++;
    cell(cell(3) - 5) += 9;
    printf("%d %d %d\n", cells[2], cells[3], cells[4]);
    swap(cells[2], cell(4));
    printf("%d %d\n", cells[2], cells[4]);
    const char *s = "hello";
    const char *&t = hold(s);
    t++;
    shift(s, 1);
    printf("%s %s\n", s, t);
    printf("%d %d\n", fact(6), fact(a - a));
    Point o;
    o.x = -1;
    o.y = -2;
    both(p, o);
    printf("%d %d %d %d\n", p.x, p.y, o.x, o.y);
    int n = 10;
    Meter m(n, 2 + 1);
    m.tick();
    m.twice().twice();
    m.value() = m.value() * 2;
    printf("%d %d\n", n, m.value());
    Meter *pm = new Meter(cells[0], n);
    pm->twice().tick();
    printf("%d\n", cells[0]);
    printf("%d %d\n", longer("abc", 2), longer("abc", 3));
    three(cells[5], cells[6], cells[7]);
    three(cells[6], cells[5], cells[7]);
    printf("%d %d %d\n", cells[5], cells[6], cells[7]);
    printf("%d\n", far(10));
    Big big;
    big.set(12);
    big.get() += 30;
    int *ptr = &big.get();
    printf("%d %d\n", big.n, *ptr);
    for (int i = 0; i < 3; i++) {
        int &c = cells[i];
        c = i * i;
    }
    printf("%d %d %d\n", cells[0], cells[1], cells[2]);
    unsigned u = 60000;
    const unsigned &cu = u;
    const int &seven = 7;
    printf("%u %d\n", cu / 2, seven);
    return 0;
}
