// more.cpp - arrays of structs, two dimensions, pointers to pointers, large frames
#include <stdio.h>
#include <string.h>

struct Item {
    char name[8];
    int qty;
    int price;
};

char *names[] = {"zero", "one", "two"};
int grid[3][4];
unsigned char bytes[4] = {250, 251, 252, 253};

int total(struct Item *it, int n)
{
    int s = 0;
    for (int i = 0; i < n; i++)
        s += it[i].qty * it[i].price;
    return s;
}

void fill(char *dst, const char *src)
{
    while ((*dst++ = *src++))
        ;
}

int strsum(char **v, int n)
{
    int s = 0;
    while (n--)
        s += strlen(v[n]);
    return s;
}

int big(void)
{
    int a[100];
    for (int i = 0; i < 100; i++)
        a[i] = i;
    int s = 0;
    for (int i = 0; i < 100; i++)
        s += a[i];
    return s;
}

int fact(int n)
{
    if (n <= 1)
        return 1;
    return n * fact(n - 1);
}

int main()
{
    struct Item stock[3];
    fill(stock[0].name, "disc");
    stock[0].qty = 10;
    stock[0].price = 3;
    fill(stock[1].name, "tape");
    stock[1].qty = 4;
    stock[1].price = 25;
    fill(stock[2].name, "rom");
    stock[2].qty = 1;
    stock[2].price = 99;
    struct Item *best = &stock[2];
    best->qty += 2;
    printf("stock %d %s %s\n", total(stock, 3), stock[1].name, best->name);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++)
            grid[r][c] = r * 10 + c;
    printf("grid %d %d %d\n", grid[2][3], grid[1][0], (int)sizeof(grid) / (int)sizeof(int));
    printf("names %s %s %d\n", names[2], names[0], strsum(names, 3));
    bytes[0]++;
    bytes[3] += 5;
    printf("bytes %d %d %d\n", bytes[0], bytes[3], bytes[1] + bytes[2]);
    printf("big %d fact %d\n", big(), fact(7));
    int v = 10;
    int *pv = &v;
    int **ppv = &pv;
    **ppv += 5;
    (*pv)++;
    printf("pp %d\n", v);
    char line[40];
    char *w = line;
    for (char c = 'a'; c <= 'e'; c++)
        *w++ = c;
    *w = 0;
    printf("chars %s %d\n", line, (int)(w - line));
    unsigned ua = 40000, ub = 30000;
    printf("uns %u %d %d\n", ua - ub, ua > ub, (ua >> 3) == 5000);
    int t = 0;
    for (int i = 0; i < 5; i++) {
        switch (i % 3) {
        case 0:
            t += 1;
            break;
        case 1:
            t += 10;
            break;
        default:
            t += 100;
        }
    }
    int cond = v > 10 ? (v > 15 ? 3 : 2) : 1;
    printf("sw %d cond %d %d\n", t, cond, (v, 99));
    int neg = -5;
    printf("neg %d %d %d %d\n", neg * neg, neg / 2, -neg % 3, neg < -4 && neg >= -5);
    return 0;
}
