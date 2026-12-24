/* SuperBASIC for LinCPC - sbgfx.h: the screen of its own (mode 0, 1 or 2), pictures, sprites,
   tiles, the keys as a game reads them, and sound. Part of sb.cpp (plan item 155).

   `mode n` takes the whole screen with gfx_open (sdk/include/gfx.h), as vrouves does, and text
   is then drawn on it by the interpreter: 20, 40 or 80 columns. A program that draws without
   having said `mode` gets mode 1, as on the CPC. Where there is no screen to take (a window of
   the desktop, telnet, a program in the background) nothing is drawn and the text goes to the
   terminal as before.

   An address (`@label`, `@array(0)`) is a place in g_prog, as everywhere in this interpreter. */

#ifdef PC
// On the PC (the tests): a screen in memory, so that point() can say what was drawn.
char g_scr[16384];
int gfx_at(int x, int y) { return ((y & 7) << 11) + (y >> 3) * 80 + x; }
int gfx_bit(int mode, int n, int pen)
{
    int b = 0;
    if (mode == 2)
        return (pen & 1) ? 128 >> n : 0;
    if (pen & 1)
        b |= 128 >> n;
    if (pen & 2)
        b |= 8 >> n;
    if (mode == 0) {
        if (pen & 4)
            b |= 32 >> n;
        if (pen & 8)
            b |= 2 >> n;
    }
    return b;
}
int gfx_pen(int mode, int pen)
{
    int b = 0, n = mode == 0 ? 2 : mode == 1 ? 4 : 8;
    for (int i = 0; i < n; i++)
        b |= gfx_bit(mode, i, pen);
    return b;
}
int pc_row(int at, int r)               // the place a line lower by r
{
    int y = ((at & 2047) / 80) * 8 + (at >> 11) + r, x = (at & 2047) % 80;
    return y > 199 ? -1 : gfx_at(x, y);
}
int gfx_open(int mode) { memset(g_scr, 0, 16384); return getenv("SB_NOSCREEN") ? -1 : 0; }
int gfx_close() { return 0; }
int gfx_inks(const char *pens) { return 0; }
int gfx_keys(char *m) { memset(m, 0, 10); return 0; }
void gfx_blit(int at, const char *src, int w, int h)
{
    for (int r = 0; r < h; r++)
        if (pc_row(at, r) >= 0)
            memcpy(g_scr + pc_row(at, r), src + r * w, w);
}
void gfx_blitm(int at, const char *src, int w, int h)
{
    for (int r = 0; r < h; r++)
        for (int i = 0; i < w && pc_row(at, r) >= 0; i++) {
            char *p = g_scr + pc_row(at, r) + i;
            *p = (*p & src[(r * w + i) * 2]) | src[(r * w + i) * 2 + 1];
        }
}
void gfx_save(int at, char *to, int w, int h)
{
    for (int r = 0; r < h; r++)
        if (pc_row(at, r) >= 0)
            memcpy(to + r * w, g_scr + pc_row(at, r), w);
}
void gfx_fill(int at, int byte, int w, int h)
{
    for (int r = 0; r < h; r++)
        if (pc_row(at, r) >= 0)
            memset(g_scr + pc_row(at, r), byte, w);
}
int snd_play(int ch, const char *notes, int n)
{
    if (getenv("SB_SOUND"))             // (the tests: what would be played)
        for (int i = 0; i < n; i++, notes += 6)
            fprintf(stderr, "snd %d: period %d noise %d vol %d fade %d frames %d slide %d\n", ch,
                    notes[0] | notes[1] << 8, notes[2], notes[3] & 15, notes[3] >> 4, notes[4], (signed char)notes[5]);
    return n;
}
int snd_stop(int chans) { return 0; }
int snd_busy(int ch) { return 0; }
int snd_close() { return 0; }
#else
#include <gfx.h>
#include <snd.h>
#endif

