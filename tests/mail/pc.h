/* What mail.cpp takes from LinCPC, on Linux: so that tests/mail.py can build it with g++
 * (g++ -include tests/mail/pc.h, LinCPC's #include lines taken out). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <sys/time.h>
#define COOKED 7
#define TIOCGTTY 7
#define SI_TERM 2
struct lc_time {
    int year;
    char month, day, hour, minute, second, source;
};
static int gettime(struct lc_time *t)
{
    time_t now = 1765789246;            /* Mon, 15 Dec 2025 09:00:46: the tests want the same text each time */
    struct tm *g = gmtime(&now);
    t->year = g->tm_year + 1900;
    t->month = g->tm_mon + 1;
    t->day = g->tm_mday;
    t->hour = g->tm_hour;
    t->minute = g->tm_min;
    t->second = g->tm_sec;
    t->source = 0;
    return 0;
}
static int lseek(int fd, unsigned p) { return (int)lseek(fd, (off_t)p, SEEK_SET); }
static int ttymode(int, int) { return 0; }
static void rerun(const char *) { _exit(3); }   /* (mail --serve: LinCPC's only) */
static int resolve(const char *h, char *a)
{
    struct hostent *e = gethostbyname(h);
    if (!e)
        return -1;
    memcpy(a, e->h_addr, 4);
    return 0;
}
static int socket(int) { return socket(AF_INET, SOCK_STREAM, 0); }
static int connect(int s, const char *a, int port)
{
    struct sockaddr_in sa = {};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    memcpy(&sa.sin_addr, a, 4);
    return connect(s, (struct sockaddr *)&sa, sizeof sa);
}
static int socktimeout(int s, unsigned t)
{
    struct timeval tv = {(long)t / 50, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    return 0;
}
static int sysinfo(int, int, char *) { return -1; }
static long jiffies() { return 123456; }
static void msleep(int ms) { usleep(ms * 1000); }
static void stackguard() {}
#define ioctl(a, b, c) (-1)
#define isatty(fd) 1                    /* (the tests drive the screen through a pipe) */
