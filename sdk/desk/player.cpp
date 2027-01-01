// player.cpp - Player: the songs of a folder, one after the other: .ym files, .pt3 modules, Music's .mus (plan item 238)
//
//      deskplayer [FILE|FOLDER]
//
//      on the PC:   tools/lcc.py sdk/desk/player.cpp -o DESKPLR --pages 20
//
// play (sdk/examples/play.cpp) makes the sound, in the background: the music goes on when this window is closed, and a song
// that another window or the shell began can be stopped here. What plays is in /tmp/.playing (sdk/play/song.h) and /tmp/.play.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "filedlg.h"

enum { MOST = 23, NAME = 16, WIDE = 26 };       // songs in the list at once (a list has 24 lines); letters of a line beside it
int g_win, g_list, g_l[4], g_b[5];
char g_dir[64];                         // the folder, with its /
char g_names[MOST * NAME];              // the songs that are shown
int g_n, g_from, g_more;                // so many; so many of the folder's are before them; there are more
int g_sel, g_cur = -1;                  // the song chosen, the one that plays (the folder's, counted from 0)
int g_pid;                              // play, while this program's own runs
int g_then;                             // after a song: 0 the next, 1 the same, 2 nothing
long g_since;                           // since when it is heard, 0: it is not yet
int g_len;                              // its seconds, 0: nobody knows
char g_shown[4][WIDE + 1];
const char *g_words[3] = {"Then: next", "Then: again", "Then: stop"};

int is(const char *f, const char *e)    // f ends with e
{
    int n = strlen(f), k = strlen(e), i;
    if (n <= k)
        return 0;
    for (i = 0; i < k; i++)
        if ((f[n - k + i] | (e[i] == '.' ? 0 : 32)) != e[i])
            return 0;
    return 1;
}

void line(int k, const char *s)         // a line beside the list, if it is another than before
{
    char t[WIDE + 1];
    int n = strlen(s);
    if (n > WIDE)
        n = WIDE;
    memcpy(t, s, n);
    t[n] = 0;
    if (!strcmp(t, g_shown[k]))
        return;
    strcpy(g_shown[k], t);
    ctl_text(g_win, g_l[k], t);
}

// The folder's songs from the from-th on, in the folder's order. at: a name; its number, or -1: it is not there. show 0: only that
int folder(int from, const char *at, int show)
{
    char t[NAME + 4];
    int fd = opendir(g_dir), k = 0, found = -1;
    if (show) {
        g_n = g_more = 0;
        g_from = from;
        list_clear(g_win, g_list);
    }
    while (fd >= 0 && readdir(fd, t)) {
        if (!is(t, ".ym") && !is(t, ".pt3") && !is(t, ".mus"))
            continue;
        if (at && !strcmp(at, t))
            found = k;
        if (show && k >= from) {
            if (g_n < MOST) {
                strcpy(g_names + NAME * g_n++, t);
                list_add(g_win, g_list, t);
            } else
                g_more = 1;
        }
        k++;
    }
    if (fd >= 0)
        close(fd);
    if (show && (g_more || from))
        list_add(g_win, g_list, g_more ? "  more ..." : "  the first ...");
    return found;
}

int run(const char *arg)                // play, without a console and for itself
{
    char f[4];
    f[0] = f[1] = f[2] = 255;
    f[3] = 1;
    return spawnfd("/usr/bin/play", arg, f);
}

void begin(int k)                       // the folder's song k
{
    char arg[100];
    int i;
    if (k < g_from || k >= g_from + g_n)
        folder(k / MOST * MOST, 0, 1);
    if (k < g_from || k >= g_from + g_n)
        return;
    g_cur = g_sel = k;
    strcpy(arg, "-q ");                 // (play itself ends the one before)
    if (g_then == 1)
        strcat(arg, "-r ");
    i = strlen(arg);
    strcat(arg, "\"");
    strcat(arg, g_dir);
    strcat(arg, g_names + NAME * (k - g_from));
    strcat(arg, "\"");
    if (g_pid)
        waitpid(g_pid, WNOHANG);
    unlink("/tmp/.playing");
    g_pid = run(arg);
    g_since = 0;
    g_len = 0;
    line(0, g_names + NAME * (k - g_from));
    line(1, "");
    line(2, g_pid < 0 ? "play is not installed" : "...");
    line(3, "");
    if (g_pid < 0)
        g_pid = 0;
}

void stop()
{
    int pid = run("-s");
    if (pid > 0)
        waitpid(pid, 0);
    if (g_pid)
        waitpid(g_pid, 0);
    g_pid = 0;
    g_cur = -1;
    line(2, "");
    line(3, "");
}

char *clock(char *p, unsigned s)        // 3:07 there: where it ends
{
    *p = 0;
    u_num(p, s / 60);
    p = strchr(p, 0);
    *p++ = ':';
    *p++ = '0' + s % 60 / 10;
    *p++ = '0' + s % 10;
    *p = 0;
    return p;
}

void two(char *p)                       // on two lines
{
    int k = strlen(p);
    if (k > WIDE)
        for (k = WIDE; k && p[k] != ' '; k--)
            ;
    line(3, p[k] ? p + k + 1 : "");
    p[k] = 0;
    line(2, p);
}

