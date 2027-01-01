/* pc.h - lpr (sdk/print) on the PC, for tests/print.py: LinCPC's calls of the PC's */
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <dirent.h>
#include <unistd.h>
#define strerror_r(e, to, n) snprintf(to, n, "%s", strerror(e))
struct lc_stat { unsigned st_mode, st_size, st_sizehi; };
static int lc_stat(const char *path, struct lc_stat *to)
{
    struct stat s;
    if (stat(path, &s) < 0)
        return -1;
    to->st_mode = s.st_mode;
    to->st_size = s.st_size & 0xFFFF;
    to->st_sizehi = s.st_size >> 16;
    return 0;
}
#define stat lc_stat
static char *itoa(int n, char *to) { sprintf(to, "%d", n); return to; }
static int pc_opendir(const char *) { return -1; }      /* (the queue is LinCPC's) */
static int pc_readdir(int, char *) { return 0; }
static int spawnfd(const char *, const char *, const char *) { return -1; }
static int pc_seek(int fd, long at) { return lseek(fd, at, SEEK_SET) < 0 ? -1 : 0; }
#define opendir pc_opendir
#define readdir pc_readdir
#define lseek pc_seek
#define waitpid(p, f) waitpid(p, 0, f)
