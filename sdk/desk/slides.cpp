// slides.cpp - a presentation on the whole screen, from a Markdown file (plan item 204)
//
//      slides talk.md              from the first slide
//      slides -n 5 talk.md         from the fifth
//      slides -t                   the file and the slide that /tmp/.slides says (the desktop's Slides)
//
//      on the PC:   tools/lcc.py sdk/desk/slides.cpp -o SLIDES -I build/desk --pages 34
//
// slide.h says where a slide begins. On it: # the title, ## a line of the second colour, lines of
// text (a paragraph is wrapped), - and * and 1. items (two spaces deeper: one level in), + an item that
// comes only with the next key, > a quotation, ``` text as it is, **bold**, *slanting*, `code`,
// and ![](picture.scr), a picture of Paint's. A picture alone on its slide takes the whole screen, in its
// mode and its colours; with text it is half as large, in the middle, and the slide is in its mode and
// has its colours. The first slide's text is in the middle of the screen.
//
// A slide has 40 columns in every mode: a column is two bytes of the screen, a letter 8 x 8 of the
// desktop's font for Mode 2 (4 x 8 in Mode 0), Greek too; titles are twice as large.
//
// SPACE, RETURN, the cursor's right and down, a click: on; left, up, DEL, the right button: back; a
// number and RETURN: that slide; B: black; ESC or Q: the end.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>
#include <lincpc.h>
enum { PIECE = 13 };                    // so many lines of a picture are read at a time
char g_buf[PIECE * 80];
#define sl_b g_buf                      // (slide.h's as well)
#define U_BUF 256
#include "scr.h"
#include "slide.h"
#include "font4.h"
#include "font8.h"

enum { TEXT = 0, BOLD, SOFT, TITLE, NSTYLE = 3, TMAX = 2400, COLS = 40, LOW = 188 };
char g_path[80], g_pic[80];
char g_text[TMAX + 2];                  // the slide's text
int g_cur, g_step, g_steps;             // the slide; so many of its + items are there, of so many
int g_mode;                             // its mode
char g_pal[17], g_none[17];             // its colours; all the paper's
int g_paper, g_ink, g_bold, g_soft;     // its pens
int g_draw;                             // 0: it is only measured
int g_item;                             // the + item that is laid out now, 0: none yet
int g_from, g_upto;                     // these items are drawn
int g_y, g_gap, g_mid;                  // the line; from one row of text to the next; 1: in the middle
int g_high;                             // so many lines it took

void sl_found(int k, const char *s) {}

// ---- letters -----------------------------------------------------------------------------------
// g_four: four pixels of a glyph as a byte of Mode 1, or as one of Mode 2 with each pixel twice; g_pair:
// two pixels as a byte of any mode. A row for every style: the pen of the text, bold's, the second one's.
char g_four[48], g_pair[12];
char g_strip[640];                      // eight lines of the screen: a row of text on its way there
char g_row[COLS + 1], g_sty[COLS + 1];  // the row: characters (font4.h's: 32-126, then Greek), their styles
int g_n;                                // so many are in it
const unsigned char *g_gl;              // (globals: the loops with them are the time a slide takes)
char *g_o, *g_f;
int g_b;

void styles()
{
    int pen[3];
    pen[0] = g_ink;
    pen[1] = g_bold;
    pen[2] = g_soft;
    int n = g_mode == 0 ? 2 : g_mode == 1 ? 4 : 8;
    for (int s = 0; s < NSTYLE; s++) {
        for (int v = 0; v < 16; v++) {
            int b = 0;
            for (int k = 0; k < n; k++)
                b |= gfx_bit(g_mode, k, v & (8 >> (g_mode == 2 ? k >> 1 : k)) ? pen[s] : g_paper);
            g_four[s * 16 + v] = b;
        }
        for (int v = 0; v < 4; v++) {
            int b = 0;
            for (int k = 0; k < n; k++)
                b |= gfx_bit(g_mode, k, v & (2 >> (g_mode == 0 ? k : g_mode == 1 ? k >> 1 : k >> 2)) ? pen[s] : g_paper);
            g_pair[s * 4 + v] = b;
        }
    }
}

