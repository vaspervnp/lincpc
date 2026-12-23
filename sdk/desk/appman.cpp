// appman.cpp - Apps: the packages of LinCPC in a window of the desktop (plan item 89)
//
//      deskapps
//
//      on the PC:   tools/lcc.py sdk/desk/appman.cpp -o DESKAPPS --pages 25
//
// The list is what the sources of /etc/cpk/sources offer (their INDEX, as cpk reads it) and what
// is installed (/var/lib/cpk/status): each package with an icon for the kinds of its programs
// (INDEX's B lines, a program each: "B name desk" of the desktop, "B name term" of the terminal; a
// window, a terminal, or both), its version, whether it is installed or has a newer version, and
// its description; under the list the chosen package's whole description and its programs, each
// with its icon. (An INDEX without B lines: the package's K line.) Refresh runs `cpk update`, Install,
// Remove and Upgrade all run cpk on the package chosen (or on all): cpk does the work, here, on a
// remote terminal of this user's (as Terminal runs the shell), so what it says shows below the
// list; as root it runs as it is, else through sudo, whose password is typed into the window.
// Show chooses what the list has: all, those with programs of the terminal, those with programs
// of the desktop, what is installed. A click on a line's box ([ ], its first three columns), or
// SPACE, marks the package: Install (which also updates one installed) and Remove then take all
// that are marked, in turns of cpk of as many names as a command line holds. While cpk works the
// pointer is an hourglass (desk_busy).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>

// The window's size is the user's (plan item 172): the list has the rows that fit above the
// package's lines, the status and cpk's output (12 as Apps comes, g_rows; 13 on the whole
// desktop); a row is 70 columns as ever.
enum { NP = 40, COLS = 70, ROWS = 13, R0 = 12, OUTR = 4, INFOR = 4 };
int g_rows = R0, g_cols = COLS;         // (g_cols: fewer in a narrower window, a desktop of 40
                                        // columns, plan item 174: every grid is that wide then)
struct App {
    char name[16], ver[10], iver[10];   // iver: the version installed, "" none
    char kind;                          // its programs: 1 the terminal's, 2 the desktop's, 3 both
    char desc[32];
    char mark;                          // chosen for Install or Remove, with others
    char src;                           // the source whose INDEX has it, and where its P line is
    unsigned at;                        // there (its whole description is read from that place)
};
App g_app[NP];
int g_n;
char g_view[NP];                        // the packages the list shows (Show)
int g_nv, g_top, g_sel = -1, g_filter;
int g_win, g_list, g_bar, g_info, g_status, g_out, g_show;
const char *g_fname[4] = {"Show: All", "Show: Terminal", "Show: Desktop", "Show: Installed"};

// ---- reading the lists -----------------------------------------------------------------------
char g_rb[256];
int g_rn, g_rat, g_rfd;
unsigned g_rpos;                        // where g_rb starts in the file

int line(char *to, int n)               // the next line of g_rfd: 1, 0 at the end
{
    int k = 0, any = 0;
    for (;;) {
        if (g_rat == g_rn) {
            g_rpos += g_rn;
            g_rn = read(g_rfd, g_rb, 256);
            g_rat = 0;
            if (g_rn <= 0) {
                g_rn = 0;
                to[k] = 0;
                return any;
            }
        }
        char c = g_rb[g_rat++];
        any = 1;
        if (c == '\n' || c == 26) {     // (#1A: the end of a CP/M text)
            to[k] = 0;
            if (c == 26)
                g_rn = g_rat = 0;
            return 1;
        }
        if (k < n - 1)
            to[k++] = c;
    }
}

int ropen(const char *path)
{
    g_rfd = open(path, O_RDONLY, 0);
    g_rn = g_rat = 0;
    g_rpos = 0;
    return g_rfd >= 0;
}

int is_desk(const char *l)              // a B line's program of the desktop: "B name desk"
{
    int n = strlen(l);
    return n > 5 && !strcmp(l + n - 5, " desk");
}

int find_app(const char *name)
{
    for (int i = 0; i < g_n; i++)
        if (!strcmp(g_app[i].name, name))
            return i;
    return -1;
}

void cpy(char *to, const char *s, int n)
{
    int i = 0;
    while (s[i] && i < n - 1) {
        to[i] = s[i];
        i++;
    }
    to[i] = 0;
}

