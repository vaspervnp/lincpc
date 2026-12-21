// sbsprite.cpp - the sprite editor of SuperBASIC, on a screen of its own in Mode 0, 1 or 2
// (plan item 157; SuperBasic CPC's sprites.sb is the model)
//
//      sbsprite [NAME]         (a sheet NAME.spr, NAME.pic or NAME.til is loaded if there is one)
//
//      on the PC:   tools/lcc.py sdk/sb/sbsprite.cpp -o SBSPRITE --pages 68
//
// A sheet is up to 64 pictures of one size in one screen mode: 1 to 8 screen bytes across (2 to 16
// pixels in Mode 0, 4 to 32 in Mode 1, 8 to 64 in Mode 2), 1 to 24 lines down, 4096 bytes in all.
// The editor takes the screen in the sheet's mode (gfx.h, as vrouves does), so the colours and the
// pixels are those the program will show. The picture is drawn large on the left; on the right it
// is as large as in a program, with the pens under it.
//
// The keys: cursor keys move, SPACE a dot of the pen, DEL or CLR a dot of pen 0 (the hole of a
// sprite), G takes the pen of the dot, Z X the pen before and the next, 0-9 a pen, I O the pen's
// colour (of the CPC's 27), N B the next picture (a new one after the last) and the one before,
// F fills, M mirrors, V turns upside down, A D W S move the picture round by a pixel, C copies
// the picture and P pastes it, E empties, U undoes, RETURN shows the pictures in turn, H the
// keys, ESC the menu: S saves NAME.spr (masked: sprite, blitm, preshift), P NAME.pic (plain:
// blit, blitx), T NAME.til (rows only: tileset), W NAME.sb (the pictures as lines of SuperBASIC:
// labels, bytes and pixelsm), L loads, N a new sheet (mode, width, height), X drops the last
// picture, Q leaves.
//
// TAB is the map, and TAB again the pictures: cells the size of a picture, each with the number
// of one (the sheet's pictures are the tiles), 1 to 255 columns and rows and 2000 cells at most;
// as much of it as fits above the text is shown, and it moves by half a screen when the cursor
// leaves that. Cursor keys move, SPACE puts the tile shown at the bottom right, DEL or CLR tile
// 0, G takes the cell's tile, Z X the tile before and the next, ESC the map's menu: S saves
// NAME.map (a byte a cell, row after row, for drawmap; then "SBM1", the columns, the rows),
// L loads one, N a new map (columns, rows), Q leaves.
//
// The three files end with 25 bytes the editor reads back: "SBS1", the mode, the width in bytes,
// the height, how many pictures, the 16 pens' colours and the border's. A program gives the file
// to load and takes picture n at n times a picture's size from where it loaded it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <gfx.h>

enum { SHEET = 4096, MAXH = 24, MAXPX = 64, CELLS = MAXH * MAXPX, CH = 7 };
enum { K_UP = 256, K_DOWN, K_RIGHT, K_LEFT, K_CLR };
char g_sheet[SHEET + 32];               // the pictures, their rows as screen bytes (and room for the 25)
int g_mode = 1, g_w = 4, g_h = 16, g_n = 1, g_cur;     // the mode, bytes across, lines, pictures, the one shown
char g_px[CELLS], g_undo[CELLS], g_clip[CELLS];        // the picture shown, a pen a dot: row y at y * MAXPX
unsigned g_q[CELLS];                    // (fill: the dots still to look at)
int g_clipped, g_stroke;                // a picture was copied; dots are being put (one undo for them)
char g_ink[17] = { 1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 24, 16, 1 };
char g_penb[16];
int g_pen = 1, g_cx, g_cy, g_changed, g_quit;
int g_ppb, g_pw, g_pens;                // pixels to a byte, the picture's pixels across, the mode's pens
int g_cwb, g_tw, g_panel;               // bytes a dot is drawn wide, a character's bytes, where the right side starts
char g_name[12];
char g_sa[24], g_sb[24], g_sc[24];      // the three lines of text as they are on the screen
// the map (TAB): cells the size of a picture, in each the number of one: the sheet's pictures are its tiles
enum { MAPMAX = 2000 };
char g_map[MAPMAX + 8];
int g_mc, g_mr;                         // its columns and rows
int g_mx, g_my, g_vx, g_vy;             // the cursor's cell; the first cell shown
int g_tile, g_inmap, g_mchanged;        // the tile that SPACE puts; the map is on the screen; not saved
char g_mname[12];
char g_n1[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF };
char g_n0[4] = { 0x00, 0x55, 0xAA, 0xFF };

// ---------------------------------------------------------------- pens and bytes
int pen_of(int b, int n)                // the pen of pixel n of a screen byte
{
    if (g_mode == 2)
        return (b >> (7 - n)) & 1;
    int p = ((b >> (7 - n)) & 1) | ((b >> (3 - n)) & 1) << 1;
    if (g_mode == 0)
        p |= ((b >> (5 - n)) & 1) << 2 | ((b >> (1 - n)) & 1) << 3;
    return p;
}

