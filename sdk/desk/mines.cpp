// mines.cpp - Mines on the desktop (plan item 202): find where the mines are without treading on one
//
//      deskmines [1-3]                 the level to begin with
//
//      on the PC:   tools/lcc.py sdk/desk/mines.cpp -o DESKMINE -I build/desk --pages 16
//
// A click opens a square: its number says how many of the eight around it have a mine. The right button
// puts a flag on one, or takes it away; so does the left one while Flags is on (F, or a click on it),
// for a mouse of one button. A click on a number that has as many flags around it opens the others. The
// first square that is opened is never a mine, nor are those around it. The best times are kept in
// ~/.mines. Drawn in pixels (pix.h) in all three modes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#define DESK_SIZE
#define DESK_DRAW
#include <desk.h>
#include <deskdraw.h>
#include <gfx.h>
#define U_BUF 256
#include "util.h"
#define PX_BITS
#define PX_TILES 18
#include "pix.h"

enum { MAXW = 30, MAXH = 16, PAD = MAXW + 2 };
enum { MINE = 16, OPEN = 32, FLAG = 64 };           // a square: how many mines are around it (0-8), and these
char g_f[PAD * (MAXH + 2)];             // the field, a square all around it that is not in it (OPEN)
const char g_lw[3] = {9, 16, 30}, g_lh[3] = {9, 16, 16}, g_lm[3] = {10, 40, 99};
const char *g_ln[3] = {"Beginner", "Intermediate", "Expert"};
int g_level, g_w, g_h, g_mines;
int g_state;                            // 0 nothing is open yet, 1 it goes on, 2 lost, 3 won
int g_left, g_flags, g_bang;            // squares to open; flags set; the mine that was trodden on
long g_t0;
int g_time;
int g_best[3];
int g_flagging;                         // the left button sets flags

int g_win, g_face, g_info, g_fb, g_vw;
int c_w, c_s;                           // a square's pixels across; a bitmap's pixel
enum { T_UP, T_LIGHT, T_DARK, T_FLAT, T_LINE, T_MINE, T_FLAG, T_BANG, T_N,          // (T_N + 1 to 7: the numbers)
       T_SHUT = 16, T_OPEN };           // a square of the field whole

const char g_inks[12] = {GFX_BRIGHT_WHITE, GFX_WHITE, GFX_BRIGHT_RED, GFX_GREEN, GFX_BLUE, GFX_RED, GFX_CYAN,
                         GFX_MAGENTA, GFX_PASTEL_BLUE, GFX_BLACK, GFX_BLACK, GFX_BLACK};
const char g_num[8][7] = {              // 5 x 7
    {0x30, 0x70, 0x30, 0x30, 0x30, 0x78, 0}, {0x70, 0xD8, 0x18, 0x70, 0xC0, 0xF8, 0}, {0xF0, 0x18, 0x70, 0x18, 0x18, 0xF0, 0},
    {0x18, 0x38, 0x58, 0xF8, 0x18, 0x18, 0}, {0xF8, 0xC0, 0xF0, 0x18, 0x18, 0xF0, 0}, {0x70, 0xC0, 0xF0, 0xD8, 0xD8, 0x70, 0},
    {0xF8, 0x18, 0x30, 0x30, 0x60, 0x60, 0}, {0x70, 0xD8, 0x70, 0xD8, 0xD8, 0x70, 0}
};
const char g_num3[8][5] = {             // 3 x 5, for Mode 0's four pixels
    {0x40, 0xC0, 0x40, 0x40, 0xE0}, {0xC0, 0x20, 0x40, 0x80, 0xE0}, {0xC0, 0x20, 0x40, 0x20, 0xC0}, {0xA0, 0xA0, 0xE0, 0x20, 0x20},
    {0xE0, 0x80, 0xC0, 0x20, 0xC0}, {0x60, 0x80, 0xE0, 0xA0, 0xE0}, {0xE0, 0x20, 0x40, 0x40, 0x40}, {0xE0, 0xA0, 0xE0, 0xA0, 0xE0}
};
const char g_pic[2][7] = {{0x10, 0x7C, 0xEC, 0xFE, 0x7C, 0x10, 0}, {0x38, 0x3C, 0x3C, 0x20, 0x20, 0x70, 0}};    // a mine, a flag
const char g_pic3[2][6] = {{0x40, 0xE0, 0xE0, 0xE0, 0x40, 0}, {0x60, 0x60, 0x40, 0x40, 0xE0, 0}};