// the INDEX of source n of /etc/cpk/sources, as cpk finds it: a directory's own, or what
// `cpk update` brought of a web source (/var/lib/cpk/INDEX.n); 0 when there is no source n
int index_path(int n, char *out)
{
    char l[80];
    int k = 0;
    if (!ropen("/etc/cpk/sources"))
        return 0;
    while (line(l, 80)) {
        char *p = l;
        while (*p == ' ')
            p++;
        if (!*p || *p == '#')
            continue;
        if (k++ < n)
            continue;
        close(g_rfd);
        if (!memcmp(p, "file:", 5))
            p += 5;
        int e = strlen(p);
        while (e && p[e - 1] == ' ')
            p[--e] = 0;
        if (!memcmp(p, "http://", 7)) {
            strcpy(out, "/var/lib/cpk/INDEX.0");
            out[19] = '0' + n;
        } else if (e < 70) {
            strcpy(out, p);
            if (p[e - 1] != '/')
                strcat(out, "/");
            strcat(out, "INDEX");
        } else
            out[0] = 0;
        return 1;
    }
    close(g_rfd);
    return 0;
}

void read_lists()
{
    char l[112], path[80];
    g_n = 0;
    for (int src = 0; src < 4 && index_path(src, path); src++) {
        if (!ropen(path))
            continue;
        App a;
        memset(&a, 0, sizeof(App));
        int more = 1, k = 0;            // k: the K line's kind, for an INDEX without B lines
        while (more) {
            unsigned at = g_rpos + g_rat;   // (where this line starts)
            more = line(l, 112);
            if ((!more || !l[0]) && a.name[0]) {        // the end of a block
                if (!a.kind)
                    a.kind = k;
                if (find_app(a.name) < 0 && g_n < NP)  // (the first source that has it wins)
                    g_app[g_n++] = a;
                memset(&a, 0, sizeof(App));
                k = 0;
                continue;
            }
            if (l[1] != ' ')
                continue;
            if (l[0] == 'P') {
                cpy(a.name, l + 2, 16);
                a.src = src;
                a.at = at;
            }
            else if (l[0] == 'V')
                cpy(a.ver, l + 2, 10);
            else if (l[0] == 'D')
                cpy(a.desc, l + 2, 32);
            else if (l[0] == 'K')
                k = l[2] == 'd' ? 2 : 1;
            else if (l[0] == 'B')
                a.kind |= is_desk(l) ? 2 : 1;
        }
        close(g_rfd);
    }
    if (ropen("/var/lib/cpk/status")) {         // what is installed: "name version ..."
        while (line(l, 112)) {
            char *sp = strchr(l, ' ');
            if (!sp || !l[0])
                continue;
            *sp = 0;
            char *v = sp + 1;
            char *e = strchr(v, ' ');
            if (e)
                *e = 0;
            int i = find_app(l);
            if (i < 0 && g_n < NP) {            // installed from somewhere the lists do not know
                i = g_n++;
                memset(&g_app[i], 0, sizeof(App));
                cpy(g_app[i].name, l, 16);
            }
            if (i >= 0)
                cpy(g_app[i].iver, v, 10);
        }
        close(g_rfd);
    }
}

// the whole description of a package, and its programs, from its block of the INDEX that has it
// (read_lists noted where): progs gets them as the info grid's last two rows show them (2 * COLS
// characters, blank where there is none), each with the icon of its kind; a name does not go over
// two rows (of g_cols characters each: progs holds two of them)
void full_desc(App *a, char *to, int n, char *progs)
{
    char l[112], path[80];
    to[0] = 0;
    memset(progs, ' ', 2 * COLS);
    if (!a->ver[0] || !index_path(a->src, path) || !ropen(path))
        return;                         // (only installed: no list has it)
    lseek(g_rfd, a->at);                // its block, read from its P line (a disc in drive A cannot
                                        // seek: there it is read from the start, as it was)
    int k = 0, found = 0;               // k: where the next program goes
    while (!found && line(l, 112))
        found = l[0] == 'P' && l[1] == ' ' && !strcmp(l + 2, a->name);
    if (found)
        while (line(l, 112) && l[0] && !(l[0] == 'P' && l[1] == ' ')) {
            if (l[0] == 'D' && l[1] == ' ')
                cpy(to, l + 2, n);
            else if (l[0] == 'B' && l[1] == ' ') {
                char *e = strchr(l + 2, ' ');
                int w = e ? e - (l + 2) : strlen(l + 2);
                if (k < g_cols && k % g_cols + w + 3 > g_cols)
                    k = g_cols;             // (the second row)
                if (k % g_cols + w + 3 > g_cols || k >= 2 * g_cols)
                    continue;               // (no room: more than two rows have)
                progs[k] = icon_char(is_desk(l) ? ICON_WINDOW : ICON_TERMINAL);
                memcpy(progs + k + 3, l + 2, w);    // (the icon is two cells wide)
                k += w + 4;
            }
        }
    close(g_rfd);
}

