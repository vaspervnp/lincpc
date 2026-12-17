/* The value of ++, -- and op= on a char is the char that was stored: 255 + 1 is 0 (plan item 110:
   lcc gave 256, and sshd's nonce never carried into its next byte) */
#include <stdio.h>

unsigned char g[8];

void next(unsigned char *iv)
{
    int i;
    for (i = 3; i >= 0; i--)
        if (++iv[i])
            break;
}

int main()
{
    unsigned char c = 255, d = 0, e = 250;
    unsigned char iv[4];
    int a, b, x, n;
    a = ++c;
    b = --d;
    x = (e += 10);
    printf("%d %d %d\n", a, b, x);
    g[1] = 255;
    printf("%d\n", ++g[1]);
    iv[0] = 0; iv[1] = 255; iv[2] = 255; iv[3] = 250;
    for (n = 0; n < 10; n++)
        next(iv);
    printf("%d %d %d %d\n", iv[0], iv[1], iv[2], iv[3]);
    return 0;
}