char *pic(int k) { return g_sheet + k * g_w * g_h; }

void decode()                           // the sheet's picture into g_px
{
    char *s = pic(g_cur);
    for (int y = 0; y < g_h; y++)
        for (int x = 0; x < g_pw; x++)
            g_px[y * MAXPX + x] = pen_of(s[y * g_w + x / g_ppb], x % g_ppb);
}

void encode()                           // and back
{
    char *s = pic(g_cur);
    for (int y = 0; y < g_h; y++)
        for (int b = 0; b < g_w; b++) {
            int v = 0;
            for (int n = 0; n < g_ppb; n++)
                v |= gfx_bit(g_mode, n, g_px[y * MAXPX + b * g_ppb + n]);
            s[y * g_w + b] = v;
        }
}

// ---------------------------------------------------------------- the screen
void gchar(int col, int row, int c, int inv)
{
    char cell[32];
    const char *gl = (const char *)(0x3C00 + (c > 127 ? '?' : c) * 8);
    int pb = g_penb[1], qb = g_penb[0], x, r;
    char *q = cell;
    if (inv) {
        pb = qb;
        qb = g_penb[1];
    }
    x = pb ^ qb;
    for (r = 0; r < 8; r++) {
        int bits = gl[r];
        if (g_mode == 2)
            *q++ = (bits & x) ^ qb;
        else if (g_mode == 1) {
            *q++ = (g_n1[bits >> 4] & x) ^ qb;
            *q++ = (g_n1[bits & 15] & x) ^ qb;
        } else {
            *q++ = (g_n0[bits >> 6] & x) ^ qb;
            *q++ = (g_n0[(bits >> 4) & 3] & x) ^ qb;
            *q++ = (g_n0[(bits >> 2) & 3] & x) ^ qb;
            *q++ = (g_n0[bits & 3] & x) ^ qb;
        }
    }
    gfx_blit(gfx_at(col * g_tw, row * 8), cell, g_tw, 8);
}

void text(int col, int row, const char *s)
{
    for (; *s; s++)
        gchar(col++, row, *s, 0);
}

// a line of 20 characters at the bottom: only what differs from what is there is drawn
void line(int k, char *was, const char *now)
{
    for (int i = 0; i < 20; i++) {
        int c = *now ? *now++ : ' ';
        if (was[i] != c) {
            was[i] = c;
            gchar(i, 22 + k, c, 0);
        }
    }
}

char *num(char *s, int v)               // v at the end of s
{
    char t[8];
    itoa(v, t);
    return strcat(s, t);
}

void map_tile();

void status()
{
    char a[40], b[40];
    if (g_inmap) {
        strcpy(a, "MAP ");
        num(a, g_mc);
        strcat(a, "x");
        num(a, g_mr);
        strcat(a, " T");
        num(a, g_tile);
        strcpy(b, "X");
        num(b, g_mx);
        strcat(b, " Y");
        num(b, g_my);
        strcat(b, " ");
        strcat(b, g_mname[0] ? g_mname : "-");
        if (g_mchanged)
            strcat(b, "*");
        a[20] = b[20] = 0;
        line(0, g_sa, a);
        line(1, g_sb, b);
        map_tile();
        return;
    }
    strcpy(a, "P");
    num(a, g_cur + 1);
    strcat(a, "/");
    num(a, g_n);
    strcat(a, " PEN");
    num(a, g_pen);
    strcat(a, " I");
    num(a, g_ink[g_pen]);
    strcpy(b, "X");
    num(b, g_cx);
    strcat(b, " Y");
    num(b, g_cy);
    strcat(b, " ");
    strcat(b, g_name[0] ? g_name : "-");
    if (g_changed)
        strcat(b, "*");
    a[20] = b[20] = 0;
    line(0, g_sa, a);
    line(1, g_sb, b);
}

void say(const char *s)                 // the third line
{
    line(2, g_sc, s);
}

void cell(int x, int y)
{
    gfx_fill(gfx_at(x * g_cwb, y * CH), g_penb[g_px[y * MAXPX + x] & 15], g_cwb, CH - 1);
}

void cursor()                           // the box round the cursor's dot: on, and off the same way
{
    char b[16];
    int at = gfx_at(g_cx * g_cwb, g_cy * CH), i;
    gfx_save(at, b, g_cwb, CH - 1);
    for (i = 0; i < g_cwb; i++) {
        b[i] ^= 255;
        b[(CH - 2) * g_cwb + i] ^= 255;
    }
    gfx_blit(at, b, g_cwb, CH - 1);
}

void preview()                          // the picture as large as in a program
{
    gfx_blit(gfx_at(g_panel, 0), pic(g_cur), g_w, g_h);
}

