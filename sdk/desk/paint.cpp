// paint.cpp - Paint: a picture of the whole screen, drawn in a window (plan item 199)
//
//      deskpaint [file.scr]            on the desktop
//
//      on the PC:   tools/lcc.py sdk/desk/paint.cpp -o DESKPAINT -I build/desk --pages 32
//
// The picture is a CPC screen in the mode of the desktop the window is on: 160 x 200 pixels of 16
// pens in Mode 0, 320 x 200 of 4 in Mode 1, 640 x 200 of 2 in Mode 2. All of it is there whatever
// the window's size: the window shows a part, pixel for pixel, and its bars (or the hand) move it.
// The bytes are the screen's, 80 a line, in a bank of the desktop's (<deskdraw.h>), where the
// routines of paint.asm draw; the desktop shows the part that changed. A second bank of the same
// size keeps the lines that the last thing done changed, as they were: Undo exchanges them, and
// the fill knows from it which pixels it took.
//
// What fills (the brush, the fill, the filled box and ellipse) is a pattern of two pens, the front
// and the back one: the front one alone, seven dithers between the two and twelve figures, 8 x 8
// pixels each (g_pats). The pencil, the spray, text and the outlines are the front pen.
//
// A picture belongs to its mode. Before the desktop's mode changes, or the window goes to a
// desktop of another mode, the user is asked (EV_MODE); with his yes the picture is cleared.
//
// A file is a CPC screen (.scr): an AMSDOS header (binary, &C000, &4000 bytes) and the 16384 bytes
// of the screen's memory, so LOAD"NAME.SCR",&C000 shows it in BASIC. In the bytes that no line
// uses, from &C7D0, are the mode, the colours of the 16 pens and "LCP" (scr.h).
//
// The picture's colours: in the window pens 0 to 3 are the desktop's, whatever the picture's are. All
// of them, 2, 4 or 16, are chosen and seen on the whole screen, which scrview.cpp takes: the picture
// goes there in a file and its colours come back in it (plan item 200).
//
// The panel at the left (tools, sizes, the two pens, the colours, the patterns) is a second
// picture, drawn with the same routines.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>
#include <lincpc.h>
#define DESK_SIZE                       // (the window's size is the user's)
#define DESK_SELECT                     // (EV_DRAG on the bar at the bottom)
#define DESK_DRAW                       // (a picture this program draws in)
#include <desk.h>
#include <deskdraw.h>
#define U_BUF 512
#include "util.h"
#include "scr.h"
#include "filedlg.h"
#include "paintb.h"                     // paint.asm, assembled: paint_code

int desk_call(int address, int a, int b, int c, int d, int e);

// ---- the routines of paint.asm, by where they stand in it ------------------------------------
enum { B_RECT = 0, B_LINE = 3, B_GET = 6, B_PUT = 9, B_FIND = 12, B_LEFT = 15, B_MERGE = 18, B_UN = 21,
       B_PK = 24, B_BSET = 27, B_CURB = 29, B_SH = 31, B_AND = 32, B_LM = 33, B_RM = 41, B_PM = 49,
       B_LPAT = 57, B_KEY = 59, B_KEEP = 60, B_SWAP = 63, B_OWN = 66, B_UNDO = 68, B_BITS = 70 };
int g_b;                                // their address

// a store: its bank's byte, its address in the window, the bytes of a line
char s_cv[4], s_un[4], s_pn[4];         // the picture, the lines before the last thing done, the panel

// ---- the mode ----------------------------------------------------------------------------------
enum { LINES = 200, BPL = 80 };
int g_mode;                             // of the picture: 0, 1, 2
int g_w;                                // its pixels across: 160, 320, 640
int g_cols;                             // its columns: 40, 80, 80 (a column of the desktop is
int g_cs;                               // 1 << g_cs pixels: 4, 4, 8)
int g_pens;                             // 16, 4, 2
char g_pb[16];                          // the byte all of whose pixels are that pen
char g_ink[16];                         // the picture's colours
int g_own;                              // pens 0 to 3 have the picture's own, not the desktop's

// ---- what is chosen ----------------------------------------------------------------------------
enum { T_SELECT, T_HAND, T_PICK, T_PENCIL, T_BRUSH, T_SPRAY, T_ERASER, T_FILL, T_TEXT, T_LINE, T_BOX,
       T_ELL, T_UNDO, T_FBOX, T_FELL, NTOOL, T_PASTE };         // (T_PASTE: from the menu)
int g_tool = T_PENCIL, g_last = T_PENCIL;       // the tool; the one before the picker
int g_size;                             // 0-3: a dot of 1, 3, 5 or 9 pixels of Mode 1
int g_fg, g_bg, g_which;                // the front and the back pen; which of them a colour goes to
int g_pat;                              // the pattern
enum { NPAT = 20 };
const char g_pats[NPAT][8] = {
    {255, 255, 255, 255, 255, 255, 255, 255},           // the front pen alone
    {255, 0xDD, 255, 0x77, 255, 0xDD, 255, 0x77},       // seven eighths of it (a 4 x 4 dither)
    {0xBB, 0xEE, 0xBB, 0xEE, 0xBB, 0xEE, 0xBB, 0xEE},   // three quarters
    {0xAA, 0xDD, 0xAA, 0x77, 0xAA, 0xDD, 0xAA, 0x77},   // five eighths
    {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55},   // half
    {0x55, 0x22, 0x55, 0x88, 0x55, 0x22, 0x55, 0x88},   // three eighths
    {0x44, 0x11, 0x44, 0x11, 0x44, 0x11, 0x44, 0x11},   // a quarter
    {0, 0x22, 0, 0x88, 0, 0x22, 0, 0x88},               // an eighth
    {255, 0, 0, 0, 255, 0, 0, 0},                       // lines across
    {0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88},   // down
    {0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88},   // rising
    {0x88, 0x44, 0x22, 0x11, 0x88, 0x44, 0x22, 0x11},   // falling
    {255, 0x88, 0x88, 0x88, 255, 0x88, 0x88, 0x88},     // squares
    {0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81},   // crossed
    {0xCC, 0xCC, 0x33, 0x33, 0xCC, 0xCC, 0x33, 0x33},   // a chessboard
    {255, 0x80, 0x80, 0x80, 255, 8, 8, 8},              // bricks
    {0x18, 0x24, 0x42, 0x81, 0, 0, 0, 0},               // roofs
    {0, 0x66, 255, 255, 255, 0x7E, 0x3C, 0x18},         // hearts
    {0x80, 0, 0, 0, 8, 0, 0, 0},                        // dots
    {0x60, 0x90, 9, 6, 0x60, 0x90, 9, 6}                // waves
};
char t_pat[32], t_fg[32], t_bg[32], t_x[32];    // tiles (paint.asm): the pattern, the pens alone; one to use

// ---- the window --------------------------------------------------------------------------------
enum { PW = 9, PH = 148, CX = 10, CY = 1 };     // the panel's columns and lines; the picture's place
int g_win, c_cv, c_un, c_pn, c_vb, c_hb, c_st;
int g_iw = 66, g_ih = 160;              // the window's columns, its lines under the title and the menus
int g_vw, g_vh, g_fx, g_fy;             // what shows of the picture: columns, lines, from which
int g_quit, g_newsize, g_close;
int g_newmode = -1;                     // the desktop's mode is this one now
int g_noask;                            // 1: the desktop does not ask before another mode
int g_changed;                          // since the file was written
char g_path[64];

// ---- the thing being done ----------------------------------------------------------------------
char g_saved[25];                       // a bit a line: it is in s_un as it was before this (paint.asm
                                        // copies a line there before it changes: B_OWN, B_UNDO, B_BITS)
int g_ax0 = 32767, g_ay0, g_ax1 = -1, g_ay1;    // the pixels that changed since the last show()
int g_down;                             // the button is held on the picture
int g_x0, g_y0, g_x1, g_y1;             // where it went down, where it was last
int g_fr, f_x0, f_y0, f_x1, f_y1;       // what is drawn on the picture in XOR: 0 nothing, else F_...
enum { F_LINE = 1, F_BOX, F_ELL };
int g_sel, z_x0, z_y0, z_x1, z_y1;      // a rectangle is selected
int g_typed = -1, g_tx, g_ty;           // the text's line: where it began, -1 none; the next letter
char g_ln[BPL], g_l2[BPL];              // lines
char g_px[640];                         // pixels, a byte each; ellipses; a file's pieces
int g_cw, g_ch;                         // what is copied: its pixels

struct DeskEvent g_next;                // an event taken and not used yet
int g_has;

void say(const char *s)
{
    ctl_text(g_win, c_st, s);
}

int get(char *st, int y, char *to)
{
    return desk_call(g_b + B_GET, (int)st, y, (int)to, 0, 0);
}

int put(char *st, int y, char *from)
{
    return desk_call(g_b + B_PUT, (int)st, y, (int)from, 0, 0);
}

