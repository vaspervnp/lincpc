// cmp A B: 0, if B begins with all of A (tests/asm.py: what comes from a disc is filled up to 128 bytes)
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
char a[256], b[256];
int main(int c, char **v)
{
    int f = open(v[1], O_RDONLY, 0), g = open(v[2], O_RDONLY, 0), n, m;
    if (f < 0 || g < 0) return 2;
    for (;;) {
        n = read(f, a, 256); m = read(g, b, 256);
        if (n > m || memcmp(a, b, n)) return 1;
        if (n <= 0) return 0;
    }
}
