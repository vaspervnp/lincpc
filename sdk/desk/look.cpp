// look.cpp - Screen: what is behind the windows, the screen saver, and what opens again with the desktop (plan item 261)
//
//      on the PC:   tools/lcc.py sdk/desk/look.cpp -o DESKLOOK --pages 41
//
// The picture is ~/.wallpaper: 'L', 'P', 80 bytes a line, 189 lines, in the desktop's four pens as Mode 1 has them, which the
// desktop reads at its start and when desk_reload asks for it. It is made here: of a GIF by gifpic (a small one is laid side by
// side), of a CPC screen (.scr, in any mode, with the colours that scr.h keeps in it: a colour that is none of the four becomes
// two of them in turn), or of a pattern. The rest are words of ~/.deskrc: saver (minutes, 0 never), saving (which),
// reopen (1: deskagain looks what is open and opens it again at the next start), wall (what the button says).
// Everything is done at the click: what one sees is what there is.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 2048
#include "util.h"
#include "rc.h"
#define FD_NOFILE
#include "filedlg.h"
#include "scr.h"

#ifdef __LINCPC__
#pragma everypart say
#endif

enum { WIDE = 80, HIGH = 189, TILE = 3840, NPAT = 6, NSAVE = 5, NMIN = 7 };
#define TMP "/tmp/.wall.pic"
int g_win, g_msg, g_pat, g_sav, g_min, g_again;
char g_path[70], g_out[70];
char g_tile[TILE];
char g_line[WIDE];
char g_tab[2][256];                     // a byte of a CPC screen as it is here, in lines of one kind and the other
int g_kind, g_after, g_saving, g_reopen;        // one colour 0, a picture 1, a pattern 2 ...

const int g_shape[NPAT - 1][16] = {
    {0x8080, 0, 0, 0, 0x0808, 0, 0, 0, 0x8080, 0, 0, 0, 0x0808, 0, 0, 0},                                                   // dots
    {0xFFFF, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0x8000, 0xFFFF, 0x0080, 0x0080, 0x0080, 0x0080, 0x0080, 0x0080, 0x0080},      // bricks
    {0x0180, 0x0660, 0x1818, 0x6006, 0x8001, 0, 0, 0, 0x0180, 0x0660, 0x1818, 0x6006, 0x8001, 0, 0, 0},                     // waves
    {0xFF10, 0x0010, 0xFF10, 0x0010, 0xFF10, 0x0010, 0xFF10, 0x0010, 0x10FF, 0x1000, 0x10FF, 0x1000, 0x10FF, 0x1000, 0x10FF, 0x1000},      // a basket
    {0x8888, 0x1111, 0x2222, 0x4444, 0x8888, 0x1111, 0x2222, 0x4444, 0x8888, 0x1111, 0x2222, 0x4444, 0x8888, 0x1111, 0x2222, 0x4444}};     // stripes
const int g_mins[NMIN] = {0, 1, 2, 5, 10, 20, 30};

void say(const char *s) { ctl_text(g_win, g_msg, s); }

void pat_text()
{
    char t[34];
    strcpy(t, "Pattern: ");
    strcat(t, g_kind == 2 ? "Dots" : g_kind == 3 ? "Bricks" : g_kind == 4 ? "Waves" : g_kind == 5 ? "Basket" : g_kind == 6 ? "Stripes" :
           g_kind == 7 ? "Stars" : "none");
    ctl_text(g_win, g_pat, t);
}

void sav_text()
{
    char t[34];
    strcpy(t, "Screen saver: ");
    strcat(t, g_saving == 0 ? "Stars" : g_saving == 1 ? "Pipes" : g_saving == 2 ? "Clock" : g_saving == 3 ? "Colours" : "Dark");
    ctl_text(g_win, g_sav, t);
}

void min_text()
{
    char t[34];
    if (!g_after)
        strcpy(t, "Never");
    else {
        strcpy(t, "After ");
        u_num(t, g_after);
        strcat(t, g_after == 1 ? " minute" : " minutes");
    }
    ctl_text(g_win, g_min, t);
}

