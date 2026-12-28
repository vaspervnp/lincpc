// pix.h - a picture in a window that a program draws in pixels, in any of the three modes (plan item 202)
//
// Solitaire, Mines and Chess are drawn with it. The picture is one of <deskdraw.h>'s: the desktop keeps
// it in a bank, and paint.asm's routines (Paint's) draw in it. Here is what they need around them: the
// measures of the mode, the tiles (a pen, or a pattern of two), rectangles, small bitmaps, and which part
// changed since it was last shown.
//
// Pixels are the mode's own: 4 to a column of the desktop in Mode 0 and 1, 8 in Mode 2. A program has
// its measures for each mode, and draws all of it again when pix_event says so (another mode).
//
//      #define DESK_SELECT             (before desk.h, when it wants EV_DRAG)
//      #define DESK_DRAW
//      #include <desk.h>
//      #include <deskdraw.h>
//      #define PX_BITS                 (when it draws small bitmaps: pix_bits, pix_text)
//      #include "pix.h"                (-I build/desk: pixb.h or pixr.h)
#ifndef DESK_PIX_H
#define DESK_PIX_H
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#ifdef PX_MAP                           // (rows of a picture's bytes and small bitmaps: maps.cpp)
#include "pixg.h"
#else
#ifdef PX_BITS                          // (tools/mkblob.py, of paint.asm with PIXONLY: rectangles alone, or
#include "pixb.h"                       // small bitmaps too (pix_bits), or men of 16 pixels (chess.cpp))
#else
#ifdef PX_MEN
#include "pixm.h"
#else
#include "pixr.h"
#endif
#endif
#endif

int desk_call(int address, int a, int b, int c, int d, int e);
enum { PX_RECT = 0, PX_DOTS = 3, PX_STEP = 6, PX_SX = 7, PX_SY = 8, PX_MAN = 9, PX_ROWS = 12, PX_MOVE = 15, PX_NIB = 60, PX_BSET = 27, PX_SH = 31, PX_AND = 32, PX_LM = 33, PX_RM = 41, PX_PM = 49, PX_LPAT = 57 };

int px_b;                               // where paint.asm's code is
int px_win, px_ctl;                     // the window, the picture's control
int px_mode = -1, px_w, px_h, px_cs;    // its mode, its pixels across, its lines, a column: 1 << px_cs pixels
char px_st[4], px_pen[16];              // its store; the byte all of whose pixels are that pen
#ifndef PX_TILES
enum { PX_TILES = 16 };
#endif
char px_tile[PX_TILES][32];             // the tiles (pix_ink, pix_mix)
int px_x0 = 32767, px_y0, px_x1 = -1, px_y1;    // what changed since pix_show
int px_new = -1;                        // the desktop's mode is this one now (pix_event)
int px_quit;

const char px_half[8] = {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
const char px_quarter[8] = {0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22};

int pix_mode()                          // of the desktop on the screen (/tmp/.deskmode: "mode 1")
{
    char b[8];
    int fd = open("/tmp/.deskmode", O_RDONLY, 0), m = 1;
    if (fd >= 0) {
        if (read(fd, b, 6) == 6 && !memcmp(b, "mode ", 5) && b[5] >= '0' && b[5] <= '2')
            m = b[5] - '0';
        close(fd);
    }
    return m;
}

void pix_mix(int t, int fg, int bg, const char *pat)    // tile t: the pattern's 8 x 8 pixels in two pens
{
    int f = px_pen[fg], x = f ^ px_pen[bg];
    char *to = px_tile[t];
    for (int r = 0; r < 8; r++) {
        int bits = pat[r] ^ 255;
        for (int c = 0; c < 4; c++) {
            int m = bits;
            if (px_mode == 1) {
                m = c & 1 ? bits & 15 : bits >> 4;
                m |= m << 4;
            } else if (px_mode == 0) {
                m = bits >> (6 - c - c) & 3;
                m = (m & 2 ? 0xAA : 0) | (m & 1 ? 0x55 : 0);
            }
            *to++ = f ^ (x & m);
        }
    }
}

void pix_ink(int t, int pen)            // tile t: that pen alone
{
    memset(px_tile[t], px_pen[pen], 32);
}

// The picture, cols columns by lines, in this mode: 0, or -1: the desktop has no memory for it. The
// first time a new control, then the same one anew. inks: pens 4 to 15 of Mode 0.
int pix_open(int win, int mode, int cols, int lines, const char *inks)
{
    struct DeskEvent e;
    if (!px_b) {
        px_b = (int)paint_code;
        char *h = (char *)px_b - 1;
        for (int i = 0; i < paint_nrel; i++) {
            h += paint_gap[i];
            *(unsigned *)h += px_b;
        }
    }
    int ppb = 2 << mode, one = mode == 0 ? 0xAA : mode == 1 ? 0x88 : 0x80, l = 0xFF, r = 0;
    char *b = (char *)px_b;
    px_mode = mode;
    px_win = win;
    px_cs = mode == 2 ? 3 : 2;
    px_w = cols << px_cs;
    px_h = lines;
    b[PX_SH] = mode + 1;
    b[PX_AND] = ppb - 1;
    for (int k = 0; k < ppb; k++) {
        int m = one >> k;
        r |= m;
        b[PX_LM + k] = l;
        b[PX_RM + k] = r;
        b[PX_PM + k] = m;
        l ^= m;
    }
    for (int p = 0; p < 16; p++)
        px_pen[p] = mode == 2 ? (p & 1 ? 0xFF : 0) : mode == 1 ? (p & 1 ? 0xF0 : 0) | (p & 2 ? 0x0F : 0)
                    : (p & 1 ? 0xC0 : 0) | (p & 2 ? 0x0C : 0) | (p & 4 ? 0x30 : 0) | (p & 8 ? 0x03 : 0);
    px_ctl = canvas_new(win, px_ctl, mode == 0 ? 1 : mode == 1 ? 0 : 2, cols, lines, inks);
    while (desk_event(&e, 500) > 0) {
        if (e.kind != EV_STORE || e.ctl != px_ctl)
            continue;
        px_st[0] = e.text[0];
        px_st[1] = e.text[1];
        px_st[2] = e.text[2];
        px_st[3] = mode == 0 ? cols * 2 : cols;
        memcpy(b + PX_BSET, e.text + 3, 4);
        return px_st[0] ? 0 : -1;
    }
    return -1;
}

void pix_box(int x0, int y0, int x1, int y1)            // this part has changed
{
    if (x0 < px_x0) px_x0 = x0;
    if (x1 > px_x1) px_x1 = x1;
    if (px_y1 < px_y0 || y0 < px_y0) px_y0 = y0;
    if (y1 > px_y1) px_y1 = y1;
}

void pix_rect(int x0, int y0, int x1, int y1, int t)    // from tile t, what of it is in the picture; -1: XOR
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= px_w) x1 = px_w - 1;
    if (y1 >= px_h) y1 = px_h - 1;
    if (x0 > x1 || y0 > y1)
        return;
    desk_call(px_b, (int)px_st, y0 | y1 << 8, x0, x1, t < 0 ? 0 : (int)px_tile[t]);
    pix_box(x0, y0, x1, y1);
}

