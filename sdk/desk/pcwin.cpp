// pcwin.cpp - PC: the folder of the PC that LinCPC Bridge shows, in a window (plan item 254)
//
//      deskpc [DIRECTORY]              Get puts its files into DIRECTORY (else the user's home)
//      deskpc -s FILE                  the button Send sends FILE, into the directory that is shown then
//
//      on the PC:   tools/lcc.py sdk/desk/pcwin.cpp -o DESKPC -I build/desk --pages 41
//
// A second click or RETURN opens a file as Files does (opener.h): it comes to /tmp, and when its program has written it, it
// goes back to the PC, where the one of before is kept (bridge/README.md). A photograph is shown on the whole screen, in
// its own colours (scrview, of the package deskpaint). Get copies what is chosen to the Amstrad, a directory with all in it
// (the command pc does that), a photograph as a .scr file; Send copies a file there.
//
// The list lies in a file of /tmp as the bridge gives it, 64 bytes a line (bridge/LinCPC.Bridge/Api/FilesApi.cs), and the
// rows that show are read from it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE
#include <desk.h>
#include <http.h>
#define U_BUF 512
#include "util.h"
#define OPEN_FROM -1
#include "opener.h"
#include "keys.h"
#define FD_NOFILE
#include "filedlg.h"
#include "../bridge/brask.h"
#include "../bridge/pcfile.h"

enum { COLS = 74, ROWS = 18, C0 = 46, R0 = 15, REC = 64, MOST = 500, FAR = 150, OPENED = 4 };
int g_win, g_where, g_grid, g_bar, g_info, g_b;
int g_cols = C0, g_rows = R0;
char g_rec[ROWS * REC];                 // the rows that show, from number g_at on
int g_at = -1;
int g_n, g_all, g_top, g_sel = -1;      // in the list; there; the first that shows; chosen
char g_path[FAR];                       // the directory there, by its short names
char g_file[20];                        // the list
char g_to[64];                          // where Get puts
char g_send[64];                        // what Send sends, "" it asks
char g_why[82];
int g_mode, g_busy, g_gone;             // photographs are made for this mode; a file is on its way; the window was closed
unsigned g_told;
struct http g_h;
// the files that were opened: where they lie, where they come from, and their size and time when they were last the same there
char g_near[OPENED][40], g_far[OPENED][FAR];
unsigned g_was[OPENED][3], g_seen[OPENED][3];

void info(const char *s)
{
    char t[40];
    int n = strlen(s);
    if (n > 31)
        n = 31;
    while (n && (s[n] & 0xC0) == 0x80)
        n--;
    memcpy(t, s, n);
    t[n] = 0;
    ctl_text(g_win, g_info, t);
}

char *u_long(char *t, long v) { return ltoa_(v, t); }

// ---- the list ----------------------------------------------------------------------------------------
char *row(int i)                        // its record, 0: there is none
{
    int fd, k;
    if (i < 0 || i >= g_n)
        return 0;
    if (g_at < 0 || i < g_at || i >= g_at + ROWS) {
        g_at = i < g_top || i >= g_top + ROWS ? i : g_top;
        k = g_n - g_at < ROWS ? g_n - g_at : ROWS;
        memset(g_rec, 0, ROWS * REC);
        fd = open(g_file, O_RDONLY, 0);
        if (fd < 0)
            return 0;
        lseek(fd, (unsigned)(g_at + 1) * REC);
        read(fd, g_rec, k * REC);
        close(fd);
    }
    return g_rec + (i - g_at) * REC;
}