// A tile of pattern p in two pens. A byte holds 2, 4 or 8 of a row's 8 pixels.
void tile(char *to, int p, int fg, int bg)
{
    int f = g_pb[fg], x = f ^ g_pb[bg];
    for (int r = 0; r < 8; r++) {
        int bits = g_pats[p][r] ^ 255;  // (where the back pen is)
        for (int c = 0; c < 4; c++) {
            int m = bits;
            if (g_mode == 1) {
                m = c & 1 ? bits & 15 : bits >> 4;
                m |= m << 4;
            } else if (g_mode == 0) {
                m = bits >> (6 - c - c) & 3;
                m = (m & 2 ? 0xAA : 0) | (m & 1 ? 0x55 : 0);
            }
            *to++ = f ^ (x & m);
        }
    }
}

void tiles()                            // after another pen or pattern
{
    memset(t_fg, g_pb[g_fg], 32);
    memset(t_bg, g_pb[g_bg], 32);
    tile(t_pat, g_pat, g_fg, g_bg);
}

// The measures of a mode, and paint.asm's
void geometry(int mode)
{
    g_mode = mode;
    int ppb = 2 << mode, one = mode == 0 ? 0xAA : mode == 1 ? 0x88 : 0x80;
    g_w = BPL * ppb;
    g_cols = mode ? 80 : 40;
    g_cs = mode == 2 ? 3 : 2;
    g_pens = mode == 0 ? 16 : mode == 1 ? 4 : 2;
    for (int p = 0; p < 16; p++)
        g_pb[p] = mode == 2 ? (p & 1 ? 0xFF : 0) : mode == 1 ? (p & 1 ? 0xF0 : 0) | (p & 2 ? 0x0F : 0)
                  : (p & 1 ? 0xC0 : 0) | (p & 2 ? 0x0C : 0) | (p & 4 ? 0x30 : 0) | (p & 8 ? 0x03 : 0);
    char *b = (char *)g_b;
    b[B_SH] = mode + 1;
    b[B_AND] = ppb - 1;
    int l = 0xFF, r = 0;
    for (int k = 0; k < ppb; k++) {
        int m = one >> k;
        r |= m;
        b[B_LM + k] = l;
        b[B_RM + k] = r;
        b[B_PM + k] = m;
        l ^= m;
    }
    g_fg = 1;
    g_bg = 0;
    g_which = 0;
    tiles();
}

// ---- the picture -------------------------------------------------------------------------------
void grown(int x0, int y0, int x1, int y1)      // these pixels changed
{
    if (x0 < g_ax0) g_ax0 = x0;
    if (x1 > g_ax1) g_ax1 = x1;
    if (g_ay1 < g_ay0 || y0 < g_ay0) g_ay0 = y0;
    if (y1 > g_ay1) g_ay1 = y1;
}

void show()                             // what changed, on to the screen
{
    if (g_ax1 >= g_ax0 && g_ay1 >= g_ay0) {
        if (g_ax0 < 0) g_ax0 = 0;
        if (g_ay0 < 0) g_ay0 = 0;
        if (g_ax1 >= g_w) g_ax1 = g_w - 1;
        if (g_ay1 >= LINES) g_ay1 = LINES - 1;
        int c = g_ax0 >> g_cs;
        canvas_show(g_win, c_cv, c, g_ay0, (g_ax1 >> g_cs) - c + 1, g_ay1 - g_ay0 + 1);
    }
    g_ax0 = 32767;
    g_ax1 = -1;
    g_ay0 = LINES;
    g_ay1 = -1;
}

int saved(int y)
{
    return g_saved[y >> 3] >> (y & 7) & 1;
}

void hold(int y0, int y1)               // lines about to change by put, or in XOR: as they are, for Undo
{
    desk_call(g_b + B_KEEP, (int)s_cv, y0 | y1 << 8, 0, 0, 0);
}

char *g_t = t_pat;                      // the tile that block and stroke draw with

void block(int y0, int y1, int x0, int x1)      // a rectangle, what of it is on the picture
{
    if (x0 < 0)
        x0 = 0;
    if (x1 >= g_w)
        x1 = g_w - 1;
    if (y0 < 0)
        y0 = 0;
    if (y1 >= LINES)
        y1 = LINES - 1;
    if (y0 <= y1 && x0 <= x1)
        desk_call(g_b, (int)s_cv, y0 | y1 << 8, x0, x1, (int)g_t);
}

// The shape in XOR, what a tool would draw if the button were let go now, or the rectangle that
// is selected: drawn on the picture itself; drawn once more it is gone.
void xline(int x0, int y0, int x1, int y1)
{
    *(int *)(g_b + B_LPAT) = 0;
    desk_call(g_b + B_LINE, (int)s_cv, x0, y0, x1, y1);
}

const char g_cos[7] = {64, 62, 55, 45, 32, 17, 0};      // 64 * the cosine of 0, 15, ... 90 degrees

void frame_xor()
{
    int x0 = f_x0, y0 = f_y0, x1 = f_x1, y1 = f_y1;
    if (g_fr != F_LINE) {               // (the corners in order)
        if (x0 > x1) { x0 = f_x1; x1 = f_x0; }
        if (y0 > y1) { y0 = f_y1; y1 = f_y0; }
    }
    if (g_fr == F_LINE)
        xline(x0, y0, x1, y1);
    else if (g_fr == F_BOX) {
        desk_call(g_b, (int)s_cv, y0 | y0 << 8, x0, x1, 0);
        if (y1 > y0)
            desk_call(g_b, (int)s_cv, y1 | y1 << 8, x0, x1, 0);
        if (y1 > y0 + 1) {
            xline(x0, y0 + 1, x0, y1 - 1);
            if (x1 > x0)
                xline(x1, y0 + 1, x1, y1 - 1);
        }
    } else {                            // an ellipse of 24 sides
        int a = (x1 - x0) >> 1, b = (y1 - y0) >> 1, px = a, py = 0;
        int cl = (x0 + x1) >> 1, cr = (x0 + x1 + 1) >> 1, ct = (y0 + y1) >> 1, cb = (y0 + y1 + 1) >> 1;
        for (int k = 1; k < 7; k++) {
            int x = (a * g_cos[k] + 32) >> 6, y = (b * g_cos[6 - k] + 32) >> 6;
            xline(cr + px, ct - py, cr + x, ct - y);
            xline(cl - px, ct - py, cl - x, ct - y);
            xline(cr + px, cb + py, cr + x, cb + y);
            xline(cl - px, cb + py, cl - x, cb + y);
            px = x;
            py = y;
        }
    }
    grown(f_x0 < f_x1 ? f_x0 : f_x1, f_y0 < f_y1 ? f_y0 : f_y1, f_x0 > f_x1 ? f_x0 : f_x1, f_y0 > f_y1 ? f_y0 : f_y1);
}

void frame_off()
{
    if (g_fr)
        frame_xor();
    g_fr = 0;
}

void frame_on(int kind, int x0, int y0, int x1, int y1)
{
    frame_off();
    g_fr = kind;
    f_x0 = x0;
    f_y0 = y0;
    f_x1 = x1;
    f_y1 = y1;
    frame_xor();
}

void frame_sel()                        // the selected rectangle's frame, if there is one
{
    if (g_sel)
        frame_on(F_BOX, z_x0, z_y0, z_x1, z_y1);
}

void guard(int on)                      // the desktop asks before another mode, or not
{
    if (on == g_noask) {
        g_noask = !on;
        win_draws(g_win);
    }
}

void begin()                            // something is to be drawn: Undo is for this from now on
{
    frame_off();
    memset(g_saved, 0, 25);
    g_changed = 1;
    guard(1);
}

// the pen of a pixel
int pen_at(int x, int y)
{
    get(s_cv, y, g_ln);
    int c = x >> (g_mode + 1), m = ((char *)g_b)[B_PM + (x & ((2 << g_mode) - 1))], p = 0;
    while (p < g_pens - 1 && (g_ln[c] ^ g_pb[p]) & m)
        p++;
    return p;
}

// ---- the tools ---------------------------------------------------------------------------------
// A dot of g_size: half its width (in pixels of Mode 1) on each of its lines
const char g_dot[4][9] = {{0}, {1, 1, 1}, {1, 2, 2, 2, 1}, {2, 3, 4, 4, 4, 4, 4, 3, 2}};
const char g_rad[4] = {0, 1, 2, 4};

void dot(int x, int y)
{
    int r = g_rad[g_size];
    const char *w = g_dot[g_size];
    for (int k = -r; k <= r; k++) {
        int h = *w++, a = y + k;
        while (k < r && *w == h) {      // (lines as wide as this one, with it)
            w++;
            k++;
        }
        if (g_mode == 0)                // (as wide as in Mode 1: half the pixels, or twice)
            block(a, y + k, x - ((h + 1) >> 1), x + (h >> 1));
        else if (g_mode == 1)
            block(a, y + k, x - h, x + h);
        else
            block(a, y + k, x - h - h, x + h + h + 1);
    }
    grown(x - 10, y - r, x + 10, y + r);
}

