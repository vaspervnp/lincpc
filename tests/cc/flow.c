/* loops, switch, break and continue, nested blocks */
#include <stdio.h>

int depth(int n)
{
    int d = 0;
    while (n) {
        n = n / 2;
        d++;
    }
    return d;
}

int classify(int c)
{
    switch (c) {
    case 'a': case 'e': case 'i': case 'o': case 'u':
        return 1;
    case ' ':
        return 2;
    }
    return 0;
}

int same(int n)             /* (a value the compiler cannot know) */
{
    return n;
}

int main(void)
{
    int i, j, s;
    char *text = "the quick brown fox";
    int kinds[3];
    s = 0;
    for (i = 0; i < 10; i++)
        s += i;
    printf("%d\n", s);
    s = 0;
    i = 10;
    while (i--)
        s = s + i * 2;
    printf("%d\n", s);
    i = 0;
    do
        i += 3;
    while (i < 20);
    printf("%d\n", i);
    for (i = 0, j = 10; i < j; i++, j--)
        ;
    printf("%d %d\n", i, j);
    for (i = 0; i < 20; i++) {
        if (i == 3)
            continue;
        if (i == 6)
            break;
        printf("%d ", i);
    }
    printf("\n");
    for (i = 0; i < 6; i++)
        switch (i) {
        case 0:
            printf("zero ");
            break;
        case 1:
        case 2:
            printf("few ");
        case 3:
            printf("three ");
            break;
        default:
            printf("many ");
        }
    printf("\n");
    kinds[0] = kinds[1] = kinds[2] = 0;
    for (i = 0; text[i]; i++)
        kinds[classify(text[i])]++;
    printf("%d %d %d\n", kinds[0], kinds[1], kinds[2]);
    for (i = 1; i < 4; i++) {
        for (j = 1; j < 4; j++) {
            int p = i * j;
            if (p == 4)
                break;
            printf("%d ", p);
        }
        printf("| ");
    }
    printf("\n%d %d %d\n", depth(1), depth(1000), depth(0));
    i = 0;
    while (1) {
        if (++i > 5)
            break;
    }
    for (;;) {
        i += 10;
        if (i > 40)
            break;
    }
    printf("%d\n", i);
    /* "not" in front of && and ||: what is left when the rest is not run */
    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++) {
            printf("%d%d%d%d", !same(i) || same(j), !same(i) && same(j), !i || !j, !i && !j || j);
            if (!same(i) || same(j))
                printf("a");
            if (!same(i) && same(j))
                printf("b");
            if (!same(i) || (j && same(j)))
                printf("c");
            if (i == 9 || !same(j) || j == 7)
                printf("d");
            printf(" ");
        }
    printf("\n");
    return 0;
}
