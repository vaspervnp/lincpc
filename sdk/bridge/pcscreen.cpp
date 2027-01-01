// pcscreen.cpp - pcscreen: the screen of the PC on the whole screen here, its mouse and its keys, by LinCPC Bridge (plan item 258)
//
//      pcscreen [-0|-1|-2]             in that mode: 160 x 200 dots in 16 colours, 320 in 4, 640 in two (the first time)
//      -w                              what goes wrong is shown on the screen, until a key (the start menu)
//
//      on the PC:   tools/lcc.py sdk/bridge/pcscreen.cpp -o PCSCREEN --pages 24
//
// The bridge looks at the PC's screen, makes the bytes of ours of it and sends what has changed, in pieces
// (bridge/LinCPC.Bridge/Api/ScreenApi.cs, Desk/View.cs): all that is done here is to put them there. Each frame is answered
// with a 0 when it is drawn. What is typed goes there, and how far the mouse went. COPY and a key after it are for us: nearer and
// farther, the mode, the keys that the CPC has not. COPY twice shows them.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include <http.h>
#define GFX_NO_PLOT
#include <gfx.h>
#define U_BUF 512
#include "../desk/util.h"
#include "brask.h"

enum { FRAME = 1300 };
enum { S_RETURN = 1, S_BACK, S_TAB, S_ESC, S_LEFT, S_UP, S_RIGHT, S_DOWN, S_PGUP, S_PGDN, S_HOME, S_END, S_DEL, S_INS, S_MENU, S_WIN, S_F1 };
struct http g_h;
char g_buf[FRAME], g_cell[640 + 130];
char g_why[82];
char g_down[10], g_hit[10];             // the keys that are down; those that were pressed
int g_mode = 2;
int g_copy;                             // COPY was pressed: the next key is for us
int g_drop;                             // what is typed is let alone for so many looks: it was for us
int g_arrows;                           // the cursor keys move the pointer, ENTER is the button
int g_buttons, g_fast;
int g_esc;                              // 1: an ESC came, 2: ESC [; g_wait: looks since then
int g_wait;
int g_help;
char g_part[6];                         // a letter on its way: 'c', its bytes' number, they; how many have come, and are to
int g_np, g_need;

int take(char *to, int n)               // n bytes of the line: 0 it has ended
{
    int k, got = 0;
    while (got < n) {
        if (g_h.at < g_h.n) {
            to[got++] = g_h.buf[g_h.at++];
            continue;
        }
        k = read(g_h.fd, to + got, n - got);
        if (k <= 0)
            return 0;
        got += k;
    }
    return 1;
}

int coming()                            // 1: bytes wait, 0: none, -1: it has ended
{
    if (g_h.at < g_h.n)
        return 1;
    int n = sockavail(g_h.fd);
    if (n > 0)
        return 1;
    n = ioctl(g_h.fd, 0, 0);
    return n == 3 || n < 0 || n >= 0xF0 ? -1 : 0;
}

int call()                              // the connection: 101, or why not
{
    int r = br_open();
    if (!r)
        r = br_begin(&g_h, "GET /api/screen");
    if (r)
        return r;
    br_put(" HTTP/1.1\r\nHost: ");
    br_put(br_host);
    br_put("\r\nConnection: Upgrade\r\nUpgrade: lincpc-screen");
    if (br_code[0]) {
        br_put("\r\nKey: ");
        br_put(br_code);
    }
    br_put("\r\n\r\n");
    br_flush();
    return br_answer(&g_h);
}

void tell(int what, int a, int b, int c, int n)         // a letter and n bytes
{
    char t[4];
    t[0] = what;
    t[1] = a;
    t[2] = b;
    t[3] = c;
    write(g_h.fd, t, n + 1);
}

void special(int key, int with) { tell('k', key, with, 0, 2); }

// ---- what comes ---------------------------------------------------------------------------------------------------
void inks(const char *p)
{
    char t[17];
    memcpy(t, p, 16);
    t[16] = p[0];
    gfx_inks(t);
}

