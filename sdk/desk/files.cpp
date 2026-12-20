// files.cpp - Files: the directories in a window of the desktop (desktop.md, plan item 87)
//
//      deskfiles [directory]
//
//      on the PC:   tools/lcc.py sdk/desk/files.cpp -o DESKFILES --pages 16
//
// A grid lists the directory: directories first, with a /, then files with their size. A click
// chooses a line; a second click on it (or Open, or RETURN) opens it: a directory is shown, a file
// goes to Notepad (a .md file to Markdown, a .xlsx one to Spreadsheet, a .docx one to Document, when they are installed). Parent goes up, Home to the user's home; the cursor keys move the choice and
// the list follows it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#include "util.h"

enum { NMAX = 80, COLS = 40, ROWS = 16 };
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
    for (int r = 0; r < ROWS; r++) {
        int i = g_top + r;
        memset(t, ' ', COLS);
        t[COLS] = 0;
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
                memcpy(t + COLS - 1 - strlen(num), num, strlen(num));
            }
        }
        grid_put(g_win, g_grid, r, 0, t);
    }
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + ROWS ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, ROWS);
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
    if (i >= g_top + ROWS)
        g_top = i - ROWS + 1;
    if (top != g_top)
        show();
    else
        grid_mark(g_win, g_grid, g_sel - g_top);
}

int ext(const char *f, const char *e)   // f ends with e (e in small letters)
{
    int n = strlen(f), k = strlen(e);
    if (n <= k)
        return 0;
    for (int i = 0; i < k; i++)
        if ((f[n - k + i] | (e[i] == '.' ? 0 : 32)) != e[i])
            return 0;
    return 1;
}

void open_sel()
{
    if (g_sel < 0 || g_sel >= g_n)
        return;
    char full[80];
    join(full, g_path, g_name[g_sel]);
    if (g_dir[g_sel])
        go(full);
    else {                              // .md to Markdown, .xlsx to Spreadsheet, .docx to Document,
        struct stat st;                 // if they are there; the rest to Notepad
        if (ext(full, ".md") && stat("/usr/bin/deskmd", &st) == 0)
            spawn("/usr/bin/deskmd", full);
        else if (ext(full, ".xlsx") && stat("/usr/bin/deskcalc", &st) == 0)
            spawn("/usr/bin/deskcalc", full);
        else if (ext(full, ".docx") && stat("/usr/bin/deskdoc", &st) == 0)
            spawn("/usr/bin/deskdoc", full);
        else
            spawn("/usr/bin/desknote", full);
    }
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
    g_win = win_new("Files", 10, 4, COLS + 5, 28 + ROWS * 7 + 10);
    ctl_icon(g_win, 1, 2, ICON_FOLDER);
    g_where = ctl_label(g_win, 4, 2, "");
    int up = ctl_button(g_win, 1, 12, 10, "Parent");
    int home = ctl_button(g_win, 12, 12, 8, "Home");
    int open_b = ctl_button(g_win, 21, 12, 8, "Open");
    g_grid = ctl_grid(g_win, 1, 27, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 27, ROWS * 7);
    g_info = ctl_label(g_win, 1, 28 + ROWS * 7, "");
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
        if (e.kind == EV_CLICK) {
            if (e.ctl == up)
                parent();
            else if (e.ctl == home) {
                char h[64];
                u_home(h);
                go(h);
            } else if (e.ctl == open_b)
                open_sel();
        } else if (e.kind == EV_SCROLL) {
            int top = g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                               : e.key == SCROLL_PAGEUP ? -(ROWS - 1) : ROWS - 1);
            if (top > g_n - ROWS) top = g_n - ROWS;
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