// ---- the window ------------------------------------------------------------------------------
int wanted(App *a)
{
    return g_filter == 0 || (g_filter == 1 && (a->kind & 1)) || (g_filter == 2 && (a->kind & 2))
           || (g_filter == 3 && a->iver[0]);
}

void put_text(char *t, int at, const char *s, int n)    // s into t from at, n at most
{
    for (int i = 0; i < n && s[i]; i++)
        t[at + i] = s[i];
}

void put_row(int grid, int r, char *t)  // a row of g_cols: two messages when it is more than 56
{                                       // characters (what a message holds)
    char c = t[g_cols];
    t[g_cols] = 0;
    if (g_cols > 56) {
        char d = t[56];
        t[56] = 0;
        grid_put(g_win, grid, r, 0, t);
        t[56] = d;
        grid_put(g_win, grid, r, 56, t + 56);
    } else
        grid_put(g_win, grid, r, 0, t);
    t[g_cols] = c;
}

void show_info()                        // the chosen package: its whole description, its programs
{
    char d[104], t[COLS + 1], pr[2 * COLS + 1];
    memset(t, ' ', COLS);
    t[COLS] = 0;
    memset(pr, ' ', 2 * COLS);
    pr[2 * COLS] = 0;
    if (g_sel >= 0) {
        App *a = &g_app[g_view[g_sel]];
        full_desc(a, d, 104, pr);
        if (!d[0])
            strcpy(d, a->desc);
        put_text(t, 0, d, g_cols);
        put_row(g_info, 0, t);
        memset(t, ' ', COLS);
        if ((int)strlen(d) > g_cols)
            put_text(t, 0, d + g_cols, g_cols);
    } else
        put_row(g_info, 0, t);
    put_row(g_info, 1, t);
    put_row(g_info, 2, pr);             // (the programs: two rows)
    put_row(g_info, 3, pr + g_cols);
}

void show_row(int r)                    // row r of the list, as its package is now
{
    char t[COLS + 1];
    memset(t, ' ', COLS);
    t[COLS] = 0;
    int k = g_top + r;
    if (k < g_nv) {
        App *a = &g_app[g_view[k]];
        put_text(t, 0, a->mark ? "[x]" : "[ ]", 3);
        if (a->kind & 2)                // its programs: the desktop's, the terminal's, or both
            t[4] = icon_char(ICON_WINDOW);
        if (a->kind & 1)
            t[4 + (a->kind & 2)] = icon_char(ICON_TERMINAL);
        put_text(t, 9, a->name, 12);
        put_text(t, 21, a->ver, 8);
        if (a->iver[0] && a->ver[0] && strcmp(a->iver, a->ver)) {
            t[30] = icon_char(ICON_UP);
            put_text(t, 33, "update", 9);
        } else if (a->iver[0]) {
            t[30] = icon_char(ICON_OK);
            put_text(t, 33, "here", 9);
        }
        put_text(t, 42, a->desc, COLS - 42);
    }
    put_row(g_list, r, t);
}

void show_status()                      // how many, how many marked
{
    char s[48];
    strcpy(s, "");
    itoa(g_nv, s);
    strcat(s, g_nv == 1 ? " package" : " packages");
    int nm = 0;
    for (int i = 0; i < g_n; i++)
        nm += g_app[i].mark;
    if (nm) {
        strcat(s, ", ");
        itoa(nm, s + strlen(s));
        strcat(s, " marked");
    }
    if (!g_n)
        strcpy(s, "No list yet: Refresh fetches it");
    ctl_text(g_win, g_status, s);
}