void line(int r)                        // a row of the grid: an icon, its own name, its size
{
    char t[COLS * 2 + 4], *p = row(g_top + r), *s;
    int n = 0, col = 0, room, at, k;
    memset(t, ' ', sizeof t);
    if (p) {
        t[0] = icon_char(p[0] == 'd' ? ICON_FOLDER : p[0] == 'p' ? ICON_PAINT : ICON_FILE);
        n = 3;
        col = 3;
        room = g_cols - 8;
        for (s = p[22] ? p + 22 : p + 7; *s && (col < room || (*s & 0xC0) == 0x80); s++) {
            t[n++] = *s;
            col += (*s & 0xC0) != 0x80;
        }
        if (p[0] == 'd' && col < room) {
            t[n++] = '/';
            col++;
        }
        k = strlen(p + 1);
        n += g_cols - 1 - k - col;
        memcpy(t + n, p + 1, k);
        n += k + 1;
    } else
        n = g_cols;
    t[n] = 0;
    for (at = col = 0; at < n;) {       // (a message holds 56 bytes)
        k = n - at < 54 ? n - at : 54;
        while ((t[at + k] & 0xC0) == 0x80)
            k--;
        char c = t[at + k];
        t[at + k] = 0;
        grid_put(g_win, g_grid, r, col, t + at);
        t[at + k] = c;
        for (; k; k--)
            col += (t[at++] & 0xC0) != 0x80;
    }
}

void marked()
{
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows);
}

void show()
{
    g_at = -1;
    for (int r = 0; r < g_rows; r++)
        line(r);
    marked();
}

void count()
{
    char t[40];
    t[0] = 0;
    u_num(t, g_all);
    strcat(t, g_all == 1 ? " entry" : " entries");
    if (g_all > g_n) {
        strcat(t, ", the first ");
        u_num(t, g_n);
    }
    info(t);
}

int load(const char *path)              // what is in that directory: 0 it cannot be had
{
    int r, fd, n = 0, k;
    char was[FAR];
    desk_busy(1);
    r = br_open();
    if (!r)
        r = br_begin(&g_h, "GET /api/files/list?r=1&n=500");
    if (!r) {
        br_arg("&p=", path);
        br_head(-1);
        r = br_answer(&g_h);
    }
    if (r != 200) {
        desk_busy(0);
        info(br_why(&g_h, r, PF_NONE, g_why, 80));
        return 0;
    }
    fd = open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (fd >= 0 && (k = http_read(&g_h, pf_buf, PF_BUF)) > 0) {
        if (!n) {
            g_all = (pf_buf[1] & 255) | (pf_buf[2] & 255) << 8;
            strcpy(was, pf_buf + 3);
        }
        if (write(fd, pf_buf, k) != k)
            break;
        n += k;
    }
    if (fd >= 0)
        close(fd);
    http_close(&g_h);
    desk_busy(0);
    g_n = n / REC - 1;
    if (g_n < 0)
        g_n = 0;
    strcpy(g_path, strlen(was) < 58 ? was : path);      // (as the bridge writes it, unless it did not fit)
    g_top = 0;
    g_sel = -1;
    n = strlen(g_path);
    strcpy(was, n > 27 ? "PC: .." : "PC: ");
    strcat(was, n > 27 ? g_path + n - 25 : g_path);
    ctl_text(g_win, g_where, was);
    show();
    count();
    return 1;
}

void again(const char *name)            // the same directory anew, name chosen (0: what was there)
{
    char keep[60];
    int top = g_top, i;
    char *p = row(g_sel);
    keep[0] = 0;
    if (name) {
        memcpy(keep, name, 59);
        keep[59] = 0;
    } else if (p)
        strcpy(keep, p + 7);
    strcpy(g_why, g_path);
    if (!load(g_why))
        return;
    for (i = 0; i < g_n && keep[0]; i++) {
        p = row(i);
        if (p && (!strcmp(p + 7, keep) || !strcmp(p + 22, keep))) {     // (the short name, or the long one)
            g_sel = i;
            break;
        }
    }
    g_top = top;
    if (g_sel >= 0 && g_sel < g_top)
        g_top = g_sel;
    if (g_sel >= g_top + g_rows)
        g_top = g_sel - g_rows + 1;
    if (g_top > g_n - g_rows)
        g_top = g_n > g_rows ? g_n - g_rows : 0;
    show();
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
        marked();
    char *p = row(i), t[34];
    if (p && strcmp(p + 7, p + 22)) {   // (the name it has here)
        strcpy(t, "here ");
        strcat(t, p + 7);
        info(t);
    } else
        count();
}

