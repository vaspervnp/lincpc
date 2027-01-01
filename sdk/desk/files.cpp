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
// follows it. Delete puts what is chosen into the bin (bin.h), and Bin shows that: there Restore puts a
// thing back where it was, Delete and Empty take one or all of them away for good. The menu Find starts finder.cpp,
// the menu PC the window with the folder of the PC (pcwin.cpp): Get there puts files into the directory shown here.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>
#define U_BUF 768                       // (/etc/passwd, /proc/mounts, a piece of the bin's index)
#include "util.h"
#include "opener.h"
#include "bin.h"

// The window's size is the user's (plan item 172): 16 rows of 40 columns as it comes, as many as
// fit the window after that, up to the whole desktop's (g_cols x g_rows).
enum { NMAX = 80, COLS = 75, ROWS = 18, C0 = 42, R0 = 16 };
int g_cols = C0, g_rows = R0;
char g_name[NMAX][16];
unsigned g_size[NMAX];
char g_dir[NMAX];                       // 1: a directory
int g_n, g_top, g_sel = -1;
char g_path[64];
int g_win, g_grid, g_where, g_info, g_bar;
int g_b;                                // the first of the six buttons
int g_bin;                              // the list is the bin: g_size is a thing's number there, and g_dir has
                                        // from bit 1 on in which of the bins it is (bin_which)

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

void insert(int at, const char *name, unsigned size, int dir)       // a line of the list, before line at
{
    if (g_n < NMAX)
        g_n++;
    for (int i = g_n - 1; i > at; i--) {
        strcpy(g_name[i], g_name[i - 1]);
        g_size[i] = g_size[i - 1];
        g_dir[i] = g_dir[i - 1];
    }
    strcpy(g_name[at], name);
    g_size[at] = size;
    g_dir[at] = dir;
}

