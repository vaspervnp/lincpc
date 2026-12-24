// chart.h - the charts of Spreadsheet (calc.cpp; plan item 207)
//
// A chart is a picture over the sheet's cells (pix.h): it has its place on the sheet, goes with it when
// that scrolls, and is drawn again when a cell it shows is another. A click on it chooses it: then the
// top line has its cells, the button held moves it (its corner: another size), DEL takes it away. Four
// kinds: columns, bars, lines and a pie. NCH at most; the desktop keeps four pictures of programs.
//
// What its cells mean is seen as other spreadsheets do: text in the first row is the names of the
// series, text in the first column those of the points; the points go along the longer side.
//
// The colours: the desktop's pens in Mode 1, with two patterns; four more in Mode 0; patterns in Mode 2.
// Text is the desktop's font (tools/mkfont4.py), a column a letter in every mode.
#define PX_TILES 10
#include "pix.h"
#include "chartfont.h"

enum { NCH = 3, CH_COLS = 1, CH_BARS, CH_LINE, CH_PIE, WMIN = 14, WMAX = 64, HMIN = 5, HMAX = 18, SLICES = 12 };
enum { SER = 6, T_PAPER = 6, T_INK, T_GRID, T_TEXT };      // the tiles: six for the series, then these

struct Chart {
    char kind;                          // 0: none here
    char r0, c0, r1, c1;                // its cells
    char x, y, w, h;                    // columns from the sheet's left side (letters, not cells), the row; its size
    char ctl;                           // its control
    char have;                          // 1 it has a picture, 2 there is no memory for one, 0 it has to be made
    char st[4];                         // the store (px_st)
    int sum;                            // of what it was drawn from, 0: not drawn
    char v[6];                          // how it shows (canvas_view)
};
Chart g_c[NCH];                         // (g_ch: the one chosen; g_look: a cell changed: calc.cpp)
int g_hd, g_lb, g_tr, g_ns, g_np;       // of the chart that is drawn: names in the first row, in the first column;
Chart *g_cc;                            // the series are rows; how many, of how many points; the chart
int g_tm = -1;                          // the mode the tiles are for
float g_cv, g_clo, g_csc, g_step;       // a cell's number; the axis' first one, pixels to 1, its steps
int g_nt;                               // so many of them
const char ch_inks[12] = {9, 6, 4, 20, 15, 26, 3, 18, 2, 8, 24, 13};

#ifdef __LINCPC__
#pragma everypart ch_take ch_tile
#endif

// ---- its letters -----------------------------------------------------------------------------------
void ch_take(const char *from, int at, char *to)        // (the font stays in this part's bank)
{
    memcpy(to, from + at, 4);
}

void ch_tile(int t, int fg, int bg, const char *pat)
{
    char p[8];
    memcpy(p, pat, 8);
    pix_mix(t, fg, bg, p);
}

int ch_glyph(int c)                     // of a cell's character (Greek: 0x80 and the low bits of U+0380 + it)
{
    if (c < 127)
        return c < 32 ? 0 : c - 32;
    c &= 127;
    return c >= 0x11 && c <= 0x29 ? c + 78 : c >= 0x31 && c <= 0x49 ? c + 71 : c >= 0x2C && c <= 0x2F ? c + 101
           : c >= 0x4C ? c + 73 : '?' - 32;
}

void ch_text(int col, int y, const char *s, int n)      // n letters of s at most, on paper
{
    int from = col, m0 = px_mode == 0;
    char b[4], *t = px_tile[T_TEXT];
    if (y < 1)
        y = 1;
    while (n-- > 0 && *s) {
        ch_take(CH_FONT, ch_glyph(*s++ & 255) * 4, b);
        char *to = t + ((m0 ? col + col : col) & 3);
        for (int r = 0; r < 8; r++) {
            int v = b[r >> 1] - 48;
            v = r & 1 ? v & 7 : v >> 3;
            char *q = to + ((y + r & 7) << 2);
            if (m0) {
                *q = (v & 6) << 5;
                q[1] = v << 7;
            } else if (px_mode == 1)
                *q = v << 5;
            else
                *q = (v & 4 ? 0xC0 : 0) | (v & 2 ? 0x30 : 0) | (v & 1 ? 0x0C : 0);
        }
        col++;
        if (!((m0 ? col + col : col) & 3) || !n || !*s) {
            pix_rect(from << px_cs, y, (col << px_cs) - 1, y + 7, T_TEXT);
            from = col;
        }
    }
}