// ---- files on their way ------------------------------------------------------------------------------------
int far_of(char *to, const char *name)  // the path there of that name in the directory shown
{
    if (strlen(g_path) + strlen(name) + 2 > FAR) {
        info("Its path is too long");
        return 0;
    }
    strcpy(to, g_path);
    if (to[strlen(to) - 1] != '/')
        strcat(to, "/");
    strcat(to, name);
    return 1;
}

void size(struct DeskEvent *e);

void pf_step(long done, long all)
{
    struct DeskEvent e;
    char t[40];
    if (g_gone)
        return;
    if (desk_event(&e, 0) > 0) {
        if (e.kind == EV_CLOSE)
            g_gone = pf_stop = 1;
        else if (e.kind == EV_SIZE)
            size(&e);
        else if (e.kind == EV_CLICK && e.ctl == g_b + 2)
            pf_stop = 1;
    }
    if ((unsigned)jiffies() - g_told < 50)
        return;
    g_told = (unsigned)jiffies();
    u_long(t, done >> 10);
    strcat(t, "K of ");
    u_long(t + strlen(t), all >> 10);
    strcat(t, "K");
    info(t);
}

void busy(int on)
{
    g_busy = on;
    g_told = (unsigned)jiffies();
    ctl_text(g_win, g_b + 2, on ? "Stop" : "Get");
    if (on)
        info("It comes ...");
    desk_busy(on);
}

const char *sorry()                     // why it failed, said
{
    busy(0);
    info(g_why);
    return 0;
}

void stamp(int k, unsigned *t)          // size and time of the file k as it lies here
{
    struct stat st;
    t[0] = t[1] = t[2] = 0;
    if (stat(g_near[k], &st) == 0) {
        t[0] = st.st_size;
        t[1] = st.st_time;
        t[2] = st.st_date;
    }
}

int same(const unsigned *a, const unsigned *b) { return !memcmp((const char *)a, (const char *)b, 6); }

const char *ending(const char *p)       // the name at its end
{
    const char *s = p;
    for (; *p; p++)
        if (*p == '/')
            s = p + 1;
    return s;
}

// A file that was opened and has been written since goes back: when it is the same at two looks (now: at once)
void back(int now)
{
    unsigned t[3];
    for (int k = 0; k < OPENED; k++) {
        if (!g_near[k][0])
            continue;
        stamp(k, t);
        if (same(t, g_was[k]) || !t[2] && !t[0])
            continue;
        if (!now && !same(t, g_seen[k])) {
            memcpy((char *)g_seen[k], (char *)t, 6);
            continue;
        }
        char dir[FAR], *n;
        strcpy(dir, g_far[k]);
        n = (char *)ending(dir);
        char name[20];
        strcpy(name, n);
        *n = 0;
        busy(1);
        info("It goes back to the PC ...");
        memcpy((char *)g_was[k], (char *)t, 6);     // (once, also when the PC does not take it)
        if (pf_put(g_near[k], dir, name, g_why) < 0)
            sorry();
        else {
            busy(0);
            strcpy(g_why, name);
            strcat(g_why, ": back on the PC");
            info(g_why);
        }
    }
}

int opened(const char *near_, const char *far_)     // from now on back() looks after it
{
    int k, n = 0;
    for (k = 0; k < OPENED; k++)
        if (!strcmp(g_near[k], near_))
            break;
    if (k == OPENED) {
        for (k = 0; k < OPENED && g_near[k][0]; k++)
            ;
        if (k == OPENED) {              // (the first of them is looked after no more)
            back(1);
            for (n = 1; n < OPENED; n++) {
                strcpy(g_near[n - 1], g_near[n]);
                strcpy(g_far[n - 1], g_far[n]);
                memcpy((char *)g_was[n - 1], (char *)g_was[n], 6);
                memcpy((char *)g_seen[n - 1], (char *)g_seen[n], 6);
            }
            k = OPENED - 1;
        }
    }
    strcpy(g_near[k], near_);
    strcpy(g_far[k], far_);
    stamp(k, g_was[k]);
    memcpy((char *)g_seen[k], (char *)g_was[k], 6);
    return k;
}

void scr_name(char *n)                  // a picture's name here
{
    int k = strlen(n), i;
    for (i = k; i && n[i] != '.'; i--)
        ;
    if (!i)
        i = k;
    strcpy(n + (i < 10 ? i : 10), ".scr");
}

