// A program that the kernel may keep in memory between its starts (lcc --keep): tests/keep.py.
// It says its word, and a number worked out with the library's long arithmetic and printed with
// its number buffer: both keep scratch in the code, which the next start must find as zeroes.
#include <stdio.h>

long g_n = 100000L;

int main(int argc, char **argv)
{
    g_n = g_n * 3 + argc;
    printf("two %ld\n", g_n);
    return 0;
}
