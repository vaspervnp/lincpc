/* deskpic.h - the C side of LinCPC.Desktop's Picture (LinCPC.Desktop.cs): a picture of Mode 1 in an
   array of the program's, four pixels a byte, w bytes a line (the first pixel in bits 7 and 3) */
#include "deskcs.h"
#include <deskimg.h>
#pragma speed deskpic_*

void deskpic_send(int win, int ctl, char *px, int w, int line)
{
    int at = 0;
    px += line * w;
    while (at < w) {                    /* (a message takes 56 bytes) */
        image_put(win, ctl, line, at, px + at, w - at);
        at += 56;
    }
}

char deskpic_all(char pen)              /* a byte of four pixels of this pen */
{
    return (pen & 1 ? 0xF0 : 0) | (pen & 2 ? 0x0F : 0);
}

void deskpic_box(char *px, int w, int x, int y, int cols, int lines, char pen)
{
    char all = deskpic_all(pen);
    char first, last;                   /* of a half byte: which of its pixels are in the box */
    int right = x + cols - 1;
    int n = (right >> 2) - (x >> 2);
    first = 0x11 * (0x0F >> (x & 3));
    last = 0x11 * ((0xF0 >> ((right & 3) + 1)) & 0x0F);
    px += y * w + (x >> 2);
    if (!n)
        first &= last;
    while (lines--) {
        *px = (*px & ~first) | (all & first);
        if (n) {
            if (n > 1)
                memset(px + 1, all, n - 1);
            px[n] = (px[n] & ~last) | (all & last);
        }
        px += w;
    }
}

void deskpic_line(char *px, int w, int h, int x, int y, int x2, int y2, char pen)
{
    char all = deskpic_all(pen);
    char m;
    int dx = x2 > x ? x2 - x : x - x2;
    int dy = y2 > y ? y2 - y : y - y2;
    int e = dx - dy;
    int e2;
    char *p;
    while (1) {
        if (x >= 0 && y >= 0 && y < h && (x >> 2) < w) {
            p = px + y * w + (x >> 2);
            m = 0x88 >> (x & 3);
            *p = (*p & ~m) | (all & m);
        }
        if (x == x2 && y == y2)
            return;
        e2 = e + e;
        if (e2 > -dy) {
            e -= dy;
            x += x2 > x ? 1 : -1;
        }
        if (e2 < dx) {
            e += dx;
            y += y2 > y ? 1 : -1;
        }
    }
}
