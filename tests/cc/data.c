/* pointers, arrays, strings and the data of a program */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int arr[5] = {1, 2, 3};
int open_arr[] = {10, 20, 30, 40};
char msg[] = "hello";
char padded[8] = "ab";
char *names[] = {"one", "two", "three", 0};
char *greeting = "hi there";
char grid[20];
int counts[4];
int *gp = counts;
char letter = 'x';

void swap(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

int sum(int *p, int n)
{
    int s = 0;
    while (n--)
        s += *p++;
    return s;
}

int count(char *s, char c)
{
    int n = 0;
    for (; *s; s++)
        if (*s == c)
            n++;
    return n;
}

void fill(char *to, int n, char c)
{
    int i;
    for (i = 0; i < n; i++)
        to[i] = c + i;
    to[n] = 0;
}

int main(void)
{
    int i, x = 3, y = 9;
    int loc[6];
    char buf[40];
    char big[200];
    int far = 77;
    char *p;
    int *q;
    char **pp;
    swap(&x, &y);
    printf("%d %d\n", x, y);
    printf("%d %d %d\n", sum(arr, 5), sum(open_arr, 4), sum(open_arr + 1, 2));
    printf("%d %d %d\n", sizeof(arr) / sizeof(arr[0]), sizeof(open_arr) / sizeof(int), sizeof(msg));
    printf("%d %d %d\n", sizeof(char), sizeof buf, sizeof(padded) + sizeof(grid));
    printf("%s %s %d %d\n", msg, padded, strlen(msg), count("banana", 'a'));
    for (i = 0; names[i]; i++)
        printf("%s/", names[i]);
    printf("\n%s %c %c\n", greeting, greeting[3], *(greeting + 1));
    for (pp = names; *pp; pp++)
        printf("%c", **pp);
    printf("\n");
    for (i = 0; i < 6; i++)
        loc[i] = i * i;
    q = loc + 2;
    printf("%d %d %d %d\n", *q, q[1], *(q + 2), q - loc);
    q++;
    *q = 100;
    q[-1]++;
    loc[5] -= 5;
    printf("%d %d %d %d\n", loc[2], loc[3], loc[5], sum(loc, 6));
    fill(buf, 5, 'a');
    printf("%s %d\n", buf, strlen(buf));
    strcpy(big, "far away");
    strcat(big, " and back");
    far += strlen(big);
    printf("%s %d\n", big, far);
    p = big;
    while (*p)
        p++;
    printf("%d %c\n", p - big, p[-1]);
    p = strchr(big, 'w');
    printf("%s %d\n", p, strcmp("abc", "abd") < 0);
    fill(grid, 3, 'x');
    counts[2] = 7;
    counts[x & 1] = 4;
    gp[3] = gp[2] + 1;
    printf("%s %d %d %d %d\n", grid, counts[0], counts[1], counts[2], counts[3]);
    letter++;
    printf("%c %d\n", letter, letter == 'y');
    p = (char *)malloc(10);
    q = (int *)malloc(8);
    strcpy(p, "heap");
    q[0] = 1;
    q[3] = q[0] + 2;
    printf("%s %d %d\n", p, q[3], atoi("-123") + 1);
    msg[0] = 'j';
    *(msg + 4) = 'y';
    printf("%s\n", msg);
    return 0;
}