void pix_frame(int x0, int y0, int x1, int y1, int t)   // its outline; -1: XOR, a second one takes it away
{
    pix_rect(x0, y0, x1, y0, t);
    pix_rect(x0, y1, x1, y1, t);
    pix_rect(x0, y0 + 1, x0, y1 - 1, t);
    pix_rect(x1, y0 + 1, x1, y1 - 1, t);
}

// n rows of a bitmap, a byte of eight pixels each, every `step` bytes; each pixel is sx across and sy down
// (The bitmap is a constant array of the program's, or the system's font: not a string in a call.)
void pix_bits(int x, int y, const char *p, int n, int step, int sx, int sy, int t)
{
#ifdef PX_BITS
    int x1 = x + (sx << 3), y1 = y + (sy == 1 ? n : n * sy);
    if (x >= 0 && y >= 0 && x1 <= px_w && y1 <= px_h) {
        char *b = (char *)px_b;
        b[PX_STEP] = step;
        b[PX_SX] = sx;
        b[PX_SY] = sy;
        desk_call(px_b + PX_DOTS, (int)px_st, y | n << 8, x, (int)p, (int)px_tile[t]);
        pix_box(x, y, x1 - 1, y1 - 1);
        return;
    }
#endif
    for (; n > 0; n--, p += step, y += sy)
        for (int c = 0, b = *p; b & 255; c++, b <<= 1)
            if (b & 128) {
                int k = 1;              // (a run of the row)
                while (k < 8 && b & (128 >> k))
                    k++;
                pix_rect(x + c * sx, y, x + (c + k) * sx - 1, y + sy - 1, t);
                c += k - 1;
                b <<= k - 1;
            }
}

void pix_text(int x, int y, const char *s, int sx, int t)       // the system's letters, 8 x 8
{
    for (; *s; s++, x += 8 * sx)
        pix_bits(x, y, (const char *)(0x3C00 + *s * 8), 8, 1, sx, 1, t);
}

void pix_show()                         // what changed, on to the screen
{
    if (px_x1 >= px_x0) {
        int c = px_x0 >> px_cs;
        canvas_show(px_win, px_ctl, c, px_y0, (px_x1 >> px_cs) - c + 1, px_y1 - px_y0 + 1);
    }
    px_x0 = 32767;
    px_x1 = -1;
    px_y0 = px_h;
    px_y1 = -1;
}

int pix_x(const struct DeskEvent *e)    // the pixel under the pointer, of EV_GRID, EV_DRAG and EV_UP; its line is e->key
{
    int v = canvas_x(e);
    return px_mode == 0 ? v >> 1 : px_mode == 2 ? v << 1 : v;
}

// The next event of the program's, as desk_event; what the picture has to know is taken: when px_new
// is not -1 afterwards the desktop is in another mode, and the program makes its picture anew
int pix_event(struct DeskEvent *e, int ticks)
{
    int r = desk_event(e, ticks);
    if (r < 0)
        px_quit = 1;
    else if (r > 0 && e->kind == EV_MODE && e->ctl == 2)
        px_new = e->key;
    return r;
}

#endif