void stroke(int x0, int y0, int x1, int y1)     // dots from one place to the other (the first is there)
{
    int ax = x1 > x0 ? x1 - x0 : x0 - x1, ay = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1;
    int w = g_mode == 0 ? ax + ax : g_mode == 2 ? ax >> 1 : ax;
    int step = g_size == 3 ? 3 : g_size ? g_size : 1;
    int n = (w > ay ? w : ay) / step + 1;       // so many dots, each the same way on: whole pixels
    int qx = ax / n * sx, qy = ay / n * sy;     // (qx, qy), and one more whenever what is left of the
    int rx = ax % n, ry = ay % n, ex = n >> 1, ey = ex;         // divisions (rx, ry) adds up to one
    for (int k = n; k > 0; k--) {
        x0 += qx;
        y0 += qy;
        if ((ex += rx) >= n) { ex -= n; x0 += sx; }
        if ((ey += ry) >= n) { ey -= n; y0 += sy; }
        dot(x0, y0);
    }
}

void thin(int x0, int y0, int x1, int y1)       // a line of the front pen, a pixel thick
{
    int a = y0 < y1 ? y0 : y1, b = y0 < y1 ? y1 : y0;
    hold(a, b);
    *(int *)(g_b + B_LPAT) = (int)t_fg;
    desk_call(g_b + B_LINE, (int)s_cv, x0, y0, x1, y1);
    grown(x0 < x1 ? x0 : x1, a, x0 < x1 ? x1 : x0, b);
}

void spray()                            // a few pixels of the front pen around the pointer
{
    int r = 4 + g_size * 3;
    g_t = t_fg;
    for (int k = 0; k < 5 + g_size * 3; k++) {
        int v = rand(), x = (v >> 3 & 31) - 15, y = (v >> 9 & 31) - 15;
        while (x < -r || x > r)
            x >>= 1;
        while (y < -r || y > r)
            y >>= 1;
        x = g_x1 + (g_mode == 0 ? x >> 1 : g_mode == 2 ? x << 1 : x);
        y += g_y1;
        block(y, y, x, x);
        grown(x, y, x, y);
    }
}

// the lines and columns that an outline is thick
int thick_x()
{
    int t = g_rad[g_size] * 2 + 1;
    return g_mode == 0 ? (t + 1) >> 1 : g_mode == 2 && g_size ? t + t : t;
}

void box(int x0, int y0, int x1, int y1, int full)
{
    int tx = thick_x(), ty = g_rad[g_size] * 2 + 1;
    g_t = full ? t_pat : t_fg;
    if (full || x0 + tx + tx > x1 || y0 + ty + ty > y1)
        block(y0, y1, x0, x1);
    else {
        block(y0, y0 + ty - 1, x0, x1);
        block(y1 - ty + 1, y1, x0, x1);
        block(y0 + ty, y1 - ty, x0, x0 + tx - 1);
        block(y0 + ty, y1 - ty, x1 - tx + 1, x1);
    }
    grown(x0, y0, x1, y1);
}

// Half the width of an ellipse on each line from its middle: a across, b down, into to[0] to to[b]
// (bb x^2 + aa y^2 - aa bb is kept as x and y go; half a pixel over is the line's still)
void half(int a, int b, int *to)
{
    long aa = (long)a * a, bb = (long)b * b, d = 0, lim = bb * a, dy = aa, dx = bb * (a + a - 1);
    int x = a;
    aa += aa;
    bb += bb;
    for (int y = 0; y <= b; y++) {
        while (x > 0 && d > lim) {
            d -= dx;
            dx -= bb;
            x--;
        }
        *to++ = x;
        d += dy;
        dy += aa;
    }
}

void ellipse(int x0, int y0, int x1, int y1, int full)
{
    int a = (x1 - x0) >> 1, b = (y1 - y0) >> 1, a2 = a - thick_x(), b2 = b - g_rad[g_size] * 2 - 1;
    int cl = (x0 + x1) >> 1, cr = (x0 + x1 + 1) >> 1, ct = (y0 + y1) >> 1, cb = (y0 + y1 + 1) >> 1;
    int *o = (int *)g_px, *in = o + 101;
    half(a, b, o);
    if (a2 < 0 || b2 < 0)
        b2 = -1;
    else if (!full) {
        half(a2, b2, in);
        for (int k = 0; k <= b2; k++)   // (each line's reach the next one's, or a fill would leak out)
            if (in[k] > o[k + 1])
                in[k] = o[k + 1];
    }
    g_t = full ? t_pat : t_fg;
    for (int k = 0; k <= b; k++) {      // from the middle line up and down
        int x = o[k], j = k, i = full || k > b2 ? -1 : in[k];
        while (j < b && o[j + 1] == x && (full || j + 1 > b2 ? -1 : in[j + 1]) == i)
            j++;                        // (lines alike are one block)
        if (i >= x)
            i = x - 1;
        for (int up = 0; up < 2; up++) {
            int a = up ? ct - j : cb + k, e = up ? ct - k : cb + j;
            if (i < 0)
                block(a, e, cl - x, cr + x);
            else {
                block(a, e, cl - x, cl - i - 1);
                block(a, e, cr + i + 1, cr + x);
            }
        }
        k = j;
    }
    grown(x0, y0, x1, y1);
}

// The fill: every pixel of the pen at x, y that can be reached from there, across and down. A line
// at a time: a run of the pen is drawn in the opposite pen, which is not it, and what is to be looked
// at next goes on a stack: the line further on, where the run is, and the line it came from, where
// the run goes past the one it came from. At the end the lines that changed are compared with what
// they were (Undo's): what differs is what was filled, and gets the pattern.
enum { FMAX = 280 };
int g_fs[FMAX * 3];                     // the stack (not malloc's: the library's free gives nothing back)
int *g_fp, g_ffull;                     // its top; it was full

void f_push(int y, int a, int e, int d) // on line y, from a to e; it came from line y - d
{
    if (y < 0 || y >= LINES)
        return;
    if (g_fp == g_fs + FMAX * 3) {
        g_ffull = 1;
        return;
    }
    *g_fp++ = d < 0 ? y | 256 : y;
    *g_fp++ = a;
    *g_fp++ = e;
}

void flood(int x, int y)
{
    int pen = g_pb[pen_at(x, y)], lo = y, hi = y;
    g_fp = g_fs;
    memset(t_x, pen ^ 255, 32);
    g_t = t_x;
    g_ffull = 0;
    f_push(y - 1, x, x, -1);
    f_push(y, x, x, 1);
    while (g_fp > g_fs) {
        g_fp -= 3;
        int yy = g_fp[0] & 255, a = g_fp[1], e = g_fp[2], d = g_fp[0] & 256 ? -1 : 1, q = a;
        while (q <= e) {
            q = desk_call(g_b + B_FIND, (int)s_cv, yy, q, e, pen | 256);
            if (q > e)
                break;
            int l = q == a ? desk_call(g_b + B_LEFT, (int)s_cv, yy, q, pen, 0) : q;
            int r = desk_call(g_b + B_FIND, (int)s_cv, yy, q, g_w - 1, pen) - 1;
            desk_call(g_b, (int)s_cv, yy | yy << 8, l, r, (int)t_x);
            grown(l, yy, r, yy);
            if (yy < lo) lo = yy;
            if (yy > hi) hi = yy;
            f_push(yy + d, l, r, d);
            if (l < a)
                f_push(yy - d, l, a - 1, -d);
            if (r > e)
                f_push(yy - d, e + 1, r, -d);
            q = r + 2;
        }
    }
    for (int k = lo; k <= hi; k++)
        if (saved(k)) {
            get(s_un, k, g_ln);
            desk_call(g_b + B_MERGE, (int)s_cv, k, (int)g_ln, (int)t_pat, 0);
        }
    say(g_ffull ? "Filled in part: too many corners" : "Fill");
}

// n pixels of a line of the picture, from x, as they were before this (Undo's lines), back
void restore(int y, int x, int n)
{
    if (y >= LINES || !saved(y))
        return;
    get(s_un, y, g_ln);
    desk_call(g_b + B_UN, (int)g_ln, x, n, (int)g_px, 0);
    get(s_cv, y, g_ln);
    desk_call(g_b + B_PK, (int)g_px, x, n, (int)g_ln, 0);
    put(s_cv, y, g_ln);
}

// ---- text --------------------------------------------------------------------------------------
// The system's letters, 8 x 8 pixels, each pixel g_size + 1 wide and high; from the click on, the
// next line under the first when the picture's side is reached.
void caret()
{
    int s = 8 * (g_size + 1) - 1, y = g_ty + s;
    frame_on(F_LINE, g_tx, g_ty, g_tx, y < LINES ? y : LINES - 1);
}

