/* What irc.cpp takes from LinCPC, on Linux: so that tests/irc.py can build it with g++
 * (g++ -include tests/irc/pc.h, LinCPC's #include lines taken out). The keys come through a pipe
 * and the screen goes to one; the terminal is IRC_COLS columns wide when the test says so. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#define COOKED 7
#define TIOCGTTY 7
#define SI_TERM 2
#undef SOCK_STREAM
#define SOCK_STREAM 1
struct lc_time {
    int year;
    char month, day, hour, minute, second, source;
};
static int gettime(struct lc_time *t)   /* (the tests want the same text each time: 09:05) */
{
    t->year = 2026;
    t->month = 12;
    t->day = 23;
    t->hour = 9;
    t->minute = 5;
    t->second = 0;
    t->source = 0;
    return 0;
}
static int ttymode(int fd, int flags)   /* 16: raw, reads that do not wait: the pipe's O_NONBLOCK */
{
    int f = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, flags == 16 ? f | O_NONBLOCK : f & ~O_NONBLOCK);
    return 0;
}
static int resolve(const char *h, char *a)
{
    struct hostent *e = gethostbyname(h);
    if (!e)
        return -1;
    memcpy(a, e->h_addr, 4);
    return 0;
}
static int socket(int) { return socket(AF_INET, 1 /* the PC's SOCK_STREAM */, 0); }
static int connect(int s, const char *a, int port)
{
    struct sockaddr_in sa = {};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    memcpy(&sa.sin_addr, a, 4);
    return connect(s, (struct sockaddr *)&sa, sizeof sa);
}
static int socktimeout(int, unsigned) { return 0; }
static int sockavail(int s)
{
    int n = 0;
    return ioctl(s, FIONREAD, &n) < 0 ? 0 : n;
}
static int sysinfo(int, int, char *b)   /* SI_TERM: +1 the terminal's columns */
{
    const char *c = getenv("IRC_COLS");
    if (!c)
        return -1;
    b[1] = atoi(c);
    return 0;
}
static void msleep(int ms) { usleep(ms * 1000); }
static int lc_ioctl(int fd, int what, int)      /* TIOCGTTY: the terminal's number; 0: a socket's state */
{
    char c;
    if (what == TIOCGTTY)
        return getenv("IRC_COLS") ? 0 : -1;
    return recv(fd, &c, 1, MSG_PEEK | MSG_DONTWAIT) == 0 ? 3 : 0;
}
#define ioctl lc_ioctl