void show_mark(int r, int chosen)       // a box clicked or SPACE: that row and the count; the
{                                       // description below only when the choice moved
    char t[4];
    put_text(t, 0, g_app[g_view[g_top + r]].mark ? "[x]" : "[ ]", 3);
    t[3] = 0;
    grid_put(g_win, g_list, r, 0, t);
    show_status();
    if (chosen) {
        grid_mark(g_win, g_list, r);
        show_info();
    }
}

void show_list()
{
    g_nv = 0;
    for (int i = 0; i < g_n; i++)
        if (wanted(&g_app[i]))
            g_view[g_nv++] = i;
    if (g_sel >= g_nv)
        g_sel = -1;
    if (g_top > g_nv - g_rows) g_top = g_nv - g_rows;
    if (g_top < 0) g_top = 0;
    for (int r = 0; r < g_rows; r++)
        show_row(r);
    grid_mark(g_win, g_list, g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_nv, g_rows);
    show_status();
    show_info();
}

// ---- cpk on a remote terminal -------------------------------------------------------------------
char g_cell[OUTR][COLS];
int g_ox, g_oesc, g_odirty;
int g_pid, g_pts = -1, g_fd = -1;

void out_put(int c)
{
    if (g_oesc) {                       // an escape sequence: up to its last letter
        if (c != '[' && c != ';' && c != '?' && (c < '0' || c > '9'))
            g_oesc = 0;
        return;
    }
    if (c == 27)
        g_oesc = 1;
    else if (c == 13)
        g_ox = 0;
    else if (c == 8) {
        if (g_ox)
            g_ox--;
    } else if (c == 10 || (c >= 32 && c < 127 && g_ox >= g_cols)) {
        memmove(g_cell[0], g_cell[1], (OUTR - 1) * COLS);
        memset(g_cell[OUTR - 1], ' ', COLS);
        grid_scroll(g_win, g_out, 1);
        g_odirty = (g_odirty >> 1) | 1 << (OUTR - 1);
        g_ox = 0;
        if (c != 10)
            out_put(c);
    } else if (c >= 32 && c < 127) {
        g_cell[OUTR - 1][g_ox++] = c;
        g_odirty |= 1 << (OUTR - 1);
    }
}

void out_flush()
{
    char t[57];
    for (int r = 0; r < OUTR; r++)
        if (g_odirty & 1 << r)
            for (int x = 0; x < g_cols; x += 56) {
                int n = g_cols - x < 56 ? g_cols - x : 56;
                memcpy(t, g_cell[r] + x, n);
                t[n] = 0;
                grid_put(g_win, g_out, r, x, t);
            }
    g_odirty = 0;
}

int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

void run(const char *what, const char *name)   // cpk what [name]: -y, through sudo unless root
{
    if (g_pid) {
        ctl_text(g_win, g_status, "Busy: cpk is still at work");
        return;
    }
    char cpk[16], prog[16], args[140];
    strcpy(cpk, exists("/usr/bin/cpk") ? "/usr/bin/cpk" : "/bin/cpk");
    args[0] = 0;
    if (geteuid()) {                    // sudo asks for the password in the window
        strcpy(prog, exists("/bin/sudo") ? "/bin/sudo" : "/usr/bin/sudo");
        strcpy(args, cpk);
        strcat(args, " ");
    } else
        strcpy(prog, cpk);
    strcat(args, what);
    if (name) {
        strcat(args, " ");
        strcat(args, name);
    }
    g_pts = ptyopen();
    if (g_pts < 0) {
        ctl_text(g_win, g_status, "No terminal is free for cpk");
        return;
    }
    // what it is doing shows first: cpk on a floppy holds the machine at once
    ctl_text(g_win, g_status, geteuid() ? "cpk at work (sudo: type your password here)" : "cpk at work");
    desk_busy(1);
    char dev[12];
    strcpy(dev, "/dev/pts0");
    dev[8] = '0' + g_pts;
    g_fd = open(dev, O_RDWR, 0);
    char fds[4];
    fds[0] = fds[1] = fds[2] = g_fd;
    fds[3] = 1;
    g_pid = g_fd < 0 ? -1 : spawnfd(prog, args, fds);
    if (g_pid > 0)                      // at the lowest priority: the desktop's turns come first
        setnice(g_pid, 19);             // (through sudo, as root: it may refuse, and cpk runs as it is)
    if (g_pid < 0) {
        g_pid = 0;
        if (g_fd >= 0)
            close(g_fd);
        ptyclose(g_pts);
        ctl_text(g_win, g_status, "cpk does not start");
        desk_busy(0);
        return;
    }
    out_put(10);
    out_put('>');
    out_put(' ');
    for (const char *p = what; *p; p++)
        out_put(*p);
    if (name) {
        out_put(' ');
        for (const char *p = name; *p; p++)
            out_put(*p);
    }
    out_put(10);
    out_flush();
}

