// saver.cpp - the screen saver (plan item 261)
//
//      desksaver [KIND]            0 stars, 1 pipes, 2 a clock, 3 colours, 4 dark; else what Screen chose (~/.deskrc: saving N)
//
//      on the PC:   tools/lcc.py sdk/desk/saver.cpp -o DESKSAVER --pages 20
//
// The desktop starts it when nobody has touched a key or the mouse for a while, and lends it the screen; any key, a button or a
// move of the mouse ends it. It runs on a console as well. What the machine is doing matters more than this: it gives way.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <gfx.h>
#define U_BUF 512
#include "util.h"
#include "rc.h"

enum { STARS, PIPES, CLOCK, COLOURS, DARK, KINDS };
enum { NS = 22 };
int g_x[NS], g_y[NS], g_vx[NS], g_vy[NS];       // a star: where it is from the middle and how fast, in 64ths
int g_at[NS];                           // the byte of the screen that has it
char g_was[NS];                         // it is there
int g_mode;
char g_pens[17];

int near(int n) { return rand() % n; }

void inks(const char *p, int n)         // pens 0 to n - 1, the rest and the border black
{
    memset(g_pens, 0, 17);
    memcpy(g_pens, p, n);
    gfx_inks(g_pens);
}

// ---- stars: they come from the middle, faster and faster ---------------------------------------------------------
void star(int k)
{
    do {
        g_vx[k] = near(161) - 80;
        g_vy[k] = near(101) - 50;
    } while (abs(g_vx[k]) + abs(g_vy[k]) < 24);
    g_x[k] = g_vx[k] * 4;
    g_y[k] = g_vy[k] * 4;
}

void stars(int first)
{
    char b[1];
    int k, x, y, v, pen;
    if (first) {
        inks("\000\013\027\032", 4);
        for (k = 0; k < NS; k++) {
            star(k);
            for (x = near(20); x; x--) {
                g_x[k] += g_vx[k];
                g_y[k] += g_vy[k];
            }
            g_was[k] = 0;
        }
    }
    for (k = 0; k < NS; k++) {
        if (g_was[k])
            gfx_fill(g_at[k], 0, 1, 1);
        g_x[k] += g_vx[k];
        g_y[k] += g_vy[k];
        g_vx[k] += g_vx[k] / 16;
        g_vy[k] += g_vy[k] / 16;
        x = 160 + g_x[k] / 64;
        y = 100 + g_y[k] / 64;
        g_was[k] = x >= 0 && x < 320 && y >= 0 && y < 200;
        if (!g_was[k]) {
            star(k);
            continue;
        }
        v = abs(g_vx[k]) + abs(g_vy[k]);
        pen = v > 220 ? 3 : v > 110 ? 2 : 1;
        g_at[k] = gfx_at(x >> 2, y);
        b[0] = gfx_bit(1, x & 3, pen);
        gfx_blit(g_at[k], b, 1, 1);
    }
}

// ---- pipes: they grow and turn until the screen is full ----------------------------------------------------------
char g_full[40 * 25];
int g_px, g_py, g_dir, g_pen, g_left;

void pipes(int first)
{
    int t, k, x, y;
    if (first) {
        inks("\000\002\006\022\030\010\024\017\005\013\025\020\032\016\003\011", 16);
        memset(g_full, 0, sizeof g_full);
        g_left = 0;
        g_pen = 0;
    }
    if (!g_left) {                      // a new one
        for (t = 0; t < 60; t++) {
            g_px = near(40);
            g_py = near(25);
            if (!g_full[g_py * 40 + g_px])
                break;
        }
        if (t == 60) {                  // (there is no room: from the beginning)
            gfx_fill(0, 0, 80, 200);
            memset(g_full, 0, sizeof g_full);
        }
        g_pen = g_pen % 15 + 1;
        g_dir = near(4);
        g_left = 60 + near(60);
    }
    g_full[g_py * 40 + g_px] = 1;
    t = gfx_at(g_px * 2, g_py * 8);
    gfx_fill(t, gfx_pen(0, g_pen), 2, 7);
    gfx_fill(t, gfx_bit(0, 0, g_pen == 12 ? 13 : 12) | gfx_bit(0, 1, g_pen), 1, 2);
    g_left--;
    if (!near(6))
        g_dir = (g_dir + 1 + 2 * near(2)) & 3;
    for (k = 0; k < 4; k++) {           // on, or round a corner
        x = g_px + (g_dir == 0) - (g_dir == 2);
        y = g_py + (g_dir == 1) - (g_dir == 3);
        if (x >= 0 && x < 40 && y >= 0 && y < 25 && !g_full[y * 40 + x]) {
            g_px = x;
            g_py = y;
            return;
        }
        g_dir = (g_dir + 1) & 3;
    }
    g_left = 0;
}

// ---- a clock, now here, now there --------------------------------------------------------------------------------
enum { CW = 50, CH = 44 };              // its size: bytes, lines
int g_cx, g_cy;