int draw(char *p, int n)                // the pieces of a frame: 0 they make no sense
{
    char *end = p + n, *q, *to, *stop;
    int k, at, w, h;
    while (p < end) {
        k = *(int *)p;
        p += 2;
        if (k < 1 || p + k > end)
            return 0;
        at = *(int *)(p + 1);
        switch (*p) {
        case 'M':
            g_mode = p[1];
            gfx_open(g_mode);
            inks(p + 2);
            break;
        case 'I':
            inks(p + 1);
            break;
        case 'F':
            gfx_fill(at, p[3], p[4], p[5]);
            break;
        case 'R':
            gfx_blit(at, p + 5, p[3], p[4]);
            break;
        case 'P':
            w = p[3];
            h = p[4];
            to = g_cell;
            stop = g_cell + w * h;
            for (q = p + 5; q < p + k && to < stop;) {
                int c = *q++ & 255;
                if (c > 127) {
                    memset(to, *q++, c - 128);
                    to += c - 128;
                } else {
                    memcpy(to, q, c);
                    q += c;
                    to += c;
                }
            }
            gfx_blit(at, g_cell, w, h);
            break;
        }
        p += k;
    }
    return 1;
}

const char *g_lines[14] = {
    "COPY, and then:",
    "",
    "cursor up, down   nearer, farther",
    "0 1 2             the mode: colours or sharpness",
    "C                 colours for what is seen now",
    "R                 all of it again",
    "M                 the cursor keys move the pointer, ENTER clicks",
    "8 9               the wheel, up and down",
    "f1 to f9, f0      F1 to F10",
    "cursor left, right, P, N    Home, End, Page up, Page down",
    "W T X D           Windows key, ALT TAB, ALT F4, Delete",
    "Q                 back to LinCPC",
    "",
    "A key goes on." };

void help()                             // on our own screen: the picture comes again after it
{
    char p[17];
    memset(p, 0, 17);
    p[1] = GFX_BRIGHT_WHITE;
    gfx_open(2);
    gfx_inks(p);
    for (int k = 0; k < 14; k++)
        gfx_text(2, gfx_at(8, 24 + k * 10), g_lines[k], 1, 0);
    g_help = 1;
}

// ---- what goes --------------------------------------------------------------------------------------------------
int ours()                              // the key after COPY: 1 that was the end
{
    int k;
    for (k = 0; k < 80 && !gfx_key(g_hit, k); k++)
        ;
    if (k == 80 || k == KEY_SHIFT || k == KEY_CTRL)
        return 0;
    g_copy = 0;
    g_drop = 8;
    switch (k) {
    case KEY_UP: tell('z', '+', 0, 0, 1); break;
    case KEY_DOWN: tell('z', '-', 0, 0, 1); break;
    case KEY_LEFT: special(S_HOME, 0); break;
    case KEY_RIGHT: special(S_END, 0); break;
    case KEY_P: special(S_PGUP, 0); break;
    case KEY_N: special(S_PGDN, 0); break;
    case KEY_0: tell('v', 0, 0, 0, 1); break;
    case KEY_1: tell('v', 1, 0, 0, 1); break;
    case KEY_2: tell('v', 2, 0, 0, 1); break;
    case KEY_8: tell('w', 1, 0, 0, 1); g_copy = 1; break;       // (again and again, until another key)
    case KEY_9: tell('w', -1, 0, 0, 1); g_copy = 1; break;
    case KEY_C: tell('i', 0, 0, 0, 0); break;
    case KEY_R: tell('r', 0, 0, 0, 0); break;
    case KEY_W: special(S_WIN, 0); break;
    case KEY_T: special(S_TAB, 2); break;
    case KEY_X: special(S_F1 + 3, 2); break;
    case KEY_D: special(S_DEL, 0); break;
    case KEY_M: g_arrows = !g_arrows; break;
    case KEY_COPY:
    case KEY_H: help(); break;
    case KEY_Q: return 1;
    case 13: special(S_F1, 0); break;                           // the keypad's f1 to f9 and f0
    case 14: special(S_F1 + 1, 0); break;
    case 5: special(S_F1 + 2, 0); break;
    case 20: special(S_F1 + 3, 0); break;
    case 12: special(S_F1 + 4, 0); break;
    case 4: special(S_F1 + 5, 0); break;
    case 10: special(S_F1 + 6, 0); break;
    case 11: special(S_F1 + 7, 0); break;
    case 3: special(S_F1 + 8, 0); break;
    case 15: special(S_F1 + 9, 0); break;
    }
    return 0;
}

