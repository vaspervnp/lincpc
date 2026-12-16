/* What browse.cpp takes from LinCPC, on Linux: so that tests/browse.py can build it with g++
 * (g++ -include tests/browse/pc.h, LinCPC's #include lines taken out). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/time.h>
#define COOKED 7
#define TIOCGTTY 7
#define SI_TERM 2
#define SI_MEM 0
static int lseek(int fd, unsigned p) { return (int)lseek(fd, (off_t)p, SEEK_SET); }
static int ttymode(int, int) { return 0; }
static int netinfo(char *b) { b[0] = 3; return 0; }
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
static int sysinfo(int what, int, char *b)      /* SI_MEM: the free memory that BROWSE_FREE_K says */
{
    if (what != 0 || !getenv("BROWSE_FREE_K"))
        return -1;
    unsigned pages = (unsigned)atoi(getenv("BROWSE_FREE_K")) * 4;
    memset(b, 0, 16);
    b[4] = pages & 255;                         /* +4: free pool pages, as the kernel puts them */
    b[5] = pages >> 8;
    b[8] = 3;                                   /* +8: processes (what browse 1.2 read by mistake) */
    return 0;
}
static int pc_open(const char *p, int f, int m)  /* the files opened, on stderr when BROWSE_LOG is set */
{
    if (getenv("BROWSE_LOG") && !strstr(p, "/tmp/brw"))
        fprintf(stderr, "open %s\n", p);
    return open(p, f, m);
}
#define open pc_open
static long jiffies() { struct timeval tv; gettimeofday(&tv, 0); return tv.tv_sec * 50L + tv.tv_usec / 20000; }
static void msleep(int ms) { usleep(ms * 1000); }
static void stackguard() {}
#define ioctl(a, b, c) (-1)
