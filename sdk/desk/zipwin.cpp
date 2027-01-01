// zipwin.cpp - Zip: what is in a zip, in a window (plan item 203)
//
//      deskzip [file.zip]
//
//      on the PC:   tools/lcc.py sdk/desk/zipwin.cpp -o DESKZIP --pages 28
//
// It reads the zip's directory itself; unzip takes files out and zip puts them in, run without a
// console while the pointer is an hourglass, and the last line they write is shown. All takes everything
// out into a directory beside the zip, with its name; Take out puts one file beside the zip; Open has it
// opened from /tmp by the program that opens such files (opener.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "opener.h"
#include "filedlg.h"

enum { NMAX = 72, NAME = 40, COLS = 75, ROWS = 17, C0 = 44, R0 = 14 };
char g_name[NMAX][NAME];
long g_size[NMAX];
int g_n, g_more, g_top, g_sel = -1;     // g_more: so many entries more than there is room for
int g_cols = C0, g_rows = R0;
char g_path[64], g_log[16];
int g_win, g_grid, g_bar, g_say, g_b[5];

void say(const char *s)
{
    ctl_text(g_win, g_say, s);
}

unsigned get2(const char *p)
{
    return p[0] | p[1] << 8;
}

int read_zip()                          // its directory: 0, or -1: it is no zip
{
    struct stat st;
    char b[128];
    g_n = g_more = g_top = 0;
    g_sel = -1;
    int fd = open(g_path, O_RDONLY, 0);
    if (fd < 0 || stat(g_path, &st) < 0)
        return -1;
    long size = st.st_size + ((long)st.st_sizehi << 16), from = size > 280 ? size - 280 : 0;
    lseekl(fd, from);
    int n = read(fd, u_buf, 280), i = n - 22;
    while (i >= 0 && memcmp(u_buf + i, "PK\5\6", 4))
        i--;
    if (i < 0) {
        close(fd);
        return -1;
    }
    int count = get2(u_buf + i + 10);
    long at = *(long *)(u_buf + i + 16);
    while (count-- > 0) {
        lseekl(fd, at);
        if (read(fd, b, 46) != 46 || memcmp(b, "PK\1\2", 4))
            break;
        int nl = get2(b + 28);
        at += 46 + nl + get2(b + 30) + get2(b + 32);
        if (g_n == NMAX) {
            g_more++;
            continue;
        }
        g_size[g_n] = *(long *)(b + 24);
        memset(g_name[g_n], 0, NAME);
        if (nl > 0 && nl < NAME) {
            read(fd, g_name[g_n], nl);
            if (g_name[g_n][nl - 1] == '/')     // (a directory has nothing of its own)
                continue;
        } else {                        // (too long to be named to unzip: its beginning, and ...)
            read(fd, g_name[g_n], NAME - 4);    // (or a damaged zip)
            strcpy(g_name[g_n] + NAME - 4, "...");
        }
        g_n++;
    }
    close(fd);
    return 0;
}

void show()
{
    char t[COLS + 1];
    for (int r = 0; r < g_rows; r++) {
        int i = g_top + r;
        memset(t, ' ', g_cols);
        t[g_cols] = 0;
        if (i < g_n) {
            char num[12];
            int n = strlen(g_name[i]), k = 11;
            long v = g_size[i];
            num[11] = 0;
            do {
                num[--k] = '0' + (int)(v % 10);
                v /= 10;
            } while (v);
            t[0] = icon_char(ICON_FILE);
            if (n > g_cols - 12)
                n = g_cols - 12;
            memcpy(t + 3, g_name[i], n);
            memcpy(t + g_cols - 1 - strlen(num + k), num + k, strlen(num + k));
        }
        if (g_cols > 56) {
            grid_put(g_win, g_grid, r, 56, t + 56);
            t[56] = 0;
        }
        grid_put(g_win, g_grid, r, 0, t);
    }
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows);
}