int g_gm = -1;                          // the mode of the screen taken; -1 none yet, -2 none to take
int g_ppb, g_sh, g_m0;                  // pixels to a byte, its shift, the bits of a byte's first pixel
int g_cw;                               // bytes a character is wide
int g_cx, g_cy;                         // the text cursor, in characters from 0
char g_ink[17] = { 1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 24, 16, 1 };
char g_penb[16];                        // a byte all of whose pixels are that pen
char g_n1[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF };
char g_n0[4] = { 0x00, 0x55, 0xAA, 0xFF };

// sprites: where each is, and what it covered when it was drawn last
char sp_on[16], sv_w[16], sv_h[16];
unsigned sp_pic[16], sp_buf[16], sp_cap[16];
int sp_x[16], sp_y[16], sv_x[16], sv_y[16];
unsigned g_tiles, g_map;                // the tile pictures, the map (0: none)
int g_tw, g_th, g_mc, g_mr;
char g_mx[10];                          // the keyboard, a bit a key

void sprites_forget()
{
    memset(sv_h, 0, 16);
}

void gcls()
{
    gfx_fill(0, g_penb[g_paper & 15], 80, 200);
    g_cx = g_cy = 0;
    sprites_forget();
}

void gmode(int m)
{
    if (m < 0 || m > 2)
        m = 1;
    flush();
    if (g_gm >= 0)
        gfx_close();
    g_gm = -2;
    g_map = 0;
    if (gfx_open(m) < 0) {              // no screen to take: the terminal, cleared
        outs("\033[2J\033[H");
        return;
    }
    g_gm = m;
    g_sh = m + 1;
    g_ppb = 1 << g_sh;
    g_cw = 8 >> g_sh;
    g_m0 = m == 0 ? 0xAA : m == 1 ? 0x88 : 0x80;
    gfx_inks(g_ink);
    for (int i = 0; i < 16; i++)
        g_penb[i] = gfx_pen(m, i);
    gcls();
}

int gready()                            // a statement that draws: is there a screen? (mode 1 if none was asked for)
{
    if (g_gm == -1)
        gmode(1);
    return g_gm >= 0;
}

void gclose()                           // the terminal again
{
    if (g_gm >= 0)
        gfx_close();
    g_gm = -1;
}

// ---------------------------------------------------------------- text on the screen
void gscroll_up()
{
    char *b = (char *)g_tmp;
    for (int r = 1; r < 25; r++) {
        gfx_save(gfx_at(0, r * 8), b, 80, 8);
        gfx_blit(gfx_at(0, r * 8 - 8), b, 80, 8);
    }
    gfx_fill(gfx_at(0, 192), g_penb[g_paper & 15], 80, 8);
    sprites_forget();
}

void gchar(int c)
{
#ifndef PC
    char cell[32];
    const char *gl = (const char *)(0x3C00 + (c > 127 ? '?' : c) * 8);
    int pb = g_penb[g_pen & 15], qb = g_penb[g_paper & 15], x = pb ^ qb, row, m;
    char *q = cell;
    for (row = 0; row < 8; row++) {
        int bits = gl[row];
        if (g_gm == 2)
            *q++ = (bits & x) ^ qb;
        else if (g_gm == 1) {
            *q++ = (g_n1[bits >> 4] & x) ^ qb;
            *q++ = (g_n1[bits & 15] & x) ^ qb;
        } else {
            *q++ = (g_n0[bits >> 6] & x) ^ qb;
            *q++ = (g_n0[(bits >> 4) & 3] & x) ^ qb;
            *q++ = (g_n0[(bits >> 2) & 3] & x) ^ qb;
            *q++ = (g_n0[bits & 3] & x) ^ qb;
        }
    }
    gfx_blit(gfx_at(g_cx * g_cw, g_cy * 8), cell, g_cw, 8);
#endif
}

void gtext(const char *s, int n)        // what print wrote, at the cursor
{
    int cols = 80 / g_cw;
    for (; n; n--, s++) {
        int c = *s;
        if (c == '\n') {
            g_cx = 0;
            g_cy++;
        } else if (c >= 32) {
            if (g_cx >= cols) {
                g_cx = 0;
                g_cy++;
            }
            if (g_cy > 24) {
                gscroll_up();
                g_cy = 24;
            }
            gchar(c);
            g_cx++;
        }
        if (g_cy > 24) {
            gscroll_up();
            g_cy = 24;
        }
    }
}