void parent()
{
    char p[FAR];
    strcpy(p, g_path);
    for (int k = strlen(p); k > 0; k--)
        if (p[k] == '/' || k == 1) {
            p[k == 1 ? 1 : k] = 0;
            break;
        }
    load(p);
}

void open_sel()
{
    char far_[FAR], near_[50], cmd[62], name[20], *p = row(g_sel);
    struct stat st;
    if (!p) {
        info("Choose one of them first");
        return;
    }
    if (!far_of(far_, p + 7))
        return;
    if (p[0] == 'd') {
        load(far_);
        return;
    }
    int pic = p[0] == 'p';
    if (pic && stat("/usr/bin/scrview", &st) < 0) {
        info("Pictures want deskpaint");
        return;
    }
    strcpy(name, p + 7);
    if (pic)
        scr_name(name);
    strcpy(near_, "/tmp/pc");           // (each user's own)
    u_num(near_, getuid());
    mkdir(near_, 0700);
    strcat(near_, "/");
    strcat(near_, name);
    back(1);                            // (a changed one of that name first)
    busy(1);
    if (pf_get(far_, near_, pic ? g_mode : -1, g_why) < 0) {
        sorry();
        return;
    }
    busy(0);
    count();
    if (pic) {
        strcpy(cmd, "=/usr/bin/scrview ");
        strcat(cmd, near_);
        desk_run(cmd);
        return;
    }
    opened(near_, far_);
    u_open(near_);
}

void child(const char *arg)             // pc with these words: what it says went wrong
{
    struct DeskEvent e;
    char fds[4];
    int fd, n, pid;
    busy(1);
    fd = open("/tmp/.pcsaid", O_RDWR | O_CREAT | O_TRUNC, 0600);
    fds[0] = fds[1] = fds[2] = fd;
    fds[3] = 1;
    pid = spawnfd("/usr/bin/pc", arg, fds);
    while (pid > 0 && waitpid(pid, WNOHANG) == 0 && !g_gone) {
        n = desk_event(&e, 15);
        if (n < 0 || (n > 0 && e.kind == EV_CLOSE))
            g_gone = 1;
        else if (n > 0 && e.kind == EV_SIZE)
            size(&e);
        else if (n > 0 && e.kind == EV_CLICK && e.ctl == g_b + 2)
            kill(pid, SIGTERM);
    }
    if (g_gone && pid > 0)
        kill(pid, SIGTERM);
    lseek(fd, 0);
    n = read(fd, g_why, 80);
    close(fd);
    unlink("/tmp/.pcsaid");
    g_why[n > 0 ? n : 0] = 0;
    for (n = 0; g_why[n] >= ' ' || g_why[n] < 0; n++)
        ;
    g_why[n] = 0;
    busy(0);
    char *s = g_why;
    if (pid < 0)
        strcpy(g_why, "pc is not installed");
    else if (!g_why[0])
        strcpy(g_why, "All of it has come");
    else if (strchr(s + 4, ':'))        // (pc: PATH: why)
        s = strchr(s + 4, ':') + 2;
    info(s);
}

void get_sel()
{
    char far_[FAR], near_[84], arg[250], name[20], *p = row(g_sel);
    if (!p) {
        info("Choose what to get");
        return;
    }
    if (!far_of(far_, p + 7))
        return;
    if (p[0] == 'd') {
        strcpy(arg, "-q get \"");
        strcat(arg, far_);
        strcat(arg, "\" \"");
        strcat(arg, g_to);
        strcat(arg, "\"");
        child(arg);
        return;
    }
    strcpy(name, p + 7);
    if (p[0] == 'p')
        scr_name(name);
    strcpy(near_, g_to);
    if (near_[strlen(near_) - 1] != '/')
        strcat(near_, "/");
    strcat(near_, name);
    int pic = p[0] == 'p';
    busy(1);
    if (pf_get(far_, near_, pic ? g_mode : -1, g_why) < 0) {
        sorry();
        return;
    }
    busy(0);
    strcpy(g_why, strlen(near_) > 31 ? ".." : "");
    strcat(g_why, strlen(near_) > 31 ? near_ + strlen(near_) - 29 : near_);
    info(g_why);
}