void count()                            // how many files there are, on the line at the bottom
{
    char t[34];
    t[0] = 0;
    u_num(t, g_n + g_more);
    strcat(t, g_n + g_more == 1 ? " file" : " files");
    if (g_more)
        strcat(t, " (not all are shown)");
    say(t);
}

void again()                            // the zip has changed, or is another one
{
    int bad = read_zip() < 0;
    u_title(g_win, "Zip", g_path);
    show();
    if (!g_path[0])
        say("File: Open a zip, or a New one");
    else if (bad)
        say("Nothing is in it yet");
    else
        count();
}

// zip or unzip with these arguments, until it has ended: 1 it went well. Its last line is shown
int g_quit;
int does(const char *prog, const char *args)
{
    char fds[4];
    struct DeskEvent e;
    int st = -1, log = open(g_log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    desk_busy(1);
    say("...");
    fds[0] = 255;
    fds[1] = fds[2] = log;
    fds[3] = 0;
    int pid = log < 0 ? -1 : spawnfd(prog, args, fds);
    if (pid > 0)
        while (waitpid(pid, WNOHANG) == 0)
            if (desk_event(&e, 10) < 0) {
                g_quit = 1;
                break;
            }
    if (log >= 0)
        close(log);
    desk_busy(0);
    if (pid < 0) {
        say("zip and unzip are not there");
        return 0;
    }
    log = open(g_log, O_RDONLY, 0);     // (the end of what it wrote)
    int n = 0, k;
    while (log >= 0 && (k = read(log, u_buf + n, U_BUF - n)) > 0) {
        n += k;
        if (n > U_BUF - 100) {
            memcpy(u_buf, u_buf + n - 100, 100);
            n = 100;
        }
    }
    if (log >= 0)
        close(log);
    unlink(g_log);
    while (n > 0 && u_buf[n - 1] == '\n')
        n--;
    u_buf[n] = 0;
    char *l = u_buf + n;
    while (l > u_buf && l[-1] != '\n')
        l--;
    st = *l >= '1' && *l <= '9';        // ("3 files taken out", "1 put in, 4 in it")
    l[32] = 0;
    say(l);
    return st;
}

char g_arg[200];
void arg(const char *a, int q)          // one more argument, in quotes if q
{
    if (g_arg[0])
        strcat(g_arg, " ");
    if (q) strcat(g_arg, "\"");
    strcat(g_arg, a);
    if (q) strcat(g_arg, "\"");
}

int chosen()
{
    if (g_sel < 0 || g_sel >= g_n) {
        say("Choose a file first");
        return 0;
    }
    if (!strcmp(g_name[g_sel] + NAME - 4, "...")) {
        say("Its name is too long: All");
        return 0;
    }
    return 1;
}

void beside(char *to)                   // the directory the zip is in
{
    strcpy(to, g_path);
    int n = strlen(to);
    while (n > 1 && to[n - 1] != '/')
        n--;
    to[n > 1 ? n - 1 : 1] = 0;
}

void act(int what)                      // 0 Open, 1 Take out, 2 All, 3 Add, 4 Remove
{
    char p[64];
    if (!g_path[0]) {
        say("File: Open a zip, or a New one");
        return;
    }
    g_arg[0] = 0;
    if (what == 0) {
        if (!chosen())
            return;
        arg("-o -d /tmp/zip", 0);
        arg(g_path, 1);
        arg(g_name[g_sel], 1);
        if (does("/usr/bin/unzip", g_arg)) {
            char f[64];
            strcpy(f, "/tmp/zip/");
            strcat(f, g_name[g_sel]);
            u_open(f);
        }
    } else if (what == 1 || what == 2) {
        if (what == 1) {
            if (!chosen())
                return;
            beside(p);
        } else {
            strcpy(p, g_path);
            p[strlen(p) - 4] = 0;       // (without .zip)
        }
        arg("-d", 0);
        arg(p, 1);
        arg(g_path, 1);
        if (what == 1)
            arg(g_name[g_sel], 1);
        does("/usr/bin/unzip", g_arg);
    } else if (what == 3) {
        p[0] = 0;
        beside(p);
        if (u_dialog(0, "*", p) <= 0)
            return;
        arg(g_path, 1);
        arg(p, 1);
        if (does("/usr/bin/zip", g_arg)) {
            read_zip();
            show();
        }
    } else if (chosen()) {
        arg("-d", 0);
        arg(g_path, 1);
        arg(g_name[g_sel], 1);
        if (does("/usr/bin/zip", g_arg)) {
            read_zip();
            show();
        }
    }
}

void choose(int i)
{
    if (i < 0 || i >= g_n)
        return;
    int top = g_top;
    g_sel = i;
    if (i < g_top)
        g_top = i;
    if (i >= g_top + g_rows)
        g_top = i - g_rows + 1;
    if (top != g_top)
        show();
    else
        grid_mark(g_win, g_grid, g_sel - g_top);
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskzip: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_log, "/tmp/.dz");
    u_num(g_log, getpid());
    g_win = win_new("Zip", 14, 8, C0 + 5, 16 + R0 * 7 + 12);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "File|New|Open|Quit");
    const char *names[5] = {"Open", "Take out", "All", "Add", "Remove"};
    int x = 1;
    for (int k = 0; k < 5; k++) {
        int w = strlen(names[k]) + 2 + (k == 0 || k == 3);      // (Greek needs a letter more: plan item 248)
        g_b[k] = ctl_button(g_win, x, 1, w, names[k]);
        x += w + 1;
    }
    g_grid = ctl_grid(g_win, 1, 15, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 15, R0 * 7);
    g_say = ctl_label(g_win, 1, 17 + R0 * 7, "");
    if (argc > 1 && strlen(argv[1]) < 64)
        strcpy(g_path, argv[1]);
    again();
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE) {
            g_cols = e.ctl - 5;
            g_rows = (e.key - 28) / 7;
            if (g_cols > COLS) g_cols = COLS;
            if (g_cols < 20) g_cols = 20;
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 4) g_rows = 4;
            ctl_place(g_win, g_grid, 1, 15, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, 15, 2, g_rows * 7);
            ctl_place(g_win, g_say, 1, 17 + g_rows * 7, 0, 0);
            if (g_top > g_n - g_rows) g_top = g_n - g_rows;
            if (g_top < 0) g_top = 0;
            show();
        } else if (e.kind == EV_CLICK) {
            for (int k = 0; k < 5; k++)
                if (e.ctl == g_b[k])
                    act(k);
        } else if (e.kind == EV_MENU) {
            if (e.key == 2)
                break;
            char p[64];
            strcpy(p, g_path);
            if (u_dialog(e.key == 0, "zip", p) > 0) {
                strcpy(g_path, p);
                again();
            }
        } else if (e.kind == EV_SCROLL) {
            int top = g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                               : e.key == SCROLL_PAGEUP ? -(g_rows - 1) : g_rows - 1);
            if (top > g_n - g_rows) top = g_n - g_rows;
            if (top < 0) top = 0;
            if (top != g_top) {
                g_top = top;
                show();
            }
        } else if (e.kind == EV_GRID) {
            int i = g_top + e.key;
            if (i == g_sel)
                act(0);                 // a second click opens it
            else
                choose(i);
        } else if (e.kind == EV_KEY)
            for (char *p = e.text; *p; p++)
                if (p[0] == 27 && p[1] == '[' && p[2]) {
                    p += 2;
                    if (*p == 'A')
                        choose(g_sel > 0 ? g_sel - 1 : 0);
                    else if (*p == 'B')
                        choose(g_sel + 1 < g_n ? g_sel + 1 : g_sel);
                } else if (*p == 13)
                    act(0);
    }
    if (!g_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