int shown()                             // what is laid out now is to be drawn
{
    return g_draw && g_item >= g_from && g_item <= g_upto;
}

void put_row(int x, int y)              // the row, from column x on
{
    memset(g_strip, gfx_pen(g_mode, g_paper), 640);
    for (int k = 0; k < g_n; k++) {
        int c = g_row[k], s = g_sty[k];
        if (c == ' ')
            continue;
        g_o = g_strip + k * 2;
        if (g_mode == 0) {
            g_f = g_pair + s * 4;
            g_gl = font4 + (c - 32) * 8;
            for (int r = 0; r < 8; r++) {
                g_b = *g_gl++;
                g_o[0] = g_f[g_b >> 2 & 3];
                g_o[1] = g_f[g_b & 3];
                g_o += 80;
            }
        } else {
            g_f = g_four + s * 16;
            g_gl = font8 + (c - 32) * 8;
            for (int r = 0; r < 8; r++) {
                g_b = *g_gl++;
                if (s == BOLD && g_mode == 2)   // (one pen for all: bold is thicker)
                    g_b |= g_b >> 1;
                g_o[0] = g_f[g_b >> 4];
                g_o[1] = g_f[g_b & 15];
                g_o += 80;
            }
        }
    }
    for (int r = 0; r < 8; r++)
        gfx_blit(gfx_at(x * 2, y + r), g_strip + r * 80, g_n * 2, 1);
}

void put_large(int x, int y)            // the row in letters of 16 x 16, 20 to a line
{
    memset(g_strip, gfx_pen(g_mode, g_paper), 640);
    g_f = g_pair + (g_mode == 2 ? TEXT : BOLD) * 4;
    for (int k = 0; k < g_n; k++) {
        if (g_row[k] == ' ')
            continue;
        g_o = g_strip + k * 4;
        g_gl = font8 + (g_row[k] - 32) * 8;
        for (int r = 0; r < 8; r++) {
            g_b = *g_gl++;
            g_o[0] = g_f[g_b >> 6];
            g_o[1] = g_f[g_b >> 4 & 3];
            g_o[2] = g_f[g_b >> 2 & 3];
            g_o[3] = g_f[g_b & 3];
            g_o += 80;
        }
    }
    for (int r = 0; r < 16; r++)
        gfx_blit(gfx_at(x * 2, y + r), g_strip + (r >> 1) * 80, g_n * 4, 1);
}

int g_large;                            // the paragraph is a title
int g_col, g_wide;                      // where its rows begin, so many columns they have

void end_row()                          // the row is full, or the paragraph's last
{
    while (g_n && g_row[g_n - 1] == ' ')
        g_n--;
    int w = g_large ? g_n * 2 : g_n, h = g_large ? 16 : 8;
    if (g_n && shown() && g_y + h <= LOW + (g_large ? 8 : 0)) {
        int x = g_mid ? (COLS - w) / 2 : g_col;
        if (g_large)
            put_large(x, g_y);
        else
            put_row(x, g_y);
    }
    g_y += g_large ? 18 : g_gap;
    g_n = 0;
}

// ---- the text ----------------------------------------------------------------------------------
const char *g_s;                        // where it is read

int letter()                            // the next character of the text, as the fonts have it; 0: its end
{
    int c = *g_s;
    if (!c)
        return 0;
    g_s++;
    if (c < 128)
        return c < 32 ? ' ' : c;
    int cp = c & 31;
    if (c >= 0xE0)
        cp &= 15;
    while ((*g_s & 0xC0) == 0x80)
        cp = cp << 6 | (*g_s++ & 63);
    if (cp >= 0x391 && cp <= 0x3A9)
        return cp - 0x391 + 127;
    if (cp >= 0x3B1 && cp <= 0x3C9)
        return cp - 0x3B1 + 152;
    const char *p = "\x86\x91\x88\x95\x89\x97\x8A\x99\x8C\x9F\x8E\xA5\x8F\xA9\xAC\xCA\xAD\xCB\xAE\xCC\xAF\xCD"
                    "\xCC\xCE\xCD\xCF\xCE\xD0\xCA\xB9\xCB\xC5\x90\xB9\xB0\xC5";
    if (cp >= 0x386 && cp < 0x3D0)      // (with an accent: the seven that the fonts have, and capitals
        for (; *p; p += 2)              // as they are without one)
            if (p[0] == (cp & 255))
                return p[1] < 0xAA ? p[1] - 0x91 + 127 : p[1] - 0xB1 + 152;
    if (cp == 0x2013 || cp == 0x2014)
        return '-';
    if (cp == 0x2018 || cp == 0x2019)
        return '\'';
    if (cp == 0x201C || cp == 0x201D || cp == 0xAB || cp == 0xBB)
        return '"';
    if (cp == 0x2026)
        return '.';
    if (cp == 0x2022)
        return '*';
    return cp == 0xA0 ? ' ' : '?';
}