int at(int x, int y)
{
    return (y + 1) * PAD + x + 1;
}

// ---- drawing -------------------------------------------------------------------------------------
void tiles()
{
    const char *n = px_mode == 0 ? "\x8\x7\x6\x8\x9\xA\x1\xB" : px_mode == 1 ? "\x3\x1\x2\x3\x2\x1\x1\x1" : "\x1\x1\x1\x1\x1\x1\x1\x1";
    if (px_mode == 0) {
        pix_ink(T_UP, 5);
        pix_ink(T_LIGHT, 4);
        pix_ink(T_DARK, 1);
        pix_ink(T_FLAT, 0);
        pix_ink(T_LINE, 5);
        pix_ink(T_FLAG, 6);
        pix_ink(T_BANG, 6);
    } else if (px_mode == 1) {
        pix_mix(T_UP, 2, 0, px_half);
        pix_ink(T_LIGHT, 0);
        pix_ink(T_DARK, 1);
        pix_ink(T_FLAT, 0);
        pix_mix(T_LINE, 1, 0, px_half);
        pix_ink(T_FLAG, 3);
        pix_ink(T_BANG, 2);
    } else {
        pix_mix(T_UP, 1, 0, px_quarter);
        pix_ink(T_LIGHT, 0);
        pix_ink(T_DARK, 1);
        pix_ink(T_FLAT, 0);
        pix_mix(T_LINE, 1, 0, px_half);
        pix_ink(T_FLAG, 1);
        pix_mix(T_BANG, 1, 0, px_half);
    }
    pix_ink(T_MINE, 1);
    for (int k = 0; k < 8; k++)
        if (T_N + 1 + k < 16)
            pix_ink(T_N + 1 + k, n[k]);
    // A square is two bytes by eight lines in every mode, two of them a tile: a shut one and an open one are
    // tiles of their own, and a new field one rectangle (five a square before: 30 x 16 took 1.7 s)
    const char *b = (const char *)px_b;
    int first = px_mode ? b[PX_RM + c_s - 1] : 0, last = b[PX_PM + (2 << px_mode) - 1];
    for (int k = 0; k < 32; k++) {
        int up = px_tile[k < 4 ? T_LIGHT : T_UP][k], line = px_tile[T_LINE][k], flat = px_tile[T_FLAT][k];
        up ^= (up ^ px_tile[T_LIGHT][k]) & (k & 1 ? 0 : first);
        up ^= (up ^ px_tile[T_DARK][k]) & (k > 27 ? 255 : k & 1 ? last : 0);
        px_tile[T_SHUT][k] = up;
        px_tile[T_OPEN][k] = flat ^ ((flat ^ line) & (k > 27 ? 255 : k & 1 ? last : 0));
    }
}

void sign(int x, int y, const char *big, const char *little, int rows, int t)
{
    if (px_mode == 0)
        pix_bits(x, y + 1, little, rows, 1, 1, 1, t);
    else
        pix_bits(x + c_s, y + 1, big, 6, 1, c_s, 1, t);
}

