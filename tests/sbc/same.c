/* same A B N: is B what A has from byte N on? (tests/sbc.py: a file of a disc is whole records, so what is behind A's end
   in B does not count) */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
char a[128], b[128];
int main(int argc, char **argv)
{
    int f = open(argv[1], O_RDONLY, 0), g = open(argv[2], O_RDONLY, 0), n, k;
    unsigned at = atoi(argv[3]);
    lseek(f, at);
    while ((n = read(f, a, 128)) > 0) {
        for (k = 0; k < n; k += read(g, b + k, n - k))
            ;
        for (k = 0; k < n; k++)
            if (a[k] != b[k]) {
                printf("byte %u: %d, %d\n", at + k, a[k] & 255, b[k] & 255);
                return 1;
            }
        at += n;
    }
    printf("the same\n%u bytes\n", at);
    return 0;
}
