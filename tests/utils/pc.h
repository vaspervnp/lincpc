/* pc.h - find, sort, diff and man (sdk/utils, sdk/man) on the PC, for tests/utils.py: LinCPC's calls of the PC's */
#include <dirent.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>

#define strerror_r(e, to, n) snprintf(to, n, "%s", strerror(e))

struct lc_stat { unsigned st_mode, st_uid, st_gid, st_size, st_sizehi, st_time, st_date; };
static int lc_stat(const char *path, struct lc_stat *to)
{
    struct stat s;
    struct tm t;
    if (stat(path, &s) < 0)
        return -1;
    localtime_r(&s.st_mtime, &t);
    to->st_mode = s.st_mode;
    to->st_uid = s.st_uid;
    to->st_gid = s.st_gid;
    to->st_size = s.st_size & 0xFFFF;
    to->st_sizehi = s.st_size >> 16;
    to->st_time = t.tm_hour << 11 | t.tm_min << 5 | t.tm_sec >> 1;
    to->st_date = (t.tm_year - 80) << 9 | (t.tm_mon + 1) << 5 | t.tm_mday;
    return 0;
}
#define stat lc_stat

struct lc_time { int year; char month, day, hour, minute, second, source; };
static int gettime(struct lc_time *to)          /* TODAY=270131: another day, for backup */
{
    time_t now = time(0);
    struct tm *t = localtime(&now);
    const char *d = getenv("TODAY");
    int v = d ? atoi(d) : 0;
    to->year = d ? 2000 + v / 10000 : t->tm_year + 1900;
    to->month = d ? v / 100 % 100 : t->tm_mon + 1;
    to->day = d ? v % 100 : t->tm_mday;
    to->hour = t->tm_hour;
    to->minute = t->tm_min;
    to->second = t->tm_sec;
    to->source = 1;
    return 0;
}
#define lseekl(fd, at) lseek(fd, at, SEEK_SET)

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
static int memsum(const char *s, int n)
{
    unsigned v = 0;
    for (int i = 0; i < n; i++)
        v = v * 31 + (unsigned char)s[i];
    return v & 0xFFFF;
}
static char *itoa(int n, char *to) { sprintf(to, "%d", n); return to; }
enum { COOKED = 1, TIOCGTTY = 6, SI_TERM = 7 };
static int ttymode(int, int) { return 0; }
static int sysinfo(int, int, char *to)          /* WIDTH x 10 rows: the tests' terminal */
{
    to[1] = atoi(getenv("WIDTH"));
    to[2] = 11;
    return 0;
}
static int pc_ioctl(int, int, int) { return 1; }
static int pc_isatty(int) { return getenv("WIDTH") != 0; }
static int pc_open(const char *path, int flags, int mode)       /* the keys: from the standard input */
{
    return strcmp(path, "/dev/tty") ? open(path, flags, mode) : 0;
}
#define ioctl pc_ioctl
#define isatty pc_isatty
#define open pc_open
static int pc_spawned;
static int spawn(const char *, const char *arg)         /* sh -c "..." */
{
    char c[300];
    snprintf(c, sizeof c, "sh %s", arg);
    pc_spawned = system(c);
    return 77;
}
static int pc_wait(int *st) { *st = pc_spawned; return 77; }
#define opendir pc_opendir
#define readdir pc_readdir
#define close pc_close
#define wait pc_wait