// ---- its cells ----------------------------------------------------------------------------------------
int ch_cell(int r, int c)               // 0 empty, 1 text, 2 a number (g_cv), 3 an error
{
    int i = cell(r, c);
    if (i < 0)
        return 0;
    if ((g_st[i] & 3) == K_TEXT)
        return 1;
    if (g_st[i] >> 4)
        return 3;
    g_cv = g_val[i];
    return 2;
}

void ch_see(Chart *c)                   // which of its cells are names: g_hd to g_np
{
    int rows = c->r1 - c->r0 + 1, cols = c->c1 - c->c0 + 1;
    g_cc = c;
    g_hd = g_lb = 0;
    if (rows > 1)
        for (int k = c->c0 + (cols > 1); k <= c->c1; k++)
            if (ch_cell(c->r0, k) == 1)
                g_hd = 1;
    if (cols > 1) {
        for (int k = c->r0 + g_hd; k <= c->r1; k++)
            if (ch_cell(k, c->c0) == 1)
                g_lb = 1;
        if (g_hd && !ch_cell(c->r0, c->c0))     // (years, say: the corner over them is empty)
            g_lb = 1;
    }
    rows -= g_hd;
    cols -= g_lb;
    g_tr = cols > rows;
    g_ns = g_tr ? rows : cols;
    g_np = g_tr ? cols : rows;
    if (g_ns > SER)
        g_ns = SER;
}

int ch_at(int s, int i)                 // point i of series s, as ch_cell
{
    int r = g_cc->r0 + g_hd, c = g_cc->c0 + g_lb;
    return g_tr ? ch_cell(r + s, c + i) : ch_cell(r + i, c + s);
}

int ch_name(int s, int i, char *t, int w)       // of point i, or with -1 of series s: its length, w at most
{
    int n = i < 0 ? s : i, down = (i < 0) == g_tr, k = -1;
    if (down ? g_lb : g_hd)
        k = down ? cell(g_cc->r0 + g_hd + n, g_cc->c0) : cell(g_cc->r0, g_cc->c0 + g_lb + n);
    else if (i >= 0 || g_ns > 1)
        digits(n + 1, u_buf);
    else
        u_buf[0] = 0;
    if (k >= 0)
        shown(k, u_buf, w);
    else if (down ? g_lb : g_hd)
        u_buf[0] = 0;
    u_buf[w] = 0;
    strcpy(t, u_buf);
    return strlen(t);
}

int ch_sum(Chart *c)                    // of all it is drawn from
{
    unsigned h = c->kind + c->r0 * 7 + c->c0 * 31 + c->r1 * 127 + c->c1 * 1031;
    for (int i = 0; i < g_nc; i++) {
        int r = g_key[i] >> 5, k = g_key[i] & 31;
        if (r < c->r0 || r > c->r1 || k < c->c0 || k > c->c1)
            continue;
        h = (h << 5) - h + g_key[i];
        const char *p = (const char *)&g_val[i];
        int n = 4;
        if ((g_st[i] & 3) == K_TEXT) {
            p = input(i);
            n = strlen(p);
        } else
            h += g_st[i] >> 4;
        for (; n > 0; n--)
            h = (h << 5) - h + *p++;
    }
    return h | 1;
}