// ---------------------------------------------------------------- pixels
int gmask(int x) { return g_m0 >> (x & (g_ppb - 1)); }     // the bits of pixel x in its byte

void gplot(int x, int y, int pen)
{
    char b[1];
    if (x < 0 || y < 0 || y > 199 || x >= 80 << g_sh)
        return;
    int at = gfx_at(x >> g_sh, y), m = gmask(x);
    gfx_save(at, b, 1, 1);
    b[0] = (b[0] & ~m) | (g_penb[pen & 15] & m);
    gfx_blit(at, b, 1, 1);
}

int gpoint(int x, int y)                // the pen of a pixel; -1 off the screen
{
    char b[1];
    if (g_gm < 0 || x < 0 || y < 0 || y > 199 || x >= 80 << g_sh)
        return -1;
    int m = gmask(x), n = g_gm == 0 ? 16 : g_gm == 1 ? 4 : 2;
    gfx_save(gfx_at(x >> g_sh, y), b, 1, 1);
    for (int p = 0; p < n; p++)
        if ((g_penb[p] & m) == (b[0] & m))
            return p;
    return 0;
}

void gcolumn(int bx, int y, int h, int m, int pb)   // one byte across, h lines: the pixels of m only
{
    char *b = (char *)g_tmp;
    int at = gfx_at(bx, y), i;
    gfx_save(at, b, 1, h);
    pb &= m;
    m = ~m;
    for (i = 0; i < h; i++)
        b[i] = (b[i] & m) | pb;
    gfx_blit(at, b, 1, h);
}

void gfill(int x, int y, int w, int h, int pen)
{
    int x2 = x + w - 1, y2 = y + h - 1, last = (80 << g_sh) - 1, i;
    if (w <= 0 || h <= 0)
        return;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x2 > last)
        x2 = last;
    if (y2 > 199)
        y2 = 199;
    if (x > x2 || y > y2)
        return;
    h = y2 - y + 1;
    int b1 = x >> g_sh, b2 = x2 >> g_sh, pb = g_penb[pen & 15], l = 0, r = 0;
    for (i = x & (g_ppb - 1); i < g_ppb; i++)
        l |= g_m0 >> i;
    for (i = x2 & (g_ppb - 1); i >= 0; i--)
        r |= g_m0 >> i;
    if (b1 == b2) {
        if ((l & r) == 255)
            gfx_fill(gfx_at(b1, y), pb, 1, h);
        else
            gcolumn(b1, y, h, l & r, pb);
        return;
    }
    if (l != 255)
        gcolumn(b1++, y, h, l, pb);
    if (r != 255)
        gcolumn(b2--, y, h, r, pb);
    if (b1 <= b2)
        gfx_fill(gfx_at(b1, y), pb, b2 - b1 + 1, h);
}

void gline(int x1, int y1, int x2, int y2, int pen)
{
    int dx = x2 - x1, dy = y2 - y1, sx = 1, sy = 1, e;
    if (dx < 0) {
        dx = -dx;
        sx = -1;
    }
    if (dy < 0) {
        dy = -dy;
        sy = -1;
    }
    if (!dy) {
        gfill(sx > 0 ? x1 : x2, y1, dx + 1, 1, pen);
        return;
    }
    if (!dx) {
        gfill(x1, sy > 0 ? y1 : y2, 1, dy + 1, pen);
        return;
    }
    e = dx - dy;
    for (;;) {
        gplot(x1, y1, pen);
        if (x1 == x2 && y1 == y2)
            return;
        int e2 = e + e;
        if (e2 > -dy) {
            e -= dy;
            x1 += sx;
        }
        if (e2 < dx) {
            e += dx;
            y1 += sy;
        }
    }
}