// What /tmp/.playing says. A line of it at a time: what goes on, the name, who made it, the seconds. 0: there is none
int told()
{
    char *p = u_buf, *q;
    int fd = open("/tmp/.playing", O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, u_buf, U_BUF - 1), k;
    if (fd >= 0)
        close(fd);
    if (n <= 0)
        return 0;
    u_buf[n] = 0;
    for (k = 0; k < 4 && p; k++, p = q) {
        q = strchr(p, '\n');
        if (q)
            *q++ = 0;
        if (k == 0) {
            if (strcmp(p, "Playing"))
                two(p);                 // (Reading 35%, or why it cannot be played)
            else if (!g_since)
                g_since = jiffies() | 1;
        } else if (k < 3 && *p) {
            char by[WIDE + 4];
            if (strlen(p) > WIDE)
                p[WIDE] = 0;
            strcpy(by, k == 2 ? "by " : "");
            strcat(by, p);
            line(k - 1, by);
        } else if (k == 3)
            g_len = atoi(p);
    }
    return 1;
}

int other()                             // what somebody else began: is it still there?
{
    char b[8];
    int fd = open("/tmp/.play", O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b, 7);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    n = atoi(b);
    return n > 1 && kill(n, 0) == 0;
}

void look()                             // once a second
{
    char t[WIDE + 2], *p;
    int s, k;
    if (g_pid && waitpid(g_pid, WNOHANG) == g_pid) {
        g_pid = 0;
        k = g_cur;
        s = g_since != 0;
        if (!s)
            told();                     // (it could not be played: why)
        g_since = 0;
        if (k < 0)
            return;
        g_cur = -1;
        if (g_then == 0 && (k + 1 < g_from + g_n || g_more))
            begin(k + 1);
        else if (s) {
            line(2, "");
            line(3, "");
        }
        return;
    }
    if (!g_pid && !other()) {
        if (g_since) {
            line(2, "");
            line(3, "");
            g_since = 0;
        }
        return;
    }
    if (!told() && !g_since && (!g_pid || is(g_shown[0], ".mus")))
        g_since = jiffies() | 1;        // (a .mus says nothing of itself)
    if (!g_since)
        return;
    s = (int)((jiffies() - g_since) / 50);
    if (g_len && s >= g_len)
        s = s % g_len;
    p = clock(t, s);
    if (g_len) {
        strcpy(p, " of ");
        clock(p + 4, g_len);
    }
    line(2, t);
    if (!g_len)
        return;
    for (k = 0; k < WIDE - 2; k++)
        t[k] = (long)k * g_len < (long)s * (WIDE - 2) ? '#' : '.';
    t[k] = 0;
    line(3, t);
}

int place(const char *path)             // a song's folder, and it: its number, -1: only a folder
{
    char *p;
    struct stat st;
    int k = stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
    if (strlen(path) > 60)
        return -1;
    strcpy(g_dir, path);
    if (k) {
        if (g_dir[strlen(g_dir) - 1] != '/')
            strcat(g_dir, "/");
        folder(0, 0, 1);
        return -1;
    }
    p = strchr(g_dir, 0);
    while (p > g_dir && p[-1] != '/')
        p--;
    *p = 0;
    path = path + (p - g_dir);
    if (!g_dir[0])
        strcpy(g_dir, "./");
    k = folder(0, path, 0);
    folder(k < 0 ? 0 : k / MOST * MOST, 0, 1);
    return k;
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    char path[64];
    int i, k;
    if (desk_open() < 0) {
        printf("deskplayer: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Player", 10, 26, 55, 92);
    if (g_win < 0)
        return 1;
    g_list = ctl_list(g_win, 1, 3, 24, 9);
    for (i = 0; i < 4; i++)
        g_l[i] = ctl_label(g_win, 27, 4 + 9 * i, i ? "" : "Choose a song");
    g_b[0] = ctl_button(g_win, 27, 43, 13, "Play");
    g_b[1] = ctl_button(g_win, 41, 43, 13, "Stop");
    g_b[2] = ctl_button(g_win, 27, 58, 13, "Next");
    g_b[3] = ctl_button(g_win, 41, 58, 13, g_words[0]);
    g_b[4] = ctl_button(g_win, 27, 73, 27, "Open ...");
    if (argc > 1)
        k = place(argv[1]);
    else {
        k = -1;
        u_home(g_dir);
        if (g_dir[strlen(g_dir) - 1] != '/')
            strcat(g_dir, "/");
        folder(0, 0, 1);
        if (!g_n) {                     // (none there: those that come with Music)
            strcpy(g_dir, "/usr/share/music/");
            folder(0, 0, 1);
        }
    }
    win_show(g_win);
    if (k >= 0)
        begin(k);
    for (;;) {
        i = desk_event(&e, 50);
        if (i < 0)
            break;
        if (!i || e.kind == EV_NONE) {
            look();
            continue;
        }
        if (e.kind == EV_QUIT || e.kind == EV_CLOSE)
            break;                      // (the music goes on)
        if (e.kind == EV_SELECT) {
            if (e.key < g_n)
                begin(g_from + e.key);
            else
                folder(g_more ? g_from + MOST : 0, 0, 1);
        }
        if (e.kind != EV_CLICK)
            continue;
        if (e.ctl == g_b[0] && g_n)
            begin(g_sel);
        else if (e.ctl == g_b[1])
            stop();
        else if (e.ctl == g_b[2] && g_n)
            begin(g_sel + 1 < g_from + g_n || g_more ? g_sel + 1 : 0);
        else if (e.ctl == g_b[3]) {
            g_then = (g_then + 1) % 3;
            ctl_text(g_win, g_b[3], g_words[g_then]);
        } else if (e.ctl == g_b[4]) {
            strcpy(path, g_dir);
            if (strlen(path) > 1)
                path[strlen(path) - 1] = 0;
            if (u_dialog(0, "*", path) > 0) {
                k = place(path);
                if (k >= 0)
                    begin(k);
            }
        }
    }
    win_close(g_win);
    desk_close();
    return 0;
}