// ---- drawing --------------------------------------------------------------------------------------------
void ch_tiles()                         // for px_mode
{
    int m = g_tm = px_mode;
    pix_ink(T_PAPER, 0);
    pix_ink(T_INK, 1);
    pix_mix(T_GRID, 1, 0, px_quarter);
    if (m == 2) {
        pix_mix(0, 1, 0, px_half);
        pix_ink(1, 1);
        pix_mix(2, 1, 0, px_quarter);
        ch_tile(3, 1, 0, "\xFF\0\0\0\xFF\0\0\0");
        ch_tile(4, 1, 0, "\x11\x22\x44\x88\x11\x22\x44\x88");
        ch_tile(5, 1, 0, "\xCC\xCC\xCC\xCC\xCC\xCC\xCC\xCC");
        return;
    }
    pix_ink(0, 2);
    pix_ink(1, 3);
    if (m == 0)
        for (int k = 2; k < SER; k++)
            pix_ink(k, k + 2);
    else {
        pix_ink(2, 1);
        pix_mix(3, 2, 0, px_half);
        pix_mix(4, 3, 0, px_half);
        pix_mix(5, 1, 0, px_half);
    }
}

void ch_box(int x0, int y0, int x1, int y1, int t)      // a column, a square: with an outline where there is room
{
    if (x1 - x0 > 2 && y1 - y0 > 2) {
        pix_rect(x0, y0, x1, y1, T_INK);
        pix_rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, t);
    } else
        pix_rect(x0, y0, x1, y1, t);
}

void ch_mark(int on)                    // the chart's frame: is it the one chosen?
{
    pix_frame(1, 1, px_w - 2, px_h - 2, on ? T_INK : T_PAPER);
    pix_rect(px_w - (1 << px_cs), px_h - 7, px_w - 2, px_h - 2, on ? T_INK : T_PAPER);
}

int ch_names()                          // the series' names along the top: the line where the rest begins
{
    char t[WMAX + 1];
    int w = g_cc->w;
    if (g_ns == 1) {
        int n = ch_name(0, -1, t, w - 4);
        ch_text((w - n) >> 1, 2, t, n);
        return n ? 11 : 5;
    }
    int each = (w - 2) / g_ns;
    for (int s = 0; s < g_ns; s++) {
        int col = 1 + s * each, x = col << px_cs;
        ch_box(x, 3, x + (1 << px_cs) - (px_mode == 2 ? 2 : 1), 7, s);
        ch_name(s, -1, t, each > 4 ? each - 3 : each - 1);
        ch_text(each > 4 ? col + 2 : col + 1, 2, t, each);
    }
    return 11;
}

int ch_px(float v)                      // a number's place along the axis
{
    return (int)((v - g_clo) * g_csc + 0.5);
}

void ch_line(int x0, int y0, int x1, int y1, int t)     // two lines thick, x0 < x1
{
    int d = y1 - y0, y = y0, from = x0, n = x1 - x0;
    long at = 128, by = n > 0 ? ((long)d << 8) / n : 0;
    for (int x = x0; x <= x1; x++) {
        int to = y0 + (int)(at >> 8);
        at += by;
        if (to != y) {
            if (x > from)
                pix_rect(from, y, x - 1, y + 1, t);
            if (to > y + 2)
                pix_rect(x, y + 1, x, to, t);
            else if (to < y - 2)
                pix_rect(x, to, x, y, t);
            from = x;
            y = to;
        }
    }
    pix_rect(from, y, x1, y + 1, t);
}

int g_x0, g_y0, g_x1, g_y1, g_over;     // where it is drawn; the room along the points

int ch_part(int of, int k, int n)       // of * k / n
{
    return (int)((long)of * k / n);
}

int ch_mid(int i)                       // the middle of point i's room
{
    return ch_part(g_over, i + i + 1, g_np) >> 1;
}

int ch_axis(int bars)                   // the numbers of the axis: how many columns they take. g_clo, g_nt, g_step
{
    float hi = 0, lo = 0, step = 1;
    int n = 0, k;
    char t[16];
    for (int s = 0; s < g_ns; s++)
        for (int i = 0; i < g_np; i++)
            if (ch_at(s, i) == 2) {
                if (g_cv > hi)
                    hi = g_cv;
                if (g_cv < lo)
                    lo = g_cv;
            }
    if (hi == lo)
        hi = 1;
    // steps of 1, 2 or 5 and noughts, three to six of them
    float raw = (hi - lo) / 4;
    while (raw >= step * 10)
        step = step * 10;
    while (raw < step)
        step = step / 10;
    raw = raw / step;
    g_step = step = step * (raw < 1.3 ? 1 : raw < 2.6 ? 2 : raw < 6 ? 5 : 10);
    raw = step * 0.999;
    g_nt = (int)((hi + raw) / step);
    k = (int)((raw - lo) / step);
    g_nt += k;
    g_clo = -k * step;
    for (k = bars ? g_nt + 1 : 0; k <= g_nt; k++) {
        fmt(g_clo + k * step, t, 7);
        if ((int)strlen(t) > n)
            n = strlen(t);
    }
    return n;
}