// ---------------------------------------------------------------- pictures
unsigned r_src;                         // a picture looked at: its rows, its size, the byte it starts in
int r_w, r_h, r_bx;
int c_x, c_y, c_w, c_h, c_sx, c_sy;     // what of it is on the screen, and from which byte and line of it

void gaddr(unsigned a, unsigned n)      // n bytes at a: all in the program's memory?
{
    if (a > POOL || n > POOL - a)
        fail(R_ADDR);
}

void gpic(unsigned pic, int x, int masked)
{
    gaddr(pic, 3);
    r_bx = x >> g_sh;
    if (masked && g_prog[pic] == 255) { // a set made by preshift: the picture at this pixel of the byte
        int k = x & (g_ppb - 1);
        if (k >= g_prog[pic + 1])
            k = 0;
        pic += 3;
        for (; k; k--) {
            gaddr(pic, 2);
            pic += 2 + 2 * g_prog[pic] * g_prog[pic + 1];
        }
        gaddr(pic, 2);
    }
    r_w = g_prog[pic];
    r_h = g_prog[pic + 1];
    r_src = pic + 2;
    gaddr(r_src, (unsigned)r_w * r_h * (masked ? 2 : 1));
}

int gclip(int bx, int y, int w, int h)  // 1: some of it is on the screen
{
    c_sx = c_sy = 0;
    if (bx < 0) {
        c_sx = -bx;
        w += bx;
        bx = 0;
    }
    if (y < 0) {
        c_sy = -y;
        h += y;
        y = 0;
    }
    if (bx + w > 80)
        w = 80 - bx;
    if (y + h > 200)
        h = 200 - y;
    c_x = bx;
    c_y = y;
    c_w = w;
    c_h = h;
    return w > 0 && h > 0;
}

void gblit(unsigned pic, int x, int y, int how)     // how: 0 over, 1 xor, 2 through its mask
{
    int unit = how == 2 ? 2 : 1, r, i;
    gpic(pic, x, how == 2);
    if (!gclip(r_bx, y, r_w, r_h))
        return;
    char *src = g_prog + r_src + (c_sy * r_w + c_sx) * unit, *b = (char *)g_tmp;
    if (how == 1) {                     // (a line at a time: the screen is read, changed and written)
        for (r = 0; r < c_h; r++, src += r_w) {
            int at = gfx_at(c_x, c_y + r);
            gfx_save(at, b, c_w, 1);
            for (i = 0; i < c_w; i++)
                b[i] ^= src[i];
            gfx_blit(at, b, c_w, 1);
        }
        return;
    }
    if (c_w == r_w) {
        if (how)
            gfx_blitm(gfx_at(c_x, c_y), src, c_w, c_h);
        else
            gfx_blit(gfx_at(c_x, c_y), src, c_w, c_h);
        return;
    }
    for (r = 0; r < c_h; r++, src += r_w * unit)
        if (how)
            gfx_blitm(gfx_at(c_x, c_y + r), src, c_w, 1);
        else
            gfx_blit(gfx_at(c_x, c_y + r), src, c_w, 1);
}

// preshift picture, room: at room a set, the masked picture once for every pixel of a byte:
// 255, how many, the mode; then each picture, a byte wider (its width, its height, its rows)
void gpreshift(unsigned pic, unsigned room)
{
    int w, h, k, r, i;
    gaddr(pic, 2);
    w = g_prog[pic];
    h = g_prog[pic + 1];
    gaddr(pic + 2, (unsigned)w * h * 2);
    gaddr(room, 3 + (unsigned)g_ppb * (2 + 2 * (w + 1) * h));
    char *q = g_prog + room;
    *q++ = 255;
    *q++ = g_ppb;
    *q++ = g_gm;
    for (k = 0; k < g_ppb; k++) {
        int keep = g_gm == 0 ? (k ? 0x55 : 0xFF) : g_gm == 1 ? (0x0F >> k) * 0x11 : 0xFF >> k;
        int up = g_ppb - k;
        char *s = g_prog + pic + 2;
        *q++ = w + 1;
        *q++ = h;
        for (r = 0; r < h; r++) {
            int pm = 255, pd = 0;       // the byte before: holes
            for (i = 0; i <= w; i++) {
                int m = 255, d = 0;
                if (i < w) {
                    m = *s++;
                    d = *s++;
                }
                if (!k) {
                    *q++ = m;
                    *q++ = d;
                } else {
                    *q++ = ((m >> k) & keep) | ((pm << up) & ~keep);
                    *q++ = ((d >> k) & keep) | ((pd << up) & ~keep);
                }
                pm = m;
                pd = d;
            }
        }
    }
}