// ---- small windows ----------------------------------------------------------------------------------------
int ask(const char *title, const char *what, const char *yes, char *text)     // text: a line to write in (0: none). 1 yes
{
    struct DeskEvent e;
    int w = win_new(title, 14, 50, 40, 40), f = 0, b, ok = 0;
    if (w < 0)
        return 0;
    ctl_label(w, 2, 3, what);
    if (text)
        f = ctl_field(w, 2, 12, 34, text);
    b = ctl_button(w, 6, 26, 12, yes);
    ctl_button(w, 22, 26, 12, "Cancel");
    win_show(w);
    // (the field gives its text with RETURN alone: a click on the button asks for no more than that)
    while (!ok && desk_event(&e, -1) > 0)
        if (e.win == g_win && e.kind == EV_SIZE)
            size(&e);
        else if (e.win == w) {
            if (e.kind == EV_ENTER && e.ctl == f) {
                strcpy(text, e.text);
                ok = text[0] != 0;
            } else if (e.kind == EV_CLICK && e.ctl == b) {
                if (!text)
                    ok = 1;
                else
                    ctl_text(w, 1, "RETURN takes it");
            } else if (e.kind == EV_CLICK || e.kind == EV_CLOSE)
                break;
        }
    win_close(w);
    return ok;
}

void send()
{
    char path[64];
    strcpy(path, g_send);
    if (!path[0]) {
        strcpy(path, g_to);
        int r = u_dialog(0, "*", path);
        if (r <= 0) {
            if (r < 0)
                info("The file dialog is missing");
            return;
        }
    }
    g_send[0] = 0;
    busy(1);
    info("It goes to the PC ...");
    if (pf_put(path, g_path, ending(path), g_why) < 0) {
        sorry();
        return;
    }
    busy(0);
    strcpy(path, pf_buf);               // (the name that it has now)
    again(path);
    info("It is on the PC");
}

void menu(int k)
{
    char text[60], far_[FAR], *p = row(g_sel);
    strcpy(text, "");
    if (k == 0)
        send();
    else if (k == 1) {
        if (!ask("New directory", "Its name:", "Make it", text))
            return;
        if (pf_do("mkdir", g_path, "&n=", text, g_why) < 0)
            info(g_why);
        else
            again(text);
    } else if (k == 4)
        again(0);
    else if (!p)
        info("Choose one of them first");
    else if (far_of(far_, p + 7)) {
        if (k == 2) {
            strcpy(text, strlen(p + 22) < 33 ? p + 22 : "");
            if (!ask("Another name", "RETURN takes it:", "Rename", text))
                return;
            if (pf_do("mv", far_, "&t=", text, g_why) < 0)
                info(g_why);
            else
                again(text);
        } else if (ask("Delete", p + 7, "Delete", 0)) {
            if (pf_do("rm", far_, 0, 0, g_why) < 0)
                info(g_why);
            else {
                again("");
                info("The PC keeps it in .lincpc-old");
            }
        }
    }
}

void place(int k)                       // the menu Get into
{
    if (k == 0)
        u_home(g_to);
    else if (k == 1)
        strcpy(g_to, "/mnt");
    else {
        char t[60];
        struct stat st;
        strcpy(t, g_to);
        if (!ask("Get into", "Which directory?", "Take it", t))
            return;
        if (stat(t, &st) < 0 || (st.st_mode & S_IFMT) != S_IFDIR) {
            info("No such directory");
            return;
        }
        strcpy(g_to, t);
    }
    strcpy(g_why, "Get puts it into ");
    strcat(g_why, g_to);
    info(g_why);
}

// ---- the window ------------------------------------------------------------------------------------------------
void size(struct DeskEvent *e)
{
    g_cols = e->ctl - 5;
    g_rows = (e->key - 38) / 7;
    if (g_cols > COLS) g_cols = COLS;
    if (g_cols < 24) g_cols = 24;
    if (g_rows > ROWS) g_rows = ROWS;
    if (g_rows < 2) g_rows = 2;
    ctl_place(g_win, g_grid, 1, 27, g_cols, g_rows);
    ctl_place(g_win, g_bar, g_cols + 2, 27, 2, g_rows * 7);
    ctl_place(g_win, g_info, 1, 28 + g_rows * 7, 0, 0);
    if (g_top > g_n - g_rows)
        g_top = g_n > g_rows ? g_n - g_rows : 0;
    show();
}