void ch_grid(int bars, int lw)          // the axis' lines and its numbers
{
    char t[16];
    int last = 0, span = bars ? g_x1 - g_x0 : g_y1 - g_y0, skip = !bars && span / g_nt < 8;
    for (int k = 0; k <= g_nt; k++) {
        int at = ch_part(span, k, g_nt);
        fmt(g_clo + k * g_step, t, 7);
        int n = strlen(t);
        if (bars) {
            int x = g_x0 + at & ~1, col = (x >> px_cs) - (n >> 1);
            pix_rect(x, g_y0, x, g_y1, T_GRID);
            if (col + n > g_cc->w - 1)
                col = g_cc->w - 1 - n;
            if (col > last) {
                ch_text(col, px_h - 10, t, n);
                last = col + n;
            }
        } else {
            at = g_y1 - at;
            pix_rect(g_x0, at, g_x1, at, T_GRID);
            if (!skip || !(k & 1))
                ch_text(1 + lw - n, at - 3, t, n);
        }
    }
}

void ch_points(int bars, int lw)        // the points' names: all of them, or as many as there is room for
{
    char t[16];
    int n, longest = 0, by = 1, down = 0, each;
    if (bars) {
        for (int i = 0; i < g_np; i++) {
            int y = g_y0 + ch_mid(i) - 3;
            if (y < down)
                continue;
            n = ch_name(0, i, t, lw);
            ch_text(1 + lw - n, y, t, n);
            down = y + 7;
        }
        return;
    }
    for (int i = 0; i < g_np; i++)
        if ((n = ch_name(0, i, t, 12)) > longest)
            longest = n;
    while ((each = ch_part(g_over, by, g_np) >> px_cs) <= longest && each < 5 && by < g_np)
        by++;
    if (each > 13)
        each = 13;
    for (int i = 0; i < g_np; i += by) {
        n = ch_name(0, i, t, each > 1 ? each - 1 : 1);
        int col = ((g_x0 + ch_mid(i) >> px_cs - 1) + 1 >> 1) - (n >> 1);
        if (col + n > g_cc->w - 1)
            col = g_cc->w - 1 - n;
        ch_text(col, px_h - 10, t, n);
    }
}

void ch_lines()
{
    int dots = g_over / g_np >= 8;
    for (int s = 0; s < g_ns; s++) {
        int px = -1, py = 0;
        for (int i = 0; i < g_np; i++) {
            if (ch_at(s, i) != 2) {
                px = -1;
                continue;
            }
            int x = g_x0 + ch_mid(i), y = g_y1 - ch_px(g_cv);
            if (px >= 0)
                ch_line(px, py, x, y, s);
            if (dots)
                pix_rect(x - 1, y - 1, x + 1, y + 2, s);
            px = x;
            py = y;
        }
    }
}

void ch_columns(int bars, int zero)
{
    for (int i = 0; i < g_np; i++) {
        int a = ch_part(g_over, i, g_np), all = ch_part(g_over, i + 1, g_np) - a, one = (all - (all >> 2)) / g_ns;
        if (one < 1)
            one = 1;
        a += all - one * g_ns >> 1;
        for (int s = 0; s < g_ns; s++, a += one) {
            if (ch_at(s, i) != 2)
                continue;
            int p = ch_px(g_cv), z = zero;
            if (p < z) {
                z = p;
                p = zero;
            }
            if (p == z)
                continue;
            if (bars)
                ch_box(g_x0 + z, g_y0 + a, g_x0 + p, g_y0 + a + one - 1, s);
            else
                ch_box(g_x0 + a, g_y1 - p, g_x0 + a + one - 1, g_y1 - z, s);
        }
    }
}