// ---------------------------------------------------------------- sprites
void gsprites()
{
    int i;
    for (i = 15; i >= 0; i--)
        if (sv_h[i]) {
            gfx_blit(gfx_at(sv_x[i], sv_y[i]), g_prog + sp_buf[i], sv_w[i], sv_h[i]);
            sv_h[i] = 0;
        }
    for (i = 0; i < 16; i++) {
        if (!sp_on[i])
            continue;
        gpic(sp_pic[i], sp_x[i], 1);
        if (!gclip(r_bx, sp_y[i], r_w, r_h))
            continue;
        unsigned need = (unsigned)c_w * c_h;
        if (sp_cap[i] < need) {         // what it covers is kept above the variables
            if (need > POOL - g_mtop)
                continue;               // (no room: not drawn)
            sp_buf[i] = g_mtop;
            sp_cap[i] = need;
            g_mtop += need;
        }
        int at = gfx_at(c_x, c_y), r;
        gfx_save(at, g_prog + sp_buf[i], c_w, c_h);
        sv_x[i] = c_x;
        sv_y[i] = c_y;
        sv_w[i] = c_w;
        sv_h[i] = c_h;
        char *src = g_prog + r_src + (c_sy * r_w + c_sx) * 2;
        if (c_w == r_w)
            gfx_blitm(at, src, c_w, c_h);
        else
            for (r = 0; r < c_h; r++, src += r_w * 2)
                gfx_blitm(gfx_at(c_x, c_y + r), src, c_w, 1);
    }
}

int gcollide(int a, int b)
{
    if (a < 0 || a > 15 || b < 0 || b > 15 || !sp_on[a] || !sp_on[b] || g_gm < 0)
        return 0;
    gpic(sp_pic[a], sp_x[a], 1);
    int ax = r_bx, aw = r_w, ah = r_h;
    gpic(sp_pic[b], sp_x[b], 1);
    return ax < r_bx + r_w && r_bx < ax + aw && sp_y[a] < sp_y[b] + r_h && sp_y[b] < sp_y[a] + ah ? -1 : 0;
}

// ---------------------------------------------------------------- tiles and the map
void gtile(int col, int row, int n, int keep)
{
    unsigned size = (unsigned)g_tw * g_th;
    if (!size || col < 0 || row < 0 || (col + 1) * g_tw > 80 || (row + 1) * g_th > 200)
        return;
    gaddr(g_tiles + n * size, size);
    gfx_blit(gfx_at(col * g_tw, row * g_th), g_prog + g_tiles + n * size, g_tw, g_th);
    if (keep && g_map && col < g_mc && row < g_mr)
        g_prog[g_map + row * g_mc + col] = n;
}

void gdrawmap(unsigned map, int cols, int rows)
{
    gaddr(map, (unsigned)cols * rows);
    g_map = map;
    g_mc = cols;
    g_mr = rows;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++)
            gtile(c, r, g_prog[map + r * cols + c], 0);
    sprites_forget();
}

