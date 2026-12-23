// filedlg.cpp - the Open and Save dialog of the desktop's programs (plan item 162)
//
//      deskopen o|s EXT RESULT [file or directory]
//
//      on the PC:   tools/lcc.py sdk/desk/filedlg.cpp -o DESKOPEN --pages 16
//
// One dialog for all of them: a program starts this (u_dialog in filedlg.h) and waits for it. o
// opens a file that is there, s names one to save (asked again before one that is there is
// replaced). The window lists a directory: directories first, then the files whose names end
// with .EXT, the program's kind of file. Type: says which, and the user changes it (TAB, the
// letters, RETURN; * or nothing: every file). A click chooses a line, a second one opens it; the
// cursor keys move the choice. What is typed is the name: a name, or a whole path. The file's
// path is written to RESULT; nothing is written when the dialog is closed or cancelled.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>
#include "util.h"

// The window's size is the user's (plan item 172): the list has the rows that fit above the
// name, the kind and the buttons (10 as the dialog comes, g_rows; up to ROWS).
enum { NMAX = 80, COLS = 40, ROWS = 16, R0 = 10, FLEN = 24, ELEN = 6 };
int g_rows = R0, g_cols = COLS;         // (g_cols: fewer in a narrower window, a desktop of 40 columns)
char g_name[NMAX][16];
char g_dir[NMAX];                       // 1: a directory
int g_n, g_top, g_sel = -1;
char g_path[64];                        // the directory shown
char g_file[FLEN + 2];                  // the name, typed or chosen
char g_ext[ELEN + 2];
int g_save, g_type, g_again;            // s; the keys go to Type:; asked once about replacing
const char *g_res;
int g_win, g_grid, g_where, g_bar, g_lname, g_ltype, g_status;

void join(char *to, const char *dir, const char *name)
{
    strcpy(to, dir);
    if (strcmp(dir, "/"))
        strcat(to, "/");
    strcat(to, name);
}

int every()                             // Type: says every file
{
    return !g_ext[0] || g_ext[0] == '*';
}

int fits(const char *f)                 // f ends with . and the extension, in letters of any case
{
    if (every())
        return 1;
    int n = strlen(f), k = strlen(g_ext);
    if (n <= k + 1 || f[n - k - 1] != '.')
        return 0;
    for (int i = 0; i < k; i++)
        if ((f[n - k + i] | 32) != (g_ext[i] | 32))
            return 0;
    return 1;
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
        int dir = stat(full, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
        if (!dir && !fits(name))
            continue;
        int at = g_n;                   // directories first, each kind in the order of names
        while (at > 0 && (g_dir[at - 1] < dir || (g_dir[at - 1] == dir && strcmp(g_name[at - 1], name) > 0))) {
            strcpy(g_name[at], g_name[at - 1]);
            g_dir[at] = g_dir[at - 1];
            at--;
        }
        strcpy(g_name[at], name);
        g_dir[at] = dir;
        g_n++;
    }
    if (d >= 0)
        close(d);
    g_top = 0;
    g_sel = -1;
}

void typed()                            // the two lines that are typed in: a _ where the keys go
{
    char t[40];
    strcpy(t, "Name: ");
    strcat(t, g_file);
    if (!g_type)
        strcat(t, "_");
    ctl_text(g_win, g_lname, t);
    strcpy(t, "Type: ");
    strcat(t, g_ext);
    if (g_type)
        strcat(t, "_");
    ctl_text(g_win, g_ltype, t);
}

void say(const char *m)
{
    ctl_text(g_win, g_status, m);
}

void show()
{
    char t[COLS + 1];
    for (int r = 0; r < g_rows; r++) {
        int i = g_top + r;
        memset(t, ' ', COLS);
        if (i < g_n) {
            int n = strlen(g_name[i]);
            t[0] = icon_char(g_dir[i] ? ICON_FOLDER : ICON_FILE);
            memcpy(t + 3, g_name[i], n);
            if (g_dir[i])
                t[3 + n] = '/';
        }
        t[g_cols] = 0;                  // (as wide as the grid is)
        grid_put(g_win, g_grid, r, 0, t);
    }
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows);
    ctl_text(g_win, g_where, g_path);
}

void go(const char *path)
{
    if (strlen(path) < 64)
        strcpy(g_path, path);
    read_dir();
    show();
    say(g_n ? "" : every() ? "Nothing here" : "No files of this type here");
}