void ch_plot()                          // columns, bars, lines
{
    int bars = g_cc->kind == CH_BARS, lw = ch_axis(bars);
    char t[16];
    if (bars)
        for (int i = 0; i < g_np; i++) {
            int n = ch_name(0, i, t, 9);
            if (n > lw)
                lw = n;
        }
    g_y0 = ch_names();
    g_y1 = px_h - 12;
    g_x0 = (1 + lw << px_cs) + 2;
    g_x1 = px_w - (1 << px_cs) - 1;
    int w = g_x1 - g_x0, h = g_y1 - g_y0;
    if (w < 8 || h < 8)
        return;
    g_over = bars ? h : w;
    g_csc = (bars ? w : h) / (g_nt * g_step);
    int zero = ch_px(0);
    ch_grid(bars, lw);
    ch_points(bars, lw);
    if (g_cc->kind == CH_LINE)
        ch_lines();
    else
        ch_columns(bars, zero);
    if (bars) {                         // the axes, over what stands on them
        pix_rect(g_x0 + zero, g_y0, g_x0 + zero, g_y1, T_INK);
        pix_rect(g_x0, g_y1 + 1, g_x1, g_y1 + 1, T_INK);
    } else {
        pix_rect(g_x0 - 1, g_y0, g_x0 - 1, g_y1, T_INK);
        pix_rect(g_x0 - 1, g_y1 - zero, g_x1, g_y1 - zero, T_INK);
    }
}

float ch_tan(float f)                   // of f of a turn, -1/4 to 1/4
{
    float a = f < 0 ? -f : f, x = (a > 0.125 ? 0.25 - a : a) * 6.2831853, q = x * x;
    x = x * (1 + q * (0.333333 + q * (0.133333 + q * (0.053968 + q * 0.021869))));
    if (a > 0.125)
        x = x < 0.0001 ? 10000 : 1 / x;
    return f < 0 ? -x : x;
}

// A pie, a line of pixels at a time: a radius from the middle crosses the line dy away from it at dy * tan(its
// angle), so a line has its slices between those places, from the left: over the middle the angles go up from
// 3/4 of a turn (round the top, where the first slice begins), under it down from there.
float g_wide;                           // so many pixels across are as long as one down
float *g_b;                             // where the slices begin, in turns

long ch_step(float f)                   // so far a radius goes across for a line down, in 65536ths of a pixel
{
    f = ch_tan(f) * g_wide;
    return (long)((f > 250 ? 250 : f < -250 ? -250 : f) * 65536);
}

int ch_half(int low, int np, long *to, char *next)      // where the radii cross, and whose slice comes after each
{
    long *first = to;
    int k = np - 1;
    while (k > 0 && g_b[k] > (low ? 0.7499 : 0.7501))
        k--;
    *next++ = k;
    if (low)
        for (; k > 0 && g_b[k] > 0.2501; k--) {
            *to++ = -ch_step(g_b[k] - 0.5);
            *next++ = k - 1;
        }
    else {
        while (++k < np) {
            *to++ = ch_step(g_b[k] - 1);
            *next++ = k;
        }
        *to++ = 0;
        *next++ = 0;
        for (k = 1; k < np && g_b[k] < 0.2499; k++) {
            *to++ = ch_step(g_b[k]);
            *next++ = k;
        }
    }
    *to = 250L << 16;                   // (the last slice goes to the edge)
    return to - first;
}

void ch_disc(int cx, int cy, int r, int np)
{
    long step[SLICES + 2], at[SLICES + 2];
    char next[SLICES + 3];
    for (int low = 0; low < 2; low++) {
        int half = r + r, last = ch_half(low, np, step, next), k;     // (half: twice the half of a line's length)
        for (k = 0; k <= last; k++)
            at[k] = step[k] >> 1;       // (the first line's middle is half a line away)
        for (int y = 0; y < r; y++) {
            int in = 4 * (r * r - y * y - y) - 1;
            while (half * half > in)
                half--;
            int hw = px_mode == 2 ? half : px_mode ? half >> 1 : half >> 2, x = -hw, line = low ? cy + y : cy - 1 - y;
            for (k = 0; k <= last; k++) {
                int to = ((int *)&at[k])[1];    // (its whole pixels)
                if (to > hw)
                    to = hw + 1;
                if (to > x) {
                    pix_rect(cx + x, line, cx + to - 1, line, next[k] % SER);
                    x = to;
                }
                at[k] += step[k];
            }
        }
    }
}

