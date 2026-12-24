// blob.cpp - Paint's routines (sdk/desk/paint.asm) against the same thing done a pixel at a time in
// C (tests/paint.py runs it on a console): the picture is in this program's own memory, and the
// "bank" is switched by a routine that only returns. In the three modes: spans from a tile and in
// XOR (and the lines kept for Undo), lines in every direction, runs of a pen found, merge, unpack and
// pack.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paintb.h"

int desk_call(int address, int a, int b, int c, int d, int e);
enum { W = 24, H = 20 };                // the picture: bytes across, lines
char g_pic[W * H], g_ref[W * H], g_old[W * H], g_was[W], g_tile[32], g_row[200], g_ret[1], g_cur[1], g_st[4], g_su[4], g_bits[3];
int g_mode, g_ppb, g_bad, g_n;
char *b;

int pm(int k)                           // pixel k of a byte
{
    return g_mode == 0 ? 0xAA >> k : g_mode == 1 ? 0x88 >> k : 0x80 >> k;
}

void check(const char *what, int k)
{
    g_n++;
    if (memcmp(g_pic, g_ref, W * H)) {
        if (g_bad++ < 6)
            printf("BAD mode %d %s %d\n", g_mode, what, k);
        memcpy(g_ref, g_pic, W * H);
    }
}

void one(int x, int y, const char *tile)        // the reference: a pixel from the tile, 0: XOR
{
    int c = x / g_ppb, m = pm(x % g_ppb);
    char *p = g_ref + y * W + c;
    if (!tile)
        *p ^= m;
    else
        *p = (*p & ~m) | (tile[(y & 7) * 4 + (c & 3)] & m);
}

int is(const char *pic, int x, int y, int pen)
{
    return ((pic[y * W + x / g_ppb] ^ pen) & pm(x % g_ppb)) == 0;
}

void noise(char *p, int n)
{
    for (int i = 0; i < n; i++)
        p[i] = rand() >> 3;
}