void pens()                             // the pens, four to a row, a bar under the one chosen
{
    for (int p = 0; p < g_pens; p++) {
        int x = g_panel + (p & 3) * 3, y = 32 + (p >> 2) * 12;
        gfx_fill(gfx_at(x, y), g_penb[p], 2, 8);
        gfx_fill(gfx_at(x, y + 9), p == g_pen ? 255 : g_penb[0], 2, 2);
    }
}

void grid()                             // the picture large, with a line at its right and under it
{
    for (int y = 0; y < g_h; y++)
        for (int x = 0; x < g_pw; x++)
            cell(x, y);
    gfx_fill(gfx_at(g_pw * g_cwb, 0), gfx_bit(g_mode, 0, 1), 1, g_h * CH);
    gfx_fill(gfx_at(0, g_h * CH - 1), g_penb[1], g_pw * g_cwb, 1);
}

void setup()                            // the sheet's mode and sizes: what follows from them
{
    g_ppb = g_mode == 0 ? 2 : g_mode == 1 ? 4 : 8;
    g_pens = g_mode == 0 ? 16 : g_mode == 1 ? 4 : 2;
    g_pw = g_w * g_ppb;
    g_cwb = g_mode == 0 ? 2 : 1;
    g_tw = 8 / g_ppb;
    g_panel = (g_mode == 2 ? 64 : 32) + 2;
    for (int i = 0; i < 16; i++)
        g_penb[i] = gfx_pen(g_mode, i & (g_pens - 1));
    if (g_pen >= g_pens)
        g_pen = 1;
    if (g_cx >= g_pw)
        g_cx = 0;
    if (g_cy >= g_h)
        g_cy = 0;
    if (g_cur >= g_n)
        g_cur = 0;
}

// ---------------------------------------------------------------- the map on the screen
int map_cols() { int n = 80 / g_w; return n < g_mc - g_vx ? n : g_mc - g_vx; }     // the cells shown
int map_rows() { int n = 176 / g_h; return n < g_mr - g_vy ? n : g_mr - g_vy; }

void map_cell(int x, int y)             // cell (x, y) of the map, if it is shown
{
    int sx = x - g_vx, sy = y - g_vy, t = g_map[y * g_mc + x];
    if (sx < 0 || sy < 0 || sx >= map_cols() || sy >= map_rows())
        return;
    if (t < g_n)
        gfx_blit(gfx_at(sx * g_w, sy * g_h), pic(t), g_w, g_h);
    else                                // (a tile the sheet has not got)
        gfx_fill(gfx_at(sx * g_w, sy * g_h), g_penb[0], g_w, g_h);
}

void map_cursor()                       // the cursor's cell: its first and last line turned over
{
    char b[8];
    int k, i;
    for (k = 0; k < 2; k++) {
        int at = gfx_at((g_mx - g_vx) * g_w, (g_my - g_vy) * g_h + (k ? g_h - 1 : 0));
        gfx_save(at, b, g_w, 1);
        for (i = 0; i < g_w; i++)
            b[i] ^= 255;
        gfx_blit(at, b, g_w, 1);
        if (g_h == 1)
            break;
    }
}

void map_tile()                         // the tile that SPACE puts, at the bottom right (where the text leaves room)
{
    if (20 * g_tw + g_w > 80)
        return;
    if (g_tile < g_n)
        gfx_blit(gfx_at(80 - g_w, 176), pic(g_tile), g_w, g_h);
    else
        gfx_fill(gfx_at(80 - g_w, 176), g_penb[0], g_w, g_h);
}

void map_draw()
{
    gfx_fill(0, g_penb[0], 80, 176);
    for (int y = g_vy; y < g_vy + map_rows(); y++)
        for (int x = g_vx; x < g_vx + map_cols(); x++)
            if (g_map[y * g_mc + x])    // (tile 0 is most of a map: drawn only where it is not empty)
                map_cell(x, y);
            else if (g_n && pic(0)[0])
                map_cell(x, y);
    map_cursor();
}

void map_fresh(int c, int r)
{
    g_mc = c;
    g_mr = r;
    g_mx = g_my = g_vx = g_vy = 0;
    memset(g_map, 0, MAPMAX);
}

int g_open = -1;                        // the mode the screen was taken in

int screen()                            // the whole of it, in the sheet's mode
{
    if (g_open != g_mode) {
        if (g_open >= 0)
            gfx_close();
        if (gfx_open(g_mode) < 0) {
            g_open = -1;
            return -1;
        }
        g_open = g_mode;
    } else
        gfx_fill(0, g_penb[0], 80, 200);
    gfx_inks(g_ink);
    memset(g_sa, 0, 24);
    memset(g_sb, 0, 24);
    memset(g_sc, 0, 24);
    if (g_inmap) {
        if (g_tile >= g_n)
            g_tile = 0;
        map_draw();
        status();
        say("TAB:PICS ESC:MENU");
        return 0;
    }
    grid();
    preview();
    pens();
    status();
    say("H:KEYS ESC:MENU");
    cursor();
    return 0;
}