void choose(int i)
{
    if (i < 0 || i >= g_n)
        return;
    g_sel = i;
    g_again = 0;
    int top = g_top;
    if (i < g_top)
        g_top = i;
    if (i >= g_top + g_rows)
        g_top = i - g_rows + 1;
    if (top != g_top)
        show();
    else
        grid_mark(g_win, g_grid, g_sel - g_top);
    if (!g_dir[i]) {                    // a file: its name is the name
        strcpy(g_file, g_name[i]);
        typed();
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

void done(const char *full)             // the answer, and that is all
{
    int fd = open(g_res, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        write(fd, full, strlen(full));
        close(fd);
    }
    win_close(g_win);
    desk_close();
    exit(0);
}

void accept()                           // RETURN, Open or Save, a second click
{
    char full[96];
    struct stat st;
    if (g_type) {                       // RETURN in Type: the files of that kind
        g_type = 0;
        typed();
        go(g_path);
        return;
    }
    if (!g_file[0]) {
        if (g_sel >= 0 && g_dir[g_sel]) {
            join(full, g_path, g_name[g_sel]);
            go(full);
        } else
            say("Type a name, or choose a file");
        return;
    }
    if (!strcmp(g_file, "..")) {
        g_file[0] = 0;
        typed();
        parent();
        return;
    }
    if (g_file[0] == '/')
        strcpy(full, g_file);
    else
        join(full, g_path, g_file);
    int there = stat(full, &st) == 0;
    if (there && (st.st_mode & S_IFMT) == S_IFDIR) {    // a directory typed: into it
        g_file[0] = 0;
        typed();
        if (strlen(full) < 64)
            go(full);
        return;
    }
    if (g_save && !every()) {           // a name without .something: the program's kind
        const char *b = full;
        for (const char *q = full; *q; q++)
            if (*q == '/')
                b = q + 1;
        if (*b && !strchr(b, '.')) {
            strcat(full, ".");
            strcat(full, g_ext);
            there = stat(full, &st) == 0;
        }
    }
    if (strlen(full) > 62) {
        say("The name is too long");
        return;
    }
    if (!g_save && !there) {
        say("No such file");
        return;
    }
    if (g_save && there && !g_again) {
        say("It is there: Save again replaces it");
        g_again = 1;
        return;
    }
    done(full);
}

void key(int c)
{
    char *t = g_type ? g_ext : g_file;
    int n = strlen(t);
    if (c == 9) {                       // TAB: the name, or the type (leaving it shows its files)
        g_type = !g_type;
        typed();
        if (!g_type)
            go(g_path);
    } else if (c == 13)
        accept();
    else if (c == 127 || c == 8) {
        if (n) {
            t[n - 1] = 0;
            typed();
        }
    } else if (c > 32 && c < 127 && n < (g_type ? ELEN : FLEN)) {
        t[n] = c;
        t[n + 1] = 0;
        typed();
    }
    g_again = g_again && c == 13;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        printf("deskopen o|s EXT RESULT [file or directory]: the desktop's Open and Save dialog\n");
        return 1;
    }
    if (desk_open() < 0) {
        printf("deskopen: no desktop runs (startx)\n");
        return 1;
    }
    g_save = argv[1][0] == 's';
    if (strlen(argv[2]) <= ELEN)
        strcpy(g_ext, argv[2]);
    g_res = argv[3];
    g_win = win_new(g_save ? "Save as" : "Open", 14, 12, COLS + 5, 136);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    g_where = ctl_label(g_win, 1, 2, "");
    int up = ctl_button(g_win, 1, 12, 10, "Parent");
    int home = ctl_button(g_win, 12, 12, 8, "Home");
    g_grid = ctl_grid(g_win, 1, 27, COLS, R0);
    g_bar = ctl_scroll(g_win, COLS + 2, 27, R0 * 7);
    g_lname = ctl_label(g_win, 1, 100, "");
    g_ltype = ctl_label(g_win, 1, 112, "");
    int ok = ctl_button(g_win, 22, 110, 9, g_save ? "Save" : "Open");
    int no = ctl_button(g_win, 32, 110, 10, "Cancel");
    g_status = ctl_label(g_win, 1, 126, "");
    char start[64];
    u_home(start);
    struct stat st;
    if (argc > 4 && strlen(argv[4]) < 64) {     // a directory; or a file: its directory, and its name
        strcpy(start, argv[4]);
        if (stat(start, &st) || (st.st_mode & S_IFMT) != S_IFDIR) {
            char *s = start;
            for (char *p = start; *p; p++)
                if (*p == '/')
                    s = p;
            if (strlen(s + 1) <= FLEN)
                strcpy(g_file, s + 1);
            if (s == start)
                s++;
            *s = 0;
            if (!start[0])
                u_home(start);
        }
    }
    typed();
    go(start);
    win_show(g_win);
    struct DeskEvent e;
    int esc = 0, out = 0;
    while (!out && desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE) {        // the user gave the window another size: the list's rows,
            g_rows = (e.key - 66) / 7;  // and what is under it where it belongs
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 2) g_rows = 2;
            int y = 30 + g_rows * 7;
            g_cols = e.ctl - 5;         // (and its columns: plan item 174)
            if (g_cols > COLS) g_cols = COLS;
            if (g_cols < 24) g_cols = 24;
            ctl_place(g_win, g_grid, 1, 27, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, 27, 2, g_rows * 7);
            ctl_place(g_win, g_lname, 1, y, 0, 0);
            ctl_place(g_win, g_ltype, 1, y + 12, 0, 0);
            ctl_place(g_win, ok, g_cols - 18, y + 10, 9, 0);
            ctl_place(g_win, no, g_cols - 8, y + 10, 10, 0);
            ctl_place(g_win, g_status, 1, y + 26, 0, 0);
            if (g_sel >= g_top + g_rows)
                g_top = g_sel - g_rows + 1;
            if (g_top > g_n - g_rows) g_top = g_n - g_rows;
            if (g_top < 0) g_top = 0;
            show();
            continue;
        }
        if (e.kind == EV_CLICK) {
            if (e.ctl == up)
                parent();
            else if (e.ctl == home) {
                u_home(start);
                go(start);
            } else if (e.ctl == ok)
                accept();
            else if (e.ctl == no)
                break;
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
            if (i == g_sel && i < g_n) {        // a second click opens it
                if (g_dir[i])
                    g_file[0] = 0;
                g_type = 0;
                accept();
            } else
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
                else if (c == 27) {
                    if (p[1] == '[')    // (a cursor key: ESC [ A, whole in one turn's keys)
                        esc = 1;
                    else {              // ESC alone: Cancel (it did nothing until desk 2.18)
                        out = 1;
                        break;
                    }
                } else
                    key(c);
            }
    }
    win_close(g_win);
    desk_close();
    return 0;
}
