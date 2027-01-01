// backwin.cpp - Backups: a backup made with a button, and any file of one put back (plan item 246)
//
//      deskback
//
//      on the PC:   tools/lcc.py sdk/desk/backwin.cpp -o DESKBACK --pages 21
//
// backup (sdk/utils/backup.cpp) does it all; what it says goes into a file of /tmp, and the list is that file. First the
// backups; RETURN or Open shows the files of one, and there letters and RETURN look for a part of a path. Put back asks
// first: the buttons are then Go on and Cancel.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 256
#include "util.h"
#include "keys.h"

enum { COLS = 36, ROWS = 14, NMAX = 700, PATH = 28 };   // (PATH: where a path begins in a line of backup -l NAME)
enum { NOTHING, LISTS, FILES, MAKE, BACK };             // what backup is doing
int g_win, g_head, g_grid, g_bar, g_b[3], g_say;
unsigned g_at[NMAX];                    // where the lines of the list begin in the file
int g_n, g_top, g_sel, g_more;
int g_in;                               // 1: the files of g_name
int g_job, g_pid, g_ask;
char g_name[12], g_text[24], g_list[16], g_log[16], g_arg[140], g_l[134];
int g_quit, g_kept;                     // g_kept: a backup was made (2), or not (1): said when the list is there

char *line(int k)                       // line k of the list
{
    int fd = open(g_list, O_RDONLY, 0), n = 0;
    if (fd >= 0) {
        lseek(fd, g_at[k]);
        n = read(fd, g_l, 132);
        close(fd);
    }
    g_l[n > 0 ? n : 0] = 0;
    for (n = 0; g_l[n] && g_l[n] != '\n'; n++)
        ;
    g_l[n] = 0;
    return g_l;
}

void row(int k)
{
    char t[COLS + 1], *p;
    int n;
    memset(t, ' ', COLS);
    t[COLS] = 0;
    if (k < g_n) {
        p = line(k);
        n = strlen(p);
        if (!g_in && n > 40) {          // 270101a  2027-01-01 02:28   143 files    212K
            memcpy(t, p + 9, 16);
            memcpy(t + 17, p + 26, 11);
            memcpy(t + 29, p + n - 7, 7);
        } else if (g_in && n > PATH) {
            memcpy(t, p + 2, 6);
            p += PATH;
            n -= PATH;
            if (n > COLS - 7) {
                t[7] = t[8] = '.';
                memcpy(t + 9, p + n - (COLS - 9), COLS - 9);
            } else
                memcpy(t + 7, p, n);
        }
    }
    grid_put(g_win, g_grid, k - g_top, 0, t);
}

void mark()
{
    grid_mark(g_win, g_grid, g_sel >= g_top && g_sel < g_top + ROWS && g_sel < g_n ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, g_n, ROWS);
}

void show()
{
    for (int k = 0; k < ROWS; k++)
        row(g_top + k);
    mark();
}

void head()
{
    char t[40];
    if (!g_in)
        strcpy(t, "The backups there are");
    else {
        strcpy(t, g_name);
        strcat(t, g_text[0] ? ", with: " : ": its files");
        strcat(t, g_text);
    }
    ctl_text(g_win, g_head, t);
}

void buttons()
{
    ctl_text(g_win, g_b[0], g_ask ? "Go on" : g_in ? "All backups" : "Back up now");
    ctl_text(g_win, g_b[1], g_ask ? "Cancel" : g_in ? "" : "Open");
    ctl_text(g_win, g_b[2], g_ask ? "" : "Put back");
}