void typed(const char *s, int n)
{
    int c, k, i;
    for (i = 0; i < n; i++) {
        c = s[i] & 255;
        if (g_esc == 2) {
            g_esc = 0;
            k = c == 'A' ? S_UP : c == 'B' ? S_DOWN : c == 'C' ? S_RIGHT : c == 'D' ? S_LEFT : c == '3' ? S_DEL : 0;
            if (k && !(g_arrows && k != S_DEL))
                special(k, 0);
        } else if (g_esc && c == '[')
            g_esc = 2;
        else if (c == 27) {
            g_esc = 1;
            g_wait = 0;
        } else if (c == 13) {
            if (!(g_arrows && gfx_key(g_down, KEY_ENTER)))
                special(S_RETURN, 0);
        } else if (c == 127 || c == 8)
            special(S_BACK, 0);
        else if (c == 9)
            special(S_TAB, gfx_key(g_down, KEY_CTRL) ? 1 : 0);
        else if (c < 32)
            tell('^', c + 64, 0, 0, 1);
        else {                          // (the bytes of a letter may come one by one)
            if ((c & 0xC0) != 0x80) {
                g_need = c < 128 ? 1 : c < 0xE0 ? 2 : 3;
                g_np = 0;
            }
            if (g_np < g_need)
                g_part[2 + g_np++] = c;
            if (g_need && g_np == g_need) {
                g_part[0] = 'c';
                g_part[1] = g_np;
                write(g_h.fd, g_part, g_np + 2);
                g_need = g_np = 0;
            }
        }
    }
}

int step(int *m)                        // the joystick, and the cursor keys if they are the mouse: 1 one of them is down
{
    int up = gfx_key(g_down, KEY_JOY_UP), down = gfx_key(g_down, KEY_JOY_DOWN), left = gfx_key(g_down, KEY_JOY_LEFT), right = gfx_key(g_down, KEY_JOY_RIGHT);
    int fire = gfx_key(g_down, KEY_FIRE1), two = gfx_key(g_down, KEY_FIRE2), by;
    int joy = up | down | left | right | fire | two;
    if (g_arrows) {
        up |= gfx_key(g_down, KEY_UP);
        down |= gfx_key(g_down, KEY_DOWN);
        left |= gfx_key(g_down, KEY_LEFT);
        right |= gfx_key(g_down, KEY_RIGHT);
        if (gfx_key(g_down, KEY_ENTER))
            if (gfx_key(g_down, KEY_SHIFT))
                two = 1;
            else
                fire = 1;
    }
    if (up | down | left | right)
        g_fast += g_fast < 32;
    else
        g_fast = 0;
    by = 1 + (g_fast >> 2);             // (the longer the faster)
    m[0] += (right - left) * by;
    m[1] += (up - down) * by;
    m[2] |= fire | two << 1;
    return joy;
}

int clip(int v) { return v > 120 ? 120 : v < -120 ? -120 : v; }

