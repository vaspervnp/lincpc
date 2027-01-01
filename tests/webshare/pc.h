/* pc.h - webshare (sdk/webshare/webshare.cpp) on the PC, for tests/webshare.py: LinCPC's calls made of the PC's.
   WEBSHARE_BOARD=1: as on the M4 Board, where the socket that listens becomes the connection, and who else has come
   to it is cut off. WEBSHARE_ROOM=N: files take N bytes and no more. */
#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>

enum { FS_M4FS = 7 };
#define strerror_r(e, to, n) snprintf(to, n, "%s", strerror(e))

struct lc_stat {
    unsigned st_mode, st_size, st_sizehi, st_time, st_date, st_uid;
    int st_fs;
};
static int lc_stat(const char *path, struct lc_stat *to)
{
    struct stat s;
    struct tm t;
    if (stat(path, &s) < 0)
        return -1;
    localtime_r(&s.st_mtime, &t);
    to->st_mode = s.st_mode;
    to->st_uid = s.st_uid;
    to->st_size = s.st_size & 0xFFFF;
    to->st_sizehi = s.st_size >> 16;
    to->st_time = t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec >> 1;
    to->st_date = (t.tm_year - 80) << 9 | (t.tm_mon + 1) << 5 | t.tm_mday;
    to->st_fs = strstr(path, "/ram") ? 1 : FS_M4FS;
    return 0;
}
#define stat lc_stat

static int pc_lines = setvbuf(stdout, 0, _IOLBF, 0);  /* (what it says goes out line by line, to a pipe too) */
static DIR *pc_dir;
static int pc_opendir(const char *path) { pc_dir = opendir(path); return pc_dir ? 9999 : -1; }
static int pc_readdir(int, char *name)
{
    struct dirent *e;
    do
        e = readdir(pc_dir);
    while (e && strlen(e->d_name) > 14);
    if (e)
        strcpy(name, e->d_name);
    return e != 0;
}
static int pc_close(int fd) { return fd == 9999 ? closedir(pc_dir) : close(fd); }

static int pc_socket(int)
{
    int s = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    signal(SIGPIPE, SIG_IGN);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    return s;
}
static int pc_bind(int s, int port)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return bind(s, (struct sockaddr *)&a, sizeof a);
}
static int pc_accept(int s)
{
    struct pollfd p = {s, POLLIN, 0};
    int c;
    if (poll(&p, 1, 10) < 1) {
        errno = ETIMEDOUT;
        return -1;
    }
    c = accept(s, 0, 0);
    if (c >= 0 && getenv("WEBSHARE_BOARD")) {
        dup2(c, s);
        close(c);
        c = s;
    }
    return c;
}
static int pc_socktimeout(int s, unsigned ticks)
{
    struct timeval t = {ticks / 50, ticks % 50 * 20000};
    return setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
}
static int pc_read(int fd, char *to, int n)
{
    n = read(fd, to, n);
    if (n < 0 && errno == EAGAIN)
        errno = ETIMEDOUT;
    return n;
}
static long pc_room = -1;
static int pc_write(int fd, const char *b, int n)
{
#undef stat
    struct stat t;
#define stat lc_stat
    if (getenv("WEBSHARE_ROOM") && fstat(fd, &t) == 0 && S_ISREG(t.st_mode)) {
        if (pc_room < 0)
            pc_room = atol(getenv("WEBSHARE_ROOM"));
        if (t.st_size + n > pc_room) {
            errno = ENOSPC;
            return -1;
        }
    }
    return write(fd, b, n);
}
static unsigned long free_k() { return 523; }
static unsigned noise() { static unsigned n = 7; n = n * 69069 + 1; return n >> 8 & 0x7FFF; }
static int my_address(char *to) { strcpy(to, "127.0.0.1"); return 0; }
static int msleep(int ms) { return usleep(ms * 1000); }
static int listen(int s) { return listen(s, 1); }
#define opendir pc_opendir
#define readdir pc_readdir
#define close pc_close
#define socket pc_socket
#define bind pc_bind
#define accept pc_accept
#define socktimeout pc_socktimeout
#define read pc_read
#define write pc_write