void again_text()
{
    char t[34];
    strcpy(t, "Open all again at start: ");
    strcat(t, g_reopen ? "yes" : "no");
    ctl_text(g_win, g_again, t);
}

// ---- the picture -------------------------------------------------------------------------------------------------
int pen_byte(int p) { return p == 0 ? 0 : p == 1 ? 0xF0 : p == 2 ? 0x0F : 0xFF; }

int ground() { return rc_get("background", 1) & 3; }

char *wall(char *to)
{
    u_home(to);
    return strcat(to, strcmp(to, "/") ? "/.wallpaper" : ".wallpaper");
}

int begin_out()                         // the file that the desktop reads, its first four bytes
{
    char h[4];
    int fd = open(wall(g_out), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    h[0] = 'L'; h[1] = 'P'; h[2] = WIDE; h[3] = HIGH;
    if (fd >= 0)
        write(fd, h, 4);
    return fd;
}

int g_have;                             // lines that wait in u_buf

int out(int fd)                         // g_line goes out, many at a time: 0 there is no room
{
    memcpy(u_buf + WIDE * g_have++, g_line, WIDE);
    if (g_have < 24)
        return 1;
    g_have = 0;
    return write(fd, u_buf, WIDE * 24) == WIDE * 24;
}

int end_out(int fd, int ok)
{
    if (g_have && write(fd, u_buf, WIDE * g_have) != WIDE * g_have)
        ok = 0;
    g_have = 0;
    if (close(fd) < 0)
        ok = 0;
    if (!ok)
        unlink(g_out);
    return ok;
}

int whole(int fd, char *to, int n)      // n bytes of a file, however many come at a time
{
    int k, got = 0;
    while (got < n && (k = read(fd, to + got, n - got)) > 0)
        got += k;
    return got;
}

int pattern(int which)                  // 0 to NPAT - 1
{
    int back, ink, fd, y, x, k, bits, ok = 1;
    back = ground();
    ink = pen_byte(back == 1 ? 3 : back == 3 ? 1 : 2);
    back = pen_byte(back);
    srand(261);
    fd = begin_out();
    if (fd < 0)
        return 0;
    g_have = 0;
    for (y = 0; ok && y < HIGH; y++) {
        if (which == NPAT - 1) {        // stars: here and there one
            memset(g_line, back, WIDE);
            for (k = rand() % 3; k; k--) {
                x = rand() % WIDE;
                bits = 0x88 >> (rand() & 3);
                g_line[x] = back & ~bits | (rand() & 3 ? ink : 0) & bits;
            }
        } else
            for (x = 0; x < 4; x++) {
                bits = g_shape[which][y & 15] >> (12 - 4 * x) & 15;
                bits |= bits << 4;
                bits = back & ~bits | ink & bits;
                for (k = x; k < WIDE; k += 4)
                    g_line[k] = bits;
            }
        ok = out(fd);
    }
    return end_out(fd, ok);
}

int place()                             // gifpic's picture: in the middle, or, a small one, again and again
{
    char h[4];
    int in = open(TMP, O_RDONLY, 0), fd, w, n, x, y, k, top, left, ok = 1, back = pen_byte(ground());
    if (in < 0 || whole(in, h, 4) != 4 || h[0] != 'L' || h[1] != 'P') {
        if (in >= 0)
            close(in);
        return 0;
    }
    w = h[2];
    n = h[3];
    fd = begin_out();
    if (fd < 0) {
        close(in);
        return 0;
    }
    g_have = 0;
    k = w <= WIDE / 2 && n <= HIGH / 2 && w * n <= TILE;
    if (k)
        whole(in, g_tile, w * n);
    top = (HIGH - n) / 2;
    left = (WIDE - w) / 2;
    for (y = 0; ok && y < HIGH; y++) {
        memset(g_line, back, WIDE);
        if (k)
            for (x = 0; x < WIDE; x += w)
                memcpy(g_line + x, g_tile + y % n * w, WIDE - x < w ? WIDE - x : w);
        else if (y >= top && y < top + n)
            whole(in, g_line + left, w);
        ok = out(fd);
    }
    close(in);
    return end_out(fd, ok);
}

int part(int c, int k) { return k == 0 ? c / 9 : k == 1 ? c / 3 % 3 : c % 3; }          // green, red, blue of a colour: 0 to 2

void two(int c, const char *desk, int *a, int *b)       // the two pens which, in turn, come nearest to colour c
{
    int p, q, k, d, far, best = 9999;
    for (p = 0; p < 4; p++)
        for (q = p; q < 4; q++) {
            for (far = k = 0; k < 3; k++) {
                d = 2 * part(c, k) - part(desk[p], k) - part(desk[q], k);
                far += d * d * (k == 0 ? 6 : k == 1 ? 4 : 2);
                d = part(desk[p], k) - part(desk[q], k);
                far += d * d;           // (rather two that are alike)
            }
            if (far < best) {
                best = far;
                *a = p;
                *b = q;
            }
        }
}

void table(int mode, const char *ink, const char *desk)         // g_tab: what each byte of such a screen becomes
{
    char pen[2][16];
    int k, v, i, a, b, p, t;
    for (k = 0; k < 16; k++) {
        two(ink[k], desk, &a, &b);
        pen[0][k] = a;
        pen[1][k] = b;
    }
    for (v = 0; v < 256; v++)
        for (t = 0; t < 2; t++) {
            b = 0;
            for (i = 0; i < 4; i++) {   // the four points here, each from the point there that has its place
                if (mode == 1)
                    p = (v >> (7 - i) & 1) | (v >> (3 - i) & 1) << 1;
                else if (mode == 2)
                    p = (v >> (7 - 2 * i) | v >> (6 - 2 * i)) & 1;
                else {
                    a = i >> 1;
                    p = (v >> (7 - a) & 1) | (v >> (3 - a) & 1) << 1 | (v >> (5 - a) & 1) << 2 | (v >> (1 - a) & 1) << 3;
                }
                b |= gfx_bit(1, i, pen[(i + t) & 1][p]);
            }
            g_tab[t][v] = b;
        }
}

int screen()                            // a CPC screen: 1 it is made
{
    char ink[17], desk[4];
    int mode, in, fd, r, y, k, x, ok = 1;
    scr_desk(desk);
    memcpy(ink, desk, 4);
    memcpy(ink + 4, scr_ink0, 12);
    in = scr_open(g_path, &mode, ink);
    if (in < 0)
        return 0;
    table(mode < 0 ? 1 : mode, ink, desk);
    // the screen's lines lie eight apart in the file: by way of a file in memory they come in order
    fd = open(TMP, O_RDWR | O_CREAT | O_TRUNC, 0600);
    memset(u_buf, 0, U_BUF);
    for (k = 0; fd >= 0 && k < 8; k++)
        write(fd, u_buf, 2000);
    for (r = 0; ok && r < 8; r++) {
        ok = whole(in, u_buf, 2048) >= 2000;
        for (y = 0; ok && y < 25; y++) {
            char *t = g_tab[r & 1], *p = u_buf + y * WIDE;
            for (x = WIDE; x; x--) {
                *p = t[*p];
                p++;
            }
            lseek(fd, (long)(y * 8 + r) * WIDE);
            ok = write(fd, p - WIDE, WIDE) == WIDE;
        }
    }
    close(in);
    in = fd;
    fd = ok ? begin_out() : -1;
    g_have = 0;
    lseek(in, 5L * WIDE);               // (the taskbar has eleven lines: the middle of the picture)
    for (y = 0; ok && fd >= 0 && y < HIGH; y++) {
        whole(in, g_line, WIDE);
        ok = out(fd);
    }
    close(in);
    return fd >= 0 && end_out(fd, ok);
}

void shown(int kind)                    // the desktop takes it
{
    g_kind = kind;
    rc_put("wall", kind);
    desk_reload();
    pat_text();
}

void picture()
{
    char t[160], m[20];
    struct stat st;
    int n, pid, ok;
    if (u_dialog(0, "*", g_path) <= 0)
        return;
    say("A moment ...");
    desk_busy(1);
    n = strlen(g_path);
    if (n > 4 && (!strcmp(g_path + n - 4, ".scr") || !strcmp(g_path + n - 4, ".SCR")))
        ok = screen();
    else if (stat("/usr/bin/gifpic", &st) < 0) {
        desk_busy(0);
        say("For a GIF: cpk install deskweb");
        return;
    } else {
        strcpy(t, "-m 1 -w 320 -h 189 ");
        strcat(t, g_path);
        strcat(t, " " TMP);
        pid = spawn("/usr/bin/gifpic", t);
        if (pid > 0)
            while (waitpid(pid, WNOHANG) == 0)
                msleep(100);
        ok = place();
    }
    unlink(TMP);
    desk_busy(0);
    if (ok) {
        shown(1);
        m[0] = 0;
        say("It is behind the windows");
    } else
        say("Not a GIF, nor a CPC screen");
}

int main()
{
    struct DeskEvent e;
    int pic, one, test, k;
    if (desk_open() < 0) {
        printf("desklook: no desktop runs (startx)\n");
        return 1;
    }
    g_kind = rc_get("wall", 0);
    g_after = rc_get("saver", 0);
    g_saving = rc_get("saving", 0) % NSAVE;
    g_reopen = rc_get("reopen", 0);
    g_win = win_new("Screen", 20, 30, 38, 100);
    if (g_win < 0)
        return 1;
    ctl_label(g_win, 2, 3, "Behind the windows:");
    pic = ctl_button(g_win, 2, 12, 17, "A picture ...");
    one = ctl_button(g_win, 20, 12, 16, "One colour");
    g_pat = ctl_button(g_win, 2, 26, 34, "Pattern");
    g_sav = ctl_button(g_win, 2, 44, 34, "Screen saver");
    g_min = ctl_button(g_win, 2, 58, 20, "Never");
    test = ctl_button(g_win, 23, 58, 13, "Show it");
    g_again = ctl_button(g_win, 2, 76, 34, "Open again");
    g_msg = ctl_label(g_win, 2, 91, "A click: the next one");
    pat_text();
    sav_text();
    min_text();
    again_text();
    win_show(g_win);
    while (desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind != EV_CLICK)
            continue;
        if (e.ctl == pic)
            picture();
        else if (e.ctl == one) {
            unlink(wall(g_out));
            shown(0);
            say("Its colour: in Settings");
        } else if (e.ctl == g_pat) {
            k = g_kind < 2 || g_kind > NPAT ? 2 : g_kind + 1;
            desk_busy(1);
            if (pattern(k - 2))
                shown(k);
            else
                say("It cannot be written");
            desk_busy(0);
        } else if (e.ctl == g_sav) {
            g_saving = (g_saving + 1) % NSAVE;
            rc_put("saving", g_saving);
            sav_text();
        } else if (e.ctl == g_min) {
            for (k = 0; k < NMIN && g_mins[k] <= g_after; k++)
                ;
            g_after = k == NMIN ? 0 : g_mins[k];
            rc_put("saver", g_after);
            min_text();
            desk_reload();
        } else if (e.ctl == test)
            desk_run("=/usr/bin/desksaver");
        else if (e.ctl == g_again) {
            g_reopen = !g_reopen;
            rc_put("reopen", g_reopen);
            again_text();
            if (g_reopen)
                desk_run("!/usr/bin/deskagain -w");
            say(g_reopen ? "From the next start on" : "No more");
        }
    }
    win_close(g_win);
    desk_close();
    return 0;
}