int look()                              // the mouse and the keys: 1 the user wants to leave
{
    char t[32];
    int m[3], n, joy, b;
    gfx_press(g_hit);
    gfx_keys(g_down);
    gfx_mouse(m);
    joy = step(m);
    n = read(0, t, 31);
    if (g_help) {                       // (any key, or a button)
        if (n > 0 || m[2] & 0x303) {
            g_help = 0;
            g_drop = 4;
            tell('r', 0, 0, 0, 0);
        }
        return 0;
    }
    b = (m[2] | m[2] >> 8) & 3;
    if (m[0] || m[1] || b != g_buttons) {
        tell('m', clip(m[0]), clip(-m[1]), b, 3);
        if (b != (m[2] & 3))            // (it went down and up between two looks)
            tell('m', 0, 0, b = m[2] & 3, 3);
        g_buttons = b;
    }
    if (g_copy) {
        if (n > 0)
            n = 0;
        if (ours())
            return 1;
    } else if (gfx_key(g_hit, KEY_COPY)) {
        g_copy = 1;
        n = 0;
    }
    if (joy)
        g_drop = 4;
    if (g_drop) {
        g_drop--;
        n = 0;
        g_esc = 0;
    }
    if (n > 0)
        typed(t, n);
    else if (g_esc == 1 && ++g_wait > 3) {
        g_esc = 0;
        special(S_ESC, 0);
    }
    return 0;
}

int run()                               // until one of the two ends it: 0 from here
{
    int n, way;
    int m[3];
    char zero[1];
    zero[0] = 0;
    do {                                // (the click that started this is not one for the PC)
        gfx_wait();
        gfx_mouse(m);
    } while (m[2] & 0x303);
    gfx_press(g_hit);
    for (;;) {
        way = coming();
        if (way > 0) {
            if (!take(g_buf, 2))
                return 1;
            n = (g_buf[0] & 255) | (g_buf[1] & 255) << 8;
            if (!n) {
                http_line(&g_h, g_why, 80);
                return 1;
            }
            if (n > FRAME || !take(g_buf, n))
                return 1;
            if (!g_help && !draw(g_buf, n)) {
                strcpy(g_why, "The bridge and pcscreen do not understand each other");
                return 1;
            }
            write(g_h.fd, zero, 1);
        } else if (way < 0)
            return 1;
        if (way ? gfx_state() == 1 : 1)
            if (gfx_wait() && !g_help)
                tell('r', 0, 0, 0, 0);  // (the user was on another console)
        if (look())
            return 0;
    }
}

int main(int argc, char **argv)
{
    char p[17];
    int i, r, wait = 0, want = -1;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-w"))
            wait = 1;
        else if (argv[i][0] == '-' && argv[i][1] >= '0' && argv[i][1] <= '2')
            want = argv[i][1] - '0';
        else {
            puts("usage: pcscreen [-0 | -1 | -2]   (man pcscreen)");
            return 2;
        }
    if (gfx_open(2) < 0) {
        puts("pcscreen: this wants the whole screen: a console, or the start menu");
        return 1;
    }
    r = call();
    if (r == 101) {
        ttymode(0, 1 << TL_NDELAY);
        if (want >= 0)
            tell('v', want, 0, 0, 1);
        r = run();
        http_close(&g_h);
        if (r && !g_why[0])
            strcpy(g_why, "The PC has ended it");
    } else
        br_why(&g_h, r, "The bridge shows no screen (--screen)", g_why, 80);
    if (g_why[0] && wait) {
        memset(p, 0, 17);
        p[1] = GFX_BRIGHT_WHITE;
        gfx_open(2);
        gfx_inks(p);
        gfx_text(2, gfx_at(4, 88), g_why, 1, 0);
        gfx_text(2, gfx_at(4, 104), "A key goes back.", 1, 0);
        ttymode(0, 1 << TL_NDELAY);
        gfx_press(g_hit);
        do {
            gfx_wait();
            gfx_mouse((int *)g_cell);
        } while (read(0, g_buf, 8) <= 0 && !(g_cell[5] & 3));
    }
    ttymode(0, COOKED);
    gfx_close();
    if (g_why[0] && !wait)
        printf("pcscreen: %s\n", g_why);
    return g_why[0] != 0;
}