int main()
{
    b = paint_code;
    char *h = b - 1;
    for (int i = 0; i < paint_nrel; i++) {
        h += paint_gap[i];
        *(unsigned *)h += (unsigned)b;
    }
    g_ret[0] = 0xC9;
    *(int *)(b + 27) = (int)g_ret;
    *(int *)(b + 29) = (int)g_cur;
    int a = (int)b;
    *(int *)(g_st + 1) = (int)g_pic;
    g_st[3] = W;
    *(int *)(g_su + 1) = (int)g_old;    // where the lines go before they change
    g_su[3] = W;
    *(int *)(b + 68) = (int)g_su;
    *(int *)(b + 70) = (int)g_bits;
    int st = (int)g_st;
    for (g_mode = 0; g_mode < 3; g_mode++) {
        g_ppb = 2 << g_mode;
        int npx = W * g_ppb;
        b[31] = g_mode + 1;
        b[32] = g_ppb - 1;
        for (int k = 0; k < g_ppb; k++) {
            int l = 0, r = 0;
            for (int j = 0; j < g_ppb; j++) {
                if (j >= k) l |= pm(j);
                if (j <= k) r |= pm(j);
            }
            b[33 + k] = l;
            b[41 + k] = r;
            b[49 + k] = pm(k);
        }
        noise(g_tile, 32);
        noise(g_pic, W * H);
        memcpy(g_ref, g_pic, W * H);
        for (int k = 0; k < 60; k++) {  // rectangles, a line and more; each line kept before it changes
            int y = rand() % H, x0 = rand() % npx, x1 = x0 + rand() % (npx - x0), y1 = k < 40 ? y : y + rand() % (H - y);
            if (k < 8)
                x1 = x0;
            const char *t = k & 1 ? g_tile : 0;
            memset(g_bits, 0, 3);
            memset(g_old, 0x5A, W * H);
            *(int *)(b + 66) = k % 5 ? st : 0;
            char was[1];
            was[0] = g_pic[y1 * W];
            desk_call(a, st, y | y1 << 8, x0, x1, (int)t);
            int kept = 0;
            for (int l = 0; l < H; l++) {
                int bit = g_bits[l >> 3] >> (l & 7) & 1, same = !memcmp(g_old + l * W, g_ref + l * W, W);
                kept += bit;
                if (bit != (t && k % 5 && l >= y && l <= y1) || (bit && !same) || (!bit && g_old[l * W] != 0x5A))
                    kept = -99;
            }
            g_n++;
            if (kept < 0 && g_bad++ < 6)
                printf("BAD mode %d kept %d\n", g_mode, k);
            for (int l = y; l <= y1; l++)
                for (int x = x0; x <= x1; x++)
                    one(x, l, t);
            check("rect", k);
        }
        *(int *)(b + 66) = st;
        memset(g_bits, 0, 3);
        g_bits[0] = 4;                  // (line 2 is kept already: not again)
        memset(g_old, 0x5A, W * H);
        desk_call(a + 60, st, 1 | 9 << 8, 0, 0, 0);
        g_n++;
        if ((g_bits[0] != 0xFE || g_bits[1] != 3 || g_old[2 * W] != 0x5A || memcmp(g_old + W, g_pic + W, W)
             || memcmp(g_old + 3 * W, g_pic + 3 * W, 7 * W) || g_old[10 * W] != 0x5A) && g_bad++ < 6)
            printf("BAD keep\n");
        desk_call(a + 63, st, 5, (int)g_su, 0, 0);
        desk_call(a + 63, st, 0, (int)g_su, 0, 0);
        memset(g_ref, 0x5A, W);         // (line 0 was not kept: what was there comes)
        check("swap", 0);
        *(int *)(b + 66) = 0;
        for (int k = 0; k < 40; k++) {  // lines
            int x0 = rand() % npx, x1 = rand() % npx, y0 = rand() % H, y1 = rand() % H;
            if (k == 0) x1 = x0;
            if (k == 1) y1 = y0;
            if (k == 2) { x1 = x0; y1 = y0; }
            char pen[4];
            memset(pen, g_mode == 2 ? 0xFF : 0xF0, 4);
            const char *t = k & 1 ? pen : 0;
            *(int *)(b + 57) = (int)t;
            desk_call(a + 3, st, x0, y0, x1, y1);
            int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
            int sx = x1 >= x0 ? 1 : -1, sy = y1 >= y0 ? 1 : -1, x = x0, y = y0;
            int e = (dx >= dy ? dx : dy) >> 1;
            for (int i = dx >= dy ? dx : dy; i >= 0; i--) {
                int c = x / g_ppb, m = pm(x % g_ppb);
                g_ref[y * W + c] = t ? (g_ref[y * W + c] & ~m) | (pen[0] & m) : g_ref[y * W + c] ^ m;
                if (dx >= dy) {
                    x += sx;
                    e -= dy;
                    if (e < 0) { e += dx; y += sy; }
                } else {
                    y += sy;
                    e -= dx;
                    if (e < 0) { e += dy; x += sx; }
                }
            }
            check("line", k);
        }
        // runs of a pen: some rows of long runs, some of noise
        for (int k = 0; k < 60; k++) {
            int y = k % H, pen = g_mode == 1 ? 0xF0 : 0;
            if (k < H && (k & 1)) {
                memset(g_pic + y * W, k & 2 ? pen : pen ^ 0xFF, W);
                g_pic[y * W + rand() % W] ^= rand();
                memcpy(g_ref, g_pic, W * H);
            }
            int x = rand() % npx, end = x + rand() % (npx - x), want = k & 1, q = x;
            while (q <= end && is(g_pic, q, y, pen) != want)
                q++;
            int r = desk_call(a + 12, st, y, x, end, pen | want << 8);
            g_n++;
            if (r != q && g_bad++ < 6)
                printf("BAD mode %d find y %d x %d end %d want %d: %d not %d\n", g_mode, y, x, end, want, r, q);
            q = x;
            while (q > 0 && is(g_pic, q - 1, y, pen))
                q--;
            r = desk_call(a + 15, st, y, x, pen, 0);
            g_n++;
            if (r != q && g_bad++ < 6)
                printf("BAD mode %d left y %d x %d: %d not %d\n", g_mode, y, x, r, q);
        }
        for (int k = 0; k < 10; k++) {  // merge, get, put
            int y = rand() % H;
            desk_call(a + 6, st, y, (int)g_was, 0, 0);
            g_n++;
            if (memcmp(g_was, g_ref + y * W, W) && g_bad++ < 6)
                printf("BAD get\n");
            for (int j = 0; j < 9; j++) {
                int x = rand() % npx;
                if (!is(g_was, x, 0, g_was[x / g_ppb] ^ g_tile[(y & 7) * 4 + (x / g_ppb & 3)]))
                    ;
                g_pic[y * W + x / g_ppb] ^= pm(x % g_ppb);
                char now = g_pic[y * W + x / g_ppb], m = pm(x % g_ppb);
                g_ref[y * W + x / g_ppb] = ((now ^ g_was[x / g_ppb]) & m)
                    ? (g_ref[y * W + x / g_ppb] & ~m) | (g_tile[(y & 7) * 4 + (x / g_ppb & 3)] & m)
                    : (g_ref[y * W + x / g_ppb] & ~m) | (g_was[x / g_ppb] & m);
            }
            desk_call(a + 18, st, y, (int)g_was, (int)g_tile, 0);
            check("merge", k);
            desk_call(a + 9, st, y, (int)g_was, 0, 0);
            memcpy(g_ref + y * W, g_was, W);
            check("put", k);
        }
        for (int k = 0; k < 30; k++) {  // unpack and pack: n pixels from one place to another
            int y = rand() % H, y2 = rand() % H, n = 1 + rand() % 90, back = k & 1;
            if (n > npx) n = npx;
            int x = rand() % (npx - n + 1), x2 = rand() % (npx - n + 1), key = k % 3 ? 255 : 0;
            desk_call(a + 21, (int)(g_pic + y * W), x, n, (int)(g_row + (back ? n - 1 : 0)), back);
            b[59] = key;
            char line[W];
            memcpy(line, g_ref + y * W, W);
            for (int i = 0; i < n; i++) {
                int from = back ? x + n - 1 - i : x + i, to = x2 + i;
                int v = line[from / g_ppb] & pm(from % g_ppb);
                v = v << (from % g_ppb) & 255;
                g_n++;
                if (g_row[i] != v && g_bad++ < 6)
                    printf("BAD mode %d unpack %d\n", g_mode, i);
                if (v != key) {
                    int m = pm(to % g_ppb);
                    char *p = g_ref + y2 * W + to / g_ppb;
                    *p = (*p & ~m) | v >> (to % g_ppb);
                }
            }
            desk_call(a + 24, (int)g_row, x2, n, (int)(g_pic + y2 * W), 0);
            check("pack", k);
        }
    }
    printf("blob: %d checks, %d bad\n", g_n, g_bad);
    return g_bad != 0;
}