void draw(int x, int y)                 // a square
{
    int v = g_f[at(x, y)], px = x * c_w, py = y * 8, x1 = px + c_w - 1, n = v & 15;
    int shown = v & OPEN || g_state > 1 && v & MINE && !(v & FLAG);
    pix_rect(px, py, x1, py + 7, shown ? T_OPEN : T_SHUT);
    if (shown) {
        if (at(x, y) == g_bang)
            pix_rect(px, py, x1 - 1, py + 6, T_BANG);
        if (v & MINE)
            sign(px, py, g_pic[0], g_pic3[0], 5, T_MINE);
        else if (n)
            sign(px + (px_mode ? c_s : 0), py, g_num[n - 1], g_num3[n - 1], 5, n == 8 ? T_MINE : T_N + n);
        return;
    }
    if (v & FLAG) {
        sign(px, py, g_pic[1], g_pic3[1], 5, T_FLAG);
        if (g_state == 2 && !(v & MINE)) {      // (a flag where no mine was: crossed out)
            pix_rect(px, py + 3, x1 - 1, py + 3, T_MINE);
            pix_rect(px, py + 5, x1 - 1, py + 5, T_MINE);
        }
    }
}

void draw_all()
{
    pix_rect(0, 0, g_w * c_w - 1, g_h * 8 - 1, T_SHUT);
    for (int y = 0; y < g_h; y++) {
        const char *f = g_f + at(0, y);
        for (int x = 0; x < g_w; x++, f++)
            if (*f & (OPEN | FLAG) || g_state > 1 && *f & MINE)
                draw(x, y);
    }
    pix_show();
}

void info()                             // the mines that have no flag yet, the time
{
    char t[34];
    strcpy(t, "Mines ");
    u_num(t, g_mines - g_flags);
    strcat(t, "  Time ");
    u_num(t, g_time);
    while (strlen(t) < 21)
        strcat(t, " ");
    ctl_text(g_win, g_info, t);
}

void face()                             // the button that begins anew says how it stands
{
    ctl_text(g_win, g_face, g_state == 2 ? "Bang!" : g_state == 3 ? "Won!" : "New");
}

// ---- the best times ------------------------------------------------------------------------------
char *best_file()
{
    char p[64];
    u_home(p);
    strcat(p, "/.mines");
    return strcpy(u_buf, p);
}

void best_load()
{
    char t[40];
    int fd = open(best_file(), O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, t, 39);
    if (fd >= 0)
        close(fd);
    t[n > 0 ? n : 0] = 0;
    const char *q = t;
    for (int k = 0; k < 3; k++) {
        g_best[k] = atoi(q);
        while (*q && *q != ' ')
            q++;
        while (*q == ' ')
            q++;
    }
}