void para(const char *s, int style)     // a paragraph: its markup read, its rows wrapped at g_wide columns
{
    int bold = 0, slant = 0, code = 0, wide = g_large ? g_wide / 2 : g_wide, was = ' ';
    g_s = s;
    for (;;) {
        int c = *g_s, st;
        if (c == '\\' && g_s[1] && !code) {
            g_s++;
            c = letter();
        } else if (c == '`') {
            code = !code;
            g_s++;
            continue;
        } else if (!code && c == '*' && g_s[1] == '*') {
            bold = !bold;
            g_s += 2;
            continue;
        } else if (!code && (c == '*' || c == '_') && (slant || was == ' ' && g_s[1] > ' ')) {
            slant = !slant;             // (a * between spaces is one, and _ in a_name)
            g_s++;
            continue;
        } else if (!code && c == '[' && strchr(g_s, ']')) {     // [text](link): the text
            const char *q = strchr(g_s, ']');
            if (q[1] == '(') {
                g_s++;
                continue;
            }
            c = letter();
        } else if (!code && c == ']' && g_s[1] == '(') {
            while (*g_s && *g_s != ')')
                g_s++;
            if (*g_s)
                g_s++;
            continue;
        } else
            c = letter();
        if (!c)
            break;
        was = c;
        st = bold ? BOLD : slant || code ? SOFT : style;
        if (c == ' ' && !g_n && g_col == 1)
            continue;
        if (g_n == wide) {              // full: the word that is not whole goes to the next row
            char w[COLS], ws[COLS];
            int k = g_n, m = 0;
            if (c != ' ') {
                while (k > 0 && g_row[k - 1] != ' ')
                    k--;
                if (k > 0) {
                    m = g_n - k;
                    memcpy(w, g_row + k, m);
                    memcpy(ws, g_sty + k, m);
                    g_n = k;
                }
            }
            end_row();
            memcpy(g_row, w, m);
            memcpy(g_sty, ws, m);
            g_n = m;
            if (c == ' ')
                continue;
        }
        g_row[g_n] = c;
        g_sty[g_n++] = st;
    }
    if (g_n)
        end_row();
}

// ---- pictures ----------------------------------------------------------------------------------
int g_pfd;
char g_pink[16];                        // its colours

int picture_open(const char *name, int *mode)   // 0, or -1: there is none of that name
{
    int n = strlen(name);
    if (name[0] == '/' || strlen(g_path) + n > 78)
        strcpy(g_pic, name);
    else {                              // (beside the text)
        strcpy(g_pic, g_path);
        char *q = g_pic;
        for (char *p = g_pic; *p; p++)
            if (*p == '/')
                q = p + 1;
        strcpy(q, name);
    }
    scr_desk(g_pink);
    memcpy(g_pink + 4, scr_ink0, 12);
    g_pfd = scr_open(g_pic, mode, g_pink);
    if (g_pfd < 0)
        return -1;
    if (*mode < 0)
        *mode = 1;
    return 0;
}

char *g_i;
void eighth(int r, int c)               // lines r, r + 8, ... of the picture: the next of them into g_buf, at g_i
{
    if (!c)
        lseek(g_pfd, scr_at + r * 2048);
    if (c == 0 || c == PIECE) {
        read(g_pfd, g_buf, PIECE * 80);
        g_i = g_buf;
    }
}