void letter(int c)
{
    int s = g_size + 1, w = 8 * s;
    frame_off();
    if (c == 13 || c == 10 || (c != 8 && c != 127 && g_tx + w > g_w)) {
        if (g_ty + w + w > LINES)
            c = 0;
        else {
            g_tx = g_typed;
            g_ty += w;
        }
    }
    if ((c == 8 || c == 127) && g_tx >= g_typed + w) {
        g_tx -= w;
        for (int y = g_ty; y < g_ty + w; y++)
            restore(y, g_tx, w);
        grown(g_tx, g_ty, g_tx + w - 1, g_ty + w - 1);
    } else if (c >= 32 && c < 127) {
        const char *f = (const char *)(0x3C00 + c * 8);
        g_t = t_fg;
        for (int r = 0; r < 8; r++)
            for (int x = 0, b = f[r]; b & 255; x++, b <<= 1)
                if (b & 128) {
                    int n = 1;          // (a run of the row)
                    while (b & (128 >> n) && n < 8)
                        n++;
                    block(g_ty + r * s, g_ty + r * s + s - 1, g_tx + x * s, g_tx + (x + n) * s - 1);
                    x += n - 1;
                    b <<= n - 1;
                }
        grown(g_tx, g_ty, g_tx + w - 1, g_ty + w - 1);
        g_tx += w;
    }
    if (g_tx >= g_w)
        g_tx = g_w - 1;
    caret();
}

void text_end()
{
    if (g_typed >= 0) {
        frame_off();
        g_typed = -1;
    }
}

// ---- Edit --------------------------------------------------------------------------------------
void undo()                             // the lines of the last thing done as they were; again: as they are now
{
    text_end();
    frame_off();
    for (int y = 0; y < LINES; y++)
        if (saved(y)) {
            desk_call(g_b + B_SWAP, (int)s_cv, y, (int)s_un, 0, 0);
            grown(0, y, g_w - 1, y);
        }
    frame_sel();
    show();
}

char g_clip[24];
const char *clip_path()                 // the user's, as clip.h's of text
{
    strcpy(g_clip, "/tmp/.clipscr");
    return u_num(g_clip, getuid());
}

int copied()                            // what is selected, to the clipboard: the mode, its pixels
{                                       // across and down, then its lines, from their first pixel on
    if (!g_sel) {
        say("Nothing is selected");
        return 0;
    }
    int fd = open(clip_path(), O_WRONLY | O_CREAT | O_TRUNC, 0600), n = z_x1 - z_x0 + 1, by = (n - 1) >> (g_mode + 1);
    int h[3];
    frame_off();                        // (its frame is on the picture itself)
    h[0] = g_mode;
    h[1] = n;
    h[2] = z_y1 - z_y0 + 1;
    int bad = fd < 0 || write(fd, (char *)h, 6) != 6;
    for (int y = z_y0; y <= z_y1 && !bad; y++) {
        get(s_cv, y, g_ln);
        desk_call(g_b + B_UN, (int)g_ln, z_x0, n, (int)g_px, 0);
        memset(g_l2, 0, BPL);
        desk_call(g_b + B_PK, (int)g_px, 0, n, (int)g_l2, 0);
        bad = write(fd, g_l2, by + 1) != by + 1;
    }
    if (fd >= 0)
        close(fd);
    frame_sel();
    show();
    say(bad ? "No room for the copy in /tmp" : "Copied");
    return !bad;
}

int clip_head()                         // the clipboard, open behind its head: g_cw, g_ch; or -1
{
    int h[3], fd = open(clip_path(), O_RDONLY, 0);
    if (fd < 0 || read(fd, (char *)h, 6) != 6) {
        say("Nothing is copied");
        if (fd >= 0)
            close(fd);
        return -1;
    }
    if (h[0] != g_mode) {
        close(fd);
        say("What is copied is another mode's");
        return -1;
    }
    g_cw = h[1];
    g_ch = h[2];
    return fd;
}

void paste(int x, int y)                // the clipboard, its corner there: what lies in the picture
{
    int fd = clip_head();
    if (fd < 0)
        return;
    int by = ((g_cw - 1) >> (g_mode + 1)) + 1, n = g_cw < g_w - x ? g_cw : g_w - x;
    begin();
    for (int k = 0; k < g_ch && y + k < LINES; k++) {
        if (read(fd, g_ln, by) != by)
            break;
        desk_call(g_b + B_UN, (int)g_ln, 0, n, (int)g_px, 0);
        hold(y + k, y + k);
        get(s_cv, y + k, g_ln);
        desk_call(g_b + B_PK, (int)g_px, x, n, (int)g_ln, 0);
        put(s_cv, y + k, g_ln);
    }
    close(fd);
    grown(x, y, x + n - 1, y + g_ch - 1);
}

void flip(int down)                     // what is selected, or all of it
{
    int x0 = 0, y0 = 0, x1 = g_w - 1, y1 = LINES - 1;
    if (g_sel) {
        x0 = z_x0; y0 = z_y0; x1 = z_x1; y1 = z_y1;
    }
    int n = x1 - x0 + 1;
    begin();
    hold(y0, y1);
    if (down)
        for (int a = y0, b = y1; a < b; a++, b--) {
            get(s_un, a, g_ln);
            desk_call(g_b + B_UN, (int)g_ln, x0, n, (int)g_px, 0);
            get(s_un, b, g_l2);
            put(s_cv, b, g_l2);
            desk_call(g_b + B_PK, (int)g_px, x0, n, (int)g_l2, 0);      // a's pixels into b's line
            get(s_un, b, g_ln);
            put(s_cv, b, g_l2);
            desk_call(g_b + B_UN, (int)g_ln, x0, n, (int)g_px, 0);
            get(s_un, a, g_ln);
            desk_call(g_b + B_PK, (int)g_px, x0, n, (int)g_ln, 0);      // and b's into a's
            put(s_cv, a, g_ln);
        }
    else
        for (int y = y0; y <= y1; y++) {
            get(s_cv, y, g_ln);
            desk_call(g_b + B_UN, (int)g_ln, x0, n, (int)(g_px + n - 1), 1);
            desk_call(g_b + B_PK, (int)g_px, x0, n, (int)g_ln, 0);
            put(s_cv, y, g_ln);
        }
    grown(x0, y0, x1, y1);
}

void rect(char *t)                      // what is selected, or all of it, from a tile (0: inverted)
{
    int x0 = 0, y0 = 0, x1 = g_w - 1, y1 = LINES - 1;
    if (g_sel) {
        x0 = z_x0; y0 = z_y0; x1 = z_x1; y1 = z_y1;
    }
    begin();
    hold(y0, y1);
    g_t = t;
    block(y0, y1, x0, x1);
    grown(x0, y0, x1, y1);
}

// ---- the panel ---------------------------------------------------------------------------------
// Its places are in pixels of Mode 1, 32 across (in Mode 2 each is two pixels): five rows of
// three tools, 10 x 10; four sizes; the front and the back pen; the colours, 8 across, 6 or 8 high;
// the patterns, four a row.
enum { Y_SIZE = 51, Y_PENS = 62, Y_COL = 74 };
const char g_icon[NTOOL][8] = {
    {0xAA, 0, 0x81, 0, 0x81, 0, 0x55, 0},                       // select: a dotted rectangle
    {0x14, 0x54, 0x55, 0x55, 0x7F, 0x7F, 0x3E, 0x1C},           // the hand
    {6, 0x0F, 0x1E, 0x2C, 0x48, 0x90, 0xE0, 0xC0},              // the picker: a pipette
    {6, 9, 0x13, 0x26, 0x4C, 0xB8, 0xD0, 0xE0},                 // the pencil
    {3, 7, 0x0E, 0x1C, 0x38, 0x70, 0x60, 0xC0},                 // the brush
    {0x54, 0x28, 0x57, 0x0F, 0x1F, 0x0F, 0x0F, 0x0F},           // the spray
    {0, 0x1F, 0x21, 0x42, 0xFC, 0x84, 0xF8, 0},                 // the eraser
    {0x10, 0x28, 0x44, 0x83, 0x47, 0x2B, 0x13, 1},              // the fill: a bucket
    {0x3C, 0x18, 0x18, 0x24, 0x24, 0x7E, 0x42, 0xE7},           // text: A
    {0x80, 0x40, 0x20, 0x10, 8, 4, 2, 1},                       // a line
    {0, 0xFF, 0x81, 0x81, 0x81, 0x81, 0xFF, 0},                 // a box
    {0, 0x3C, 0x42, 0x81, 0x81, 0x42, 0x3C, 0},                 // an ellipse
    {0x20, 0x60, 0xFE, 0x63, 0x21, 1, 3, 0x3E},                 // undo: an arrow back
    {0, 0xFF, 0xD5, 0xAB, 0xD5, 0xAB, 0xFF, 0},                 // a filled box
    {0, 0x3C, 0x56, 0xAB, 0xD5, 0x6A, 0x3C, 0}                  // a filled ellipse
};
const char *g_name[NTOOL] = {"Select: hold and mark", "Hand: hold and move the picture", "Picker: a click takes its pen",
    "Pencil", "Brush", "Spray", "Eraser: the back pen", "Fill", "Text: click, then type", "Line", "Box", "Ellipse",
    "Undo", "Filled box", "Filled ellipse"};
char t_ink[32], t_pap[32];

int y_pat()                             // where the patterns begin: under the colours
{
    return Y_COL + (g_mode ? 8 : 24) + 3;
}

