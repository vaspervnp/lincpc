// present.cpp - Slides: the slides of a Markdown file in a list, and the presentation (plan item 204)
//
//      deskslides [talk.md]
//
//      on the PC:   tools/lcc.py sdk/desk/present.cpp -o DESKSLID --pages 28
//
// The text is written in Markdown (Edit starts it, or Notepad); this shows where its slides begin
// (slide.h) and has them presented on the whole screen by slides, from the first or from the one that
// is chosen. The colours that the menu gives are a comment at the beginning of the file.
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
#define sl_b u_buf
#include "slide.h"
#include "filedlg.h"

enum { NAME = 36, COLS = 75, ROWS = 17, C0 = 40, R0 = 14 };
char g_title[SL_MAX][NAME];
int g_top, g_sel, g_cols = C0, g_rows = R0;
char g_path[80];
int g_win, g_grid, g_bar, g_say, g_b[3];

// the colours of the menu: paper, text, titles, the rest
enum { NLOOK = 6 };
const char g_look[NLOOK * 4] = {1, 26, 24, 20,  0, 26, 24, 11,  26, 0, 6, 2,  25, 0, 3, 1,  9, 26, 24, 22,  4, 26, 24, 16};

const char *g_new = "<!-- colours 1 26 24 20 -->\n# The title\n\nWho, and when\n\n# The second slide\n\n- A point\n"
                    "+ One that comes with the next key\n+ And another\n\n## A heading\n\nText, with **bold** in it.\n";

void sl_found(int k, const char *s)     // (the marks of its text go: they are the slide's matter)
{
    char *to = g_title[k];
    int n = 0;
    for (; *s && n < NAME - 1; s++)
        if (*s != '*' && *s != '`' && !(*s == '#' && !n) && !(*s == ' ' && !n))
            to[n++] = *s;
    while (n && (to[n - 1] & 0xC0) == 0x80 && !*s == 0)     // (cut in the middle of a letter, maybe)
        n--;
    if (n && to[n - 1] >= 0xC0)
        n--;
    to[n] = 0;
    if (to[0] == '!' && to[1] == '[')
        strcpy(to, "(a picture)");
}

void say(const char *s)
{
    ctl_text(g_win, g_say, s);
}

int cells(const char *s)                // so many columns: a letter of UTF-8 is one
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void show()
{
    char t[COLS + 50], num[8];
    for (int r = 0; r < g_rows; r++) {
        int i = g_top + r, n = 0;
        t[0] = 0;
        if (i < sl_n) {
            itoa(i + 1, num);
            strcpy(t, i < 9 ? "  " : " ");
            strcat(t, num);
            strcat(t, "  ");
            strcat(t, g_title[i][0] ? g_title[i] : "...");
            n = cells(t);
        }
        int k = strlen(t), full = g_cols > 55 ? 55 : g_cols;
        while (n < full) {
            t[k++] = ' ';
            n++;
        }
        t[k] = 0;
        if (k > 56) {                   // (a message holds 56 bytes: cut at a letter)
            for (k = 40; (t[k] & 0xC0) == 0x80; k--)
                ;
            char *rest = t + k;
            int c = 0;
            for (char *p = t; p < rest; p++)
                c += (*p & 0xC0) != 0x80;
            grid_put(g_win, g_grid, r, c, rest);
            *rest = 0;
        }
        grid_put(g_win, g_grid, r, 0, t);
    }
    grid_mark(g_win, g_grid, sl_n && g_sel >= g_top && g_sel < g_top + g_rows ? g_sel - g_top : -1);
    scroll_set(g_win, g_bar, g_top, sl_n, g_rows);
}

void again()                            // the file is read (anew: Markdown may have changed it)
{
    char t[34];
    int ok = g_path[0] && sl_read(g_path) == 0;
    if (!ok)
        sl_n = 0;
    if (g_sel >= sl_n)
        g_sel = sl_n ? sl_n - 1 : 0;
    if (g_top > g_sel)
        g_top = g_sel;
    show();
    if (!g_path[0])
        strcpy(t, "File: New, or Open a .md file");
    else if (!ok)
        strcpy(t, "The file cannot be read");
    else {
        t[0] = 0;
        u_num(t, sl_n);
        strcat(t, sl_n == 1 ? " slide" : " slides");
    }
    say(t);
}

