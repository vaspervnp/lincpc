// the library's routines for Greek text and for counting bytes (libx.asm, lcc only: plan item 128)
// expect: 6:61 93 ce 20 62 86 | 6 9:61 ce 93 cf 8e 20 62 ce 86 | 2 3| 2 3| -1 -1| 3 0 3
// expect: 6 0 3 0
// expect: 6 0 -1 -1 -1 -1 -1 | 255 340 -1 254 94
#include <stdio.h>
#include <string.h>
int main()
{
    char t[64], u[80];
    strcpy(t, "a\xCE\x93\xCF\x8E b\xCE\x86");
    int n = grpack(t, strlen(t));
    printf("%d:", n);
    for (int i = 0; i < n; i++) printf("%x ", t[i] & 255);
    t[n] = 0;
    int r = grunpack(u, t, 255, 55);
    printf("| %d %d:", r & 255, (r >> 8) & 255);
    for (int i = 0; u[i]; i++) printf("%x ", u[i] & 255);
    r = grunpack(u, t, 255, 4);
    printf("| %d %d", r & 255, (r >> 8) & 255);
    r = grunpack(u, t, 2, 55);
    printf("| %d %d", r & 255, (r >> 8) & 255);
    strcpy(t, "x\xC3\xA9y");
    printf("| %d", grpack(t, 4));
    strcpy(t, "x\xCE");
    printf(" %d", grpack(t, 2));
    printf("| %d %d %d", memcount("a\nb\n\nc", 6, '\n'), memcount("abc", 0, 'a'), memcount("aaa", 3, 'a'));
    printf("\n%d %d %d %d\n", memcspn("plain *x", 8, "\\`*_"), memcspn("_a", 2, "\\`*_"), memcspn("abc", 3, "*"),
           memcspn("abc", 0, "*"));
    // memfindi (sbhelp's search, plan items 165 and 166): small letters looked for, capitals
    // found; at the start, at the very end, over the end (no), past a round of 256 bytes
    char big[600];
    memset(big, 'x', 600);
    memcpy(big + 255, "Wall", 4);
    memcpy(big + 596, "WALL", 4);
    printf("%d %d %d %d %d %d %d | %d %d %d %d %d\n", memfindi("Hello World", 11, "world"), memfindi("Hello World", 11, "hello"),
           memfindi("Hello World", 10, "d"), memfindi("abc", 3, "abcd"), memfindi("abc", 0, "a"), memfindi("x@y[z", 5, "{z"),
           memfindi("abc", 3, ""), memfindi(big, 600, "wall"), memfindi(big + 256, 344, "wall"),
           memfindi(big + 256, 343, "wall"), memfindi(big + 1, 258, "w"), memfindi(big + 500, 100, "xxw"));
    return 0;
}