// ---------------------------------------------------------------- the keys
int key()                               // 0: none; a character; a cursor key (K_UP ...)
{
    char c;
    int i;
    if (read(0, &c, 1) <= 0)
        return 0;
    if (c != 27)
        return c;
    for (i = 0; i < 2; i++) {           // ESC: of a cursor key the rest comes at once
        for (int w = 0; w < 3 && read(0, &c, 1) <= 0; w++) {
            c = 0;
            gfx_wait();
        }
        if (!i && c != '[')
            return 27;
    }
    return c == 'A' ? K_UP : c == 'B' ? K_DOWN : c == 'C' ? K_RIGHT : c == 'D' ? K_LEFT : c == '3' ? K_CLR : 0;
}

int wait_key()
{
    int k;
    while (!(k = key()))
        gfx_wait();
    return k;
}

// what is typed on the third line after a question: its length, -1 with ESC
int ask(const char *q, char *to, int max)
{
    char l[40];
    int n = strlen(to);                 // (what is there already is kept: RETURN alone takes it)
    for (;;) {
        strcpy(l, q);
        to[n] = 0;
        strcat(l, to);
        strcat(l, "_");
        say(l);
        int k = wait_key();
        if (k == 27 || k == 3)
            return -1;
        if (k == 13 || k == 10)
            return n;
        if ((k == 127 || k == 8) && n)
            n--;
        else if (n < max && k > 32 && k < 127 && k != '/')
            to[n++] = k;
    }
}

int ask_num(const char *q, int was)     // a number, or `was` with RETURN alone
{
    char t[8];
    t[0] = 0;
    int n = ask(q, t, 3);
    return n > 0 ? atoi(t) : n ? -1 : was;
}

// ---------------------------------------------------------------- files
char g_file[20];
char *named(const char *ext)
{
    strcpy(g_file, g_name);
    strcat(g_file, ext);
    return g_file;
}

void trailer(char *t)
{
    memcpy(t, "SBS1", 4);
    t[4] = g_mode;
    t[5] = g_w;
    t[6] = g_h;
    t[7] = g_n;
    memcpy(t + 8, g_ink, 17);
}

int hole(int b)                         // the mask of a byte: the bits of its dots of pen 0
{
    int m = 0;
    for (int n = 0; n < g_ppb; n++)
        if (!pen_of(b, n))
            m |= gfx_bit(g_mode, n, 15);
    return m;
}