void job(int what)                      // backup started for that
{
    char fds[4], *to = what == LISTS || what == FILES ? g_list : g_log;
    int fd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (what == LISTS)
        strcpy(g_arg, "-l");
    else if (what == FILES) {
        strcpy(g_arg, "-l ");
        strcat(g_arg, g_name);
        if (g_text[0]) {
            strcat(g_arg, " \"");
            strcat(g_arg, g_text);
            strcat(g_arg, "\"");
        }
    } else if (what == MAKE)
        g_arg[0] = 0;                   // (BACK: g_arg is made by put_back)
    fds[0] = 255;
    fds[1] = fds[2] = fd;
    fds[3] = 0;
    g_pid = fd < 0 ? -1 : spawnfd("/usr/bin/backup", g_arg, fds);
    if (fd >= 0)
        close(fd);
    g_job = what;
    if (g_pid <= 0) {
        g_job = g_pid = 0;
        ctl_text(g_win, g_say, "backup is not there");
    } else
        ctl_text(g_win, g_say, what == LISTS || what == FILES ? "Reading ..." : what == MAKE ? "It is being made ..." : "Putting back ...");
}

void tail()                             // the last line that backup wrote, its end if it is long
{
    struct stat st;
    int fd = open(g_log, O_RDONLY, 0), n = 0, k;
    if (fd < 0)
        return;
    if (!stat(g_log, &st) && st.st_size > 130)
        lseek(fd, st.st_size - 130);
    while (n < 130 && (k = read(fd, u_buf + n, 130 - n)) > 0)
        n += k;
    close(fd);
    while (n && u_buf[n - 1] == '\n')
        n--;
    u_buf[n] = 0;
    for (k = n; k && u_buf[k - 1] != '\n'; k--)
        ;
    if (!memcmp(u_buf + k, "backup: ", 8))
        k += 8;
    ctl_text(g_win, g_say, u_buf + (n - k > 31 ? n - 31 : k));
}