void ps(int y0, int y1, int x0, int x1, const char *t)  // a rectangle of the panel from a tile
{
    if (g_mode == 2) {
        x0 += x0;
        x1 += x1 + 1;
    }
    desk_call(g_b, (int)s_pn, y0 | y1 << 8, x0, x1, (int)t);
}

void pframe(int y0, int y1, int x0, int x1, const char *t)      // its outline
{
    ps(y0, y0, x0, x1, t);
    ps(y1, y1, x0, x1, t);
    ps(y0, y1, x0, x0, t);
    ps(y0, y1, x1, x1, t);
}

void p_tool(int k)
{
    int on = k == g_tool, y = k / 3 * 10, x = 1 + k % 3 * 10;
    ps(y, y + 9, x, x + 9, on ? t_ink : t_pap);
    for (int r = 0; r < 8; r++)
        for (int c = 0, b = g_icon[k][r]; b & 255; c++, b <<= 1)
            if (b & 128) {
                int n = 1;
                while (n < 8 && b & (128 >> n))
                    n++;
                ps(y + 1 + r, y + 1 + r, x + 1 + c, x + c + n, on ? t_pap : t_ink);
                c += n - 1;
                b <<= n - 1;
            }
}

void p_size(int k)
{
    int r = g_rad[k], on = k == g_size, x = k * 8 + 3;
    ps(Y_SIZE, Y_SIZE + 9, k * 8, k * 8 + 7, on ? t_ink : t_pap);
    if (r > 3)
        r = 3;
    ps(Y_SIZE + 4 - r, Y_SIZE + 4 + r, x - r, x + r, on ? t_pap : t_ink);
}

void p_pens()                           // the front pen, the back one, and the pattern of the two
{
    for (int k = 0; k < 2; k++) {
        int x = k * 11;
        ps(Y_PENS, Y_PENS + 9, x, x + 10, t_pap);
        ps(Y_PENS + 1, Y_PENS + 6, x + 1, x + 8, k ? t_bg : t_fg);
        pframe(Y_PENS, Y_PENS + 7, x, x + 9, t_ink);
        if (k == g_which)               // (the one a colour goes to)
            ps(Y_PENS + 9, Y_PENS + 9, x, x + 9, t_ink);
    }
    ps(Y_PENS + 1, Y_PENS + 6, 23, 30, t_pat);
    pframe(Y_PENS, Y_PENS + 7, 22, 31, t_ink);
}

void p_colour(int p)
{
    int h = g_mode ? 8 : 6, w = g_mode == 2 ? 16 : 8, x = (p & 3) * w, y = Y_COL + (p >> 2) * h;
    memset(t_x, g_pb[p], 32);
    ps(y + 1, y + h - 2, x + 1, x + w - 2, t_x);
    pframe(y, y + h - 1, x, x + w - 1, t_ink);
    if (p == (g_which ? g_bg : g_fg))   // (the chosen one: a spot in it)
        ps(y + h / 2 - 1, y + h / 2, x + w / 2 - 1, x + w / 2, p == 1 ? t_pap : t_ink);
}

void p_pattern(int k)
{
    int x = (k & 3) * 8, y = y_pat() + (k >> 2) * 9;
    tile(t_x, k, g_fg, g_bg);
    pframe(y, y + 8, x, x + 7, k == g_pat ? t_ink : t_pap);
    ps(y + 1, y + 7, x + 1, x + 6, t_x);
}

void p_show(int y, int h)
{
    canvas_show(g_win, c_pn, 0, y, PW, h);
}

void p_colours()                        // the pens, the colours, the patterns: after another pen
{
    p_pens();
    for (int p = 0; p < g_pens; p++)
        p_colour(p);
    p_show(Y_PENS, y_pat() - Y_PENS);
    for (int k = 0; k < NPAT; k++) {
        p_pattern(k);
        if ((k & 3) == 3)
            p_show(y_pat() + (k >> 2) * 9, 9);
    }
}

void panel()                            // all of it
{
    memset(t_ink, g_pb[1], 32);
    memset(t_pap, g_pb[0], 32);
    ps(0, PH - 1, 0, 33, t_pap);
    ps(0, PH - 1, 34, 34, t_ink);       // (a line between it and the picture)
    ps(0, PH - 1, 35, 35, t_pap);
    for (int k = 0; k < NTOOL; k++)
        p_tool(k);
    for (int k = 0; k < 4; k++)
        p_size(k);
    p_colours();
    p_show(0, Y_PENS);
}

void set_tool(int k)
{
    text_end();
    frame_off();
    if (k != T_SELECT && k != T_PASTE)
        g_sel = 0;
    show();
    int old = g_tool;
    if (g_tool != T_PICK)
        g_last = g_tool == T_PASTE ? T_SELECT : g_tool;
    g_tool = k;
    if (old < NTOOL) {
        p_tool(old);
        p_show(old / 3 * 10, 10);
    }
    if (k < NTOOL) {
        p_tool(k);
        p_show(k / 3 * 10, 10);
        say(g_name[k]);
    }
}

void set_size(int k)
{
    int old = g_size;
    g_size = k;
    p_size(old);
    p_size(k);
    p_show(Y_SIZE, 10);
    if (g_typed >= 0) {                 // (the letters' size: the caret's too)
        caret();
        show();
    }
}

void set_pen(int p)
{
    if (g_which)
        g_bg = p;
    else
        g_fg = p;
    tiles();
    p_colours();
}

void set_pat(int k)
{
    int old = g_pat;
    g_pat = k;
    tiles();
    p_pattern(old);
    p_pattern(k);
    p_pens();
    p_show(Y_PENS, 10);
    p_show(y_pat() + (old >> 2) * 9, 9);
    p_show(y_pat() + (k >> 2) * 9, 9);
}

void panel_click(int x, int y)
{
    if (g_mode == 0)                    // (the pointer's steps are Mode 1's pixels)
        x >>= 1;
    if (x > 31)
        x = 31;
    int yp = y_pat();
    if (y < 50) {
        int k = y / 10 * 3 + (x < 11 ? 0 : x < 21 ? 1 : 2);
        if (k == T_UNDO)
            undo();
        else if (k != g_tool)
            set_tool(k);
    } else if (y >= Y_SIZE && y < Y_SIZE + 10)
        set_size(x >> 3);
    else if (y >= Y_PENS && y < Y_PENS + 10) {
        int k = x < 11 ? 0 : x < 22 ? 1 : 2;
        if (k < 2 && k != g_which) {
            g_which = k;
            p_pens();
            for (int p = 0; p < g_pens; p++)
                p_colour(p);
            p_show(Y_PENS, yp - Y_PENS);
            say(k ? "A colour is for the back pen" : "A colour is for the front pen");
        } else if (k == 2) {            // the two exchanged
            int t = g_fg;
            g_fg = g_bg;
            g_bg = t;
            tiles();
            p_colours();
        }
    } else if (y >= Y_COL && y < yp - 3) {
        int p = g_mode == 2 ? x >> 4 : (x >> 3) + (g_mode ? 0 : (y - Y_COL) / 6 * 4);
        set_pen(p);
    } else if (y >= yp && y < yp + NPAT / 4 * 9)
        set_pat((y - yp) / 9 * 4 + (x >> 3));
}

// ---- the window --------------------------------------------------------------------------------
void bars(int down, int across)         // where the picture stands: the two bars, or one of them
{
    char t[80];
    if (down)
        scroll_set(g_win, c_vb, g_fy, LINES, g_vh);
    if (!across)
        return;
    int tr = g_vw - 2, len = tr * g_vw / g_cols, at = tr * g_fx / g_cols;
    memset(t, ' ', g_vw);
    t[0] = '<';
    t[g_vw - 1] = '>';
    memset(t + 1 + at, ' ' | 128, len);
    t[g_vw] = 0;
    if (g_vw > 50) {
        grid_put(g_win, c_hb, 0, 50, t + 50);
        t[50] = 0;
    }
    grid_put(g_win, c_hb, 0, 0, t);
}

void view(int fx, int fy)               // the picture from that column and line on
{
    if (fx > g_cols - g_vw) fx = g_cols - g_vw;
    if (fy > LINES - g_vh) fy = LINES - g_vh;
    if (fx < 0) fx = 0;
    if (fy < 0) fy = 0;
    int across = fx != g_fx, down = fy != g_fy;
    if (!across && !down)
        return;
    g_fx = fx;
    g_fy = fy;
    canvas_view(g_win, c_cv, CX, CY, g_mode ? fx : fx + fx, fy, g_vw, g_vh);
    bars(down, across);
}