int save(int kind)                      // 0 .spr (masked), 1 .pic (plain), 2 .til (rows): 0, -1
{
    char t[32], row[20];
    int fd = open(named(kind == 0 ? ".spr" : kind == 1 ? ".pic" : ".til"), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int size = g_w * g_h, ok = fd >= 0, k, y, i;
    for (k = 0; ok && k < g_n; k++) {
        char *s = pic(k);
        if (kind < 2) {
            t[0] = g_w;
            t[1] = g_h;
            ok = write(fd, t, 2) == 2;
        }
        if (kind)
            ok = ok && write(fd, s, size) == size;
        else
            for (y = 0; ok && y < g_h; y++) {
                for (i = 0; i < g_w; i++) {
                    row[i * 2] = hole(s[y * g_w + i]);
                    row[i * 2 + 1] = s[y * g_w + i];
                }
                ok = write(fd, row, g_w * 2) == g_w * 2;
            }
    }
    trailer(t);
    ok = ok && write(fd, t, 25) == 25;
    if (fd >= 0)
        close(fd);
    return ok ? 0 : -1;
}

void put(int fd, const char *s, int *ok)
{
    int n = strlen(s);
    if (*ok && write(fd, s, n) != n)
        *ok = 0;
}

int save_text()                         // NAME.sb: the pictures as lines of SuperBASIC
{
    char l[100];
    int fd = open(named(".sb"), O_WRONLY | O_CREAT | O_TRUNC, 0644), ok = fd >= 0, k, y, x, p;
    int keep = g_cur;
    strcpy(l, "' ");
    strcat(l, g_name);
    strcat(l, ": ");
    num(l, g_n);
    strcat(l, " pictures of ");
    num(l, g_pw);
    strcat(l, " by ");
    num(l, g_h);
    strcat(l, " in mode ");
    num(l, g_mode);
    strcat(l, " (sbsprite)\n");
    put(fd, l, &ok);
    for (p = 0; p < g_pens; p++) {      // the colours, as a line to take the ' from
        strcpy(l, p ? " : ink " : "' ink ");
        num(l, p);
        strcat(l, ", ");
        num(l, g_ink[p]);
        put(fd, l, &ok);
    }
    put(fd, "\n", &ok);
    for (k = 0; ok && k < g_n; k++) {
        g_cur = k;
        decode();
        strcpy(l, ":");
        strcat(l, g_name);
        num(l, k);
        strcat(l, " bytes ");
        num(l, g_w);
        strcat(l, ", ");
        num(l, g_h);
        strcat(l, "\n");
        put(fd, l, &ok);
        for (y = 0; y < g_h; y++) {
            strcpy(l, "pixelsm ");
            num(l, g_mode);
            strcat(l, ", \"");
            int at = strlen(l);
            for (x = 0; x < g_pw; x++) {
                p = g_px[y * MAXPX + x];
                l[at++] = !p ? '.' : p < 10 ? '0' + p : 'A' + p - 10;
            }
            l[at] = 0;
            strcat(l, "\"\n");
            put(fd, l, &ok);
        }
    }
    g_cur = keep;
    decode();
    if (fd >= 0)
        close(fd);
    return ok ? 0 : -1;
}

int take(char *t)                       // the 25 bytes at a file's end: 0, or -1 when they are not ours
{
    if (memcmp(t, "SBS1", 4) || t[4] > 2 || t[5] < 1 || t[5] > 8 || t[6] < 1 || t[6] > MAXH || !t[7]
        || t[5] * t[6] * t[7] > SHEET)
        return -1;
    g_mode = t[4];
    g_w = t[5];
    g_h = t[6];
    g_n = t[7];
    memcpy(g_ink, t + 8, 17);
    return 0;
}

int load()                              // NAME.spr, .pic or .til, the first there is: 0, -1 none, -2 not a sheet
{
    char t[32], row[20];
    int kind, fd = -1, n = 0, got;
    for (kind = 0; kind < 3 && fd < 0; kind++)
        fd = open(named(kind == 0 ? ".spr" : kind == 1 ? ".pic" : ".til"), O_RDONLY, 0);
    if (fd < 0)
        return -1;
    kind--;
    if (kind == 2) {                    // rows only: the sizes are at the end
        got = read(fd, g_sheet, SHEET + 26);
        close(fd);
        if (got < 26 || got > SHEET + 25)
            return -2;
        memcpy(t, g_sheet + got - 25, 25);
        return take(t) < 0 || g_w * g_h * g_n != got - 25 ? -2 : 0;
    }
    for (;;) {                          // pictures, each with its width and height, until the 25
        if (read(fd, t, 2) != 2)
            break;
        if (t[0] > 8) {
            got = read(fd, t + 2, 23);
            close(fd);
            return got != 23 || take(t) < 0 || g_n != n ? -2 : 0;
        }
        int w = t[0], h = t[1], y, i;
        if (!w || !h || h > MAXH || (n + 1) * w * h > SHEET)
            break;
        char *s = g_sheet + n * w * h;
        for (y = 0; y < h; y++)
            if (kind) {
                if (read(fd, s + y * w, w) != w)
                    break;
            } else {
                if (read(fd, row, w * 2) != w * 2)
                    break;
                for (i = 0; i < w; i++)
                    s[y * w + i] = row[i * 2 + 1];
            }
        if (y < h)
            break;
        n++;
    }
    close(fd);
    return -2;
}

void fresh(int mode, int w, int h)      // a sheet with one empty picture
{
    g_mode = mode;
    g_w = w;
    g_h = h;
    g_n = 1;
    g_cur = g_cx = g_cy = 0;
    memset(g_sheet, 0, SHEET);
}

// ---------------------------------------------------------------- what is done to a picture
void before()                           // the picture as it is, for U
{
    memcpy(g_undo, g_px, CELLS);
    g_changed = 1;
}

void after()                            // the whole picture drawn again
{
    encode();
    grid();
    preview();
    cursor();
    status();
}

void dot(int pen)
{
    if (g_px[g_cy * MAXPX + g_cx] == pen)
        return;
    if (!g_stroke)
        before();
    g_stroke = 1;
    g_px[g_cy * MAXPX + g_cx] = pen;
    encode();
    cell(g_cx, g_cy);
    cursor();
    preview();
    status();
}

void fill()
{
    int from = g_px[g_cy * MAXPX + g_cx], head = 0, tail = 0, d;
    if (from == g_pen)
        return;
    before();
    g_px[g_cy * MAXPX + g_cx] = g_pen;
    g_q[tail++] = g_cy * MAXPX + g_cx;
    while (head < tail) {
        int at = g_q[head++], x = at % MAXPX, y = at / MAXPX;
        for (d = 0; d < 4; d++) {
            int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3);
            if (nx < 0 || ny < 0 || nx >= g_pw || ny >= g_h || g_px[ny * MAXPX + nx] != from)
                continue;
            g_px[ny * MAXPX + nx] = g_pen;
            g_q[tail++] = ny * MAXPX + nx;
        }
    }
    after();
}

