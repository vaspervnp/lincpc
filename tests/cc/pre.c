/* the preprocessor and what the lexer has to read */
#include <stdio.h>
#include <string.h>
#include <string.h>
#define N 7
#define M (N + 3)   // a comment behind a #define
#define GREETING "hello"
#define LOOP for (i = 0; i < N; i++)
#ifdef NOT_DEFINED
#define N 99
this is not C at all
#else
#define ELSE_SEEN 1
#endif
#ifndef N
#define N 100
#endif
#ifdef __LINCPC__
#define WHERE 1
#else
#define WHERE 1
#endif

/* a comment
   over lines */
int main(void)
{
    int i, s = 0;
    char *t = "one" " two" /* in between */ " three";
    LOOP s += i;
    printf("%d %d %d %d\n", N, M, M * 2, s);
    printf("%s %s %d\n", GREETING, t, ELSE_SEEN + WHERE);
    printf("%d %d %d %d\n", 0x1F, 017, 'A', '\n');
    printf("%d %d %d %d\n", '\\', '\'', '\x41', '\0');
    printf("here \"quoted\" back\\slash %c%c\n", 'o', 'k');   // done
    printf("%d %d\n", strlen("a\tb\x21\n"), 10/2-1);
    printf("%d %d %s\n", '\101', '\7', "\110\151\041 \0617");   // octal: up to three digits
    return 0;
}