void layout()                           // everything where the window's size puts it
{
    g_vw = g_iw - CX - 3;
    g_vh = g_ih - CY - 19;
    if (g_vw > g_cols) g_vw = g_cols;
    if (g_vh > LINES) g_vh = LINES;
    if (g_vw < 5) g_vw = 5;
    if (g_vh < 24) g_vh = 24;
    if (g_fx > g_cols - g_vw) g_fx = g_cols - g_vw;
    if (g_fy > LINES - g_vh) g_fy = LINES - g_vh;
    ctl_place(g_win, c_vb, CX + g_vw, CY, 2, g_vh);
    ctl_place(g_win, c_hb, CX, CY + g_vh + 1, g_vw, 1);
    ctl_place(g_win, c_st, 1, g_ih - 9, 0, 0);
    canvas_view(g_win, c_pn, 1, CY, 0, 0, PW, g_ih - 11 < PH ? g_ih - 11 : PH);
    canvas_view(g_win, c_cv, CX, CY, g_mode ? g_fx : g_fx + g_fx, g_fy, g_vw, g_vh);
    bars(1, 1);
}

void keep(struct DeskEvent *e)          // an event of the window that came while something else was
{                                       // waited for: what must not be lost
    if (e->win != g_win)
        return;
    if (e->kind == EV_SIZE) {
        g_iw = e->ctl;
        g_ih = e->key;
        g_newsize = 1;
    } else if (e->kind == EV_MODE && e->ctl == 2)
        g_newmode = e->key;
    else if (e->kind == EV_CLOSE)
        g_close = 1;
}

// A picture made (canvas_new gave ctl): where its store is, into st. The mode of the window's
// desktop, or -1: no memory for it, or no desktop (g_quit), or one older than 2.33, which does not
// know such pictures and says nothing (g_old: ten seconds without a word).
int g_old;

int store(int ctl, char *st, int bpl)
{
    struct DeskEvent e;
    int r;
    while ((r = desk_event(&e, 500)) > 0) {
        if (e.kind != EV_STORE || e.ctl != ctl) {
            keep(&e);
            continue;
        }
        st[0] = e.text[0];
        st[1] = e.text[1];
        st[2] = e.text[2];
        st[3] = bpl;
        memcpy((char *)g_b + B_BSET, e.text + 3, 4);
        return st[0] ? e.key : -1;
    }
    if (r)
        g_quit = 1;
    else
        g_old = 1;
    return -1;
}

void wipe()                             // the picture: paper; nothing to undo, nothing to lose
{
    frame_off();
    g_sel = 0;
    g_typed = -1;
    memset(g_ln, g_pb[0], BPL);
    for (int y = 0; y < LINES; y++)
        put(s_cv, y, g_ln);
    memset(g_saved, 0, 25);
    g_changed = 0;
    g_own = 0;
    guard(0);
}

int blank()                             // is there anything on it?
{
    frame_off();
    for (int y = 0; y < LINES; y++) {
        get(s_cv, y, g_ln);
        if (memrun(g_ln, BPL, g_pb[0], g_pb[0]) != BPL)
            return 0;
    }
    return 1;
}

int pictures(int mode)                  // the picture and the panel for that mode: 0, or -1
{
    geometry(mode);
    int k = mode == 0 ? 1 : mode == 1 ? 0 : 2;
    *(int *)(g_b + B_OWN) = (int)s_cv;
    *(int *)(g_b + B_UNDO) = (int)s_un;
    *(int *)(g_b + B_BITS) = (int)g_saved;
    memcpy(g_ink + 4, scr_ink0, 12);
    c_cv = canvas_new(g_win, c_cv, k, g_cols, LINES, g_ink + 4);
    if (store(c_cv, s_cv, BPL) < 0)
        return -1;
    c_pn = canvas_new(g_win, c_pn, k, PW, PH, g_ink + 4);
    if (store(c_pn, s_pn, mode ? PW : PW * 2) < 0)
        return -1;
    g_fx = g_fy = 0;
    wipe();
    return 0;
}

// a question in a window of its own: which button (1 to 3), 0: closed
int ask(const char *l1, const char *l2, const char *b1, const char *b2, const char *b3)
{
    int w = win_new("Paint", 20, 60, 36, 42), b[3], r = -1;
    if (w < 0)
        return 0;
    ctl_label(w, 2, 4, l1);
    ctl_label(w, 2, 13, l2);
    b[0] = b[1] = b[2] = -1;
    int n1 = strlen(b1) + 2, n2 = strlen(b2) + 2, n3 = strlen(b3) + 2;
    b[0] = ctl_button(w, 2, 26, n1, b1);
    if (*b2)
        b[1] = ctl_button(w, 3 + n1, 26, n2, b2);
    if (*b3)
        b[2] = ctl_button(w, 34 - n3, 26, n3, b3);
    win_show(w);
    struct DeskEvent e;
    while (r < 0) {
        if (desk_event(&e, -1) <= 0) {
            g_quit = 1;
            return 0;
        }
        if (e.win != w)
            keep(&e);
        else if (e.kind == EV_CLOSE)
            r = 0;
        else if (e.kind == EV_CLICK)
            for (int k = 0; k < 3; k++)
                if (e.ctl == b[k])
                    r = k + 1;
    }
    win_close(w);
    return r;
}

// ---- files -------------------------------------------------------------------------------------
void named()
{
    u_title(g_win, "Paint", g_path);
}

void inks_of(const char *ink)            // the picture has these: its own, if the first are not the desktop's
{
    scr_desk(g_ink);
    g_own = memcmp(g_ink, ink, g_pens == 2 ? 2 : 4) != 0;
    memcpy(g_ink, ink, 16);
    if (g_mode == 0)
        canvas_inks(g_win, g_ink + 4);
}

int put_file(const char *path)          // the picture to a file: 0, or -1
{
    frame_off();
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    if (!g_own)
        scr_desk(g_ink);
    char *h = g_px;                     // an AMSDOS header: user, name, type (2: binary), the load
    memset(h, 0, 128);                  // address, the length, the sum of its first 67 bytes
    memset(h + 1, ' ', 11);
    const char *b = path;
    for (const char *q = path; *q; q++)
        if (*q == '/')
            b = q + 1;
    for (int k = 1; *b && k < 12; b++) {
        if (*b == '.')
            k = 9;
        else if (k != 9 || b[-1] == '.')
            h[k++] = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
    }
    h[18] = 2;
    h[22] = 0xC0;
    h[25] = 0x40;
    h[65] = 0x40;
    int sum = 0;
    for (int k = 0; k < 67; k++)
        sum += h[k];
    *(int *)(h + 67) = sum;
    int bad = write(fd, h, 128) != 128;
    for (int r = 0; r < 8 && !bad; r++) {
        for (int c = 0; c < 25 && !bad; c += 5) {
            for (int k = 0; k < 5; k++)
                get(s_cv, (c + k) * 8 + r, g_px + k * BPL);
            bad = write(fd, g_px, 5 * BPL) != 5 * BPL;
        }
        memset(g_px, 0, 48);
        if (!r) {                       // the mode, the pens' colours, whose they are
            g_px[0] = g_mode;
            memcpy(g_px + 1, g_ink, 16);
            memcpy(g_px + 17, "LCP", 3);
        }
        bad |= write(fd, g_px, 48) != 48;
    }
    if (close(fd) < 0)
        bad = 1;
    return bad ? -1 : 0;
}

int load(const char *path)
{
    char ink[16];
    int mode, fd = scr_open(path, &mode, ink);
    if (fd < 0) {
        say("Not a CPC screen (.scr, 16K)");
        return -1;
    }
    if (mode >= 0 && mode != g_mode) {
        char a[40], b[40];
        strcpy(a, "It is a screen of Mode 0;");
        a[23] += mode;
        strcpy(b, "this desktop is in Mode 0.");
        b[24] += g_mode;
        close(fd);
        ask(a, b, "OK", "", "");
        return -1;
    }
    desk_busy(1);
    wipe();
    view(0, 0);
    if (mode >= 0)
        inks_of(ink);
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 25; c += 5) {
            if (read(fd, g_px, 5 * BPL) <= 0)
                break;
            for (int k = 0; k < 5; k++)
                put(s_cv, (c + k) * 8 + r, g_px + k * BPL);
        }
        read(fd, g_px, 48);
    }
    close(fd);
    grown(0, 0, g_w - 1, LINES - 1);
    show();
    desk_busy(0);
    guard(1);
    strcpy(g_path, path);
    named();
    say("Opened");
    return 0;
}

int dialog(int sv, char *p)
{
    strcpy(p, g_path);
    int r = u_dialog(sv, "scr", p);
    if (r < 0)
        say("No file dialog: /usr/bin/deskopen");
    return r > 0;
}

int save(int as)                        // 1: it is saved
{
    char p[64];
    strcpy(p, g_path);
    if ((as || !p[0]) && !dialog(1, p))
        return 0;
    desk_busy(1);
    int r = put_file(p);
    desk_busy(0);
    if (r < 0) {
        say("Cannot write the file");
        return 0;
    }
    strcpy(g_path, p);
    named();
    g_changed = 0;
    say("Saved");
    return 1;
}

#include "toprint.h"
void print()                            // to lpr's window (plan item 233)
{
    char p[24];
    desk_busy(1);
    int r = put_file(u_prn(p, ".scr"));
    desk_busy(0);
    if (r < 0)
        say("No room for it in /tmp");
    else if (u_print(p, g_path) < 0)
        say("To print: cpk install print");
}

