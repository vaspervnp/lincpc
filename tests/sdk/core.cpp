// core.cpp - the C core: arithmetic, control flow, arrays, pointers, strings
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

int gcd(int a, int b)
{
    while (b) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

int table[5] = {5, 3, 9, 1, 7};
char greeting[] = "hey";
const int N = 5;
enum { RED, GREEN = 5, BLUE };
int counter;

void sort(int *a, int n)
{
    for (int i = 0; i < n - 1; i++)
        for (int j = 0; j < n - 1 - i; j++)
            if (a[j] > a[j + 1]) {
                int t = a[j];
                a[j] = a[j + 1];
                a[j + 1] = t;
            }
}

int bump(void) { return ++counter; }

int main()
{
    printf("fib=%d gcd=%d\n", fib(15), gcd(1071, 462));
    sort(table, N);
    for (int i = 0; i < N; i++)
        printf("%d ", table[i]);
    printf("\n");
    int x = -7;
    unsigned u = 50000;
    printf("ar %d %d %d %d %u\n", x / 2, x % 3, x * -3, x >> 1, u / 7);
    printf("bits %x %d %d\n", 0x1234 & 0xFF0 | 1, 1 << 10, ~5);
    printf("cmp %d%d%d%d %d%d\n", x < 0, x > 0, u > 40000, x == -7, 3 <= 3, 3 != 3);
    char buf[20];
    strcpy(buf, greeting);
    strcat(buf, " you");
    printf("str %s %d %d %c\n", buf, (int)strlen(buf), strcmp("a", "b") < 0, buf[1]);
    int i = 0, sum = 0;
    do {
        sum += i;
        i++;
    } while (i <= 10);
    while (1) {
        if (sum > 60)
            break;
        sum += 100;
    }
    printf("loop %d %d\n", sum, i);
    switch (BLUE) {
    case RED:
        puts("red");
        break;
    case 6:
        puts("blue");
    case 7:
        puts("fall");
        break;
    default:
        puts("def");
    }
    char *p = buf;
    int n = 0;
    while (*p++)
        n++;
    int *q = table + 2;
    printf("ptr %d %d %d %d\n", n, *q, q[1], (int)(q - table));
    x = 5;
    x += 3;
    x *= 2;
    x -= 1;
    x /= 3;
    x <<= 2;
    x |= 1;
    x ^= 3;
    int y = x++;
    int z = --x;
    printf("op %d %d %d\n", x, y, z);
    int a = bump() && bump() || bump();
    int b = (counter > 5) && bump();
    printf("logic %d %d %d %d\n", a, b, counter, !counter);
    int m[3] = {10, 20, 30};
    m[1] += m[0];
    m[2]--;
    char word[] = "CPC";
    word[0] = word[0] + 1;
    printf("arr %d %d %d %s %d\n", m[0], m[1], m[2], word, (int)sizeof(m) / (int)sizeof(m[0]));
    int total = 0;
    for (int k = 0; k < 10; k++) {
        if (k == 3)
            continue;
        if (k == 8)
            break;
        total += k;
    }
    printf("for %d %d %d\n", total, abs(-42), atoi("123") + atoi("-23"));
    printf("oct %d %d %s\n", '\101', '\7', "\110\151\041 \0617");
    return 0;
}