void turn(int how)                      // 0 mirror, 1 upside down, 2-5 round by a pixel: left, right, up, down
{
    char *t = (char *)g_q;              // (the picture as it was: the fill's room is free now)
    before();
    memcpy(t, g_px, CELLS);
    for (int y = 0; y < g_h; y++)
        for (int x = 0; x < g_pw; x++) {
            int sx = x, sy = y;
            if (how == 0)
                sx = g_pw - 1 - x;
            else if (how == 1)
                sy = g_h - 1 - y;
            else if (how == 2)
                sx = (x + 1) % g_pw;
            else if (how == 3)
                sx = (x + g_pw - 1) % g_pw;
            else if (how == 4)
                sy = (y + 1) % g_h;
            else
                sy = (y + g_h - 1) % g_h;
            g_px[y * MAXPX + x] = t[sy * MAXPX + sx];
        }
    after();
}

void go(int k)                          // to picture k
{
    g_cur = k;
    decode();
    g_stroke = 0;
    memcpy(g_undo, g_px, CELLS);
    grid();
    preview();
    cursor();
    status();
}

void show_all()                         // RETURN: the pictures in turn, six a second, until a key
{
    int k = 0, t = 0;
    while (!key()) {
        gfx_wait();
        if (++t >= 8) {
            t = 0;
            k = (k + 1) % g_n;
            gfx_blit(gfx_at(g_panel, 0), pic(k), g_w, g_h);
        }
    }
    preview();
}

void help()
{
    int i;
    const char *l[24];
    l[0] = "CURSOR KEYS MOVE";     l[1] = "SPACE  A DOT";          l[2] = "DEL    PEN 0, A HOLE";
    l[3] = "G      TAKE THE PEN";  l[4] = "Z X    PEN -, PEN +";   l[5] = "0-9    A PEN";
    l[6] = "I O    ITS COLOUR";    l[7] = "N B    NEXT, BEFORE";   l[8] = "F      FILL";
    l[9] = "M V    MIRROR, FLIP";  l[10] = "A D W S MOVE IT";      l[11] = "C P    COPY, PASTE";
    l[12] = "E U    EMPTY, UNDO";  l[13] = "RETURN SHOW THEM ALL"; l[14] = "ESC, THEN:";
    l[15] = "S .SPR SPRITE BLITM"; l[16] = "P .PIC BLIT";          l[17] = "T .TIL TILESET";
    l[18] = "W .SB  AS A PROGRAM"; l[19] = "L LOAD  N NEW SHEET";  l[20] = "X DROP LAST  Q QUIT";
    l[21] = "TAB THE MAP: SPACE G";l[22] = "Z X TILES ESC S L N";
    gfx_fill(0, g_penb[0], 80, 200);
    for (i = 0; i < 23; i++)
        text(0, i, l[i]);
    text(0, 24, "A KEY...");
    wait_key();
    screen();
}

void menu()
{
    char name[12];
    int r, m, w, h;
    say("S P T W L N X Q ?");
    int k = wait_key();
    if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == 'Q') {
        if (g_changed || g_mchanged) {
            say("NOT SAVED. Q AGAIN");
            k = wait_key();
            if (k != 'q' && k != 'Q') {
                say("H:KEYS ESC:MENU");
                return;
            }
        }
        g_quit = 1;
        return;
    }
    if (k == 'S' || k == 'P' || k == 'T' || k == 'W' || k == 'L') {
        strcpy(name, g_name);
        if (ask("NAME:", name, 8) <= 0) {
            say("H:KEYS ESC:MENU");
            return;
        }
        strcpy(g_name, name);
        if (k == 'L') {
            r = load();
            if (r < 0) {
                if (r == -2)            // (what was read of it is no sheet: an empty one)
                    fresh(g_mode, g_w, g_h);
                setup();
                decode();
                screen();
                say(r == -1 ? "NO SUCH SHEET" : "NOT A SHEET");
                return;
            }
            g_changed = 0;
            setup();
            decode();
            screen();
            say("LOADED");
            return;
        }
        encode();
        r = k == 'W' ? save_text() : save(k == 'S' ? 0 : k == 'P' ? 1 : 2);
        if (!r)
            g_changed = 0;
        status();
        say(r ? "CANNOT WRITE IT" : k == 'S' ? "SAVED .SPR" : k == 'P' ? "SAVED .PIC" : k == 'T' ? "SAVED .TIL"
            : "SAVED .SB");
        return;
    }
    if (k == 'N') {
        m = ask_num("MODE 0-2:", g_mode);
        if (m < 0 || m > 2) {
            say("H:KEYS ESC:MENU");
            return;
        }
        int ppb = m == 0 ? 2 : m == 1 ? 4 : 8;
        w = ask_num("WIDTH PIXELS:", m == g_mode ? g_pw : 2 * ppb);
        h = w < 0 ? -1 : ask_num("HEIGHT:", g_h);
        w = (w + ppb - 1) / ppb;        // (a whole number of screen bytes)
        if (w < 1 || w > 8 || h < 1 || h > MAXH) {
            say("1-8 BYTES, 1-24 LINES");
            return;
        }
        fresh(m, w, h);
        g_changed = 0;
        setup();
        decode();
        screen();
        return;
    }
    if (k == 'X' && g_n > 1) {
        g_n--;
        g_changed = 1;
        if (g_cur >= g_n)
            go(g_n - 1);
        status();
    }
    say("H:KEYS ESC:MENU");
}