void lines()                            // the list's file is there: where its lines begin
{
    int fd = open(g_list, O_RDONLY, 0), n, k;
    unsigned at = 0;
    int fresh = 1;
    g_n = g_top = g_sel = g_more = 0;
    while (fd >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        for (k = 0; k < n; k++, at++) {
            if (fresh) {
                if (g_n < NMAX)
                    g_at[g_n++] = at;
                else
                    g_more = 1;
            }
            fresh = u_buf[k] == '\n';
        }
    if (fd >= 0)
        close(fd);
    if (!g_in) {                        // (the last one made first)
        for (k = 0; k < g_n / 2; k++) {
            at = g_at[k];
            g_at[k] = g_at[g_n - 1 - k];
            g_at[g_n - 1 - k] = at;
        }
        if (g_n == 1 && strlen(line(0)) < 40) {         // ("No backups in ...", or what went wrong)
            ctl_text(g_win, g_say, g_l);
            g_n = 0;
            return;
        }
    }
    strcpy(u_buf, "");
    u_num(u_buf, g_n);
    strcat(u_buf, g_more ? " of them: write a part of one" : g_in ? " files: write a part of a path" : g_n == 1 ? " backup" : " backups");
    ctl_text(g_win, g_say, u_buf);
}

void done()                             // backup has ended
{
    int was = g_job;
    g_job = g_pid = 0;
    if (was == LISTS || was == FILES) {
        lines();
        head();
        show();
        if (g_kept == 2)
            ctl_text(g_win, g_say, "Made, read back and right");
        else if (g_kept)
            tail();
        g_kept = 0;
        return;
    }
    tail();
    if (was == MAKE) {                  // the list anew, and how it went stays
        g_kept = 1;
        for (char *p = u_buf; *p; p++)
            if (!memcmp(p, " directories, ", 14))
                g_kept = 2;
        job(LISTS);
    }
}

void put_back()                         // what is chosen: asked about first, then done
{
    if (g_sel >= g_n) {
        ctl_text(g_win, g_say, "Choose one first");
        return;
    }
    strcpy(g_arg, "-y -r ");
    if (!g_in) {
        line(g_sel)[7] = 0;
        strcat(g_arg, g_l);
    } else {
        strcat(g_arg, g_name);
        strcat(g_arg, " \"");
        strcat(g_arg, line(g_sel) + PATH);
        strcat(g_arg, "\"");
    }
    g_ask = 1;
    buttons();
    ctl_text(g_win, g_say, !g_in ? "ALL its files over today's?" : g_l[strlen(g_l) - 1] == '/' ? "All in it over today's?" : "This file over today's?");
}

void open_it()
{
    if (g_in || g_sel >= g_n)
        return;
    line(g_sel)[7] = 0;
    strcpy(g_name, g_l);
    g_text[0] = 0;
    g_in = 1;
    g_n = g_top = 0;
    buttons();
    head();
    show();
    job(FILES);
}

void up()                               // the backups again
{
    g_in = g_n = g_top = 0;
    buttons();
    head();
    show();
    job(LISTS);
}

void choose(int k)
{
    if (k < 0 || k >= g_n)
        return;
    g_sel = k;
    if (k < g_top || k >= g_top + ROWS) {
        g_top = k < g_top ? k : k - ROWS + 1;
        show();
    } else
        mark();
}

void to(int top)
{
    if (top > g_n - ROWS)
        top = g_n - ROWS;
    if (top < 0)
        top = 0;
    if (top != g_top) {
        g_top = top;
        show();
    }
}

void key(int c)
{
    int n = strlen(g_text);
    if (g_ask || g_pid)
        return;
    if (c == K_UP || c == K_DOWN)
        choose(g_sel + (c == K_DOWN ? 1 : -1));
    else if (!g_in) {
        if (c == 13)
            open_it();
        else if (c == 27 || c == 'q')
            g_quit = 1;
    } else if (c == 27) {
        if (g_text[0]) {
            g_text[0] = 0;
            head();
            job(FILES);
        } else
            up();
    } else if (c == 13)
        job(FILES);
    else if ((c == 127 || c == 8) && n) {
        g_text[n - 1] = 0;
        head();
    } else if (c > ' ' && c < 127 && c != '"' && n < 10) {
        g_text[n] = c;
        g_text[n + 1] = 0;
        head();
    }
}

int main()
{
    struct DeskEvent e;
    int r, k;
    if (desk_open() < 0) {
        printf("deskback: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_list, "/tmp/.bl");
    u_num(g_list, getpid());
    strcpy(g_log, "/tmp/.bo");
    u_num(g_log, getpid());
    g_win = win_new("Backups", 16, 12, COLS + 4, 16 + ROWS * 7 + 30);
    if (g_win < 0)
        return 1;
    g_head = ctl_label(g_win, 1, 2, "The backups there are");
    g_grid = ctl_grid(g_win, 1, 12, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 1, 12, ROWS * 7);
    g_b[0] = ctl_button(g_win, 1, 14 + ROWS * 7, 13, "Back up now");
    g_b[1] = ctl_button(g_win, 15, 14 + ROWS * 7, 8, "Open");
    g_b[2] = ctl_button(g_win, 24, 14 + ROWS * 7, 10, "Put back");
    g_say = ctl_label(g_win, 1, 28 + ROWS * 7, "");
    win_show(g_win);
    job(LISTS);
    while (!g_quit) {
        r = desk_event(&e, g_pid ? 25 : k_wait());
        if (r < 0)
            break;
        if (g_pid && waitpid(g_pid, WNOHANG) == g_pid)
            done();
        else if (g_pid && g_job >= MAKE)
            tail();
        if (!r) {
            k_alone();
            continue;
        }
        if (e.kind == EV_CLOSE) {
            if (!g_pid)
                break;
        } else if (e.kind == EV_KEY)
            k_text(e.text);
        else if (e.kind == EV_SCROLL)
            to(g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? 1 - ROWS : ROWS - 1));
        else if (g_pid)
            continue;
        else if (e.kind == EV_GRID && !g_ask) {
            k = g_top + e.key;
            if (k == g_sel && k < g_n && !g_in)
                open_it();
            else
                choose(k);
        } else if (e.kind == EV_CLICK) {
            if (g_ask) {
                if (e.ctl == g_b[2])
                    continue;
                g_ask = 0;
                buttons();
                ctl_text(g_win, g_say, "");
                if (e.ctl == g_b[0])
                    job(BACK);
            } else if (e.ctl == g_b[2])
                put_back();
            else if (e.ctl == g_b[1])
                open_it();
            else if (g_in)
                up();
            else
                job(MAKE);
        }
    }
    unlink(g_list);
    unlink(g_log);
    win_close(g_win);
    desk_close();
    return 0;
}
