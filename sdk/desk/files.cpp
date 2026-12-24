// files.cpp - Files: the directories in a window of the desktop (desktop.md, plan item 87)
//
//      deskfiles [directory]
//
//      on the PC:   tools/lcc.py sdk/desk/files.cpp -o DESKFILES --pages 17
//
// A grid lists the directory: directories first, with a /, then files with their size. A click
// chooses a line; a second click on it (or Open, or RETURN) opens it: a directory is shown, a file
// goes to the program that its name asks for (opener.h), or to Notepad. Zip puts what is chosen into a
// zip beside it. Parent goes up, Home to the user's home; the cursor keys move the choice and the list
// follows it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>
#include "util.h"
#include "opener.h"

// The window's size is the user's (plan item 172): 16 rows of 40 columns as it comes, as many as
// fit the window after that, up to the whole desktop's (g_cols x g_rows).
enum { NMAX = 80, COLS = 75, ROWS = 18, C0 = 40, R0 = 16 };
int g_cols = C0, g_rows = R0;
char g_name[NMAX][16];
unsigned g_size[NMAX];
char g_dir[NMAX];                       // 1: a directory
int g_n, g_top, g_sel = -1;
char g_path[64];
int g_win, g_grid, g_where, g_info, g_bar;

void unum(unsigned v, char *t)          // v in decimal
{
    char r[6];
    int n = 0;
    do {
        r[n++] = '0' + v % 10;
        v /= 10;
    } while (v);
    for (int i = 0; i < n; i++)
        t[i] = r[n - 1 - i];
    t[n] = 0;
}

void join(char *to, const char *dir, const char *name)
{
    strcpy(to, dir);
    if (strcmp(dir, "/"))
        strcat(to, "/");
    strcat(to, name);
}

void read_dir()
{
    g_n = 0;
    int d = opendir(g_path);
    char name[16], full[80];
    struct stat st;
    while (d >= 0 && g_n < NMAX && readdir(d, name)) {
        if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
            continue;
        if (strlen(g_path) + strlen(name) > 76)
            continue;
        join(full, g_path, name);
        int dir = 0;
        unsigned size = 0;
        if (stat(full, &st) == 0) {
            dir = (st.st_mode & S_IFMT) == S_IFDIR;
            size = st.st_sizehi ? 65535 : st.st_size;
        }
        int at = g_n;                   // directories first, each kind in the order of names
        while (at > 0 && (g_dir[at - 1] < dir || (g_dir[at - 1] == dir && strcmp(g_name[at - 1], name) > 0))) {
            strcpy(g_name[at], g_name[at - 1]);
            g_size[at] = g_size[at - 1];
            g_dir[at] = g_dir[at - 1];
            at--;
        }
        strcpy(g_name[at], name);
        g_size[at] = size;
        g_dir[at] = dir;
        g_n++;
    }
    if (d >= 0)
        close(d);
    g_top = 0;
    g_sel = -1;
}

void show()
{
    char t[COLS + 1];
    for (int r = 0; r < g_rows; r++) {
        int i = g_top + r;
        memset(t, ' ', g_cols);
        t[g_cols] = 0;
        if (i < g_n) {
            int n = strlen(g_name[i]);
            t[0] = icon_char(g_dir[i] ? ICON_FOLDER : ICON_FILE);
            memcpy(t + 3, g_name[i], n);
            if (g_dir[i])
                t[3 + n] = '/';
            else {
                char num[8];
                if (g_size[i] == 65535)
                    strcpy(num, ">64K");
                else
                    unum(g_size[i], num);
                memcpy(t + g_cols - 1 - strlen(num), num, strlen(num));
            }
        }
        if (g_cols > 56) {              // (a message holds 56 characters: a wide row in two)
            grid_put(g_win, g_grid, r, 56, t + 56);
            t[56] = 0;
        }
        grid_put(g_win, g_grid, r, 0, t);
    }
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows);
    ctl_text(g_win, g_where, g_path);
    char info[24];
    strcpy(info, "");
    u_num(info, g_n);
    strcat(info, g_n == 1 ? " entry" : " entries");
    ctl_text(g_win, g_info, info);
}

void go(const char *path)
{
    if (strlen(path) < 64)
        strcpy(g_path, path);
    read_dir();
    show();
}

void choose(int i)
{
    if (i < 0 || i >= g_n)
        return;
    g_sel = i;
    int top = g_top;
    if (i < g_top)
        g_top = i;
    if (i >= g_top + g_rows)
        g_top = i - g_rows + 1;
    if (top != g_top)
        show();
    else
        grid_mark(g_win, g_grid, g_sel - g_top);
}

void open_sel()
{
    if (g_sel < 0 || g_sel >= g_n)
        return;
    char full[80];
    join(full, g_path, g_name[g_sel]);
    if (g_dir[g_sel])
        go(full);
    else                                // (the program its name asks for: opener.h)
        u_open(full);
}