void best_save()
{
    char t[40];
    int fd = open(best_file(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    t[0] = 0;
    for (int k = 0; k < 3; k++) {
        u_num(t, g_best[k]);
        strcat(t, k < 2 ? " " : "\n");
    }
    write(fd, t, strlen(t));
    close(fd);
}

void bests()
{
    int w = win_new("Best times", 40, 50, 30, 60);
    if (w < 0)
        return;
    desk_nctl[w] = 0;
    for (int k = 0; k < 3; k++) {
        char t[34];
        strcpy(t, g_ln[k]);
        while (strlen(t) < 16)
            strcat(t, " ");
        if (g_best[k])
            strcat(u_num(t, g_best[k]), " s");
        else
            strcat(t, "none yet");
        ctl_label(w, 2, 5 + 10 * k, t);
    }
    int ok = ctl_button(w, 11, 42, 8, "OK");
    win_show(w);
    struct DeskEvent e;
    while (pix_event(&e, -1) > 0)
        if (e.win == w && (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok)))
            break;
    if (!px_quit)
        win_close(w);
}

// ---- the game ------------------------------------------------------------------------------------
void fresh()                            // a field without mines: they come with the first square opened
{
    g_w = g_lw[g_level];
    g_h = g_lh[g_level];
    g_mines = g_lm[g_level];
    memset(g_f, OPEN, sizeof g_f);
    for (int y = 0; y < g_h; y++)
        memset(g_f + at(0, y), 0, g_w);
    g_state = g_flags = g_time = 0;
    g_bang = -1;
    g_left = g_w * g_h - g_mines;
}

const int g_near[8] = {-PAD - 1, -PAD, -PAD + 1, -1, 1, PAD - 1, PAD, PAD + 1};

void lay(int first)                     // the mines, none on `first` nor beside it
{
    int n = g_mines;
    while (n) {
        int a = at((rand() & 0x7FFF) % g_w, (rand() & 0x7FFF) % g_h), d = a - first;
        if (g_f[a] & MINE || d >= -1 && d <= 1 || d >= PAD - 1 && d <= PAD + 1 || d >= -PAD - 1 && d <= -PAD + 1)
            continue;
        g_f[a] |= MINE;
        n--;
        for (int k = 0; k < 8; k++)
            if (!(g_f[a + g_near[k]] & OPEN))   // (all are closed still: OPEN is the edge)
                g_f[a + g_near[k]]++;
    }
}

int g_q[MAXW * MAXH];                   // squares to open: their neighbours are to be opened too

void redraw(int a)
{
    draw(a % PAD - 1, a / PAD - 1);
}

void reveal(int a)                      // a square, and from an empty one all it reaches
{
    int n = 0, i = 0;
    if (g_f[a] & (OPEN | FLAG))
        return;
    if (g_f[a] & MINE) {
        g_bang = a;
        g_state = 2;
        return;
    }
    g_f[a] |= OPEN;
    g_q[n++] = a;
    while (i < n) {
        a = g_q[i++];
        g_left--;
        redraw(a);
        if (!(i & 15))
            pix_show();                 // (a field that opens wide is seen opening)
        if (g_f[a] & 15)
            continue;
        for (int k = 0; k < 8; k++) {
            int b = a + g_near[k];
            if (!(g_f[b] & (OPEN | FLAG))) {
                g_f[b] |= OPEN;
                g_q[n++] = b;
            }
        }
    }
}

void after()                            // what a move has made of it
{
    if (g_state == 1 && !g_left)
        g_state = 3;
    if (g_state > 1) {
        for (int y = 0; y < g_h; y++)   // the mines are seen; those without a flag have one when it is won
            for (int x = 0; x < g_w; x++) {
                int a = at(x, y);
                if (g_state == 3 && g_f[a] & MINE && !(g_f[a] & FLAG)) {
                    g_f[a] |= FLAG;
                    g_flags++;
                    draw(x, y);
                } else if (g_state == 2 && (g_f[a] & MINE || g_f[a] & FLAG))
                    draw(x, y);
            }
        face();
        if (g_state == 3 && (!g_best[g_level] || g_time < g_best[g_level])) {
            g_best[g_level] = g_time;
            best_save();
        }
    }
    pix_show();
    info();
}

void tread(int a)                       // the left button on a square
{
    if (g_state > 1 || g_f[a] & FLAG)
        return;
    if (!g_state) {
        lay(a);
        g_state = 1;
        g_t0 = jiffies();
    }
    if (!(g_f[a] & OPEN))
        reveal(a);
    else {                              // a number: with all its flags around it the others are opened
        int n = 0;
        for (int k = 0; k < 8; k++)
            if (g_f[a + g_near[k]] & FLAG)
                n++;
        if (g_f[a] & 15 && n == (g_f[a] & 15))
            for (int k = 0; k < 8 && g_state == 1; k++)
                reveal(a + g_near[k]);
    }
    after();
}

void flag(int a)
{
    if (g_state > 1 || g_f[a] & OPEN)
        return;
    g_f[a] ^= FLAG;
    g_flags += g_f[a] & FLAG ? 1 : -1;
    redraw(a);
    pix_show();
    info();
}

// ---- the window ----------------------------------------------------------------------------------
int g_ww;                               // its columns: a desktop in Mode 0 has 40

void layout()                           // the field in its middle, the buttons at its ends
{
    int c = px_mode == 0 ? g_w : g_w * 2, x = (g_ww - c) / 2;
    ctl_place(g_win, g_fb, g_ww - 12, 2, 11, 0);
    canvas_view(g_win, px_ctl, x < 1 ? 1 : x, 16, 0, 0, c, g_h * 8);
}

int open_field(int mode)                // the picture for the level, in this mode
{
    int c = mode == 0 ? g_w : g_w * 2;
    c_w = mode == 0 ? 4 : mode == 1 ? 8 : 16;
    c_s = mode == 2 ? 2 : 1;
    if (pix_open(g_win, mode, c, g_h * 8, g_inks) < 0)
        return -1;
    layout();
    tiles();
    draw_all();
    return 0;
}

int make()                              // the window for the level
{
    int mode = pix_mode(), w = g_w * 2 + 2 < 24 ? 24 : g_w * 2 + 2;     // (40 of it at most in Mode 0)
    char t[26];
    strcpy(t, "Mines");
    g_win = win_new(t, mode == 0 ? 4 : 40, 10, w, g_h * 8 + 29);
    if (g_win < 0)
        return -1;
    desk_nctl[g_win] = 0;
    px_ctl = 0;
    g_ww = mode == 0 && w > 40 ? 40 : w;
    win_adapt(g_win);
    win_menu(g_win, "Game|New|Beginner|Intermediate|Expert|Best times|Quit");
    g_face = ctl_button(g_win, 1, 2, 7, "New");
    g_fb = ctl_button(g_win, g_ww - 12, 2, 11, g_flagging ? "Flags on" : "Flags off");
    g_info = ctl_label(g_win, 1, g_h * 8 + 19, "");
    if (open_field(mode) < 0)
        return -1;
    info();
    win_show(g_win);
    return 0;
}

int again(int level)                    // a new game; 0, or -1
{
    if (level == g_level) {
        fresh();
        face();
        info();
        draw_all();
        return 0;
    }
    g_level = level;
    win_close(g_win);
    fresh();
    return make();
}

int main(int argc, char **argv)
{
    if (desk_join(2) < 0) {
        printf("deskmines: no desktop runs (startx)\n");
        return 1;
    }
    srand((unsigned)jiffies() + getpid());
    if (argc > 1 && argv[1][0] >= '1' && argv[1][0] <= '3')
        g_level = argv[1][0] - '1';
    if (argc > 2)                       // (a field's number: for a test)
        srand(atoi(argv[2]));
    best_load();
    fresh();
    int ok = make();
    struct DeskEvent e;
    while (!ok && !px_quit) {
        if (px_new >= 0) {
            int m = px_new;
            px_new = -1;
            ok = open_field(m);
            continue;
        }
        int got = pix_event(&e, g_state == 1 ? 25 : -1);
        if (got < 0)
            break;
        if (g_state == 1) {             // the seconds
            int t = (int)((jiffies() - g_t0) / 50);
            if (t != g_time) {
                g_time = t;
                info();
            }
        }
        if (!got || e.win != g_win)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE) {
            g_ww = e.ctl;
            layout();
        }
        if ((e.kind == EV_GRID || e.kind == EV_RIGHT) && e.ctl == px_ctl) {
            int x = pix_x(&e) / c_w, y = e.key >> 3;
            if (x < g_w && y < g_h) {
                if (e.kind == EV_RIGHT || g_flagging)
                    flag(at(x, y));
                else
                    tread(at(x, y));
            }
        } else if (e.kind == EV_CLICK && e.ctl == g_face)
            ok = again(g_level);
        else if (e.kind == EV_CLICK && e.ctl == g_fb || e.kind == EV_KEY && (e.key | 32) == 'f') {
            g_flagging = !g_flagging;
            ctl_text(g_win, g_fb, g_flagging ? "Flags on" : "Flags off");
        } else if (e.kind == EV_KEY && (e.key | 32) == 'n')
            ok = again(g_level);
        else if (e.kind == EV_MENU) {
            if (e.key == 0)
                ok = again(g_level);
            else if (e.key < 4)
                ok = again(e.key - 1);
            else if (e.key == 4)
                bests();
            else
                break;
        }
    }
    if (!px_quit)
        win_close(g_win);
    desk_close();
    return ok ? 1 : 0;
}
