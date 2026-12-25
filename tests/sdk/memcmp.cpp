// memcmp takes two bytes at a time (plan item 213): every length from 0 to 24, even and odd, with
// the one byte that differs at every place, below and above, 127 and 128, and just behind the
// bytes asked for; then lengths around 256 and 512, over the ends of 256 byte pages. A plain loop
// says what is right
#include <stdio.h>
#include <string.h>

char a[620], b[620];

int sign(int x)
{
    return x < 0 ? -1 : x > 0;
}

int slow(const char *p, const char *q, int n)
{
    for (int i = 0; i < n; i++) {
        int x = p[i] & 255, y = q[i] & 255;
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

int g_n, g_bad;

void one(int from, int n)               // a[from ...] with b[from + 3 ...]: they cross a page apart
{
    int r = sign(memcmp(a + from, b + from + 3, n));
    g_n++;
    if (r != slow(a + from, b + from + 3, n) && g_bad++ < 5)
        printf("wrong: from %d, %d bytes: %d\n", from, n, r);
}

void differ(int from, int n, int at)    // the byte at `at` below, above, and over the sign
{
    char *p = a + from + at, *q = b + from + 3 + at, p0 = *p, q0 = *q;
    *p = 1; *q = 2;
    one(from, n);
    *p = 200; *q = 3;
    one(from, n);
    *p = 127; *q = (char)128;
    one(from, n);
    *p = p0; *q = q0;
}

int main()
{
    int i, n;
    for (i = 0; i < 610; i++)
        a[i] = b[i + 3] = (char)(i * 7 + (i >> 5));
    for (n = 0; n <= 24; n++) {
        one(5, n);
        for (i = 0; i <= n; i++)        // (at n: behind them, the same)
            differ(5, n, i);
    }
    printf("short: %d compared, %d wrong\n", g_n, g_bad);
    for (n = 254; n <= 258; n++) {
        one(1, n);
        one(2, n + 256);
        differ(1, n, 0);
        differ(1, n, n - 2);
        differ(1, n, n - 1);
        differ(1, n, n);
        differ(2, n + 256, 255);
        differ(2, n + 256, 256);
        differ(2, n + 256, n + 255);
    }
    printf("long: %d compared, %d wrong\n", g_n, g_bad);
    printf("order: %d %d %d\n", sign(memcmp("abc", "abd", 3)), sign(memcmp("abd", "abc", 3)), memcmp("abc", "abd", 2));
    return 0;
}
