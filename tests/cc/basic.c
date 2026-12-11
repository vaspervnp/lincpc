/* the C core: numbers, operators, flow, functions */
#include <stdio.h>

int g = 5;
int zero;
unsigned short u = 40000;
enum { RED, GREEN = 5, BLUE };
const int LIMIT = 10;
#define TWICE 2 * LIMIT

int add(int a, int b) { return a + b; }
int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
int fib(int n)
{
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}
int six(int a, int b, int c, int d, int e, int f) { return a - b + c * d - e / f; }
int side;
int bump(void) { return ++side; }

int main(void)
{
    int i, j, x = 3, y = -7;
    unsigned short a = 50000, b = 3;
    char c = 'A';
    printf("%d %d %d %d\n", add(2, 3), fact(7), fib(15), six(1, 2, 3, 4, 50, 5));
    printf("%d %d %d %d %d\n", x + y, x - y, x * y, y / x, y % x);
    printf("%d %d %d %d\n", x << 4, y >> 1, x & 6, x | 8);
    printf("%d %d %d\n", x ^ 5, ~x, -y);
    printf("%d %d %d %d %d %d\n", x < y, x > y, x <= 3, x >= 4, x == 3, x != 3);
    printf("%d %d %d %d\n", a > b, a / b, a % 7, a >> 3);
    printf("%d %d %d\n", !x, !zero, x && y);
    printf("%d %d %d\n", zero || y, zero && bump(), x || bump());
    printf("%d %d %d %d\n", RED, GREEN, BLUE, TWICE);
    printf("%d %d\n", 7 + 3 * 4 - 10 / 5, (7 + 3) * (4 - 10) / 5);
    printf("%d %d %d\n", 100 - x, 100 / x, 2 < x);
    x = 10;
    x += 5; x -= 3; x *= 4; x /= 6; x %= 5; x <<= 3; x |= 1; x &= 29; x ^= 3; x >>= 1;
    printf("%d\n", x);
    i = 5;
    j = i++ + i;
    printf("%d %d\n", i, j);
    j = --i * 2;
    printf("%d %d\n", i, j);
    j = i--;
    printf("%d %d\n", i, j);
    printf("%d %d\n", c + 1, (char)(c + 300));
    c++;
    printf("%c%c\n", c, c + 1);
    printf("%d %d\n", g, g > 2 ? g * 2 : -1);
    printf("%d %d\n", (x = 4, x + 1), bump() + bump());
    printf("%d\n", side);
    printf("%u %x %s %%\n", u, 0xBEEF, "ok");
    return 0;
}
