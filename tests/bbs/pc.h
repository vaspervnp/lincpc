/* pc.h - the BBS (sdk/bbs/bbs.cpp) on the PC, for tests/bbs.py: LinCPC's calls made of the PC's. BBS_CONF: where its settings are */
#include "../webshare/pc.h"
#include <sys/wait.h>
typedef unsigned short u16;
enum { TL_NDELAY = 4, COOKED = 7 };
struct lc_time {
    int year;
    char month, day, hour, minute, second, source;
};
static int gettime(struct lc_time *t)
{
    time_t s = time(0);
    struct tm m;
    localtime_r(&s, &m);
    t->year = m.tm_year + 1900;
    t->month = m.tm_mon + 1;
    t->day = m.tm_mday;
    t->hour = m.tm_hour;
    t->minute = m.tm_min;
    t->second = m.tm_sec;
    return 0;
}
static long jiffies()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 50 + t.tv_nsec / 20000000;
}
static char *itoa(int n, char *to) { sprintf(to, "%d", n); return to; }
static long lseek(int fd, long at) { return lseek(fd, at, SEEK_SET); }
static int ttymode(int, int) { return 0; }