void digit(int x, int y, int n)         // of seven strokes, 9 bytes wide
{
    int s = "\167\044\135\155\056\153\173\045\177\157"[n], b = gfx_pen(1, 1 + near(3));
    if (s & 1) gfx_fill(gfx_at(x + 1, y), b, 7, 5);
    if (s & 2) gfx_fill(gfx_at(x, y + 4), b, 2, 17);
    if (s & 4) gfx_fill(gfx_at(x + 7, y + 4), b, 2, 17);
    if (s & 8) gfx_fill(gfx_at(x + 1, y + 19), b, 7, 5);
    if (s & 16) gfx_fill(gfx_at(x, y + 22), b, 2, 17);
    if (s & 32) gfx_fill(gfx_at(x + 7, y + 22), b, 2, 17);
    if (s & 64) gfx_fill(gfx_at(x + 1, y + 38), b, 7, 5);
}

void clock_(int first)
{
    struct lc_time t;
    if (first)
        inks("\000\013\017\030", 4);
    else
        gfx_fill(gfx_at(g_cx, g_cy), 0, CW, CH);
    g_cx = near(80 - CW);
    g_cy = near(200 - CH);
    gettime(&t);
    digit(g_cx, g_cy, t.hour / 10);
    digit(g_cx + 11, g_cy, t.hour % 10);
    gfx_fill(gfx_at(g_cx + 24, g_cy + 12), 0xFF, 2, 6);
    gfx_fill(gfx_at(g_cx + 24, g_cy + 26), 0xFF, 2, 6);
    digit(g_cx + 30, g_cy, t.minute / 10);
    digit(g_cx + 41, g_cy, t.minute % 10);
}

// ---- colours: a picture in fifteen pens, whose colours go round --------------------------------------------------
const char g_wheel[16] = "\002\013\024\023\022\025\030\017\006\007\010\005\004\003\001";
int g_turn, g_what;

void picture()
{
    int k;
    g_what = (g_what + 1) % 3;
    if (g_what == 0)                    // squares in squares
        for (k = 0; k < 25; k++)
            gfx_fill(gfx_at(k + k / 2, k * 4), gfx_pen(0, k % 15 + 1), 80 - 2 * (k + k / 2), 200 - 8 * k);
    else if (g_what == 1)               // a cloth
        for (k = 0; k < 200; k++)
            gfx_fill(gfx_at(k % 10 * 8, k / 10 * 10), gfx_pen(0, (k % 10 * 3 + k / 10 * 2) % 15 + 1), 8, 10);
    else                                // stairs
        for (k = 0; k < 40; k++) {
            gfx_fill(gfx_at(k * 2, 0), gfx_pen(0, k % 15 + 1), 2, 100 - (k & 7) * 6);
            gfx_fill(gfx_at(k * 2, 100 - (k & 7) * 6), gfx_pen(0, (54 - k) % 15 + 1), 2, 100 + (k & 7) * 6);
        }
}

void colours(int first)
{
    int k;
    if (first || g_turn == 600) {
        if (!first)
            g_turn = 0;
        picture();
    }
    g_turn++;
    for (k = 0; k < 15; k++)
        g_pens[k + 1] = g_wheel[(k + g_turn) % 15];
    g_pens[0] = g_pens[16] = 0;
    gfx_inks(g_pens);
}

// ------------------------------------------------------------------------------------------------------------------
int main(int argc, char **argv)
{
    char keys[10];
    int m[3], kind, first = 1, n, k, every;
    kind = argc > 1 ? atoi(argv[1]) : rc_get("saving", 0);
    if (kind < 0 || kind >= KINDS)
        kind = 0;
    g_mode = kind == PIPES || kind == COLOURS ? 0 : 1;
    every = kind == STARS ? 1 : kind == PIPES ? 3 : kind == CLOCK ? 250 : kind == COLOURS ? 5 : 50;
    if (gfx_open(g_mode) < 0) {
        puts("desksaver: it wants the screen: a console, in the foreground");
        return 1;
    }
    setnice(0, 10);
    srand((int)jiffies());
    g_what = near(3);
    memset(g_pens, 0, 17);
    gfx_inks(g_pens);
    for (n = 0; n < 15; n++) {          // (the key that started it goes up again, the mouse comes to rest)
        gfx_wait();
        gfx_press(keys);
        gfx_mouse(m);
    }
    for (n = 0;; n++) {
        if (gfx_wait())                 // (back from another console: a dark screen)
            first = 1;
        gfx_press(keys);
        for (k = 0; k < 10 && !keys[k]; k++)
            ;
        gfx_mouse(m);
        if (k < 10 || m[0] || m[1] || m[2])
            break;
        if (!first && n % every)
            continue;
        if (kind == STARS)
            stars(first);
        else if (kind == PIPES)
            pipes(first);
        else if (kind == CLOCK)
            clock_(first);
        else if (kind == COLOURS)
            colours(first);
        first = 0;
    }
    gfx_close();
    return 0;
}