// marked packages: their names wait here, and go to cpk a command line at a time
char g_queue[NP * 16];
const char *g_qwhat;

void run_next()                         // the next names of the queue, as many as a line holds
{
    char names[100];
    int n = 0, at = 0;
    while (g_queue[at] == ' ')
        at++;
    while (g_queue[at]) {
        int e = at;
        while (g_queue[e] && g_queue[e] != ' ')
            e++;
        if (n && n + 1 + e - at >= 100)
            break;
        if (n)
            names[n++] = ' ';
        memcpy(names + n, g_queue + at, e - at);
        n += e - at;
        at = e;
        while (g_queue[at] == ' ')
            at++;
    }
    names[n] = 0;
    memmove(g_queue, g_queue + at, strlen(g_queue + at) + 1);
    if (n)
        run(g_qwhat, names);
}

void run_marked(const char *what)       // cpk on what is marked: 0 when nothing is
{
    g_queue[0] = 0;
    for (int i = 0; i < g_n; i++)
        if (g_app[i].mark) {
            strcat(g_queue, " ");
            strcat(g_queue, g_app[i].name);
            g_app[i].mark = 0;
        }
    if (!g_queue[0])
        return;
    g_qwhat = what;
    show_list();                        // (the marks gone first: then cpk's status stays on the line)
    run_next();
}

void pump()                             // what cpk wrote; its end
{
    char buf[128];
    int got = 0;
    for (int i = 0; i < 4; i++) {
        int n = ptyread(g_fd, buf, 128);
        if (n <= 0)
            break;
        for (int j = 0; j < n; j++)
            out_put(buf[j] & 255);
        got += n;
    }
    if (got)
        out_flush();
    else if (waitpid(g_pid, WNOHANG) != 0) {    // done: the lists again
        close(g_fd);
        ptyclose(g_pts);
        g_pid = 0;
        g_fd = -1;
        if (g_queue[0]) {               // more marked ones
            run_next();
            if (g_pid)
                return;
        }
        desk_busy(0);
        read_lists();
        show_list();
        ctl_text(g_win, g_status, "Done");
    }
}