void whole()                            // the picture on the whole screen
{
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 25; c++) {
            eighth(r, c);
            gfx_blit(gfx_at(0, c * 8 + r), g_i, 80, 1);
            g_i += 80;
        }
}

// At half its size: every second pixel, and every second line, not always the same one of two (Paint's
// patterns stay mixtures). g_lt and g_rt: a byte's pixels as the left and as the right half of a byte.
char g_lt[256], g_rt[256];
void half(int x, int y)                 // from column x and line y on
{
    int n = 2 << g_mode;
    for (int odd = 0; odd < 2; odd++) {
        memset(g_lt, 0, 256);
        memset(g_rt, 0, 256);
        for (int v = 1; v < 256; v++) { // (from the value without its lowest bit, and that bit's)
            int low = v & -v;
            if (v != low) {
                g_lt[v] = g_lt[v ^ low] | g_lt[low];
                g_rt[v] = g_rt[v ^ low] | g_rt[low];
                continue;
            }
            for (int k = odd; k < n; k += 2)
                for (int p = 1; p < 16; p <<= 1)        // (a bit is one bit of one pixel's pen)
                    if (gfx_bit(g_mode, k, p) == v && (p == 1 || g_mode < 2) && (p < 4 || !g_mode)) {
                        g_lt[v] = gfx_bit(g_mode, k >> 1, p);
                        g_rt[v] = gfx_bit(g_mode, (k >> 1) + (n >> 1), p);
                    }
        }
        for (int r = odd ? 3 : 0; r < 8; r += 4)        // lines 0, 4 of eight; and 3, 7
            for (int c = 0; c < 25; c++) {
                eighth(r, c);
                for (g_o = g_strip; g_o != g_strip + 40; g_o++) {
                    *g_o = g_lt[g_i[0]] | g_rt[g_i[1]];
                    g_i += 2;
                }
                gfx_blit(gfx_at(x * 2, y + c * 4 + (r >> 1)), g_strip, 40, 1);
            }
    }
}

// ---- a slide -----------------------------------------------------------------------------------
int g_only;                             // it has nothing but a picture

int image(const char *s, char *name)    // s is ![...](name): 1
{
    if (s[0] != '!' || s[1] != '[')
        return 0;
    const char *p = strchr(s, ']');
    if (!p || p[1] != '(')
        return 0;
    int k = 0;
    for (p += 2; *p && *p != ')' && *p != ' ' && k < 63; p++)
        name[k++] = *p;
    name[k] = 0;
    return 1;
}