int map_save()
{
    strcpy(g_file, g_mname);
    strcat(g_file, ".map");
    int fd = open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0644), n = g_mc * g_mr;
    memcpy(g_map + n, "SBM1", 4);       // (six bytes after the cells: the editor reads them back)
    g_map[n + 4] = g_mc;
    g_map[n + 5] = g_mr;
    int ok = fd >= 0 && write(fd, g_map, n + 6) == n + 6;
    if (fd >= 0)
        close(fd);
    memset(g_map + n, 0, 6);
    return ok ? 0 : -1;
}

int map_load()                          // 0, -1 none, -2 not a map (the map is then an empty one)
{
    strcpy(g_file, g_mname);
    strcat(g_file, ".map");
    int fd = open(g_file, O_RDONLY, 0);
    if (fd < 0)
        return -1;
    int n = read(fd, g_map, MAPMAX + 7) - 6;
    close(fd);
    int c = n > 0 ? g_map[n + 4] : 0, r = n > 0 ? g_map[n + 5] : 0;
    if (n < 1 || n > MAPMAX || memcmp(g_map + n, "SBM1", 4) || c * r != n) {
        map_fresh(g_mc, g_mr);
        return -2;
    }
    memset(g_map + n, 0, 8);
    g_mc = c;
    g_mr = r;
    g_mx = g_my = g_vx = g_vy = 0;
    return 0;
}

void map_menu()
{
    char name[12];
    int r, c;
    say("S L N Q ?");
    int k = wait_key();
    if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == 'Q') {
        if (g_changed || g_mchanged) {
            say("NOT SAVED. Q AGAIN");
            k = wait_key();
            if (k != 'q' && k != 'Q') {
                say("TAB:PICS ESC:MENU");
                return;
            }
        }
        g_quit = 1;
        return;
    }
    if (k == 'S' || k == 'L') {
        strcpy(name, g_mname);
        if (ask("NAME:", name, 8) <= 0) {
            say("TAB:PICS ESC:MENU");
            return;
        }
        strcpy(g_mname, name);
        r = k == 'S' ? map_save() : map_load();
        if (k == 'L')
            map_draw();
        if (!r)
            g_mchanged = 0;
        status();
        say(r == -2 ? "NOT A MAP" : r && k == 'L' ? "NO SUCH MAP" : r ? "CANNOT WRITE IT" : k == 'S' ? "SAVED .MAP" : "LOADED");
        return;
    }
    if (k == 'N') {
        c = ask_num("COLUMNS:", g_mc);
        r = c < 0 ? -1 : ask_num("ROWS:", g_mr);
        if (c < 1 || c > 255 || r < 1 || r > 255 || c * r > MAPMAX) {
            say("1-255, 2000 CELLS");
            return;
        }
        map_fresh(c, r);
        g_mchanged = 0;
        map_draw();
        status();
    }
    say("TAB:PICS ESC:MENU");
}

void map_put(int t)
{
    if (g_map[g_my * g_mc + g_mx] == t)
        return;
    g_map[g_my * g_mc + g_mx] = t;
    g_mchanged = 1;
    map_cell(g_mx, g_my);
    map_cursor();
    status();
}

void map_act(int k)
{
    if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == K_UP || k == K_DOWN || k == K_LEFT || k == K_RIGHT) {
        int cols = 80 / g_w, rows = 176 / g_h, vx = g_vx, vy = g_vy;
        map_cursor();
        if (k == K_UP && g_my > 0) g_my--;
        if (k == K_DOWN && g_my < g_mr - 1) g_my++;
        if (k == K_LEFT && g_mx > 0) g_mx--;
        if (k == K_RIGHT && g_mx < g_mc - 1) g_mx++;
        // the cursor left what is shown: the map moves by half a screen
        while (g_mx < g_vx) g_vx -= cols > 1 ? cols / 2 : 1;
        while (g_mx >= g_vx + cols) g_vx += cols > 1 ? cols / 2 : 1;
        while (g_my < g_vy) g_vy -= rows > 1 ? rows / 2 : 1;
        while (g_my >= g_vy + rows) g_vy += rows > 1 ? rows / 2 : 1;
        if (g_vx < 0) g_vx = 0;
        if (g_vy < 0) g_vy = 0;
        if (vx != g_vx || vy != g_vy)
            map_draw();
        else
            map_cursor();
        status();
    } else if (k == ' ')
        map_put(g_tile);
    else if (k == 127 || k == 8 || k == K_CLR)
        map_put(0);
    else if (k == 'G' || k == 'X' || k == 'Z') {
        g_tile = k == 'G' ? g_map[g_my * g_mc + g_mx] : (g_tile + (k == 'X' ? 1 : g_n - 1)) % g_n;
        if (g_tile >= g_n)
            g_tile = 0;
        status();
    } else if (k == 9) {                // TAB: the pictures again
        g_inmap = 0;
        screen();
    } else if (k == 'H')
        help();
    else if (k == 27)
        map_menu();
    else if (k == 3)
        g_quit = 1;
}