// scroll across, down: the picture goes left by `across` characters of two bytes and up by `down`
// rows of eight lines; what comes in is the paper. (The CPC's display chip is not asked: the rows
// are moved, which takes a few frames.)
void gscroll(int across, int down)
{
    char *b = (char *)g_tmp;
    int dx = across * 2, pb = g_penb[g_paper & 15], i, r, w = 80 - (dx < 0 ? -dx : dx);
    if (!dx && !down)
        return;
    if (w <= 0 || down > 24 || down < -24) {
        gfx_fill(0, pb, 80, 200);
        sprites_forget();
        return;
    }
    for (i = 0; i < 25; i++) {
        r = down >= 0 ? i : 24 - i;     // (the row that is written was read before, or is not needed)
        int from = r + down;
        if (from < 0 || from > 24) {
            gfx_fill(gfx_at(0, r * 8), pb, 80, 8);
            continue;
        }
        gfx_save(gfx_at(dx > 0 ? dx : 0, from * 8), b, w, 8);
        gfx_blit(gfx_at(dx > 0 ? 0 : -dx, r * 8), b, w, 8);
        if (dx)
            gfx_fill(gfx_at(dx > 0 ? w : 0, r * 8), pb, 80 - w, 8);
    }
    for (i = 0; i < 16; i++)            // what the sprites covered went with the picture
        if (sv_h[i]) {
            sv_x[i] -= dx;
            sv_y[i] -= down * 8;
            if (sv_x[i] < 0 || sv_y[i] < 0 || sv_x[i] + sv_w[i] > 80 || sv_y[i] + sv_h[i] > 200)
                sv_h[i] = 0;
        }
    g_cy -= down;
    if (g_cy < 0)
        g_cy = 0;
    if (g_cy > 24)
        g_cy = 24;
}

// ---------------------------------------------------------------- keys
int gkey(int n)
{
    if (n < 0 || n > 79)
        return 0;
    gfx_keys(g_mx);
    return (g_mx[n >> 3] >> (n & 7)) & 1 ? -1 : 0;
}

int gjoy(int n)                         // joystick 0 or 1: up 1, down 2, left 4, right 8, fire2 16, fire 32
{
    int first = n ? 48 : 72, v = 0, i;
    gfx_keys(g_mx);
    for (i = 0; i < 4; i++)
        if ((g_mx[(first + i) >> 3] >> ((first + i) & 7)) & 1)
            v |= 1 << i;
    if ((g_mx[(first + 4) >> 3] >> ((first + 4) & 7)) & 1)
        v |= 16;
    if ((g_mx[(first + 5) >> 3] >> ((first + 5) & 7)) & 1)
        v |= 32;
    return v;
}

// ---------------------------------------------------------------- sound
// The system plays notes that a program queues (sdk/include/snd.h): eight to a channel. A tune's
// streams are read a little ahead of the time and their notes queued; an effect or a `sound`
// takes its channel, and the tune goes on under it, unheard. Of a stream's bytes the note, the
// rest, the volume, the envelope (as a fade), the noise, the slide (its low byte) and the tempo
// are played; arpeggio, vibrato and the chip's own envelope are read and left out.
enum { VOICES = 6, AHEAD = 12 };
unsigned vo_at[VOICES], vo_start[VOICES];   // where a voice is in its stream (0: silent), the stream
int vo_due[VOICES];                     // the frame its next note starts at
char vo_tempo[VOICES], vo_vol[VOICES], vo_env[VOICES], vo_noise[VOICES], vo_slide[VOICES];
char g_envd[8], g_envs[8];              // envelopes 0-7: decay frames, sustain level
int g_snd;                              // something plays: the streams are looked at
int g_per0[12] = { 1911, 1804, 1703, 1607, 1517, 1432, 1351, 1276, 1204, 1136, 1073, 1012 };

void vstart(int v, unsigned at)
{
    vo_at[v] = vo_start[v] = at;
    vo_tempo[v] = 6;
    vo_vol[v] = 12;
    vo_env[v] = vo_noise[v] = vo_slide[v] = 0;
    vo_due[v] = now();
    if (at)
        g_snd = 1;
}

