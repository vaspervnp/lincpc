/* pc.h - Web (sdk/desk/web.cpp) on the PC, for tests/webpic.py: the network as the PC has it
   (tests/browse/pc.h), gifpic as a program of the PC, and in the desktop's place a desk_sys that
   writes down what it is sent and hands out the keys of a script.

   WEB_LOG     the file that gets a line for every message Web sends: its letter, its bytes in hex
   WEB_KEYS    the keys, a word each: RET, UP, DOWN, LEFT, RIGHT, ESC, or the characters themselves. A key is
               given only when Web waits for one (not while a page loads), to the window opened
               last that is still open; after the last, the desktop ends (EV_QUIT)
   WEB_GIFPIC  gifpic, built for the PC
   WEB_WEBPASS what is run for webpass (none: there is no such program) */
#include "../browse/pc.h"
#include <errno.h>
#include <sys/stat.h>

/* (what lcc's library has beyond the PC's) */
static int memrun(const char *s, int n, int lo, int hi)
{
    int k = 0;
    while (k < n && (unsigned char)s[k] >= lo && (unsigned char)s[k] <= hi)
        k++;
    return k;
}
static int memsum(const char *s, int n)
{
    unsigned v = 0;
    for (int i = 0; i < n; i++)
        v = v * 31 + (unsigned char)s[i];
    return v & 0xFFFF;
}
static int setnice(int, int) { return 0; }
#define memchr(p, c, n) ((const char *)memchr(p, c, n))

static int pc_status;
static int pc_spawn(const char *prog, const char *args)     /* gifpic or webpass: at once, its status kept for wait */
{
    char c[1024];
    const char *what = strstr(prog, "webpass") ? getenv("WEB_WEBPASS") : getenv("WEB_GIFPIC");
    if (!what)
        return -1;
    snprintf(c, sizeof c, "%s %s 2>/dev/null", what, args);
    pc_status = system(c) ? 1 : 0;
    return 77;
}
static int pc_wait(int *st) { *st = pc_status; return 77; }
#define spawn pc_spawn
#define wait pc_wait

static int dk_next = 1, dk_top[16], dk_n;       /* the windows open, the last on top */
static char dk_reply[4];
static int dk_has;
static char *dk_keys;

static int desk_sys(int op, const void *p, int ticks, int bc)
{
    const unsigned char *m = (const unsigned char *)p;
    if (op == 8)
        return 1;
    if (op == 6) {                              /* a message: written down */
        int n = bc >> 8;
        FILE *f = fopen(getenv("WEB_LOG"), "a");
        fprintf(f, "%c", m[0]);
        for (int i = 1; i < n; i++)
            fprintf(f, " %02x", m[i]);
        fprintf(f, "\n");
        fclose(f);
        if (m[0] == 'W') {                      /* a window: its number is the answer */
            dk_reply[1] = 'w';
            dk_reply[2] = dk_next;
            dk_has = 1;
            dk_top[dk_n++] = dk_next++;
        } else if (m[0] == 'X') {
            for (int i = 0; i < dk_n; i++)
                if (dk_top[i] == m[1]) {
                    memmove(dk_top + i, dk_top + i + 1, (dk_n - i - 1) * sizeof(int));
                    dk_n--;
                    break;
                }
        }
        return 0;
    }
    if (op != 7)
        return 0;
    char *out = (char *)p;
    if (dk_has) {
        dk_has = 0;
        memcpy(out, dk_reply, 3);
        return 3;
    }
    if (ticks == 0)
        return 0;
    if (!dk_keys)
        dk_keys = getenv("WEB_KEYS") ? getenv("WEB_KEYS") : (char *)"";
    while (*dk_keys == ' ')
        dk_keys++;
    out[0] = 0;
    out[2] = dk_n ? dk_top[dk_n - 1] : 0;
    out[3] = 0;
    if (!*dk_keys) {
        out[1] = 'Q';
        return 3;
    }
    char w[16];
    int n = 0;
    while (*dk_keys && *dk_keys != ' ' && n < 15)
        w[n++] = *dk_keys++;
    w[n] = 0;
    const char *t = !strcmp(w, "RET") ? "\r" : !strcmp(w, "UP") ? "\033[A" : !strcmp(w, "DOWN") ? "\033[B"
                    : !strcmp(w, "LEFT") ? "\033[D" : !strcmp(w, "RIGHT") ? "\033[C" : !strcmp(w, "ESC") ? "\033" : w;
    out[1] = 'k';
    out[4] = t[0];
    strcpy(out + 5, t);
    return 5 + strlen(t) + 1;
}