// Its lines, from the top: measured (g_draw 0), or drawn as far as shown() says
void lay()
{
    char *p = g_text, name[64];
    int code = 0, open = 0, m;          // open: a paragraph's lines are being joined
    g_item = g_n = 0;
    while (*p) {
        char *l = p, *e = strchr(p, '\n');
        if (e)
            *e = 0;
        p = e ? e + 1 : p + strlen(p);
        int in = 0;
        while (!code && *l == ' ') {
            l++;
            in++;
        }
        g_large = 0;
        g_col = 1;
        g_wide = COLS - 2;
        if (!memcmp(l, "```", 3)) {
            code = !code;
            g_y += 3;
        } else if (code) {              // as it is, a bar at its left
            int k = 0;
            g_col = 3;
            for (g_s = l; k < COLS - 4 && (m = letter()) != 0; k++) {
                g_row[k] = m;
                g_sty[k] = TEXT;
            }
            int y = g_y;
            m = g_mid;
            g_mid = 0;
            g_n = k;
            end_row();
            g_mid = m;
            if (shown() && y + 8 <= LOW)
                gfx_fill(gfx_at(3, y), gfx_pen(g_mode, g_soft), 1, g_gap);
        } else if (!*l || (l[0] == '<' && l[1] == '!') || sl_rule(l)) {
            if (!*l && g_y)
                g_y += g_mid ? 6 : 4;
        } else if (image(l, name)) {
            if (g_draw && shown() && picture_open(name, &m) == 0) {
                if (m == g_mode && g_y + 100 <= 200)
                    half(10, g_y);
                close(g_pfd);
            }
            g_y += 104;
        } else if (l[0] == '#') {
            m = 0;
            while (*l == '#') {
                l++;
                m++;
            }
            while (*l == ' ')
                l++;
            if (m == 1) {
                g_large = 1;
                g_wide = COLS;
                g_col = 0;
                para(l, TITLE);
                if (!g_mid) {           // a rule under it
                    if (shown())
                        gfx_fill(gfx_at(0, g_y), gfx_pen(g_mode, g_soft), 80, 1);
                    g_y += 7;
                }
            } else
                para(l, SOFT);
        } else {
            int mark = 0;
            if ((l[0] == '-' || l[0] == '*' || l[0] == '+') && l[1] == ' ') {
                mark = 1;
                if (l[0] == '+')
                    g_item++;
                l += 2;
            } else if (l[0] >= '0' && l[0] <= '9' && (l[1] == '.' || (l[1] >= '0' && l[1] <= '9' && l[2] == '.')))
                mark = 2;
            else if (l[0] == '>') {
                l++;
                while (*l == ' ')
                    l++;
                mark = 3;
            }
            while (e && *p && *p != '\n') {     // the lines after it, up to one that is something else
                char *q = p;
                while (*q == ' ')
                    q++;
                if (!*q || *q == '\n' || *q == '#' || *q == '!' || *q == '<' || *q == '>' || !memcmp(q, "```", 3)
                    || ((*q == '-' || *q == '*' || *q == '+') && (q[1] == ' ' || q[1] == *q && q[2] == *q))
                    || (*q >= '0' && *q <= '9' && (q[1] == '.' || q[2] == '.')))
                    break;
                *e = ' ';
                e = strchr(p, '\n');
                if (e)
                    *e = 0;
                p = e ? e + 1 : p + strlen(p);
            }
            if (mark == 0)
                para(l, TEXT);
            else if (mark == 3) {
                g_col = 4;
                g_wide = COLS - 6;
                m = g_y;
                para(l, SOFT);
                if (shown() && !g_mid && g_y <= LOW)
                    gfx_fill(gfx_at(5, m), gfx_pen(g_mode, g_bold), 1, g_y - m);
            } else {
                int y = g_y, n = 0;
                in = in > 5 ? 4 : in > 1 ? 2 : 0;
                if (mark == 2)          // its number
                    while (*l != ' ' && *l && n < 3) {
                        g_row[n] = *l++;
                        g_sty[n++] = BOLD;
                    }
                while (*l == ' ')
                    l++;
                m = g_mid;
                g_mid = 0;
                if (n) {
                    g_n = n;
                    g_col = 1 + in;
                    end_row();
                    g_y = y;
                } else if (shown() && y + 8 <= LOW)     // a square: a column wide, or half of one
                    gfx_fill(gfx_at((1 + in) * 2, y + 2), gfx_pen(g_mode, g_bold), in ? 1 : 2, in ? 3 : 5);
                g_col = 1 + in + (n > 2 ? 4 : n ? 3 : 2);
                g_wide = COLS - 1 - g_col;
                para(l, TEXT);
                g_mid = m;
                g_y += g_gap > 8 ? 2 : 0;
            }
        }
        if (e)
            *e = '\n';
        g_n = 0;
    }
    g_steps = g_item;
    g_high = g_y;
}

int dark(int up)                        // the pen, of the first `up`, with the darkest colour
{
    int b = 0;
    for (int k = 1; k < up; k++)
        if (g_pal[k] < g_pal[b])
            b = k;
    return b;
}

int far(int up, int a, int b, int c)    // the pen whose colour is furthest from these three pens'
{
    int best = b, d = -1;
    for (int k = 0; k < up; k++) {
        int x = abs(g_pal[k] - g_pal[a]), y = abs(g_pal[k] - g_pal[b]), z = abs(g_pal[k] - g_pal[c]);
        if (k == a || k == b || k == c || x < 5)        // (it must be read on the paper, a)
            continue;
        if (y < x) x = y;
        if (z < x) x = z;
        if (x > d) {
            d = x;
            best = k;
        }
    }
    return best;
}