int lose()                              // the picture may go: saved, or the user says so
{
    if (!g_changed || blank())
        return 1;
    int r = ask("The picture is not saved.", "", "Save", "Don't save", "Cancel");
    return r == 2 || (r == 1 && save(0));
}

// ---- the whole screen ---------------------------------------------------------------------------
// The desktop lends it to scrview (desk_run): the picture alone, or its colours (-c).
int whole(const char *cmd)
{
    text_end();
    int bad = put_file(SCR_TMP) < 0;
    frame_sel();
    show();
    if (bad)
        say("No room in /tmp");
    else
        desk_run(cmd);
    return !bad;
}

void lent()                             // until the desktop has the screen again: it takes what is asked
{                                       // in its order, so a window is asked for, never shown (win_new
    char m[64];                         // does not wait as long as one may look at colours)
    memset(desk_msg, 0, 16);
    desk_msg[0] = 'W';
    desk_msg[5] = 16;
    desk_msg[6] = 20;
    desk_send(8);
    do {
        m[1] = 0;
        if (desk_sys(7, m, -1, 0) < 0 || m[1] == 'Q') {
            g_quit = 1;
            return;
        }
    } while (m[1] != 'w');
    if (m[2])
        win_close(m[2]);
}

void inks()                             // all the pens' colours, for the picture (Image, Colours)
{
    char ink[16];
    int mode, fd;
    if (!whole("=/usr/bin/scrview -c " SCR_TMP))
        return;
    lent();
    fd = g_quit ? -1 : scr_open(SCR_TMP, &mode, ink);
    if (fd < 0)
        return;
    close(fd);
    if (!memcmp(ink, g_ink, 16)) {
        say("The colours are as they were");
        return;
    }
    inks_of(ink);
    g_changed = 1;
    guard(1);
    say(g_own ? "Whole screen has these colours" : "The picture has these colours");
}

// ---- another mode ------------------------------------------------------------------------------
void to_mode(int mode)                  // the desktop is in it: a new picture, and nothing is left of the old
{
    if (pictures(mode) < 0)
        return;
    g_path[0] = 0;
    named();
    panel();
    layout();
    char t[24];
    strcpy(t, "A new picture in Mode 0");
    t[22] += mode;
    say(t);
}

void mode_asked(int move, int mode)     // by the desktop: Settings changed its mode, or the window is
{                                       // to go to a desktop of another one. Nothing has happened yet.
    if (!blank()) {
        char a[40];
        strcpy(a, move ? "The next desktop is in Mode 0." : "This desktop goes to Mode 0.");
        a[move ? 28 : 26] += mode;
        int r = ask(a, "The picture will be cleared.", "Save it", "Clear it", "Cancel");
        if (r != 2 && !(r == 1 && save(0))) {
            frame_sel();
            show();
            strcpy(a, "The picture stays, in Mode 0");
            a[27] += g_mode;
            say(a);
            return;
        }
    }
    guard(0);                           // it may go: now, or when another window's program agrees too
    if (move)
        win_next(g_win);
    else
        desk_reload();
}

// ---- a colour of Mode 0 ------------------------------------------------------------------------
void colours()                          // the 27, for the pen chosen: a click is shown at once
{
    int p = g_which ? g_bg : g_fg;
    if (g_mode || p < 4) {
        say("The desktop's pen: Image, Colours");
        return;
    }
    char t[32];
    strcpy(t, "Colour of pen ");
    u_num(t, p);
    int w = win_new(t, 24, 40, 30, 116);
    if (w < 0)
        return;
    int g = ctl_grid(w, 1, 2, 28, 14), ok = ctl_button(w, 10, 102, 10, "OK");
    for (int k = 0; k < 27; k++)
        grid_put(w, g, k % 14, k / 14 * 14 + 1, scr_colour[k]);
    int k = g_ink[p];
    grid_cursor(w, g, k % 14, k / 14 * 14);
    win_show(w);
    struct DeskEvent e;
    for (;;) {
        if (desk_event(&e, -1) <= 0) {
            g_quit = 1;
            return;
        }
        if (e.win != w)
            keep(&e);
        else if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok))
            break;
        else if (e.kind == EV_GRID) {
            k = e.key + (e.col >= 14 ? 14 : 0);
            if (k < 27) {
                g_ink[p] = k;
                g_changed = 1;
                canvas_inks(g_win, g_ink + 4);
                grid_cursor(w, g, k % 14, k / 14 * 14);
            }
        }
    }
    win_close(w);
}

// ---- what comes from the desktop ---------------------------------------------------------------
int next(struct DeskEvent *e, int ticks)
{
    if (g_has) {
        memcpy((char *)e, (char *)&g_next, sizeof(struct DeskEvent));
        g_has = 0;
        return 1;
    }
    return desk_event(e, ticks);
}

int g_vx, g_vy;                         // the pointer in the part that shows
void place(const struct DeskEvent *e, int *x, int *y)   // the pixel of the picture under the pointer
{
    int v = canvas_x(e);
    g_vx = v;
    g_vy = e->key;
    v = (g_mode == 0 ? v >> 1 : g_mode == 2 ? v << 1 : v) + (g_fx << g_cs);
    *x = v < g_w ? v : g_w - 1;
    v = e->key + g_fy;
    *y = v < LINES ? v : LINES - 1;
}

int shape()                             // the frame of the tool, 0: it draws at once
{
    return g_tool == T_LINE ? F_LINE : g_tool == T_ELL || g_tool == T_FELL ? F_ELL
           : g_tool == T_BOX || g_tool == T_FBOX || g_tool == T_SELECT ? F_BOX : 0;
}

void corners(int x, int y)              // where a shape is, on the status line
{
    char t[40];
    t[0] = 0;
    u_num(t, g_x0);
    strcat(t, ",");
    u_num(t, g_y0);
    strcat(t, " to ");
    u_num(t, x);
    strcat(t, ",");
    u_num(t, y);
    strcat(t, ": ");
    u_num(t, (x > g_x0 ? x - g_x0 : g_x0 - x) + 1);
    strcat(t, " x ");
    u_num(t, (y > g_y0 ? y - g_y0 : g_y0 - y) + 1);
    say(t);
}

void press(int x, int y)
{
    g_down = 1;
    g_x0 = g_x1 = x;
    g_y0 = g_y1 = y;
    if (g_tool == T_SELECT || g_tool == T_PASTE) {
        frame_off();
        g_sel = 0;
    }
    if (g_tool == T_PASTE) {
        int r = x + g_cw - 1, b = y + g_ch - 1;
        frame_on(F_BOX, x, y, r < g_w ? r : g_w - 1, b < LINES ? b : LINES - 1);
    } else if (shape())
        frame_on(shape(), x, y, x, y);
    else if (g_tool == T_PENCIL) {
        begin();
        thin(x, y, x, y);
    } else if (g_tool == T_BRUSH || g_tool == T_ERASER) {
        begin();
        g_t = g_tool == T_BRUSH ? t_pat : t_bg;
        dot(x, y);
    } else if (g_tool == T_SPRAY) {
        begin();
        spray();
    } else if (g_tool == T_FILL) {
        begin();
        desk_busy(1);
        flood(x, y);
        desk_busy(0);
    } else if (g_tool == T_PICK) {
        set_pen(pen_at(x, y));
        g_down = 0;
        set_tool(g_last);
    } else if (g_tool == T_TEXT) {
        begin();
        if (y > LINES - 8 * (g_size + 1))
            y = LINES - 8 * (g_size + 1);
        g_typed = g_tx = x;
        g_ty = y;
        caret();
        say("Type (DEL rubs out; ESC ends)");
    } else if (g_tool == T_HAND) {
        g_x0 = g_fx;
        g_y0 = g_fy;
        g_x1 = g_vx >> (g_mode ? 2 : 3);
        g_y1 = g_vy;
    }
    show();
}

void drag(int x, int y)
{
    if (g_tool == T_HAND) {
        view(g_x0 + g_x1 - (g_vx >> (g_mode ? 2 : 3)), g_y0 + g_y1 - g_vy);
        return;
    }
    if (x == g_x1 && y == g_y1)
        return;
    if (g_tool == T_PASTE) {
        int r = x + g_cw - 1, b = y + g_ch - 1;
        frame_on(F_BOX, x, y, r < g_w ? r : g_w - 1, b < LINES ? b : LINES - 1);
    } else if (shape())
        frame_on(shape(), g_x0, g_y0, x, y);
    else if (g_tool == T_PENCIL)
        thin(g_x1, g_y1, x, y);
    else if (g_tool == T_BRUSH || g_tool == T_ERASER)
        stroke(g_x1, g_y1, x, y);
    g_x1 = x;
    g_y1 = y;
    if (g_tool == T_SPRAY)
        spray();
    show();
}

