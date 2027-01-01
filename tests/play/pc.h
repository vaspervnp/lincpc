/* pc.h - playay and ymopen (sdk/play) on the PC, for tests/playay.py: the chip writes its registers into the file AY_LOG, the
   clock is the test's own (so nothing is late), notes go nowhere; programs of /usr/bin are those of the directory PLAY_BIN */
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
static int g_time;
static long jiffies() { return g_time; }
static int pc_msleep(int ms) { g_time += ms / 20; return 0; }
static int memrun(const char *s, int n, int lo, int hi) { int k = 0; while (k < n && (s[k] & 255) >= lo && (s[k] & 255) <= hi) k++; return k; }
static char *itoa(int v, char *s) { sprintf(s, "%d", v); return s; }
static int pc_open(const char *p, int f, int m) { return open(p, f, m); }
struct lc_stat { unsigned st_size; int st_sizehi; };
static int pc_stat(const char *p, struct lc_stat *t)
{
#undef stat
    struct stat s;
    int r = stat(p, &s);
    t->st_size = s.st_size;
    t->st_sizehi = 0;
    return r;
}
static FILE *g_log;
static long g_left = -1;
static void chip_begin() { g_log = fopen(getenv("AY_LOG"), "wb"); if (getenv("AY_MOST")) g_left = atol(getenv("AY_MOST")); }
static int pc_period(int clock, unsigned v)     /* of this chip, to the nearest: what chip.asm does */
{
    return clock == 0 ? v : clock == 1 ? (v + 1) >> 1 : (v * 9 + 8) >> 4;
}
static void chip_play(char *r, int clock)
{
    int k, v;
    unsigned e = (r[11] & 255) | (unsigned)(r[12] & 255) << 8;
    for (k = 0; k < 6; k += 2) {
        v = pc_period(clock, (r[k] & 255) | (r[k + 1] & 15) << 8);
        r[k] = v;
        r[k + 1] = v >> 8;
    }
    r[6] = pc_period(clock, r[6] & 31);
    e = clock == 0 ? e : clock == 1 ? e >> 1 : (e >> 1) + (e >> 4);
    r[11] = e;
    r[12] = e >> 8;
    for (k = 8; k < 11; k++)
        r[k] &= 31;
    fwrite(r, 1, 14, g_log);
    if (g_left > 0 && !--g_left) {
        fclose(g_log);
        _exit(0);
    }
}
static int pc_spawn(const char *path, const char *args)
{
    char exe[200], a[200], *v[8], *p;
    int n = 0, pid;
    sprintf(exe, "%s%s", getenv("PLAY_BIN"), strrchr(path, '/'));
    strcpy(a, args);
    v[n++] = exe;
    for (p = strtok(a, " "); p; p = strtok(0, " "))
        v[n++] = p;
    v[n] = 0;
    pid = fork();
    if (!pid) {
        execv(exe, v);
        _exit(99);
    }
    return pid;
}
static int pc_exec(const char *path, const char *args) { printf("exec %s %s\n", path, args); exit(0); return 0; }
static int pc_signal(int s, int how) { signal(s, how ? SIG_IGN : SIG_DFL); return 0; }
#define spawn pc_spawn
#define exec pc_exec
#define spawnfd(p, a, f) pc_spawn(p, a)
#define signal pc_signal
static void snd_note(char *, int, int, int, int, int, int) {}
static int snd_play(int, const char *, int) { return 1; }
static int snd_stop(int) { return 0; }
static int snd_close() { return 0; }
#define stat lc_stat
#define msleep pc_msleep
static int lseek(int fd, unsigned p) { return (int)lseek(fd, (off_t)p, SEEK_SET); }
