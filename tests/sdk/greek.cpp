// the library's routines for Greek text and for counting bytes (libx.asm, lcc only: plan item 128)
// expect: 6:61 93 ce 20 62 86 | 6 9:61 ce 93 cf 8e 20 62 ce 86 | 2 3| 2 3| -1 -1| 3 0 3
// expect: 6 0 3 0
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
    return 0;
}