void read_bin()                         // the bins' lists as one, what was deleted last first
{
    char path[BIN_PATH];
    struct stat st;
    int no;
    g_n = 0;
    for (int k = 0; bin_which(k); k++)
        if (bin_open())
            while ((no = bin_line(path))) {
                char *s = path;
                for (char *p = path; *p; p++)
                    if (*p == '/')
                        s = p + 1;
                if (strlen(s) < 16 && bin_stat(no, &st) == 0)
                    insert(0, s, no, k * 2 + ((st.st_mode & S_IFMT) == S_IFDIR));
            }
    g_top = 0;
    g_sel = -1;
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
        while (at > 0 && (g_dir[at - 1] < dir || (g_dir[at - 1] == dir && strcmp(g_name[at - 1], name) > 0)))
            at--;
        insert(at, name, size, dir);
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
            t[0] = icon_char(g_dir[i] & 1 ? ICON_FOLDER : ICON_FILE);
            memcpy(t + 3, g_name[i], n);
            if (g_dir[i] & 1)
                t[3 + n] = '/';
            else if (!g_bin) {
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
    ctl_text(g_win, g_where, g_bin ? "What was deleted" : g_path);
    char info[24];
    strcpy(info, "");
    u_num(info, g_n);
    strcat(info, g_n == 1 ? " entry" : " entries");
    ctl_text(g_win, g_info, info);
}

void buttons()                          // for a directory or the bin, side by side in a narrow window
{
    const char *w = g_bin ? "\010\006\011\001\010\007" : g_cols < C0 ? "\010\006\006\005\010\005" : "\010\006\007\005\010\006";
    for (int k = 0, x = 1; k < 6; k++) {
        if (g_bin && k == 3)
            x = 120;                    // (Zip: out of sight)
        ctl_place(g_win, g_b + k, x, 12, w[k], 0);
        if (g_bin && k == 3)
            x = g_cols < C0 ? 24 : 27;
        else
            x += w[k] + (g_cols >= C0);
    }
    ctl_text(g_win, g_b + 2, g_bin ? "Restore" : "Open");
    ctl_text(g_win, g_b + 5, g_bin ? "Empty" : "Bin");
}

void bin()
{
    g_bin = 1;
    read_bin();
    buttons();
    show();
}

void go(const char *path)
{
    if (strlen(path) < 64)
        strcpy(g_path, path);
    if (g_bin) {
        g_bin = 0;
        buttons();
    }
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
    if (g_bin && bin_which(g_dir[i] >> 1)) {    // where it was
        char path[BIN_PATH], t[34];
        if (!bin_path(g_size[i], path))
            return;
        int n = strlen(path);
        strcpy(t, "was ");
        strcat(t, n > 27 ? ".." : "");
        strcat(t, n > 27 ? path + n - 25 : path);
        ctl_text(g_win, g_info, t);
    }
}

void open_sel()
{
    if (g_sel < 0 || g_sel >= g_n)
        return;
    char full[80];
    if (g_bin)
        return;
    join(full, g_path, g_name[g_sel]);
    if (g_dir[g_sel] && !memcmp(g_name[g_sel], ".trash", 6))
        bin();
    else if (g_dir[g_sel])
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

void size(struct DeskEvent *e)          // the user gave the window another size: the list for it
{
    g_cols = e->ctl - 5;
    g_rows = (e->key - 38) / 7;
    if (g_cols > COLS) g_cols = COLS;
    if (g_cols < 20) g_cols = 20;
    if (g_rows > ROWS) g_rows = ROWS;
    if (g_rows < 2) g_rows = 2;
    buttons();
    ctl_place(g_win, g_grid, 1, 27, g_cols, g_rows);
    ctl_place(g_win, g_bar, g_cols + 2, 27, 2, g_rows * 7);
    ctl_place(g_win, g_info, 1, 28 + g_rows * 7, 0, 0);
    if (g_top > g_n - g_rows) g_top = g_n - g_rows;
    if (g_top < 0) g_top = 0;
    show();
}

int sure(const char *what, const char *more)    // for good? asked in a window: 1 yes
{
    struct DeskEvent e;
    int w = win_new("Delete", 16, 50, 36, 38), yes = 0;
    if (w < 0)
        return 0;
    ctl_label(w, 2, 3, what);
    ctl_label(w, 2, 12, more);
    int b = ctl_button(w, 6, 23, 10, "Delete");
    ctl_button(w, 20, 23, 10, "Keep");
    win_show(w);
    while (desk_event(&e, -1) > 0)
        if (e.win == g_win && e.kind == EV_SIZE)
            size(&e);
        else if (e.win == w && (e.kind == EV_CLICK || e.kind == EV_CLOSE)) {
            yes = e.kind == EV_CLICK && e.ctl == b;
            break;
        }
    win_close(w);
    return yes;
}

void again(int r, int err)              // the list anew where it was; r < 0: why it did not work
{
    char t[40];
    int top = g_top;
    if (g_bin)
        read_bin();
    else
        read_dir();
    g_top = top < g_n ? top : 0;
    show();
    if (r < 0) {
        strerror_r(err, t, 32);
        ctl_text(g_win, g_info, t);
    }
}

// Delete: into the bin; what is there already, or lies on a floppy, goes for good after a question
void delete_sel()
{
    char p[BIN_PATH + 8];
    int r, no = 0;
    if (g_sel < 0 || g_sel >= g_n) {
        ctl_text(g_win, g_info, "Choose what to delete");
        return;
    }
    if (g_bin) {
        no = g_size[g_sel];
        bin_which(g_dir[g_sel] >> 1);
        bin_no(p, no);
    } else {
        join(p, g_path, g_name[g_sel]);
        r = bin_put(p);
        if (r == 0 || errno != EXDEV) {
            again(r, errno);
            if (!r)
                ctl_text(g_win, g_info, "It is in the bin");
            return;
        }
    }
    if (!sure(g_name[g_sel], "goes for good."))
        return;
    desk_busy(1);
    r = bin_wipe(p);
    int err = errno;
    if (no && !r)
        bin_drop(no);
    desk_busy(0);
    again(r, err);
}

void restore_sel()
{
    char path[BIN_PATH];
    if (g_sel < 0 || g_sel >= g_n) {
        ctl_text(g_win, g_info, "Choose what to restore");
        return;
    }
    bin_which(g_dir[g_sel] >> 1);
    int r = bin_back(g_size[g_sel], path), err = errno;
    again(r, err);
    if (r < 0 && err == EEXIST)
        ctl_text(g_win, g_info, "One of that name is there");
}

void empty()
{
    int r = 0, err = 0;
    if (!g_n || !sure("All that is in the bin", "goes for good."))
        return;
    desk_busy(1);
    for (int k = 0; bin_which(k); k++)  // (the bins themselves, with what the list has no room for)
        if (bin_open()) {
            close(bin_fd);
            bin_fd = -1;
            if (bin_wipe(bin_at) < 0) {
                r = -1;
                err = errno;
            }
        }
    desk_busy(0);
    again(r, err);
}

void parent()
{
    if (g_bin) {                        // (back to where one was)
        go(g_path);
        return;
    }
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

// Find (finder.cpp, plan item 245) for a directory, PC (pcwin.cpp, 254) for one or with a file to send
void other(const char *prog, const char *from, const char *name)
{
    char cmd[150];
    struct stat st;
    strcpy(cmd, "/usr/bin/");
    strcat(cmd, prog);
    if (stat(cmd, &st) < 0) {
        ctl_text(g_win, g_info, "It is not installed: see Apps");
        return;
    }
    strcat(cmd, name ? " -s " : " ");
    int n = strlen(cmd);
    if (name)
        join(cmd + n, from, name);
    else
        strcat(cmd, from);
    if (strlen(cmd) < 62)
        desk_run(cmd);
}

void menu(struct DeskEvent *e)
{
    if (!e->ctl)
        other("deskfind", e->key ? "/" : g_path, 0);
    else if (!e->key)
        other("deskpc", g_path, 0);
    else if (g_bin || g_sel < 0 || g_sel >= g_n || (g_dir[g_sel] & 1))
        ctl_text(g_win, g_info, "Choose a file to send");
    else
        other("deskpc", g_path, g_name[g_sel]);
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskfiles: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Files", 10, 4, C0 + 5, 28 + R0 * 7 + 10);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_menu(g_win, "Find|In this directory|Everywhere");
    win_menu(g_win, "PC|Its folder|Send this file");
    g_where = ctl_label(g_win, 1, 2, "");       // (a window has ten controls at most)
    g_b = ctl_button(g_win, 1, 12, 8, "Parent");
    ctl_button(g_win, 10, 12, 6, "Home");
    ctl_button(g_win, 17, 12, 7, "Open");       // (as wide as their Greek names need: plan item 248)
    ctl_button(g_win, 25, 12, 5, "Zip");
    ctl_button(g_win, 31, 12, 8, "Delete");
    ctl_button(g_win, 40, 12, 6, "Bin");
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
        if (e.kind == EV_SIZE)
            size(&e);
        else if (e.kind == EV_MENU)
            menu(&e);
        else if (e.kind == EV_CLICK) {
            int k = e.ctl - g_b;
            if (k == 0)
                parent();
            else if (k == 1) {
                char h[64];
                u_home(h);
                go(h);
            } else if (k == 2 && g_bin)
                restore_sel();
            else if (k == 2)
                open_sel();
            else if (k == 3)
                zip_sel();
            else if (k == 4)
                delete_sel();
            else if (k == 5 && g_bin)
                empty();
            else if (k == 5)
                bin();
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