void release()
{
    if (!g_down)
        return;
    g_down = 0;
    int x0 = g_x0, y0 = g_y0, x1 = g_x1, y1 = g_y1;
    if (g_tool == T_PASTE) {
        paste(x1, y1);
        show();
        return;
    }
    if (!shape())
        return;
    if (g_tool != T_LINE) {
        if (x0 > x1) { x0 = g_x1; x1 = g_x0; }
        if (y0 > y1) { y0 = g_y1; y1 = g_y0; }
    }
    if (g_tool == T_SELECT) {
        if (x1 > x0 || y1 > y0) {       // (a click alone: nothing)
            g_sel = 1;
            z_x0 = x0; z_y0 = y0; z_x1 = x1; z_y1 = y1;
            corners(g_x1, g_y1);
        } else
            frame_off();
        show();
        return;
    }
    begin();
    if (g_tool == T_LINE) {
        g_t = t_fg;
        if (g_size) {
            dot(x0, y0);
            stroke(x0, y0, x1, y1);
        } else
            thin(x0, y0, x1, y1);
    } else if (g_tool == T_BOX || g_tool == T_FBOX)
        box(x0, y0, x1, y1, g_tool == T_FBOX);
    else
        ellipse(x0, y0, x1, y1, g_tool == T_FELL);
    show();
    corners(g_x1, g_y1);
}

const char *g_letters = "shkpbaeftlrou";        // the tools' keys, in their order; R and O: the filled ones

void key(int c)
{
    if (c == 26)                        // CTRL+Z, S, C, X, V
        undo();
    else if (c == 19)
        save(0);
    else if (g_typed >= 0) {
        if (c == 27) {
            text_end();
            say(g_name[T_TEXT]);
        } else
            letter(c);
        show();
    } else if (c == 3)
        copied();
    else if (c == 24 && copied()) {
        rect(t_bg);
        frame_sel();
        show();
    } else if (c == 22) {
        int fd = clip_head();
        if (fd >= 0) {
            close(fd);
            set_tool(T_PASTE);
            say("Hold where it goes, and let go");
        }
    } else if (c >= '1' && c <= '4')
        set_size(c - '1');
    else if (c == 'R' || c == 'O')
        set_tool(c == 'R' ? T_FBOX : T_FELL);
    else if (c > 32) {
        const char *p = strchr(g_letters, c | 32);
        if (p && p - g_letters == T_UNDO)
            undo();
        else if (p)
            set_tool(p - g_letters);
    }
}

void menu(int m, int k)
{
    if (m == 0) {                       // File
        if (k == 0) {
            if (lose()) {
                wipe();
                view(0, 0);
                grown(0, 0, g_w - 1, LINES - 1);
                show();
                g_path[0] = 0;
                named();
                say("New");
            }
        } else if (k == 1) {
            char p[64];
            if (lose() && dialog(0, p))
                load(p);
        } else if (k == 2 || k == 3)
            save(k == 3);
        else if (k == 4)
            print();
        else
            g_close = 1;
        if (!g_quit) {                  // (the selection's frame, if it is still there)
            frame_sel();
            show();
        }
        return;
    }
    if (m == 2) {                       // Image
        if (k == 0)
            whole("=/usr/bin/scrview " SCR_TMP);
        else if (k == 1)
            inks();
        else if (k == 2)
            colours();
        else {
            g_sel = 0;
            rect(t_bg);
            show();
        }
        return;
    }
    text_end();
    if (k == 0)                         // Edit
        undo();
    else if (k == 1)
        key(24);
    else if (k == 2)
        key(3);
    else if (k == 3)
        key(22);
    else if (k == 4) {
        set_tool(T_SELECT);
        g_sel = 1;
        z_x0 = z_y0 = 0;
        z_x1 = g_w - 1;
        z_y1 = LINES - 1;
        frame_sel();
        show();
    } else {
        desk_busy(1);
        if (k == 7)
            rect(0);
        else
            flip(k == 6);
        frame_sel();
        show();
        desk_busy(0);
    }
}

int g_grab = -1;                        // the bar at the bottom is held: which of the thumb's cells

void hbar(int col, int first)
{
    int tr = g_vw - 2, len = tr * g_vw / g_cols, at = 1 + tr * g_fx / g_cols;
    if (first) {
        g_grab = -1;
        if (col <= 0)
            view(g_fx - 2, g_fy);
        else if (col >= g_vw - 1)
            view(g_fx + 2, g_fy);
        else if (col < at)
            view(g_fx - g_vw + 2, g_fy);
        else if (col >= at + len)
            view(g_fx + g_vw - 2, g_fy);
        else
            g_grab = col - at;
    } else if (g_grab >= 0)
        view((col - 1 - g_grab) * g_cols / tr, g_fy);
}

int main(int argc, char **argv)
{
    g_b = (int)paint_code;              // paint.asm where it lies: its own addresses (tools/mkblob.py)
    char *h = (char *)g_b - 1;
    for (int i = 0; i < paint_nrel; i++) {
        h += paint_gap[i];
        *(unsigned *)h += g_b;
    }
    if (desk_join(2) < 0) {
        printf("deskpaint: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Paint", 4, 2, g_iw, g_ih);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_select(g_win);
    win_menu(g_win, "File|New|Open|Save|Save as|Print|Quit");
    win_menu(g_win, "Edit|Undo|Cut|Copy|Paste|All|Flip across|Flip down|Invert");
    win_menu(g_win, "Image|Whole screen|Colours|Colour of the pen|Clear");
    g_noask = 1;
    c_st = ctl_label(g_win, 1, g_ih - 9, "");
    c_vb = ctl_scroll(g_win, CX + 1, CY, 100);
    c_hb = ctl_grid(g_win, CX, 120, 10, 1);
    // the lines for Undo first: it is the same in every mode, and says which mode the desktop is in
    c_un = canvas_new(g_win, 0, 0, 80, LINES, 0);
    int mode = store(c_un, s_un, BPL);
    canvas_view(g_win, c_un, 0, 0, 0, 0, 1, 0);         // (never shown)
    if (mode < 0 || pictures(mode) < 0) {
        if (!g_quit) {
            win_close(g_win);
            if (g_old)
                ask("Paint wants desk 2.33 or newer:", "cpk upgrade, and startx again.", "OK", "", "");
            else
                ask("No memory for the picture:", "is another Paint or Web open?", "OK", "", "");
        }
        desk_close();
        return 1;
    }
    panel();
    layout();
    say(g_name[g_tool]);
    if (argc > 1)
        load(argv[1]);
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit) {
        if (g_close) {
            g_close = 0;
            if (lose())
                break;
            frame_sel();
            show();
            continue;
        }
        if (g_newmode >= 0) {           // (before the size: the picture is made for the mode first)
            int m = g_newmode;
            g_newmode = -1;
            g_newsize = 0;
            g_down = 0;
            to_mode(m);
            continue;
        }
        if (g_newsize) {
            g_newsize = 0;
            layout();
            continue;
        }
        int spraying = g_down && g_tool == T_SPRAY, got = next(&e, spraying ? 2 : -1), x, y;
        if (got < 0)
            break;
        if (!got) {
            if (spraying) {
                spray();
                show();
            }
            continue;
        }
        if (e.win != g_win)             // (a dialog's, gone since)
            continue;
        if (e.kind == EV_DRAG && e.ctl == c_cv && (shape() || g_tool == T_HAND || g_tool == T_PASTE))
            while (!g_has && desk_event(&g_next, 0) > 0)        // the pointer went on: the last place
                if (g_next.kind == EV_DRAG && g_next.ctl == c_cv)       // that is known, for what
                    memcpy((char *)&e, (char *)&g_next, sizeof e);      // is drawn anew at each
                else
                    g_has = 1;
        if (e.kind == EV_GRID && e.ctl == c_cv) {
            release();                  // (an EV_UP that did not come)
            place(&e, &x, &y);
            press(x, y);
        } else if ((e.kind == EV_DRAG || e.kind == EV_UP) && e.ctl == c_cv) {
            if (g_down) {
                place(&e, &x, &y);
                drag(x, y);
                if (e.kind == EV_UP)
                    release();
            }
        } else if (e.kind == EV_GRID && e.ctl == c_pn)
            panel_click(canvas_x(&e), e.key);
        else if (e.kind == EV_GRID && e.ctl == c_hb)
            hbar(e.col, 1);
        else if (e.kind == EV_DRAG && e.ctl == c_hb)
            hbar(e.col, 0);
        else if (e.kind == EV_SCROLL)
            view(g_fx, g_fy + (e.key == SCROLL_UP ? -8 : e.key == SCROLL_DOWN ? 8
                               : e.key == SCROLL_PAGEUP ? 8 - g_vh : g_vh - 8));
        else if (e.kind == EV_KEY) {
            for (char *p = e.text; *p; p++)
                if (p[0] == 27 && p[1] == '[')  // (a cursor key: it moves the pointer)
                    p += p[2] ? 2 : 1;
                else
                    key(*p);
        } else if (e.kind == EV_MENU)
            menu(e.ctl, e.key);
        else if (e.kind == EV_MODE && e.ctl < 2)
            mode_asked(e.ctl, e.key);
        else
            keep(&e);
    }
    if (!g_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
