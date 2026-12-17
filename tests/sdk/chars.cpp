// The value of ++, -- and op= on a char is the char that was stored: 255 + 1 is 0, 0 - 1 is
// 255, 250 + 10 is 4 (lcc gave 256, 65535 and 260, and sshd's nonce, counted up with
// if (++iv[i]) break, never carried into its next byte: a wrong tag after its low byte went
// round, plan item 110)
#include <stdio.h>

unsigned char g[8];

void next(unsigned char *iv)            // a big-endian counter of 4 bytes, as sshd's
{
    int i;
    for (i = 3; i >= 0; i--)
        if (++iv[i])
            break;
}

int main()
{
    unsigned char c = 255, d = 0, e = 250, f = 3;
    int a = ++c;
    int b = --d;
    int x = (e += 10);
    int y = (f -= 4);
    printf("pre: %d %d\n", a, b);
    printf("op=: %d %d\n", x, y);
    printf("stored: %d %d %d %d\n", c, d, e, f);
    g[1] = 255;
    printf("array: %d", ++g[1]);
    printf(" %d", g[1]++);
    printf(" %d\n", g[1]);
    unsigned char *p = g + 4;
    *p = 1;
    int p1 = --*p;
    int p2 = --*p;
    printf("pointer: %d %d\n", p1, p2);
    unsigned char iv[4] = {0, 0, 0, 250};
    int n;
    for (n = 0; n < 300; n++)
        next(iv);
    printf("counter: %d %d %d %d\n", iv[0], iv[1], iv[2], iv[3]);
    iv[1] = iv[2] = iv[3] = 255;
    next(iv);
    printf("carry: %d %d %d %d\n", iv[0], iv[1], iv[2], iv[3]);
    int k = 0;
    unsigned char w = 250;
    while (++w)
        k++;
    printf("loop: %d\n", k);
    return 0;
}