// the next note of a voice into note[6]: its length in frames, 0 at the stream's end
int vnote(int v, char *note)
{
    int guard = 0;
    for (;;) {
        if (vo_at[v] >= POOL - 6 || ++guard > 16) {
            vo_at[v] = 0;
            return 0;
        }
        char *p = g_prog + vo_at[v];
        int c = *p;
        if (c <= 96) {
            int len = p[1] * vo_tempo[v], per = 0, fade = 0, e = vo_env[v];
            vo_at[v] += 2;
            if (!len)
                continue;
            if (c)
                per = g_per0[(c - 1) % 12] >> ((c - 1) / 12);
            if (e && g_envs[e] < 15) {  // an envelope that falls: a step quieter every so many frames
                fade = g_envd[e] / (15 - g_envs[e]);
                if (fade < 1)
                    fade = 1;
                if (fade > 15)
                    fade = 15;
            }
            note[0] = vo_noise[v] & 128 ? 0 : per;
            note[1] = vo_noise[v] & 128 ? 0 : per >> 8;
            note[2] = vo_noise[v] & 31;
            note[3] = (c ? vo_vol[v] : 0) | fade << 4;
            note[5] = vo_slide[v];
            return len;
        }
        if (c == 0xFF) {
            vo_at[v] = 0;
            return 0;
        }
        if (c == 0xFE)
            vo_at[v] = vo_start[v];
        else if (c >= 0x80 && c <= 0x8F) {
            vo_vol[v] = c & 15;
            vo_at[v]++;
        } else if (c >= 0x90 && c <= 0x97) {
            vo_env[v] = c & 7;
            vo_at[v]++;
        } else if (c == 0xA0) {
            vo_noise[v] = p[1];
            vo_at[v] += 2;
        } else if (c == 0xA2) {
            vo_slide[v] = p[1];
            vo_at[v] += 3;
        } else if (c == 0xA3) {
            vo_tempo[v] = p[1] ? p[1] : 1;
            vo_at[v] += 2;
        } else if (c == 0xA4 || c == 0xA5)
            vo_at[v] += 2;
        else if (c == 0xA6)
            vo_at[v] += 4;
        else if (c == 0xA7) {
            g_envd[p[1] & 7] = p[3];
            g_envs[p[1] & 7] = p[4] & 15;
            vo_at[v] += 6;
        } else {
            vo_at[v] = 0;
            return 0;
        }
    }
}

void snd_poll()                         // queue what is due soon
{
    char note[6];
    int t = now(), v, any = 0, len, n;
    for (v = VOICES - 1; v >= 0; v--) { // (the effects first: they say which channels the tune keeps off)
        int ch = v % 3, fx = v >= 3;
        while (vo_at[v] && vo_due[v] - t < AHEAD) {
            unsigned was = vo_at[v];
            len = vnote(v, note);
            if (!len)
                break;
            // a tune's note under an effect, or one whose time has gone, is not played
            if (!fx && (vo_at[v + 3] || vo_due[v + 3] - t > 0 || vo_due[v] + len - t <= 0)) {
                vo_due[v] += len;
                continue;
            }
            for (n = len; n > 0; n -= 255) {
                note[4] = n > 255 ? 255 : n;
                if (snd_play(ch, note, 1) < 1) {    // (the queue is full: again later)
                    if (n == len)
                        vo_at[v] = was;
                    n = -1;
                    break;
                }
            }
            if (n == -1 && vo_at[v] == was)
                break;
            vo_due[v] += len;
        }
        if (vo_at[v])
            any = 1;
    }
    g_snd = any;
}

void gsound(int ch, int period, int vol, int frames)    // sound channel, period, volume [, frames]
{
    char note[6];
    if (ch < 1 || ch > 3)
        return;
    ch--;
    vo_at[ch + 3] = 0;
    snd_stop(1 << ch);
    vo_due[ch + 3] = now();
    if (!period || !vol)
        return;
    if (frames < 1 || frames > 255)
        frames = 255;
    note[0] = period;
    note[1] = period >> 8;
    note[2] = 0;
    note[3] = vol & 15;
    note[4] = frames;
    note[5] = 0;
    snd_play(ch, note, 1);
    vo_due[ch + 3] += frames;           // (the tune keeps off the channel meanwhile)
}