void pens()                             // which of the picture's pens the slide's text has
{
    int up = g_mode == 0 ? 16 : g_mode == 1 ? 4 : 2, light = 0, d = dark(up);
    for (int k = 1; k < up; k++)
        if (g_pal[k] > g_pal[light])
            light = k;
    g_paper = sl_ink[0] <= sl_ink[1] ? d : light;       // (dark on light, or light on dark, as the others)
    g_ink = sl_ink[0] <= sl_ink[1] ? light : d;
    g_bold = far(up, g_paper, g_ink, g_ink);
    g_soft = far(up, g_paper, g_ink, g_bold);
}

void slide_text(int k)                  // its text into g_text
{
    int fd = open(g_path, O_RDONLY, 0), n = 0;
    long size = sl_at[k + 1] - sl_at[k];
    if (fd >= 0) {
        lseekl(fd, sl_at[k]);
        n = read(fd, g_text, size < TMAX ? (int)size : TMAX);
        close(fd);
    }
    g_text[n > 0 ? n : 0] = 0;
    for (char *p = g_text; *p; p++)
        if (*p == '\r' || *p == '\t')
            *p = ' ';
}

void blank(int colour)                  // the screen of the mode, all of it that colour
{
    memset(g_none, colour, 17);
    gfx_inks(g_none);
}

void begin_at(int high)                 // g_y for a slide that takes so many lines: from the top, or in the middle
{
    g_y = g_gap == 8 ? 0 : g_mid && high < 180 ? (202 - high) / 2 : 4;
}

void draw()                             // the slide, with g_step of its items
{
    char name[64], *p, first[64];
    int m, text = 0, was = g_mode;
    slide_text(g_cur);
    first[0] = 0;
    g_mode = 1;
    memcpy(g_pal, sl_ink, 4);
    memset(g_pal + 4, 0, 12);
    g_paper = 0;
    g_ink = 1;
    g_bold = 2;
    g_soft = 3;
    for (p = g_text; *p; ) {            // is there a picture on it, and anything else?
        while (*p == ' ' || *p == '\n')
            p++;
        if (image(p, name)) {
            if (!first[0])
                strcpy(first, name);
        } else if (*p && !sl_rule(p) && !(p[0] == '<' && p[1] == '!') && memcmp(p, "---\n", 4))
            text = 1;
        while (*p && *p != '\n')
            p++;
    }
    g_only = 0;
    if (first[0] && picture_open(first, &m) == 0) {
        g_mode = m;
        memcpy(g_pal, g_pink, 16);
        for (int k = 0; k < 16; k++)
            if (g_pal[k] > 26)
                g_pal[k] = 0;
        g_only = !text;
        if (text) {
            close(g_pfd);
            pens();
        } else
            g_paper = dark(g_mode == 0 ? 16 : g_mode == 1 ? 4 : 2);
    }
    g_pal[16] = g_pal[g_paper];
    if (was != g_mode)
        gfx_open(g_mode);
    blank(g_pal[g_paper]);              // (it is seen when it is whole)
    if (g_only) {
        whole();
        close(g_pfd);
        g_steps = g_step = 0;
    } else {
        gfx_fill(0, gfx_pen(g_mode, g_paper), 80, 200);
        styles();
        g_draw = 0;                     // measured: closer rows if it is long, in the middle if it is the first
        g_mid = !g_cur;
        g_gap = 10;
        g_y = 0;
        lay();
        if (g_high > LOW - 4) {
            g_gap = 8;
            g_y = 0;
            lay();
        }
        begin_at(g_high);
        if (g_step > g_steps)
            g_step = g_steps;
        g_draw = 1;
        g_from = 0;
        g_upto = g_step;
        lay();
        if (g_cur) {                    // which one it is
            char t[12];
            t[0] = 0;
            u_num(t, g_cur + 1);
            g_n = strlen(t);
            memcpy(g_row, t, g_n);
            memset(g_sty, SOFT, g_n);
            put_row(COLS - g_n, 192);
            g_n = 0;
        }
    }
    gfx_inks(g_pal);
}