void ch_pie()
{
    float b[SLICES + 1], all = 0;
    char t[WMAX + 1];
    int np = g_np > SLICES ? SLICES : g_np, k, y = 0;
    g_b = b;
    g_wide = px_mode == 0 ? 0.5 : px_mode;
    g_ns = 1;
    y = ch_names();
    for (k = 0; k < np; k++) {
        b[k] = all;
        if (ch_at(0, k) == 2 && g_cv > 0)
            all = all + g_cv;
    }
    b[np] = all;
    if (all == 0) {
        ch_text(2, y + 2, "No numbers to show", g_cc->w - 3);
        return;
    }
    for (k = 0; k <= np; k++)
        b[k] = b[k] / all;
    int r = px_h - y - 4 >> 1, half = (int)(r * g_wide), room = px_w * 3 / 10;
    if (half > room) {
        half = room;
        r = (int)(half / g_wide);
    }
    ch_disc((2 << px_cs) + half, y + (px_h - y - 3 >> 1), r, np);
    // whose slice is whose, and how much of it all
    int col = ((2 << px_cs) + half + half >> px_cs) + 2, w = g_cc->w - 1 - col;
    for (k = 0; k < np && y + 10 < px_h && w > 3; k++, y += 8) {
        int x = col << px_cs;
        ch_box(x, y + 1, x + (1 << px_cs) - (px_mode == 2 ? 2 : 1), y + 5, k % SER);
        digits((long)((b[k + 1] - b[k]) * 100 + 0.5), t);
        strcat(t, "%");
        int n = strlen(t);
        if (w > 7 + n)
            ch_text(g_cc->w - 1 - n, y, t, n);
        else
            n = -1;
        ch_text(col + 2, y, t, ch_name(0, k, t, w - n - 3));
    }
}

void ch_use(Chart *c)                   // pix.h draws in this one
{
    px_ctl = c->ctl;
    memcpy(px_st, c->st, 4);
    px_w = c->w << px_cs;
    px_h = c->h * 7;
}

void ch_draw(Chart *c)
{
    ch_use(c);
    ch_see(c);
    pix_rect(0, 0, px_w - 1, px_h - 1, T_PAPER);
    pix_frame(0, 0, px_w - 1, px_h - 1, T_INK);
    if (g_np > 0 && g_ns > 0)
        if (c->kind == CH_PIE)
            ch_pie();
        else
            ch_plot();
    if (g_ch >= 0 && c == &g_c[g_ch])
        ch_mark(1);
    if (c->v[5] != 255)                 // (one that has no place yet shows when it is put there)
        pix_show();
    px_x0 = 32767;
    px_x1 = -1;
    px_y0 = px_h;
    px_y1 = -1;
}

// ---- its place ------------------------------------------------------------------------------------------
void ch_place(Chart *c)                 // what of it lies on the cells that are seen: told to the desktop
{
    char v[6];
    int x = c->x - g_left * CW, y = c->y - g_top, from = 0, line = 0, w = c->w, h = c->h;
    if (x < 0) {
        from = -x;
        w += x;
        x = 0;
    }
    if (y < 0) {
        line = -y;
        h += y;
        y = 0;
    }
    if (x + w > g_vcol * CW)
        w = g_vcol * CW - x;
    if (y + h > g_vrow)
        h = g_vrow - y;
    if (w <= 0 || h <= 0)
        x = y = from = line = w = h = 0;
    v[0] = 1 + HW + x;
    v[1] = 14 + (y + 2) * 7;
    v[2] = px_mode == 0 ? from + from : from;
    v[3] = line * 7;
    v[4] = w ? w : 1;
    v[5] = h * 7;
    if (!memcmp(v, c->v, 6))
        return;
    memcpy(c->v, v, 6);
    canvas_view(g_win, c->ctl, v[0], v[1], v[2], v[3], v[4], v[5]);
}