void gsfx(int ch, unsigned at)
{
    if (ch < 1 || ch > 3)
        return;
    ch--;
    snd_stop(1 << ch);
    vstart(ch + 3, at);
    snd_poll();
}

void gmusic(unsigned tune)
{
    int v, t;
    char rest[6];
    do {                                // (a rest of eight frames for each voice, all three within a tick: they
        snd_stop(7);                    // begin together. The second's is one longer: when the notes of all
        t = now();                      // three end at once the system is silent a frame too soon)
        for (v = 0; tune && v < 3; v++) {
            memset(rest, 0, 6);
            rest[4] = v == 1 ? 9 : 8;
            snd_play(v, rest, 1);
        }
    } while (now() != t);
    for (v = 0; v < 3; v++) {
        unsigned a = 0;
        if (tune) {
            gaddr(tune, 6);
            a = getw(g_prog + tune + v * 2);
        }
        vstart(v, a);
        vo_due[v] = t + (v == 1 ? 10 : 9);
    }
    if (tune)
        snd_poll();
}

// ---------------------------------------------------------------- the statements
// (their arguments are in g_a, n of them: read by args(), beside the expressions)
void gstmt(int c, int n)
{
    int *a = g_a;
    if (c == K_SOUND) {
        gsound(a[0], a[1], a[2], n > 3 ? a[3] : 0);
        return;
    }
    if (c == K_ENV) {
        g_envd[a[0] & 7] = a[2];
        g_envs[a[0] & 7] = a[3] & 15;
        return;
    }
    if (c == K_SFX) {
        gsfx(a[0], a[1]);
        return;
    }
    if (c == K_MUSIC) {
        gmusic(a[0]);
        return;
    }
    if (c == K_INK || c == K_BORDER) {
        int pen = c == K_INK ? a[0] & 15 : 16, col = c == K_INK ? a[1] : a[0];
        if (col >= 0 && col <= 26)
            g_ink[pen] = col;
        if (g_gm >= 0)
            gfx_inks(g_ink);
        return;
    }
    if (c == K_TILESET) {
        g_tiles = a[0];
        g_tw = a[1];
        g_th = a[2];
        return;
    }
    if (c == K_SPRITE || c == K_SPRITEOFF) {
        if (a[0] < 0 || a[0] > 15)
            return;
        sp_on[a[0]] = c == K_SPRITE;
        if (c == K_SPRITE) {
            sp_pic[a[0]] = a[1];
            sp_x[a[0]] = a[2];
            sp_y[a[0]] = a[3];
        }
        return;
    }
    if (c == K_FLIP || !gready())       // (one screen: what is drawn shows at once)
        return;
    switch (c) {
    case K_PLOT:
        gplot(a[0], a[1], a[2]);
        break;
    case K_LINE:
        gline(a[0], a[1], a[2], a[3], a[4]);
        break;
    case K_FILL:
        gfill(a[0], a[1], a[2], a[3], a[4]);
        break;
    case K_BLIT:
    case K_BLITX:
    case K_BLITM:
        gblit(a[0], a[1], a[2], c - K_BLIT);
        break;
    case K_SPRITES:
        gsprites();
        break;
    case K_TILE:
        gtile(a[0], a[1], a[2], 1);
        break;
    case K_DRAWMAP:
        gdrawmap(a[0], a[1], a[2]);
        break;
    case K_SCROLL:
        gscroll(a[0], a[1]);
        break;
    case K_PRESHIFT:
        gpreshift(a[0], a[1]);
        break;
    }
}

int gfunc(int c, int a, int b)          // key, joy, collide, mapget, point
{
    if (c == F_KEY)
        return gkey(a);
    if (c == F_JOY)
        return gjoy(a);
    if (c == F_COLLIDE)
        return gcollide(a, b);
    if (c == F_POINT)
        return gpoint(a, b);
    if (!g_map || a < 0 || b < 0 || a >= g_mc || b >= g_mr)
        return 0;
    return g_prog[g_map + b * g_mc + a];
}