// Zip: the file or the directory that is chosen goes into a zip beside it, with its name (plan item 203)
void zip_sel()
{
    char arg[200], zip[80];
    struct DeskEvent e;
    if (g_sel < 0 || g_sel >= g_n) {
        ctl_text(g_win, g_info, "Choose what to zip");
        return;
    }
    join(zip, g_path, g_name[g_sel]);
    if (strlen(zip) > 56)
        return;
    int n = strlen(zip);                // (NAME.txt is NAME.zip)
    for (int k = n - 1; !g_dir[g_sel] && k > 0 && zip[k] != '/'; k--)
        if (zip[k] == '.') {
            zip[k] = 0;
            break;
        }
    strcpy(arg, "\"");
    strcat(arg, zip);
    strcat(arg, ".zip\" \"");
    join(zip, g_path, g_name[g_sel]);
    strcat(arg, zip);
    strcat(arg, "\"");
    char fds[4];
    int no = open("/dev/null", O_RDWR, 0);      // (what it says; closed, its files would have those numbers)
    fds[0] = fds[1] = fds[2] = no;
    fds[3] = 0;
    desk_busy(1);
    int pid = spawnfd("/usr/bin/zip", arg, fds);
    if (no >= 0)
        close(no);
    if (pid > 0)
        while (waitpid(pid, WNOHANG) == 0 && desk_event(&e, 10) >= 0)
            ;
    desk_busy(0);
    char was[16];
    strcpy(was, g_name[g_sel]);
    n = g_top;
    read_dir();
    g_top = n;
    for (int k = 0; k < g_n; k++)
        if (!strcmp(g_name[k], was))
            g_sel = k;
    show();
    if (pid < 0)
        ctl_text(g_win, g_info, "zip is not installed");
}

void parent()
{
    char *s = 0;
    for (char *p = g_path; *p; p++)
        if (*p == '/')
            s = p;
    if (!s)
        return;
    if (s == g_path)
        s[1] = 0;
    else
        *s = 0;
    go(g_path);
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskfiles: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Files", 10, 4, C0 + 5, 28 + R0 * 7 + 10);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    ctl_icon(g_win, 1, 2, ICON_FOLDER);
    g_where = ctl_label(g_win, 4, 2, "");
    int up = ctl_button(g_win, 1, 12, 10, "Parent");
    int home = ctl_button(g_win, 12, 12, 8, "Home");
    int open_b = ctl_button(g_win, 21, 12, 8, "Open");
    int zip_b = ctl_button(g_win, 30, 12, 7, "Zip");
    g_grid = ctl_grid(g_win, 1, 27, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 27, R0 * 7);
    g_info = ctl_label(g_win, 1, 28 + R0 * 7, "");
    if (argc > 1)
        go(argv[1]);
    else {
        char h[64];
        u_home(h);
        go(h);
    }
    win_show(g_win);                    // (with the directory in it: shown first, it was drawn empty
                                        // and then again)
    struct DeskEvent e;
    int esc = 0;
    while (desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE) {        // the user gave the window another size: the list for it
            g_cols = e.ctl - 5;
            g_rows = (e.key - 38) / 7;
            if (g_cols > COLS) g_cols = COLS;
            if (g_cols < 20) g_cols = 20;
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 2) g_rows = 2;
            ctl_place(g_win, g_grid, 1, 27, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, 27, 2, g_rows * 7);
            ctl_place(g_win, g_info, 1, 28 + g_rows * 7, 0, 0);
            if (g_top > g_n - g_rows) g_top = g_n - g_rows;
            if (g_top < 0) g_top = 0;
            show();
        } else if (e.kind == EV_CLICK) {
            if (e.ctl == up)
                parent();
            else if (e.ctl == home) {
                char h[64];
                u_home(h);
                go(h);
            } else if (e.ctl == open_b)
                open_sel();
            else if (e.ctl == zip_b)
                zip_sel();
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
                open_sel();             // a second click opens it
            else
                choose(i);
        } else if (e.kind == EV_KEY)
            for (char *p = e.text; *p; p++) {
                int c = *p & 255;
                if (esc == 2) {
                    esc = 0;
                    if (c == 'A')
                        choose(g_sel > 0 ? g_sel - 1 : 0);
                    else if (c == 'B')
                        choose(g_sel + 1 < g_n ? g_sel + 1 : g_sel);
                } else if (esc == 1)
                    esc = c == '[' ? 2 : 0;
                else if (c == 27)
                    esc = 1;
                else if (c == 13)
                    open_sel();
                else if (c == 127)
                    parent();
            }
    }
    win_close(g_win);
    desk_close();
    return 0;
}