void ch_all()                           // the charts as the sheet is now: called after show()
{
    for (int k = 0; k < NCH; k++) {
        Chart *c = &g_c[k];
        if (!c->kind)
            continue;
        if (!c->have) {
            px_ctl = c->ctl;
            c->have = pix_open(g_win, g_mode, c->w, c->h * 7, ch_inks) < 0 ? 2 : 1;
            c->ctl = px_ctl;
            memcpy(c->st, px_st, 4);
            c->v[5] = 255;              // (it has to be put in its place)
            c->sum = 0;
            if (g_tm != px_mode)
                ch_tiles();
            if (c->have == 2)
                status("No memory for the chart's picture");
        }
        if (c->have == 1 && (g_look || !c->sum)) {
            int s = ch_sum(c);
            if (s != c->sum) {
                c->sum = s;
                ch_draw(c);
            }
        }
        ch_place(c);
    }
    g_look = 0;
}

void ch_pick(int k)                     // chart k is the one chosen, -1: none is
{
    if (k == g_ch)
        return;
    int old = g_ch;
    g_ch = k;
    if (old >= 0 && g_c[old].kind && g_c[old].have == 1) {
        ch_use(&g_c[old]);
        ch_mark(0);
        pix_show();
    }
    if (k >= 0 && g_c[k].have == 1) {
        ch_use(&g_c[k]);
        ch_mark(1);
        pix_show();
    }
}

void ch_drop(int k)                     // chart k is no more (its control waits for another)
{
    Chart *c = &g_c[k];
    if (g_ch == k)
        g_ch = -1;
    if (!c->kind)
        return;
    c->kind = 0;
    if (c->have) {
        px_ctl = c->ctl;
        pix_open(g_win, g_mode, 0, 0, ch_inks);
    }
    c->have = 0;
}

void ch_range(char *s)                  // the cells of the one chosen: A1:C6
{
    Chart *c = &g_c[g_ch];
    cell_name(c->r0, c->c0, s);
    strcat(s, ":");
    cell_name(c->r1, c->c1, s + strlen(s));
}

int ch_cells(Chart *c, const char *s)   // its cells from such text: 0, or -1
{
    int r0, c0, r1, c1;
    g_p = s;
    if (!ref(&r0, &c0))
        return -1;
    r1 = r0;
    c1 = c0;
    if (*g_p == ':') {
        g_p++;
        if (!ref(&r1, &c1))
            return -1;
    }
    if (*g_p && *g_p != '\t' || r0 >= NROW || r1 >= NROW || c0 >= NCOL || c1 >= NCOL)
        return -1;
    c->r0 = r0 < r1 ? r0 : r1;
    c->r1 = r0 < r1 ? r1 : r0;
    c->c0 = c0 < c1 ? c0 : c1;
    c->c1 = c0 < c1 ? c1 : c0;
    return 0;
}

int ch_retype(const char *s)            // other cells for the one chosen
{
    if (ch_cells(&g_c[g_ch], s) < 0) {
        status("Cells look like A1:C6");
        return -1;
    }
    g_changed = 1;
    return 0;
}

void ch_size(Chart *c, int w, int h)    // within what there may be
{
    c->w = w < WMIN ? WMIN : w > WMAX ? WMAX : w;
    c->h = h < HMIN ? HMIN : h > HMAX ? HMAX : h;
}

void ch_move(int x, int y)              // the one chosen, there: on the sheet
{
    Chart *c = &g_c[g_ch];
    if (x > NCOL * CW - c->w)
        x = NCOL * CW - c->w;
    if (y > NROW - c->h)
        y = NROW - c->h;
    c->x = x < 0 ? 0 : x;
    c->y = y < 0 ? 0 : y;
    g_changed = 1;
}

int ch_hit(int x, int y)                // the chart there, the one that lies over the others: -1 none
{
    int k = -1;
    for (int i = 0; i < NCH; i++) {
        Chart *c = &g_c[i];
        if (c->kind && x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h && (k < 0 || c->ctl > g_c[k].ctl))
            k = i;
    }
    return k;
}

