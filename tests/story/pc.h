/* pc.h - the story interpreter on the PC (tests/story.py), after tests/utils/pc.h: what it lacks for this one */
#include <stdlib.h>
enum { TL_NDELAY = 4 };
static int msleep(int) { return 0; }
static long jiffies() { return 12345; }
static int memdiff(const char *a, const char *b, int n)
{
    int k = 0;
    while (k < n && a[k] == b[k])
        k++;
    return k;
}