int main()
{
    if (desk_join(2) < 0) {
        printf("deskapps: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Apps", 2, 4, COLS + 5, 141 + 7 * OUTR);       // (above the taskbar: 85 lines and the list's)
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    int refresh = ctl_button(g_win, 1, 0, 10, "Refresh");
    int install = ctl_button(g_win, 12, 0, 10, "Install");
    int remove = ctl_button(g_win, 23, 0, 10, "Remove");
    int upgrade = ctl_button(g_win, 34, 0, 14, "Upgrade all");
    g_show = ctl_button(g_win, 50, 0, 20, g_fname[0]);
    g_list = ctl_grid(g_win, 1, 14, COLS, R0);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, R0 * 7);
    g_info = ctl_grid(g_win, 1, 100, COLS, INFOR);     // its description, its programs
    g_status = ctl_label(g_win, 1, 102 + 7 * INFOR, "");
    g_out = ctl_grid(g_win, 1, 112 + 7 * INFOR, COLS, OUTR);
    memset(g_cell, ' ', OUTR * COLS);
    grid_cursor(g_win, g_out, -1, 0);
    win_show(g_win);
    read_lists();
    show_list();
    struct DeskEvent e;
    for (;;) {
        int k = desk_event(&e, g_pid ? 2 : -1);
        if (k < 0 || (k > 0 && e.kind == EV_CLOSE))
            break;
        if (g_pid)
            pump();
        if (k <= 0)
            continue;
        if (e.kind == EV_SIZE) {        // the user gave the window another size: the list's rows,
            // and what is under it where it belongs; its columns, and in a narrow window (a
            // desktop of 40 columns: plan item 174) the buttons in two rows
            g_cols = e.ctl - 5;
            if (g_cols > COLS) g_cols = COLS;
            if (g_cols < 30) g_cols = 30;
            int narrow = g_cols < 66, y0 = narrow ? 26 : 14;
            g_rows = (e.key - 71 - y0) / 7;
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 2) g_rows = 2;
            int yi = y0 + 2 + g_rows * 7;
            ctl_place(g_win, refresh, 1, 0, narrow ? 9 : 10, 0);
            ctl_place(g_win, install, narrow ? 11 : 12, 0, narrow ? 9 : 10, 0);
            ctl_place(g_win, remove, narrow ? 21 : 23, 0, narrow ? 8 : 10, 0);
            ctl_place(g_win, upgrade, narrow ? 1 : 34, narrow ? 12 : 0, 14, 0);
            ctl_place(g_win, g_show, narrow ? 16 : 50, narrow ? 12 : 0, narrow ? 18 : 20, 0);
            ctl_place(g_win, g_list, 1, y0, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, y0, 2, g_rows * 7);
            ctl_place(g_win, g_info, 1, yi, g_cols, INFOR);
            ctl_place(g_win, g_status, 1, yi + 30, 0, 0);
            ctl_place(g_win, g_out, 1, yi + 40, g_cols, OUTR);
            g_odirty = (1 << OUTR) - 1; // (the grids are empty: all of it again)
            out_flush();
            grid_cursor(g_win, g_out, -1, 0);
            if (g_sel >= g_top + g_rows)
                g_top = g_sel - g_rows + 1;
            show_list();
            continue;
        }
        if (e.kind == EV_CLICK) {
            const char *name = g_sel >= 0 ? g_app[g_view[g_sel]].name : 0;
            int marked = 0;
            for (int i = 0; i < g_n; i++)
                marked |= g_app[i].mark;
            if ((e.ctl == install || e.ctl == remove) && marked && g_pid)
                ctl_text(g_win, g_status, "Busy: cpk is still at work");
            else if ((e.ctl == install || e.ctl == remove) && marked)
                run_marked(e.ctl == install ? "-y install" : "-y remove");
            else if (e.ctl == refresh)
                run("update", 0);
            else if (e.ctl == upgrade)
                run("-y upgrade", 0);
            else if ((e.ctl == install || e.ctl == remove) && !name)
                ctl_text(g_win, g_status, "Choose a package first");
            else if (e.ctl == install)
                run("-y install", name);
            else if (e.ctl == remove)
                run("-y remove", name);
            else if (e.ctl == g_show) {
                g_filter = (g_filter + 1) & 3;
                ctl_text(g_win, g_show, g_fname[g_filter]);
                g_sel = -1;
                g_top = 0;
                show_list();
            }
        } else if (e.kind == EV_GRID && e.ctl == g_list) {
            int i = g_top + e.key;
            if (i < g_nv && e.col < 3) {        // its box: marked, or not
                g_app[g_view[i]].mark ^= 1;
                int was = g_sel;
                g_sel = i;
                show_mark(e.key, was != i);
            } else if (i < g_nv) {
                g_sel = i;
                grid_mark(g_win, g_list, e.key);
                show_info();
            }
        } else if (e.kind == EV_SCROLL) {
            int top = g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                               : e.key == SCROLL_PAGEUP ? -(g_rows - 1) : g_rows - 1);
            if (top > g_nv - g_rows) top = g_nv - g_rows;
            if (top < 0) top = 0;
            if (top != g_top) {
                g_top = top;
                show_list();
            }
        } else if (e.kind == EV_KEY && g_pid)   // (a password for sudo)
            for (char *p = e.text; *p; p++)
                ioctl(g_fd, TIOCSTI, *p & 255);
        else if (e.kind == EV_KEY && e.text[0] == ' ' && g_sel >= 0) {     // SPACE: the chosen one marked
            g_app[g_view[g_sel]].mark ^= 1;
            if (g_sel >= g_top && g_sel < g_top + g_rows)
                show_mark(g_sel - g_top, 0);
        }
    }
    if (g_pid) {
        close(g_fd);
        ptyclose(g_pts);
        desk_busy(0);
    }
    win_close(g_win);
    desk_close();
    return 0;
}