void ch_block(Chart *c)                 // the cells chosen; one alone: all that hang together with it
{
    int r0 = g_row, r1 = g_r2, c0 = g_col, c1 = g_c2, more = r0 == r1 && c0 == c1;
    if (r0 > r1) {
        r0 = r1;
        r1 = g_row;
    }
    if (c0 > c1) {
        c0 = c1;
        c1 = g_col;
    }
    while (more) {
        more = 0;
        for (int i = 0; i < g_nc; i++) {
            int r = g_key[i] >> 5, k = g_key[i] & 31;
            if (r < r0 - 1 || r > r1 + 1 || k < c0 - 1 || k > c1 + 1)
                continue;
            if (r < r0) { r0 = r; more = 1; }
            if (r > r1) { r1 = r; more = 1; }
            if (k < c0) { c0 = k; more = 1; }
            if (k > c1) { c1 = k; more = 1; }
        }
    }
    c->r0 = r0;
    c->r1 = r1;
    c->c0 = c0;
    c->c1 = c1;
}

void ch_menu(int kind)                  // a new one, or the one chosen of another kind; past CH_PIE: away with it
{
    int k = g_ch;
    if (kind > CH_PIE) {
        if (k >= 0) {
            ch_drop(k);
            g_changed = 1;
            status("");
        } else
            status("Click on the chart first");
        return;
    }
    if (k < 0) {
        for (k = 0; k < NCH && g_c[k].kind; k++)
            ;
        if (k == NCH) {
            status("Three charts at most");
            return;
        }
        Chart *c = &g_c[k];
        ch_block(c);
        ch_size(c, g_vcol * CW < 40 ? 27 : 36, 11);
        // beside its cells, or where there is room on what is seen
        int x = (c->c1 + 1) * CW + 1, y = c->r0, edge = (g_left + g_vcol) * CW;
        if (x + c->w > edge) {
            x = edge - c->w;
            y = c->r1 + 1;
            int h = g_top + g_vrow - y;
            if (h > 7 && h < 11)
                c->h = h;
        }
        if (y + c->h > g_top + g_vrow)
            y = g_top + g_vrow - c->h;
        c->kind = kind;
        c->have = 0;
        ch_pick(-1);
        g_ch = k;
        ch_move(x, y);
        status("Drag it, or its corner; DEL");
    }
    g_c[k].kind = kind;
    g_c[k].sum = 0;
    g_changed = 1;
}

// ---- in the file --------------------------------------------------------------------------------------------
void ch_mode(int m)                     // the desktop is in another mode: all of them anew
{
    g_mode = m;
    for (int k = 0; k < NCH; k++)
        g_c[k].have = 0;
}

int ch_put(int k, char *t)              // chart k as a line for xlsx: "@", kind, cells, x, y, w, h, what are names
{
    Chart *c = &g_c[k];
    if (!c->kind)
        return 0;
    int was = g_ch;
    ch_see(c);
    strcpy(t, "@\t");
    digits(c->kind, t + 2);
    strcat(t, "\t");
    g_ch = k;
    ch_range(t + strlen(t));
    g_ch = was;
    char *n = &c->x;
    for (int i = 0; i < 4; i++) {
        strcat(t, "\t");
        digits(n[i], t + strlen(t));
    }
    strcat(t, "\t");
    digits(g_hd | g_lb << 1 | g_tr << 2, t + strlen(t));
    strcat(t, "\n");
    return strlen(t);
}

void ch_get(char *t)                    // and back
{
    int k, n[4];
    for (k = 0; k < NCH && g_c[k].kind; k++)
        ;
    char *p = strchr(t, '\t');
    int kind = p ? atoi(++p) : 0;
    if (k == NCH || kind < CH_COLS || kind > CH_PIE || !(p = strchr(p, '\t')) || ch_cells(&g_c[k], ++p) < 0) {
        g_lost++;
        return;
    }
    for (int i = 0; i < 4; i++) {
        p = strchr(p, '\t');
        n[i] = p ? atoi(++p) : 0;
        if (!p)
            p = t;
    }
    ch_size(&g_c[k], n[2], n[3]);
    g_c[k].have = 0;
    g_ch = k;
    ch_move(n[0], n[1]);
    g_ch = -1;
    g_c[k].kind = kind;
}