void to(int top)
{
    if (top > g_n - g_rows)
        top = g_n - g_rows;
    if (top < 0)
        top = 0;
    if (top == g_top)
        return;
    g_top = top;
    show();
}

void key(int c)
{
    if (c == K_DOWN)
        choose(g_sel + 1 < g_n ? g_sel + 1 : g_sel);
    else if (c == K_UP)
        choose(g_sel > 0 ? g_sel - 1 : 0);
    else if (c == 13)
        open_sel();
    else if (c == 127 || c == 8)
        parent();
    else if (c == 'g')
        get_sel();
    else if (c == 'r')
        again(0);
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    int r, n;
    if (desk_open() < 0) {
        printf("deskpc: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_file, "/tmp/.pc");
    u_num(g_file, getpid());
    u_home(g_to);
    if (argc > 2 && !strcmp(argv[1], "-s") && strlen(argv[2]) < 63)
        strcpy(g_send, argv[2]);
    else if (argc > 1 && argv[1][0] == '/' && strlen(argv[1]) < 63)
        strcpy(g_to, argv[1]);
    g_win = win_new("PC", 8, 6, C0 + 5, 28 + R0 * 7 + 10);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "PC|Send a file|New directory|Rename|Delete|Look again");
    win_menu(g_win, "Get into|My files|The SD card|Another");
    win_menu(g_win, "Photos|16 colours|4 colours|2 colours, fine");
    g_where = ctl_label(g_win, 1, 2, "");
    g_b = ctl_button(g_win, 1, 12, 9, "Parent");
    ctl_button(g_win, 11, 12, 7, "Open");
    ctl_button(g_win, 19, 12, 8, "Get");
    ctl_button(g_win, 28, 12, 9, "Send");
    g_grid = ctl_sgrid(g_win, 1, 27, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 27, R0 * 7);
    g_info = ctl_label(g_win, 1, 28 + R0 * 7, "The PC is asked ...");
    win_show(g_win);
    strcpy(g_path, "/");
    load("/");
    if (g_send[0]) {
        strcpy(g_why, "Send puts here ");
        strcat(g_why, ending(g_send));
        info(g_why);
    }
    while (!g_gone) {
        n = k_wait();
        r = desk_event(&e, n < 0 && g_near[0][0] ? 250 : n);
        if (r < 0)
            break;
        if (!r) {
            k_alone();
            back(0);
            continue;
        }
        if (e.kind == EV_CLOSE) {
            back(1);
            for (n = 0; n < OPENED && g_near[n][0]; n++)
                ;
            if (n && !ask("Close", "What is open goes back no more", "Close", 0))
                continue;
            break;
        }
        if (e.kind == EV_SIZE)
            size(&e);
        else if (e.kind == EV_KEY)
            k_text(e.text);
        else if (e.kind == EV_MENU && e.ctl == 0)
            menu(e.key);
        else if (e.kind == EV_MENU && e.ctl == 1)
            place(e.key);
        else if (e.kind == EV_MENU) {
            g_mode = e.key;
            info(e.key ? e.key == 1 ? "Photographs in Mode 1" : "Photographs in Mode 2" : "Photographs in Mode 0");
        } else if (e.kind == EV_SCROLL)
            to(g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : (e.key == SCROLL_PAGEUP ? -1 : 1) * (g_rows - 1)));
        else if (e.kind == EV_GRID) {
            if (g_top + e.key == g_sel)
                open_sel();
            else
                choose(g_top + e.key);
        } else if (e.kind == EV_CLICK) {
            n = e.ctl - g_b;
            if (n == 0)
                parent();
            else if (n == 1)
                open_sel();
            else if (n == 2)
                get_sel();
            else if (n == 3)
                send();
        }
    }
    unlink(g_file);
    if (!g_gone)
        win_close(g_win);
    desk_close();
    return 0;
}