void present(int from)
{
    char t[8];
    again();
    if (!sl_n)
        return;
    int fd = open(SL_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    itoa(from + 1, t);
    write(fd, t, strlen(t));
    write(fd, " ", 1);
    write(fd, g_path, strlen(g_path));
    close(fd);
    desk_run("=/usr/bin/slides -t");
}

void edit()                             // its text, in Markdown or in Notepad
{
    struct stat st;
    char cmd[100];
    if (!g_path[0]) {
        say("File: New, or Open a .md file");
        return;
    }
    const char *p = stat("/usr/bin/deskmd", &st) == 0 ? "/usr/bin/deskmd" : "/usr/bin/desknote";
    strcpy(cmd, p);
    strcat(cmd, " ");
    strcat(cmd, g_path);
    if (strlen(cmd) < 62)
        desk_run(cmd);
    else
        spawn(p, g_path);
}

void colours(int look)                  // the file with these: a line at its beginning, or the one it has
{
    char tmp[84], line[48];
    if (!g_path[0] || sl_read(g_path) < 0)
        return;
    strcpy(tmp, g_path);
    char *q = tmp;
    for (char *p = tmp; *p; p++)
        if (*p == '/')
            q = p + 1;
    strcpy(q, ".slides.new");
    strcpy(line, "<!-- colours");
    for (int k = 0; k < 4; k++) {
        strcat(line, " ");
        u_num(line, g_look[look * 4 + k]);
    }
    strcat(line, " -->\n");
    int in = open(g_path, O_RDONLY, 0), out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644), n, bad = 0;
    long at = 0, skip = sl_inkat, to = (long)sl_inkat + sl_inklen;
    if (in < 0 || out < 0)
        bad = 1;
    else {
        n = strlen(line);
        bad = write(out, line, n) != n;
        while (!bad && (n = read(in, u_buf, U_BUF)) > 0) {
            int a = 0, b = n;           // (what of this piece is the old line: not again)
            if (skip >= 0 && at < to && at + n > skip) {
                a = skip > at ? (int)(skip - at) : 0;
                b = to < at + n ? (int)(to - at) : n;
                bad = write(out, u_buf, a) != a || write(out, u_buf + b, n - b) != n - b;
            } else
                bad = write(out, u_buf, n) != n;
            at += n;
        }
    }
    if (in >= 0)
        close(in);
    if (out >= 0 && close(out) < 0)
        bad = 1;
    if (bad) {
        unlink(tmp);
        say("Cannot write the file");
        return;
    }
    unlink(g_path);
    rename(tmp, g_path);
    again();
    say("The slides have these colours");
}

void file(int what)                     // 0 New, 1 Open
{
    char p[64];
    p[0] = 0;
    if (strlen(g_path) < 64)
        strcpy(p, g_path);
    if (what == 0 && p[0]) {            // (in the same directory, no name yet)
        int n = strlen(p);
        while (n > 1 && p[n - 1] != '/')
            n--;
        p[n > 1 ? n - 1 : 1] = 0;
    }
    if (u_dialog(what == 0, "md", p) <= 0)
        return;
    if (what == 0) {
        struct stat st;
        if (stat(p, &st) < 0) {
            int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0) {
                say("Cannot write the file");
                return;
            }
            write(fd, g_new, strlen(g_new));
            close(fd);
        }                               // (one that is there stays as it is)
    }
    strcpy(g_path, p);
    g_top = g_sel = 0;
    u_title(g_win, "Slides", g_path);
    again();
    if (what == 0)
        edit();
}

void choose(int i)
{
    if (i < 0 || i >= sl_n)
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
        printf("deskslides: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Slides", 12, 10, C0 + 5, 26 + R0 * 7 + 12);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "File|New|Open|Read again|Quit");
    win_menu(g_win, "Colours|Blue|Night|Paper|Desktop|Green|Purple");
    g_b[0] = ctl_button(g_win, 1, 1, 9, "Present");
    g_b[1] = ctl_button(g_win, 11, 1, 11, "From here");
    g_b[2] = ctl_button(g_win, 23, 1, 6, "Edit");
    g_grid = ctl_grid(g_win, 1, 15, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 15, R0 * 7);
    g_say = ctl_label(g_win, 1, 17 + R0 * 7, "");
    if (argc > 1 && strlen(argv[1]) < 79) {
        strcpy(g_path, argv[1]);
        u_title(g_win, "Slides", g_path);
    }
    again();
    win_show(g_win);
    struct DeskEvent e;
    while (desk_event(&e, -1) > 0) {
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
            if (g_top > sl_n - g_rows) g_top = sl_n - g_rows;
            if (g_top < 0) g_top = 0;
            show();
        } else if (e.kind == EV_CLICK) {
            if (e.ctl == g_b[2])
                edit();
            else
                present(e.ctl == g_b[1] ? g_sel : 0);
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 1)
                colours(e.key);
            else if (e.key == 3)
                break;
            else if (e.key == 2)
                again();
            else
                file(e.key);
        } else if (e.kind == EV_SCROLL) {
            int top = g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                               : e.key == SCROLL_PAGEUP ? -(g_rows - 1) : g_rows - 1);
            if (top > sl_n - g_rows) top = sl_n - g_rows;
            if (top < 0) top = 0;
            if (top != g_top) {
                g_top = top;
                show();
            }
        } else if (e.kind == EV_GRID) {
            int i = g_top + e.key;
            if (i == g_sel && i < sl_n)
                present(i);             // a second click: from there
            else
                choose(i);
        } else if (e.kind == EV_KEY)
            for (char *p = e.text; *p; p++)
                if (p[0] == 27 && p[1] == '[' && p[2]) {
                    p += 2;
                    if (*p == 'A')
                        choose(g_sel - 1);
                    else if (*p == 'B')
                        choose(g_sel + 1);
                } else if (*p == 13)
                    present(g_sel);
                else if ((*p | 32) == 'e')
                    edit();
    }
    win_close(g_win);
    desk_close();
    return 0;
}