void act(int k)
{
    int moved = 0;
    if (g_inmap) {
        map_act(k);
        return;
    }
    if (k == 9) {                       // TAB: the map, of this sheet's pictures
        encode();
        g_stroke = 0;
        g_inmap = 1;
        screen();
        return;
    }
    if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == K_UP || k == K_DOWN || k == K_LEFT || k == K_RIGHT) {
        cursor();
        if (k == K_UP && g_cy > 0) g_cy--;
        if (k == K_DOWN && g_cy < g_h - 1) g_cy++;
        if (k == K_LEFT && g_cx > 0) g_cx--;
        if (k == K_RIGHT && g_cx < g_pw - 1) g_cx++;
        cursor();
        status();
        return;
    }
    if (k == ' ') {
        dot(g_pen);
        return;
    }
    if (k == 127 || k == 8 || k == K_CLR) {
        dot(0);
        return;
    }
    g_stroke = 0;
    if (k == 'G')
        g_pen = g_px[g_cy * MAXPX + g_cx];
    else if (k == 'X')
        g_pen = (g_pen + 1) % g_pens;
    else if (k == 'Z')
        g_pen = (g_pen + g_pens - 1) % g_pens;
    else if (k >= '0' && k <= '9' && k - '0' < g_pens)
        g_pen = k - '0';
    else if (k == 'I' || k == 'O') {
        g_ink[g_pen] = (g_ink[g_pen] + (k == 'I' ? 1 : 26)) % 27;
        gfx_inks(g_ink);
        g_changed = 1;
    } else
        moved = 1;
    if (!moved) {
        pens();
        status();
        return;
    }
    if (k == 'N') {
        if (g_cur + 1 < g_n)
            go(g_cur + 1);
        else if (g_n < 64 && (g_n + 1) * g_w * g_h <= SHEET) {
            memset(pic(g_n), 0, g_w * g_h);
            g_n++;
            g_changed = 1;
            go(g_n - 1);
        } else
            say("THE SHEET IS FULL");
    } else if (k == 'B') {
        if (g_cur)
            go(g_cur - 1);
    } else if (k == 'F')
        fill();
    else if (k == 'M')
        turn(0);
    else if (k == 'V')
        turn(1);
    else if (k == 'A')
        turn(2);
    else if (k == 'D')
        turn(3);
    else if (k == 'W')
        turn(4);
    else if (k == 'S')
        turn(5);
    else if (k == 'C') {
        memcpy(g_clip, g_px, CELLS);
        g_clipped = 1;
        say("COPIED");
    } else if (k == 'P') {
        if (g_clipped) {
            before();
            memcpy(g_px, g_clip, CELLS);
            after();
        }
    } else if (k == 'E') {
        before();
        memset(g_px, 0, CELLS);
        after();
    } else if (k == 'U') {
        char *t = (char *)g_q;          // (the two change places: U again does it again)
        memcpy(t, g_px, CELLS);
        memcpy(g_px, g_undo, CELLS);
        memcpy(g_undo, t, CELLS);
        g_changed = 1;
        after();
    } else if (k == 13 || k == 10)
        show_all();
    else if (k == 'H')
        help();
    else if (k == 27)
        menu();
    else if (k == 3)                    // (CTRL+C comes as a key here)
        g_quit = 1;
}

int main(int argc, char **argv)
{
    int r = -1;
    if (argc > 1 && strlen(argv[1]) <= 8) {
        strcpy(g_name, argv[1]);
        r = load();
        if (r == -2) {
            printf("sbsprite: %s is not a sheet of pictures\n", g_file);
            return 1;
        }
    }
    if (r < 0)
        fresh(1, 4, 16);
    setup();
    decode();
    memcpy(g_undo, g_px, CELLS);
    map_fresh(80 / g_w, 176 / g_h);     // (a map of what a screen shows, until another is asked for)
    if (screen() < 0) {
        printf("sbsprite: the screen cannot be taken (a console, in the foreground)\n");
        return 1;
    }
    ttymode(0, 1 << TL_NDELAY);         // keys as they are pressed
    while (!g_quit) {
        if (gfx_wait())                 // (back from another console: all of it again)
            screen();
        int k = key();
        if (k)
            act(k);
    }
    gfx_close();
    ttymode(0, COOKED);
    return 0;
}