void one_more()                         // the next item of the slide comes
{
    g_step++;
    g_from = g_upto = g_step;
    g_mid = !g_cur;
    g_y = 0;
    g_draw = 0;
    lay();
    begin_at(g_high);
    g_draw = 1;
    lay();
}

// ---- the keys and the mouse --------------------------------------------------------------------
enum { K_UP = 128, K_DOWN, K_RIGHT, K_LEFT };
char g_kb[16];
int g_kn, g_kp;
int g_btn = 3;                          // the buttons at the last look

int typed()
{
    if (g_kp >= g_kn) {
        g_kp = 0;
        g_kn = read(0, g_kb, 16);
        if (g_kn <= 0) {
            g_kn = 0;
            return 0;
        }
    }
    return g_kb[g_kp++];
}

int key()                               // a character, K_UP to K_LEFT, a button as a cursor key; 0: none
{
    int m[3], c = typed();
    if (!c) {
        gfx_mouse(m);
        int down = (m[2] | m[2] >> 8) & 3 & ~g_btn;
        g_btn = m[2] & 3;
        return down & 1 ? K_RIGHT : down ? K_LEFT : 0;
    }
    if (c != 27)
        return c;
    if (typed() != '[')
        return 27;
    c = typed();
    return c >= 'A' && c <= 'D' ? K_UP + c - 'A' : 0;
}

void to(int k)                          // slide k, from its beginning
{
    g_cur = k < 0 ? 0 : k >= sl_n ? sl_n - 1 : k;
    g_step = 0;
    draw();
}

int main(int argc, char **argv)
{
    int n = 1, black = 0, num = 0, k;
    for (k = 1; k < argc; k++)
        if (!strcmp(argv[k], "-n") && k + 1 < argc)
            n = atoi(argv[++k]);
        else if (!strcmp(argv[k], "-t")) {
            int fd = open(SL_TMP, O_RDONLY, 0), m = fd < 0 ? 0 : read(fd, u_buf, 90);
            if (fd >= 0)
                close(fd);
            u_buf[m > 0 ? m : 0] = 0;
            char *p = strchr(u_buf, ' ');
            if (p && strlen(p) < 80) {
                n = atoi(u_buf);
                strcpy(g_path, p + 1);
            }
        } else if (strlen(argv[k]) < 79)
            strcpy(g_path, argv[k]);
    if (!g_path[0]) {
        printf("usage: slides [-n slide] file.md\n");
        return 1;
    }
    if (sl_read(g_path) < 0) {
        printf("slides: cannot read %s\n", g_path);
        return 1;
    }
    if (!sl_n) {
        printf("slides: %s: there is nothing on it\n", g_path);
        return 1;
    }
    if (gfx_open(1) < 0) {
        printf("slides: only on the console, in the foreground\n");
        return 1;
    }
    g_mode = 1;
    ttymode(0, 1 << TL_NDELAY);
    while (key())
        ;
    to(n - 1);
    for (;;) {
        if (gfx_wait()) {               // (the user was on another console)
            if (black)
                blank(0);
            else
                draw();
        }
        k = key();
        if (!k)
            continue;
        if (k == 27 || k == 3 || (k | 32) == 'q')
            break;
        if (k >= '0' && k <= '9') {
            num = num * 10 + k - '0';
            if (num > 999)
                num = 0;
            continue;
        }
        if (black == 2 && k != K_LEFT && k != K_UP && k != 127)
            break;                      // (after the last one)
        if (black) {                    // from black back to the slide, and nothing more
            black = 0;
            gfx_inks(g_pal);
        } else if (num && (k == 13 || k == 10))
            to(num - 1);
        else if ((k | 32) == 'b' || k == '.') {
            black = 1;
            blank(0);
        } else if (k == K_LEFT || k == K_UP || k == 127) {
            if (g_step) {               // (its items go away together)
                g_step = 0;
                draw();
            } else if (g_cur)
                to(g_cur - 1);
        } else if (g_step < g_steps)
            one_more();
        else if (g_cur + 1 < sl_n)
            to(g_cur + 1);
        else {
            black = 2;
            blank(0);
        }
        num = 0;
    }
    gfx_close();
    ttymode(0, COOKED);
    return 0;
}
