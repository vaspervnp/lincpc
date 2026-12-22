// desk.cpp - LinCPC's desktop: the display server (desktop.md, plan item 87)
//
//      desk -k [-f]            as root, at boot (/etc/rc): load the desktop's kernel module
//                              (/usr/lib/desk/kmod.bin), with 1MB of RAM or more (-f: any)
//      desk                    the desktop itself; startx runs it (-s, once the screen's size
//                              against a larger desktop, is taken and changes nothing)
//
//      on the PC:   tools/lcc.py sdk/desk/desk.cpp -o DESK -I build/desk --pages 86
//
// Mode 1, four pens: pale yellow inside windows (pen 0), black (1), orange (2) for the active
// title and the selection, bright blue (3) for inactive titles and blue text. The desktop behind the
// windows is one of the four, black (1) unless ~/.deskrc says another (background N). The desktop
// is the screen above the taskbar (plan item 115: no larger desktop that scrolls), a picture kept in
// a whole bank (DESK_PICTURE): 80 bytes a line, 189 lines. Everything is drawn into that picture first, in bands
// built in memory here, and then what the screen shows is copied to it, by the routines of
// pic.asm, which run from this program's memory in HIGH. Programs describe their windows by
// messages (desk.h); the desktop draws them and sends back what happened.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <gfx.h>
#include <lincpc.h>
// Small routines that every part calls: each part has its own copy, since a call into another
// part costs about half a millisecond (plan item 127: a row drawn again made some twenty)
#pragma everypart ctl_h ctop win_of pput tget tput set_stride bfill bcol u8next grid_part grid_dirty grid_clean band_show
// What is used once, at the start or at the end, or seldom, fills part 0 (the library, the data and
// 5K of functions), so that what draws a band (bfill, bcol, btext, the grids, the controls, the
// windows) is in one part: bfill and its like were in part 0 and their callers in part 1, and
// every call between parts goes through the kernel, some 0.2 ms, hundreds for a window (plan item 147)
#pragma first flush has home u16 memk load setup_pic number_after read_rc ptr_make1 ptr_make leave win_banks clock_text launch
#include "pic.h"
#include "font4.h"
#include "icons.h"

int desk_sys(int op, const void *p, int de, int bc);
int desk_call(int address, int a, int b, int c, int d, int e);

const char *g_mod = "/usr/lib/desk/kmod.bin";

// ---- the module: desk -k --------------------------------------------------------------------
char g_buf[128];
int g_fill;
unsigned g_at;

int flush()
{
    if (g_fill && desk_sys(1, g_buf, g_at, g_fill) < 0)
        return 1;
    g_at += g_fill;
    g_fill = 0;
    return 0;
}

// to of size n gets s, cut short
void scpy(char *to, const char *s, int n)
{
    int i = 0;
    while (s[i] && i < n - 1) {
        to[i] = s[i];
        i++;
    }
    to[i] = 0;
}

int has(const char *s, const char *w)   // does s hold w?
{
    int n = strlen(w);
    for (; *s; s++)
        if (!memcmp(s, w, n))
            return 1;
    return 0;
}

enum { BUFSZ = 2400 };
char g_band[BUFSZ];                     // a band being drawn (and a buffer at other times)

// the home directory of the user who runs this, from /etc/passwd ("/" if none)
void home(char *dir)
{
    strcpy(dir, "/");
    int fd = open("/etc/passwd", O_RDONLY, 0);
    if (fd < 0)
        return;
    char *b = g_band;                   // (free while nothing is drawn)
    int n = read(fd, b, 1024);
    close(fd);
    if (n <= 0)
        return;
    b[n] = 0;
    char *l = b;
    while (*l) {
        char *e = strchr(l, '\n');
        if (e)
            *e = 0;
        char *f[7];
        int k = 0;
        f[0] = l;
        for (char *c = l; *c && k < 6; c++)
            if (*c == ':') {
                *c = 0;
                f[++k] = c + 1;
            }
        if (k == 6 && atoi(f[2]) == getuid()) {
            scpy(dir, f[5], 48);
            break;
        }
        if (!e)
            break;
        l = e + 1;
    }
}

int u16(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

int memk()                              // the machine's RAM in K
{
    char b[64];
    if (sysinfo(SI_MEM, 0, b) < 0)
        return 0;
    return u16(b);
}

int load(int force)
{
    if (geteuid()) {
        printf("desk: only root loads the desktop's module\n");
        return 1;
    }
    if (!force && memk() < 1024) {
        printf("desk: the desktop needs 1MB of RAM or more (this machine has %dK)\n", memk());
        return 1;
    }
    int fd = open(g_mod, O_RDONLY, 0);
    char *m = (char *)malloc(1200);
    int n = fd < 0 ? -1 : read(fd, m, 1200);
    if (fd >= 0)
        close(fd);
    if (n < 7 || m[0] != 'L' || m[1] != 'M' || m[2] != 1) {
        printf("desk: no module %s\n", g_mod);
        return 1;
    }
    int size = u16(m + 3), nrel = u16(m + 5);
    char *code = m + 7 + 2 * nrel;
    // the module is linked to the kernel's addresses: built for this one? (its stamp at +9, the
    // kernel's at #0040, tools/kstamp.py; a kernel older than the stamp would take any module)
    if (code[9] != 'K' || code[10] != 'S' || u16(code + 11) != u16((const char *)0x40)) {
        printf("desk: %s was built for another kernel: install the desk package of this system\n", g_mod);
        return 1;
    }
    int base = desk_sys(0, 0, 0, ((size + 255) >> 8) << 8);
    if (base == -1) {
        printf("desk: no memory for the module\n");
        return 1;
    }
    int page = ((unsigned)base >> 8) - 0x40;
    for (int i = 0; i < nrel; i++)
        code[u16(m + 7 + 2 * i)] += page;
    for (int i = 0; i < size; i++) {
        g_buf[g_fill++] = code[i];
        if (g_fill == 128 && flush())
            break;
    }
    if (flush() || desk_sys(2, 0, 0, 0) < 0) {
        printf(errno == ENOEXEC ? "desk: the module was built for another kernel\n" : "desk: the kernel took no module\n");
        return 1;
    }
    // at every boot from now on: /etc/rc gets the line, if a system older than the desktop
    // does not have it (the package runs desk -k when it is installed)
    fd = open("/etc/rc", O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, m, 1199);
    if (fd >= 0)
        close(fd);
    m[n > 0 ? n : 0] = 0;
    if (!has(m, "desk -k")) {
        fd = open("/etc/rc", O_WRONLY | O_APPEND, 0);
        if (fd >= 0) {
            const char *line = "[ -f /usr/bin/desk ] && desk -k\n";
            write(fd, line, strlen(line));
            close(fd);
        }
    }
    return 0;
}

// ---- the picture --------------------------------------------------------------------------
enum { P0 = 0x00, P1 = 0xF0, P2 = 0x0F, P3 = 0xFF };    // a byte of four pixels of pen 0-3
enum { VW = 80, VH = 189, TBY = 189, TBH = 11 };       // the screen above the taskbar, the taskbar
enum { DH = VH, LPB = 200, STRIDE = VW };              // the desktop is the screen above the taskbar
                                        // (lines; lines a bank; the bytes of a line of the screen)
// Its columns, of four pixels: DW. Mode 1 has 80. In Mode 0 (plan item 170: "mode 0" in ~/.deskrc,
// which Settings writes) a pixel is twice as wide and the screen holds 40. Everything is drawn as
// ever, into bands of Mode 1's bytes in the same four pens, and so are the windows' pictures;
// pic.asm makes two bytes of the screen of each on its way there (p_out). A window may then be
// wider than the desktop (VW at most): its title moves it to the left to show the rest.
int g_m0;                               // 1: Mode 0
int g_dw = VW;
int g_tbw = 13, g_tbd = VW - 15;        // the taskbar: a window's button, where the desktops' are
int g_remode;                           // 1: Settings chose the other mode (the main loop opens it)
#define DW g_dw
char g_bank[16];                        // the text bank, the windows' pictures', the screen's,
                                        // &bank_set, &cur_bank
int g_tbank;                            // the text bank: what grids and menus hold
enum { NWB = 4 };                       // banks for the windows' own pictures, at most
char g_wb[NWB];
int g_nwb;
int g_pic;                              // the routines (pic.asm) in memory
enum { x0 = 0, y0 = 0 };                // where the screen is on the desktop: the same place
int g_bg = P1;                          // the desktop's byte: one pen (~/.deskrc: background)
int g_shown = 1;                        // the picture is on the screen (not another console)

void pput(int bank, int at, const char *from, int w, int h)
{
    desk_call(g_pic + 3, bank, at, (int)from, w, h);
}

void pmove(int at, int from, int w, int h, int back)
{
    desk_call(g_pic + 9, at, from, w, h, back);
}

// the text bank (#4000-#7EFF): the menus of window i at #4000 + 256 i (4 of 64 bytes), then the
// text of grids, NG slots of 2048 bytes (80x25 at most)
enum { NG = 6, TB_GRID = 0x4C00 };
char g_gown[NG];                        // 1: the slot is a grid's

void tget(int at, char *to, int n)
{
    desk_call(g_pic + 12, g_tbank, at, (int)to, n, 0);
}

void tput(int at, const char *from, int n)
{
    pput(g_tbank, at, from, n, 1);
}

// (A place on the screen is given to pic.asm as a column + 256 * a line: its p_sat makes the
// address of it, which scr_at did here, a copy in every part.)

int setup_pic()
{
    // pic.asm's code runs where it is, in desk's data (plan item 128: a copy at a whole page of the
    // heap took 2.7K more of desk's 86 pages, and with the Greek routines there was no room for it).
    // tools/mkblob.py lists the high bytes of its own addresses, each by how far it is from the
    // one before; each is the second byte of a word, to which the code's address is added.
    unsigned a = (unsigned)pic_code;
    char *q = (char *)a, *h = q - 1;
    for (int i = 0; i < pic_nrel; i++) {
        h += pic_gap[i];
        *(unsigned *)h += a;
    }
    int nb = 1;                         // (the text bank)
    g_tbank = g_bank[nb - 1] & 255;
    for (int i = 0; i < g_nwb; i++)     // then the windows' pictures'
        g_wb[i] = g_bank[nb + i];
    nb += g_nwb;
    q[18] = g_bank[nb + 1];             // &bank_set
    q[19] = g_bank[nb + 2];
    q[20] = g_bank[nb + 3];             // &cur_bank
    q[21] = g_bank[nb + 4];
    q[22] = g_bank[nb];                 // the screen
    q[23] = STRIDE;
    q[24] = STRIDE >> 8;
    q[33] = g_m0;
    q[25] = (int)font4;
    q[26] = (int)font4 >> 8;
    g_pic = a;
    return 0;
}

// ---- windows ------------------------------------------------------------------------------
enum { NW = 12, NC = 10, TH = 10, MH = 9 };    // windows, controls in one, the title bar's lines,
                                                // the menu bar's
enum { W_FREE, W_HIDDEN, W_AWAY, W_SHOWN, W_MENU };    // W_AWAY: shown, on another desktop than g_ws
enum { PM = -5 };                       // kf of a menu of programs (the start menu, a category's)
enum { C_LABEL = 1, C_BUTTON, C_FIELD, C_LIST, C_GRID, C_ICON, C_SCROLL, C_IMAGE };
enum { I_UP, I_DOWN, I_LEFT, I_RIGHT, I_CLOSE, I_FOLDER, I_FILE, I_TERMINAL, I_NOTEPAD, I_SETTINGS,
       I_TASKS, I_INFO, I_HELLO, I_OK, I_WARN, I_DISK, I_HOME, I_LEAVE, I_WINDOW, I_PLAY };
enum { TXT = 34, LMAX = 24, ITW = 22, NLB = 4 };    // a text; a list's items, their width; lists at once
struct Ctl {
    char kind, id, x, y, w, down;       // down: a button held; a list's or a grid's rows
    char top, lb, n;                    // a list: the first shown, its block, its items; a grid: its
                                        // cursor's row (255: none), its slot, the cursor's column;
                                        // a picture: lb its store (g_ib; NI: none), text[0] to
                                        // text[1] its lines to draw again
    int sel;                            // the line chosen, -1 none (a char is unsigned in lcc)
    char text[TXT];                     // a label's, a button's, a field's (up to 32 characters);
                                        // a grid: the rows to draw again, text[0] to text[1]
};
struct Win {
    char state, cid, nctl;              // cid: the program's number for it (1-15); a menu that
                                        // drops from a window: that window + 1 (0: the start menu)
    char nmenu;                         // the menus of its menu bar (0-4)
    int kf;                             // the field typed in, -1 none; a menu dropped: which
    int pid;
    int dirty;                          // controls changed by messages, drawn when none wait (a bit each)
    int x, y, w, h;
    char title[26];
    Ctl ctl[NC];
    char pb;                            // its own picture: in bank g_wb[pb - 1] at pat; 0 none
    char stale;                         // that picture is behind what the screen shows (a window
                                        // in front changes on the screen alone; pic_fresh)
    int pat;
    char ws;                            // the desktop it is on, 0-3 (g_ws: the one on the screen)
    char min;                           // minimized: W_HIDDEN, on the taskbar of its desktop
    char pad[12];                       // (512 bytes: g_win[i] is a shift, not a call of __mul)
};
Win g_win[NW];
int g_ws;                               // the desktop on the screen, 0-3 (four of the screen's size: a
                                        // window remembers which it is on, nothing more is kept)
int g_dirty;                            // some window has dirty controls (the main loop looks only then)
int g_more;                             // 1: the last message scrolled a grid: its new rows are on their
                                        // way (plan item 131); 2: a styled grid's row got its text,
                                        // and its styles (or the cursor) follow: drawn at once, the
                                        // row was drawn twice (a page of Markdown, plan item 147)
long g_dsince;                          // since when
long g_drawn;                           // when the controls that changed were last drawn
char g_items[NLB * LMAX * ITW];         // the lines of the lists, a block of LMAX for each
char g_lbown[NLB];                      // 1: the block is a list's

char *item(Ctl *c, int i)
{
    return g_items + (c->lb * LMAX + i) * ITW;
}
// A picture a program shows (ctl_image of desk.h, a GIF in Web: plan item 169) is kept in the banks
// of the windows' own pictures, beside them: NI at once, each in bank g_ib - 1 (0: free) at g_iat,
// g_isz bytes; one stays while its window is open (a window's own picture gives way to it).
enum { NI = 2 };
char g_ib[NI];
int g_iat[NI], g_isz[NI];
char g_z[NW];                           // the order: g_z[0] at the back
int g_nz;
int g_focus = -1;                       // the window in front with the keyboard

void grid_clean(Ctl *c)                 // no rows of a grid to draw again (see grid_part)
{
    char *t = c->text;
    t[0] = t[4] = 255;
    t[1] = t[5] = 0;
    memset(t + 6, 0, 28);
}

int ctop(Win *w)                        // where the controls begin, under the title and the menus
{
    return w->y + TH + (w->nmenu ? MH : 0);
}

int top()
{
    return g_nz ? g_z[g_nz - 1] : -1;
}

void z_out(int w)
{
    int j = 0;
    for (int i = 0; i < g_nz; i++)
        if (g_z[i] != w)
            g_z[j++] = g_z[i];
    g_nz = j;
}

void z_top(int w)
{
    z_out(w);
    g_z[g_nz++] = w;
}

// ---- drawing into a band ------------------------------------------------------------------
int bx, by, bw, bh;                     // the band: where on the desktop, how big
char g_tab[16];                         // a glyph's 4 pixels -> the byte, for the pens of the text

// (A grid's cells are pic.asm's from the font's rows, which are masks: tools/mkfont4.py. The tables
// of each style's bytes and the glyphs kept drawn for plain cells, 760 bytes, are gone: plan item 168.)
int g_pfg = -1, g_pbg;                  // the pens g_tab holds


void pens(int fg, int bg);

// a rectangle of one byte, clipped to the band
void bfill(int x, int y, int w, int h, int byte)
{
    if (x < bx) { w -= bx - x; x = bx; }
    if (y < by) { h -= by - y; y = by; }
    if (x + w > bx + bw) w = bx + bw - x;
    if (y + h > by + bh) h = by + bh - y;
    if (w <= 0 || h <= 0)
        return;
    desk_call(g_pic + 6, (int)(g_band + (y - by) * bw + (x - bx)), byte, w, h, bw);     // (pic.asm's rfill:
}                                       // a memset a line here)

// one column's pixels: keep is what stays of each byte, set what is added (a border)
void bcol(int x, int y, int h, int keep, int set)
{
    if (x < bx || x >= bx + bw)
        return;
    if (y < by) { h -= by - y; y = by; }
    if (y + h > by + bh) h = by + bh - y;
    char *p = g_band + (y - by) * bw + (x - bx);
    if (h > 0)                          // (pic.asm's col: the frames of every window and control)
        desk_call(g_pic + 44, (int)p, h, (keep & 255) | set << 8, bw, 0);
}

// UTF-8 (plan item 116): the next character of *s, which moves past it; a byte that does not
// begin a whole sequence is a character of its own
int u8next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    int c = p[0];
    if (c >= 0xC2 && c < 0xE0 && (p[1] & 0xC0) == 0x80) {
        *s += 2;
        return (c & 31) << 6 | (p[1] & 63);
    }
    if (c >= 0xE0 && c < 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *s += 3;
        return (c & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63);
    }
    *s += 1;
    return c;
}

// (A Greek letter's glyph, after the 95 of ASCII in font4: pic.asm's p_grk, tools/mkfont4.py.)

// text in the 4x8 font, in the pens of pens(), at most n characters (UTF-8: Greek letters drawn,
// other characters past ASCII a ?)
void btext(int x, int y, const char *s, int n)
{
    int r0 = y < by ? by - y : 0, r1 = y + 8 > by + bh ? by + bh - y : 8;
    if (r0 >= r1)
        return;
    if (g_pfg < 0)                      // (no pens() yet)
        pens(1, 0);
    if (x < bx && n > 0) {              // (left of the band: pic.asm's skip)
        int k = desk_call(g_pic + 62, (int)s, bx - x < n ? bx - x : n, 0, 0, 0);
        s += k & 255;
        k = (k >> 8) & 255;
        x += k;
        n -= k;
    }
    if (n > bx + bw - x)
        n = bx + bw - x;
    char *at = g_band + (y + r0 - by) * bw + (x - bx);
    int rows = r1 - r0, line = bw;
    for (; n > 0 && *s; n--, at++) {
        if ((*s & 255) >= 32) {         // ASCII and Greek letters: pic.asm's btext, glyphs straight
            int k = desk_call(g_pic + 41, (int)at, (int)s, n | rows << 8, line | r0 << 8, (int)g_tab);
            int cells = k & 255;        // from the font (the loop of C, and the glyphs it kept for
            s += cells + (k >> 8);      // one pair of pens, took most of a window's time; a Greek
            at += cells;                // letter is two bytes: the high byte counts them)
            n -= cells;
            if (n <= 0 || !*s)
                break;
        }
        int c = u8next(&s) - 32;
        if (c < 0 || c > 94)
            c = '?' - 32;
        const unsigned char *f = font4 + (c << 3) + r0;
        char *p = at;
        for (int r = rows; r > 0; r--, p += line)
            *p = g_tab[(*f++ & 7) << 1];        // (the font's row: -xxx-xxx)
    }
}

// (here, after btext: with what draws a window, in one part of the program)
void pens(int fg, int bg)
{
    if (fg == g_pfg && bg == g_pbg)     // (the same as the last time: most labels and buttons)
        return;
    g_pfg = fg;
    g_pbg = bg;
    // (pic.asm: the loop of C took 4 ms; titles, buttons and labels change pens all the time. The
    // loops of C that stood here and in bcol for a desk without pic.asm are gone: it runs where
    // it lies since plan item 128, and cannot be missing.)
    desk_call(g_pic + 38, (int)g_tab, fg, bg, 0, 0);
}

void bframe(int x, int y, int w, int h)  // a black line around a rectangle
{
    bfill(x, y, w, 1, P1);
    bfill(x, y + h - 1, w, 1, P1);
    bcol(x, y, h, 0x77, 0x80);
    bcol(x + w - 1, y, h, 0xEE, 0x10);
}

void bicon(int x, int y, int k);

char g_row[82];                         // a row of a grid's text
char g_rowa[82];                        // a styled grid's row of styles
enum { GA_GREEK = 16 };                 // in a styled grid's styles: the cell's character c is Greek
                                        // letter c - 32 (bit 7: inverse), from UTF-8 (grid_put)

// a grid: the rows that meet the band, by pic.asm's grows, from the text bank: the cells in their
// styles, the underlines, the icons, the chosen row and the cursor. Rows that are whole in the band
// go in one call; one that the band cuts (a window drawn in bands) in a call of its own, which
// draws the lines of it that the band holds. (All of this was C, a call to pic.asm for each run of
// cells of one style: 5 ms of C a row, and the cells with a style from a table at 300 microseconds
// each. A row of 56 cells with styles took desk 59 ms from message to screen, now 32: plan item 168.)
void draw_grid(Ctl *c, int x, int y)
{
    int cols = c->w, rows = c->down;
    int c0 = x < bx ? bx - x : 0, c1 = x + cols > bx + bw ? bx + bw - x : cols;
    if (c0 >= c1)
        return;
    int rf = by > y ? (by - y) / 7 : 0, rl = (by + bh - 1 - y) / 7 + 1;   // (the rows that meet the
    if (rl > rows)                                                      // band: one, when a key
        rl = rows;                                                      // changed one)
    int par[14];
    par[2] = c1 - c0;
    par[5] = cols;
    par[6] = bw;
    par[8] = g_tbank;
    par[10] = c->text[2] ? (int)icons : 0;      // (characters 1-31: only in a grid that has had any)
    par[11] = (int)icon_mask;
    par[12] = NICON;
    int cc = c->n, top = c->top;                // the cursor: its cell, if that is among those drawn
    par[13] = cc - c0;
    if (cc < c0 || cc >= c1)
        top = 255;
    int at = TB_GRID + c->lb * 2048 + c0, sat = c->text[3] ? TB_GRID + ((c->text[3] & 255) - 1) * 2048 + c0 : 0;
    for (int r = rf, n; r < rl; r += n) {
        int ry = y + r * 7;
        int r0 = ry < by ? by - ry : 0, r1 = ry + 7 > by + bh ? by + bh - ry : 7;
        n = 1;
        if (!r0 && r1 == 7) {                   // whole rows from here: as many as the band holds
            n = (by + bh - ry) / 7;
            if (n > rl - r)
                n = rl - r;
        }
        par[0] = (int)(g_band + (ry + r0 - by) * bw + x + c0 - bx);
        par[1] = at + r * cols;
        par[3] = n;
        par[4] = r0 | r1 << 8;
        par[7] = sat ? sat + r * cols : 0;
        par[9] = (c->sel >= r && c->sel < r + n ? c->sel - r : 255) | (top >= r && top < r + n ? top - r : 255) << 8;
        desk_call(g_pic + 53, (int)par, 0, 0, 0, 0);
        if (c->text[2] && r1 - r0 < 7) {        // the icons of a row the band cuts: bicon clips them
            tget(at + r * cols, g_row, c1 - c0);
            for (int i = 0; i < c1 - c0; i++)
                if (g_row[i] > 0 && g_row[i] < 32)
                    bicon(x + c0 + i, ry, g_row[i] - 1);
        }
    }
}

// icon k (8x7, icons.h) at x, y: its pixels over what is there
void bicon(int x, int y, int k)
{
    if (k < 0 || k >= NICON || y + 7 <= by || y >= by + bh || x + 2 <= bx || x >= bx + bw)
        return;                         // (not in the band: most of a window's icons, a row drawn)
    const unsigned char *d = icons + k * 14, *m = icon_mask + k * 14;
    if (x >= bx && x + 2 <= bx + bw && y >= by && y + 7 <= by + bh) {    // all of it: pic.asm
        desk_call(g_pic + 47, (int)(g_band + (y - by) * bw + x - bx), (int)d, (int)m, bw, 0);
        return;
    }
    for (int r = 0; r < 7; r++, d += 2, m += 2) {
        int yy = y + r;
        if (yy < by || yy >= by + bh)
            continue;
        char *p = g_band + (yy - by) * bw + x - bx;
        if (x >= bx && x < bx + bw)
            p[0] = (p[0] & ~m[0]) | d[0];
        if (x + 1 >= bx && x + 1 < bx + bw)
            p[1] = (p[1] & ~m[1]) | d[1];
    }
}

// a scroll bar, 2 columns wide and h lines high: the up and down arrows, the track, and on it
// the thumb, for `shown` of `total` lines from `top`
int bar_thumb(int h, int top, int total, int shown, int *len)   // the thumb's line in the bar
{
    int th = h - 16;
    if (th <= 0 || total <= shown || total <= 0) {
        *len = 0;
        return 0;
    }
    int n = (int)((long)th * shown / total);
    if (n < 3) n = 3;
    if (n > th) n = th;
    *len = n;
    int t = top > total - shown ? total - shown : top;
    return 8 + (int)((long)(th - n) * t / (total - shown));
}

void draw_bar(int x, int y, int h, int top, int total, int shown)
{
    bfill(x, y, 2, h, P0);
    int len, at = bar_thumb(h, top, total, shown, &len);
    if (len)
        bfill(x, y + at, 2, len, P2);
    bicon(x, y + 1, I_UP);
    bicon(x, y + h - 8, I_DOWN);
    bfill(x, y + 8, 2, 1, P1);
    bfill(x, y + h - 9, 2, 1, P1);
    bcol(x, y, h, 0x77, 0x80);          // a line on its left
}

// where a click on a bar of h lines is, y from its top: 1 up, 2 down, 3 a page up, 4 a page down
int bar_hit(int y, int h, int top, int total, int shown)
{
    if (y < 8)
        return 1;
    if (y >= h - 8)
        return 2;
    int len, at = bar_thumb(h, top, total, shown, &len);
    return y < at ? 3 : y >= at + len ? 4 : 0;
}

int get16(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

void set_stride(int s);

// h lines of w bytes kept in a bank at `at` (a window's own picture, a program's), which are the
// rectangle at x, y of the desktop: what the band holds of them, into the band
void bcopy(int bank, int at, int x, int y, int ww, int hh)
{
    int ax = x > bx ? x : bx, ay = y > by ? y : by;
    int ex = x + ww < bx + bw ? x + ww : bx + bw, ey = y + hh < by + bh ? y + hh : by + bh;
    if (ax >= ex || ay >= ey)
        return;
    set_stride(ww);
    desk_call(g_pic + 12, bank, at + (ay - y) * ww + (ax - x), (int)(g_band + (ay - by) * bw + (ax - bx)),
              (ex - ax) | bw << 8, ey - ay);
    set_stride(STRIDE);
}

void draw_ctl(Win *w, int k)
{
    Ctl *c = &w->ctl[k];
    int x = w->x + c->x, y = ctop(w) + c->y;
    if (c->kind == C_GRID) {
        draw_grid(c, x, y);
        return;
    }
    if (c->kind == C_LABEL) {
        pens(1, 0);
        btext(x, y, c->text, w->w - c->x - 1);
    } else if (c->kind == C_BUTTON) {
        bfill(x, y, c->w, 12, c->down ? P2 : P0);
        bframe(x, y, c->w, 12);
        int n = strlen(c->text);
        if (n > c->w - 2)
            n = c->w - 2;
        pens(1, c->down ? 2 : 0);
        btext(x + (c->w - n) / 2, y + 2, c->text, n);
    } else if (c->kind == C_ICON) {
        if (c->down)
            bfill(x, y, 2, 7, P2);
        bicon(x, y, c->n);
    } else if (c->kind == C_SCROLL) {
        draw_bar(x, y, c->down, get16(c->text), get16(c->text + 2), get16(c->text + 4));
        bframe(x, y, 2, c->down);
    } else if (c->kind == C_IMAGE) {    // a picture: the lines of it that have come, from the bank
        if (c->lb == NI)                // (no memory for it: a box)
            bframe(x, y, c->w, c->down & 255);
        else
            bcopy(g_wb[g_ib[c->lb] - 1], g_iat[c->lb], x, y, c->w, c->top & 255);
    } else if (c->kind == C_FIELD) {
        bfill(x, y, c->w, 12, P0);
        bframe(x, y, c->w, 12);
        const char *t = c->text;        // (UTF-8: a column a character)
        int n = 0, vis = c->w - 3;
        for (const char *q = t; *q; q++)
            n += (*q & 0xC0) != 0x80;
        int off = n > vis ? n - vis : 0;
        for (int j = off; j > 0; j--)
            u8next(&t);
        pens(1, 0);
        btext(x + 1, y + 2, t, vis);
        if (w->kf == k && &g_win[g_focus] == w)            // the cursor, where typing goes
            bfill(x + 1 + n - off, y + 9, 1, 1, P1);
        bfill(x + 1, y + 11, c->w - 2, 1, P1);
    } else if (c->kind == C_LIST) {
        int rows = c->down, h = rows * 9 + 2, more = c->n > rows;
        int tw = c->w - 2 - (more ? 2 : 0);
        bfill(x, y, c->w, h, P0);
        bframe(x, y, c->w, h);
        for (int r = 0; r < rows && c->top + r < c->n; r++) {
            int at = c->top + r, yy = y + 1 + r * 9;
            if (at == c->sel)
                bfill(x + 1, yy, tw, 9, P2);
            pens(1, at == c->sel ? 2 : 0);
            char *t = item(c, at);
            if (t[0] > 0 && t[0] < 32) {        // an icon first
                bicon(x + 1, yy + 1, t[0] - 1);
                btext(x + 4, yy + 1, t + 1, tw - 3);
            } else
                btext(x + 1, yy + 1, t, tw);
        }
        if (more)                       // its scroll bar
            draw_bar(x + c->w - 3, y + 1, h - 2, c->top, c->n, rows);
    }
}

// the title of menu m of window i (up to 12 characters): its length
int menu_title(int i, int m, char *t)
{
    tget(0x4000 + i * 256 + m * 64, t, 13);
    int n = 0;
    while (n < 12 && t[n] && t[n] != '|')
        n++;
    t[n] = 0;
    return n;
}

int ctl_h(Ctl *c);

void draw_pm(Win *w);

void draw_win(int i)
{
    Win *w = &g_win[i];
    if (w->x >= bx + bw || w->x + w->w <= bx || w->y >= by + bh || w->y + w->h <= by)
        return;
    if (w->state == W_MENU && w->kf == PM) {
        draw_pm(w);
        return;
    }
    if (w->state == W_MENU) {
        bfill(w->x, w->y, w->w, w->h, P0);
        bframe(w->x, w->y, w->w, w->h);
        pens(1, 0);
        for (int k = 0; k < w->nctl; k++) {
            Ctl *c = &w->ctl[k];
            if (c->down) {
                bfill(w->x + 1, w->y + 2 + 10 * k, w->w - 2, 10, P2);
                pens(1, 2);
            }
            if (c->n) {                 // an icon before it
                bicon(w->x + 1, w->y + 3 + 10 * k, c->n - 1);
                btext(w->x + 4, w->y + 3 + 10 * k, c->text, w->w - 5);
            } else
                btext(w->x + 2, w->y + 3 + 10 * k, c->text, w->w - 3);
            pens(1, 0);
        }
        return;
    }
    for (int k = 0; k < w->nctl; k++) {     // a band that lies in a grid (rows of it that changed):
        Ctl *c = &w->ctl[k];                // the grid alone, which draws every cell (the window
        int cx = w->x + c->x, cy = ctop(w) + c->y;      // under it was filled and framed first)
        if (c->kind == C_GRID && cx <= bx && cy <= by && cx + c->w >= bx + bw && cy + c->down * 7 >= by + bh) {
            draw_ctl(w, k);
            return;
        }
    }
    if (w->y + TH > by) {               // the title bar (not when a row below it is drawn)
        int act = i == g_focus;
        bfill(w->x, w->y, w->w, TH, act ? P2 : P3);
        pens(act ? 1 : 0, act ? 2 : 3);
        btext(w->x + 2, w->y + 1, w->title, w->w - 13);
        bfill(w->x + w->w - 9, w->y + 1, 2, 8, P0);          // minimize
        bicon(w->x + w->w - 9, w->y + 2, I_DOWN);
        bfill(w->x + w->w - 6, w->y + 1, 2, 8, P0);          // to the next desktop
        bicon(w->x + w->w - 6, w->y + 2, I_RIGHT);
        bfill(w->x + w->w - 3, w->y + 1, 2, 8, P0);          // the close box
        bicon(w->x + w->w - 3, w->y + 2, I_CLOSE);
    }
    bfill(w->x, w->y + TH, w->w, w->h - TH, P0);
    bframe(w->x, w->y, w->w, w->h);
    bfill(w->x, w->y + TH - 1, w->w, 1, P1);
    if (w->nmenu) {                     // the menu bar: the titles
        int y = w->y + TH;
        if (y + MH > by && y < by + bh) {
            pens(1, 0);
            int x = w->x + 1;
            for (int m = 0; m < w->nmenu; m++) {
                char t[14];
                int n = menu_title(i, m, t);
                btext(x + 1, y, t, w->x + w->w - x - 2);
                x += n + 2;
            }
            bfill(w->x, y + MH - 1, w->w, 1, P1);
        }
    }
    for (int k = 0; k < w->nctl; k++) {     // the controls that meet the band
        Ctl *c = &w->ctl[k];
        int cy = ctop(w) + c->y, cx = w->x + c->x;
        int cw = c->kind == C_LABEL ? w->w - c->x : c->kind == C_ICON ? 2 : c->w;
        if (cy >= by + bh || cy + ctl_h(c) <= by || cx >= bx + bw || cx + cw <= bx)
            continue;
        draw_ctl(w, k);
    }
}

// ---- each window's own picture (desktop.md section 10) -------------------------------------
// A shown window that fits a bank (16128 bytes) gets a picture of its own in the banks after the
// text bank, when the module could give those (desk asks for them while 256K and more stay free).
// Its controls are drawn into it, and the desktop's picture is made of copies of the windows'
// pictures, so a window brought to the front or moved costs copies, not drawing. When the banks are
// full, the windows furthest back give theirs up first; a window without one is drawn from its
// description, as before.
enum { PB_END = 0x7F00 };

void set_stride(int s)                  // the line of the picture pic.asm copies to or from
{
    char *q = (char *)g_pic;
    q[23] = s;
    q[24] = s >> 8;
}

// (A program's pictures, g_ib, are kept in these banks too: where a window's picture goes, none is.)
// (ints are 16 bits: #7904 + 14596 is negative, so the sums are kept under #7F00 by asking
// how much room is left, never adding past it)
int pic_fit(int b, int size)            // a place in bank b for size bytes, 0 none
{
    int at = 0x4000, moved = 1;
    while (moved) {
        if (size > PB_END - at)
            return 0;
        moved = 0;
        for (int i = 0; i < NW; i++) {
            Win *w = &g_win[i];
            if (w->pb != b + 1)
                continue;
            int e = w->pat + w->w * w->h;
            if (w->pat < at + size && e > at) {
                at = e;
                moved = 1;
            }
        }
        for (int k = 0; k < NI; k++)
            if (g_ib[k] == b + 1 && g_iat[k] < at + size && g_iat[k] + g_isz[k] > at) {
                at = g_iat[k] + g_isz[k];
                moved = 1;
            }
    }
    return at;
}

int img_get(int size)                   // a store of size bytes for a picture: which, NI none
{
    int k = 0;
    while (k < NI && g_ib[k])
        k++;
    if (k == NI || !g_nwb)
        return NI;
    for (;;) {
        for (int b = 0; b < g_nwb; b++) {
            int at = pic_fit(b, size);
            if (at) {
                g_ib[k] = b + 1;
                g_iat[k] = at;
                g_isz[k] = size;
                return k;
            }
        }
        int v = -1;                     // no room: the window furthest back gives its picture up
        for (int z = 0; z < g_nz && v < 0; z++)
            if (g_win[g_z[z]].pb)
                v = g_z[z];
        if (v < 0)
            return NI;
        g_win[v].pb = 0;
    }
}

int pic_get(int i)                      // window i's picture: 1 it has one, 2 a new one, 0 none
{
    Win *w = &g_win[i];
    if (w->pb)
        return 1;
    if (!g_nwb || w->state != W_SHOWN || w->h > 16128 / w->w)
        return 0;
    int size = w->w * w->h;
    for (;;) {
        for (int b = 0; b < g_nwb; b++) {
            int at = pic_fit(b, size);
            if (at) {
                w->pb = b + 1;
                w->pat = at;
                w->stale = 0;           // (the caller paints it all)
                return 2;
            }
        }
        int v = -1;                     // no room: the one furthest back gives its up
        for (int k = 0; k < g_nz && v < 0; k++)
            if (g_z[k] != i && g_win[g_z[k]].pb)
                v = g_z[k];
        if (v < 0)
            return 0;
        g_win[v].pb = 0;
    }
}

// the part x, y, w, h of window i drawn into its picture, in bands
void paint(int i, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    if (x < w->x) { ww -= w->x - x; x = w->x; }
    if (y < w->y) { hh -= w->y - y; y = w->y; }
    if (x + ww > w->x + w->w) ww = w->x + w->w - x;
    if (y + hh > w->y + w->h) hh = w->y + w->h - y;
    if (ww <= 0 || hh <= 0)
        return;
    int lines = BUFSZ / ww;
    if (lines > 200)
        lines = 200;
    for (int yy = y; yy < y + hh; yy += lines) {
        bx = x;
        by = yy;
        bw = ww;
        bh = y + hh - yy < lines ? y + hh - yy : lines;
        draw_win(i);
        set_stride(w->w);
        pput(g_wb[w->pb - 1], w->pat + (by - w->y) * w->w + (bx - w->x), g_band, bw, bh);
        set_stride(STRIDE);
    }
}

// a window's picture drawn again whole if it is behind: before anything copies from it
void pic_fresh(int i)
{
    Win *w = &g_win[i];
    if (w->pb && w->stale) {
        w->stale = 0;
        paint(i, w->x, w->y, w->w, w->h);
    }
}

// window i's picture into the band, where they meet
void wcopy(int i)
{
    Win *w = &g_win[i];
    bcopy(g_wb[w->pb - 1], w->pat, w->x, w->y, w->w, w->h);
}

// ---- a rectangle of the desktop, drawn into the picture and shown -------------------------
int g_ptr_on;
int g_ux, g_uy;                         // where the pointer is shown: its byte across, its line
void ptr_hide();
void ptr_show();
void ptr_poll();
void band_show(int more, int fill);

// The desktop has no picture of its own (it had one, a bank that every band was copied to as well
// as to the screen: a tenth of all drawing, plan item 147): what the screen shows is made of the
// windows' pictures and descriptions each time, and on another console nothing is drawn.
void redraw(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > DW) w = DW - x;
    if (y + h > DH) h = DH - y;
    if (w <= 0 || h <= 0 || !g_shown)
        return;
    int lines = BUFSZ / w;
    if (lines > 200)
        lines = 200;
    for (int k = 0; k < g_nz; k++) {   // (pictures to copy from: up to date first)
        Win *o = &g_win[g_z[k]];
        if (o->stale && o->state >= W_SHOWN && o->x < x + w && x < o->x + o->w && o->y < y + h && y < o->y + o->h)
            pic_fresh(g_z[k]);
    }
    for (int yy = y; yy < y + h; yy += lines) {
        bx = x;
        by = yy;
        bw = w;
        bh = y + h - yy < lines ? y + h - yy : lines;
        int k0 = -1, any = 0;           // the window furthest in front that is over all of the band:
        for (int k = 0; k < g_nz; k++) {    // neither the desktop nor the windows behind it are drawn
            Win *o = &g_win[g_z[k]];
            if (o->state < W_SHOWN || o->x >= bx + bw || o->x + o->w <= bx || o->y >= by + bh || o->y + o->h <= by)
                continue;
            any = 1;
            if (o->x <= bx && o->y <= by && o->x + o->w >= bx + bw && o->y + o->h >= by + bh)
                k0 = k;
        }
        if (!any) {                     // no window in it: the desktop's colour, on the screen itself
            band_show(yy + lines < y + h, 1);
            continue;
        }
        if (k0 < 0) {                   // the desktop: one colour (the band at once)
            memset(g_band, g_bg, bw * bh);
            k0 = 0;
        }
        for (int k = k0; k < g_nz; k++) {
            int j = g_z[k];
            if (g_win[j].state < W_SHOWN)
                continue;
            if (g_win[j].pb)
                wcopy(j);
            else
                draw_win(j);
        }
        band_show(yy + lines < y + h, 0);
    }
}

// the band onto the screen (pic.asm's bshow: not read back from the picture); the pointer off
// only while a band under it is shown, and, between bands (more: more come), the mouse read
// (plan item 125: a window drawn whole took up to two seconds with Web loading, and the pointer
// stood still meanwhile)
void band_show(int more, int fill)       // (fill: not the band, the desktop's colour)
{
    if (!g_shown)
        return;
    int on = g_ptr_on && g_ux < bx - x0 + bw && bx - x0 < g_ux + 3 && g_uy < by - y0 + bh
             && by - y0 < g_uy + 10;
    if (on)
        ptr_hide();
    if (fill)
        desk_call(g_pic, bx + (by << 8), g_bg, bw, bh, 0);
    else
        desk_call(g_pic + 50, bx + (by << 8), (int)g_band, bw, bh, bw);
    if (on)
        ptr_show();
    if (more)
        ptr_poll();
}

void redraw_in(int i, int x, int y, int ww, int hh);

// window i drawn again whole: into its own picture, if it can have one, and onto the screen
void redraw_win(int i)
{
    Win *w = &g_win[i];
    w->stale = 0;
    w->dirty = 0;                       // (what messages changed is drawn with the rest: a window
    for (int k = 0; k < w->nctl; k++)   // shown after its rows came drew its grid twice)
        if (w->ctl[k].kind == C_GRID)
            grid_clean(&w->ctl[k]);
    redraw_in(i, w->x, w->y, w->w, w->h);
}

// the rectangle lies inside window i, and no window in front of i covers any of it
int in_front(int i, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    if (x < w->x || y < w->y || x + ww > w->x + w->w || y + hh > w->y + w->h)
        return 0;
    int k = 0;
    while (k < g_nz && g_z[k] != i)
        k++;
    for (k++; k < g_nz; k++) {
        Win *o = &g_win[g_z[k]];
        if (o->state >= W_SHOWN && o->x < x + ww && x < o->x + o->w && o->y < y + hh && y < o->y + o->h)
            return 0;
    }
    return 1;
}

// grid c of window i, in front and on the desktop, up by r rows: its pixels moved in the
// window's picture, the desktop's and on the screen, instead of drawing them all again. 0: it
// cannot be (covered, or partly off the desktop), and the caller draws it all.
int grid_up(int i, Ctl *c, int r)
{
    Win *w = &g_win[i];
    int gx = w->x + c->x, gy = ctop(w) + c->y, gw = c->w, gh = (c->down & 255) * 7, d = r * 7;
    if (w->state != W_SHOWN || gx < 0 || gy < 0 || gx + gw > DW || gy + gh > DH
        || !in_front(i, gx, gy, gw, gh))
        return 0;
    int n = gh - d;
    w->stale = 1;                       // the window's own picture: drawn again when something
                                        // will copy from it (pic_fresh), not moved at every scroll
    if (g_shown) {                      // the screen
        int on = g_ptr_on;
        if (on)
            ptr_hide();
        pmove(gx + (gy << 8), gx + ((gy + d) << 8), gw, n, 0);
        if (on)
            ptr_show();
    }
    return 1;
}

// a part of window i changed
void redraw_in(int i, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    int got = pic_get(i);
    if (got == 2) {                     // (a new picture: all of it)
        x = w->x;
        y = w->y;
        ww = w->w;
        hh = w->h;
    }
    if (x >= 0 && y >= 0 && x + ww <= DW && y + hh <= DH && in_front(i, x, y, ww, hh)) {
        // Nothing covers it: what is drawn into the band goes to the window's picture and the
        // screen as it is, without the other windows under it (a window opened was drawn into
        // its picture, read back from there and shown: now drawn and shown)
        int lines = BUFSZ / ww;
        if (lines > 200)
            lines = 200;
        for (int yy = y; yy < y + hh; yy += lines) {
            bx = x;
            by = yy;
            bw = ww;
            bh = y + hh - yy < lines ? y + hh - yy : lines;
            draw_win(i);
            if (got && !w->stale) {
                set_stride(w->w);
                pput(g_wb[w->pb - 1], w->pat + (by - w->y) * w->w + (bx - w->x), g_band, bw, bh);
                set_stride(STRIDE);
            }
            band_show(yy + lines < y + hh, 0);
        }
        return;
    }
    if (got && !w->stale)               // (a stale one is drawn whole by redraw)
        paint(i, x, y, ww, hh);
    redraw(x, y, ww, hh);
}

// ---- the taskbar --------------------------------------------------------------------------
int g_menu = -1;                        // the start menu's window, -1 closed
char g_clock[6];

int on_bar(Win *w)                      // a button on the taskbar: shown, or hidden on this desktop
{                                       // (minimized, or a program's window not shown yet)
    return w->state == W_SHOWN || w->state == W_HIDDEN && w->ws == g_ws && (w->pid || w->min);
}

// Across it: the start button (9 columns), a button for each window while there is room (g_tbw
// columns each: 13, 7 in Mode 0), the four desktops (8), the clock (5 and a column)
void taskbar()
{
    memset(g_band, P0, DW * TBH);       // (drawn in the band and shown from it, as a band is: in
    memset(g_band, P1, DW);             // Mode 0 too. A copy of it was kept, 880 bytes, for nothing)
    bx = 0; by = 0; bw = DW; bh = TBH;
    int st = g_menu >= 0 && !g_win[g_menu].cid;
    bfill(0, 1, 9, 10, st ? P1 : P2);
    pens(st ? 0 : 1, st ? 1 : 2);
    btext(1, 2, "LinCPC", 6);
    int x = 10;
    for (int k = 0; k < NW && x + g_tbw <= g_tbd; k++) {
        Win *w = &g_win[k];
        if (!on_bar(w))
            continue;
        int act = k == g_focus;
        bfill(x, 1, g_tbw, 10, act ? P1 : P0);
        bframe(x, 1, g_tbw, 10);
        pens(act ? 0 : 1, act ? 1 : 0);
        btext(x + 1, 2, w->title, g_tbw - 2);
        x += g_tbw + 1;
    }
    for (int d = 0; d < 4; d++) {       // the desktops, 1-4: the one on the screen black
        int on = d == g_ws, dx = g_tbd + 2 * d;
        bfill(dx, 1, 2, 10, on ? P1 : P0);
        bframe(dx, 1, 2, 10);
        pens(on ? 0 : 1, on ? 1 : 0);
        char n[2] = {(char)('1' + d), 0};
        btext(dx, 2, n, 1);
    }
    pens(1, 0);
    btext(DW - 6, 2, g_clock, 5);
    if (g_shown) {
        int on = g_ptr_on;
        if (on)
            ptr_hide();
        desk_call(g_pic + 50, TBY << 8, (int)g_band, DW, TBH, DW);
        if (on)
            ptr_show();
    }
}

// ---- the pointer --------------------------------------------------------------------------
int px = 160, py = 100;                 // on the screen, in pixels
const char *g_arrow[10] = {"1.....", "11....", "101...", "1001..", "10001.", "100001",
                           "100111", "101...", "11....", "1....."};
const char *g_hglass[10] = {"111111", "100001", "100001", "010010", "001100", "001100", "010010",
                            "110011", "111111", "111111"};
char g_ptr[4][60];                      // four shifts: 3 bytes x 10 lines of mask and picture
char g_hptr[4][60];                     // the same of the hourglass. (In Mode 0, of two pixels a
                                        // byte: two shifts of 4 bytes x 10 lines, in the same room)
int g_wait;                             // the hourglass is shown
char g_under[40];
int g_us;                               // the pointer's byte on the screen (g_ux: its column)

void ptr_make1(const char **shape, char *out)
{
    int ppb = g_m0 ? 2 : 4, nb = g_m0 ? 4 : 3, m = g_m0 ? 0xAA : 0x88;   // pixels a byte, bytes across,
    for (int s = 0; s < ppb; s++)                                       // the first pixel's bits
        for (int r = 0; r < 10; r++)
            for (int b = 0; b < nb; b++) {
                int mask = 0xFF, pic = 0;
                for (int i = 0; i < 6; i++) {
                    int at = i + s;
                    if (at / ppb != b || shape[r][i] == '.')
                        continue;
                    int j = at % ppb;
                    mask &= ~(m >> j);
                    if (shape[r][i] == '1')
                        pic |= 0x80 >> j;
                }
                *out++ = mask;          // (shift after shift, line after line)
                *out++ = pic;
            }
}

void ptr_make()
{
    ptr_make1(g_arrow, g_ptr[0]);
    ptr_make1(g_hglass, g_hptr[0]);
}

void ptr_show()
{
    if (!g_shown || g_ptr_on)           // (already there: shown again, what it kept as lying under
        return;                         // it was the pointer itself, left behind at its next move:
                                        // the mouse moved while the desktop was first drawn)
    int pw = g_m0 ? 4 : 3;              // (px counts Mode 1's pixels in both modes: a byte is four)
    g_us = px >> 2;
    g_ux = g_m0 ? g_us >> 1 : g_us;
    g_uy = py;
    int h = py + 10 > 200 ? 200 - py : 10;
    if (g_us + pw <= 80) {
        const char *p = g_wait ? g_hptr[0] : g_ptr[0];
        p += g_m0 ? (px & 2) * 40 : (px & 3) * 60;
        gfx_save(gfx_at(g_us, g_uy), g_under, pw, h);
        gfx_blitm(gfx_at(g_us, g_uy), p, pw, h);
        g_ptr_on = 1;
    }
}

void ptr_hide()
{
    if (!g_ptr_on)
        return;
    int h = g_uy + 10 > 200 ? 200 - g_uy : 10;
    if (g_shown)
        gfx_blit(gfx_at(g_us, g_uy), g_under, g_m0 ? 4 : 3, h);
    g_ptr_on = 0;
}

// the mouse, read between messages too (a Terminal pouring out output sends many): the pointer
// moves, and what the buttons did wait for the main loop
int g_mb;                               // the buttons: low byte now, high byte pressed since
char g_nokeys[10];                      // gfx_keys with none down
int g_moved;

void ptr_move(int dx, int dy)
{
    int nx = px + dx, ny = py + dy;
    if (nx < 0) nx = 0;
    if (nx > 319) nx = 319;
    if (ny < 0) ny = 0;
    if (ny > 199) ny = 199;
    if (nx != px || ny != py) {
        ptr_hide();
        px = nx;
        py = ny;
        ptr_show();
        g_moved = 1;
    }
}

void ptr_poll()
{
    int m[3];
    gfx_mouse(m);
    g_mb = (g_mb & 0xFF00) | m[2];
    if (m[0] || m[1])
        ptr_move(m[0], -m[1]);
}

// ~/.deskrc, which Settings writes: "pens A B C D" (colours 0-26), "background N" (the desktop's
// pen 0-3), "mode N" (the screen's: 0, or 1 as without the line); the lines "size" and "step" of a
// desktop larger than the screen (before plan item 115) are passed over
char g_inks[17] = {GFX_PASTEL_YELLOW, GFX_BLACK, GFX_ORANGE, GFX_BRIGHT_BLUE, 0, 0, 0, 0,
                   0, 0, 0, 0, 0, 0, 0, 0, GFX_BLACK};

int number_after(const char *b, const char *w, int *at)     // the numbers after a word, one by one
{
    int n = strlen(w);
    for (const char *p = b; *p; p++)
        if (!memcmp(p, w, n) && (p == b || p[-1] == '\n')) {
            p += n;
            for (int k = 0; k < *at; k++) {     // skip the ones taken already
                while (*p == ' ') p++;
                while (*p >= '0' && *p <= '9') p++;
            }
            while (*p == ' ') p++;
            if (*p < '0' || *p > '9')
                return -1;
            (*at)++;
            return atoi(p);
        }
    return -1;
}

void read_rc()
{
    char path[64], b[160];
    home(path);
    strcat(path, "/.deskrc");
    int fd = open(path, O_RDONLY, 0);
    int n = fd < 0 ? 0 : read(fd, b, 159);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    int at = 0;
    for (int k = 0; k < 4; k++) {
        int v = number_after(b, "pens ", &at);
        if (v >= 0 && v <= 26)
            g_inks[k] = v;
    }
    at = 0;
    int bg = number_after(b, "background ", &at);
    char pb[4] = {P0, P1, P2, P3};
    g_bg = pb[bg >= 0 && bg <= 3 ? bg : 1];
    at = 0;
    g_m0 = number_after(b, "mode ", &at) == 0;
    g_dw = g_m0 ? VW / 2 : VW;
    g_tbw = g_m0 ? 7 : 13;
    g_tbd = g_dw - 15;
}

void menu_close();

// ---- the programs: messages ---------------------------------------------------------------
int win_of(int pid, int cid)
{
    for (int i = 0; i < NW; i++)
        if (g_win[i].state != W_FREE && g_win[i].state != W_MENU && g_win[i].pid == pid
            && g_win[i].cid == cid)
            return i;
    return -1;
}

// a message to a program: kind, its window, a control, a value; then a text, if any
int tell(int pid, int kind, int a, int b, int v, const char *text)       // -1 and errno EAGAIN: its
{                                                                       // mailbox is full
    char m[62];
    m[0] = kind;
    m[1] = a;
    m[2] = b;
    m[3] = v;
    int n = 4;
    if (text) {
        scpy(m + 4, text, 58);
        n += strlen(m + 4) + 1;
    }
    return pid ? desk_sys(6, m, 0, (n << 8) | pid) : 0;
}

int ctl_h(Ctl *c)                       // a control's height in lines
{
    return c->kind == C_LIST ? c->down * 9 + 2 : c->kind == C_GRID ? c->down * 7
           : c->kind == C_SCROLL || c->kind == C_IMAGE ? c->down & 255 : c->kind == C_ICON ? 7
           : c->kind == C_LABEL ? 8 : 12;
}

void redraw_ctl(int i, int k)
{
    Win *w = &g_win[i];
    Ctl *c = &w->ctl[k];
    if (c->kind == C_GRID) {            // only its rows that changed
        int r0 = c->text[0] & 255, r1 = c->text[1] & 255;
        int c0 = c->text[4] & 255, c1 = c->text[5] & 255;
        char m[28];
        memcpy(m, c->text + 6, 28);
        grid_clean(c);
        if (c1 > (c->w & 255))
            c1 = c->w & 255;
        if (c->text[2] || c0 >= c1) {   // (icons are two cells wide: the whole rows)
            c0 = 0;
            c1 = c->w & 255;
        }
        if (w->state != W_SHOWN)
            w->stale = 1;
        else
            for (int r = r0, e; r <= r1; r = e + 1) {       // each run of rows that changed (rows
                e = r;                                      // from the 28th on: all up to the last)
                if (r < 28 && !m[r])
                    continue;
                while (e < r1 && (e > 26 || m[e + 1]))
                    e++;
                redraw_in(i, w->x + c->x + c0, ctop(w) + c->y + r * 7, c1 - c0, (e - r + 1) * 7);
            }
        return;
    }
    int y0 = 0, hh = ctl_h(c);
    if (c->kind == C_IMAGE) {           // a picture: the lines that came
        y0 = c->text[0] & 255;
        hh = (c->text[1] & 255) - y0 + 1;
        c->text[0] = 255;
        c->text[1] = 0;
        if (hh < 1)
            return;
    }
    if (w->state != W_SHOWN)            // (on another desktop or minimized: its picture is behind
        w->stale = 1;                   // from now, and good until now: plan item 147)
    else
        redraw_in(i, w->x + c->x, ctop(w) + c->y + y0, c->kind == C_LABEL ? w->w - c->x : c->w, hh);
}

// A grid's rows to be drawn again are a byte each from text[6] on (the first 28 rows), between
// the first, text[0], and the last, text[1]: the cell chosen in a sheet changes its row and the top
// line, and the rows between them were drawn too when only the first and the last were kept (plan
// item 148).
// Columns c0 to c1 - 1 of rows r0 to r1 of a grid to be drawn again: the rows in text[0] and
// text[1], the columns in text[4] and text[5] (one box round all that changed). A character typed
// is a box of two cells, the letter and the cursor: drawn as the whole row of 56 it was 16 ms of
// the 85 a key took desk (plan item 132).
void grid_part(Ctl *c, int r0, int r1, int c0, int c1)
{
    char *t = c->text;                  // (once: a row's text and its styles each come through here)
    if (r0 < (t[0] & 255))
        t[0] = r0;
    if (r1 > (t[1] & 255))
        t[1] = r1;
    if (c0 < (t[4] & 255))
        t[4] = c0;
    if (c1 > (t[5] & 255))
        t[5] = c1 > 255 ? 255 : c1;
    if (r0 == r1) {                     // (one row, nearly always)
        if (r0 < 28)
            t[6 + r0] = 1;
        return;
    }
    for (; r0 <= r1 && r0 < 28; r0++)
        t[6 + r0] = 1;
}

void grid_dirty(Ctl *c, int r0, int r1)  // rows r0 to r1 of a grid to be drawn again, whole
{
    grid_part(c, r0, r1, 0, 255);
}

void grid_blank(Ctl *c, int r0, int r1)  // rows r0 to r1 of spaces
{
    memset(g_row, ' ', c->w);
    memset(g_rowa, 0, c->w);
    for (int r = r0; r <= r1; r++) {
        tput(TB_GRID + c->lb * 2048 + r * c->w, g_row, c->w);
        if (c->text[3])                 // (plain styles)
            tput(TB_GRID + ((c->text[3] & 255) - 1) * 2048 + r * c->w, g_rowa, c->w);
    }
    grid_dirty(c, r0, r1);
}

// The keyboard to window i, which comes to the front. shown: it is on the screen as it is, with
// nothing over it (the window left in front when another closed, went away or was minimized, after
// the place of that one was drawn): only its title changes. It was drawn whole a second time.
void focus2(int i, int shown)
{
    int old = g_focus;
    g_focus = i;
    if (i >= 0)
        z_top(i);
    if (old >= 0 && old != i && g_win[old].state == W_SHOWN)
        redraw_in(old, g_win[old].x, g_win[old].y, g_win[old].w, TH);
    if (i >= 0) {
        Win *w = &g_win[i];
        if (shown)
            redraw_in(i, w->x, w->y, w->w, TH);
        else if (w->pb && !w->stale) {  // its picture is up to date but for the title's pens
            if (old != i)
                paint(i, w->x, w->y, w->w, TH);
            redraw(w->x, w->y, w->w, w->h);
        } else
            redraw_win(i);
    }
    taskbar();
}

void focus(int i)
{
    focus2(i, 0);
}

void menu_close();

void close_win(int i)
{
    if (g_menu >= 0 && g_menu != i && g_win[g_menu].cid == i + 1)
        menu_close();
    Win *w = &g_win[i];
    int x = w->x, y = w->y, ww = w->w, h = w->h, sh = w->state >= W_SHOWN;
    for (int k = 0; k < w->nctl; k++)
        if (w->ctl[k].kind == C_LIST)
            g_lbown[w->ctl[k].lb] = 0;
        else if (w->ctl[k].kind == C_GRID) {
            g_gown[w->ctl[k].lb] = 0;
            if (w->ctl[k].text[3])
                g_gown[(w->ctl[k].text[3] & 255) - 1] = 0;
        } else if (w->ctl[k].kind == C_IMAGE && w->ctl[k].lb < NI)
            g_ib[w->ctl[k].lb] = 0;
    w->state = W_FREE;
    w->pb = 0;
    z_out(i);
    if (g_focus == i)
        g_focus = -1;
    if (sh)
        redraw(x, y, ww, h);
    if (g_focus < 0 && top() >= 0 && g_win[top()].state == W_SHOWN)
        focus2(top(), sh);
    else
        taskbar();
}

int has_grid(Win *w)
{
    for (int k = 0; k < w->nctl; k++)
        if (w->ctl[k].kind == C_GRID)
            return 1;
    return 0;
}

void keys_to(int i, int k)              // the keys of window i: to its field k, -1 its program
{
    Win *w = &g_win[i];
    int old = w->kf;
    if (old == k)
        return;
    w->kf = k;
    if (old >= 0)
        redraw_ctl(i, old);
    if (k >= 0)
        redraw_ctl(i, k);
}

// The hourglass: from a start in the menu until the program shows a window (thirty seconds at
// most), and while a program says it is at work (desk_busy, message 'D'), until it says it is
// done or it ends
int g_lpid;                             // a program started from the menu, not yet shown
long g_ltime;
char g_bpid[4];                         // programs at work

void wait_set()
{
    int w = g_lpid != 0;
    for (int k = 0; k < 4; k++)
        if (g_bpid[k])
            w = 1;
    if (w != g_wait) {
        int on = g_ptr_on;
        if (on)
            ptr_hide();
        g_wait = w;
        if (on)
            ptr_show();
    }
}

void wait_check()                       // (once a second) the ones that ended, the start that took long
{
    if (g_lpid && jiffies() - g_ltime >= 1500)
        g_lpid = 0;
    for (int k = 0; k < 4; k++)
        if (g_bpid[k] && (kill(g_bpid[k] & 255, 0) < 0 || waitpid(g_bpid[k] & 255, WNOHANG) > 0))
            g_bpid[k] = 0;
    wait_set();
}

void busy_set(int pid, int on)
{
    int k;
    for (k = 0; k < 4 && (g_bpid[k] & 255) != pid; k++)
        ;
    if (k < 4 && !on)
        g_bpid[k] = 0;
    if (k == 4 && on)
        for (k = 0; k < 4; k++)
            if (!g_bpid[k]) {
                g_bpid[k] = pid;
                break;
            }
    wait_set();
}

// a program and its arguments, started: the hourglass until its window is there. (The start
// menu's, and what a program asks for with desk_run: started by the desktop, it does not lie
// over the desktop's memory as a program's own child would, plan item 165.)
void run(char *cmd)
{
    char *sp = strchr(cmd, ' ');
    if (sp)
        *sp++ = 0;
    int pid = spawn(cmd, sp ? sp : "");
    if (pid > 0) {
        g_lpid = pid;
        g_ltime = jiffies();
        wait_set();
    }
}

void message(char *m, int n)
{
    int pid = m[0] & 255, k = m[1];
    // What a short message does not say is 0, not the last one's. (Not for a grid's text, styles and
    // cursor, the most of all messages: they are whole from 6 bytes on, the text ends where the
    // message does and pic.asm's sty reads no run past it. The fill was 0.3 ms a message.)
    if (n < 6 || (k != 'R' && k != 'E' && k != 'U'))
        memset(m + n, 0, 64 - n);
    if (k == 'O') {                     // desk_run: start this program (desk 2.18)
        run(m + 2);
        return;
    }
    if (k == 'P') {                     // Settings saved ~/.deskrc: what can change now does
        int bg = g_bg, m0 = g_m0;
        read_rc();
        if (m0 != g_m0) {               // the other mode: nothing more is drawn in this one, and
            menu_close();               // the main loop opens the screen in it, as when the user
            ptr_hide();                 // comes back from another console
            g_shown = 0;
            g_remode = 1;
            return;
        }
        gfx_inks(g_inks);
        if (bg != g_bg)                 // another background: the desktop's picture again (the
                                        // windows' own hold none of it)
            redraw(0, 0, DW, DH);
        return;
    }
    if (k == 'D') {                     // a program at work (desk_busy): the hourglass
        busy_set(pid, m[3]);
        return;
    }
    if (k == 'W') {
        int i;
        for (i = 0; i < NW && g_win[i].state != W_FREE; i++)
            ;
        int cid = 1;
        while (win_of(pid, cid) >= 0)
            cid++;
        if (i == NW || cid > 15) {
            tell(pid, 'w', 0, 0, 0, 0);
            return;
        }
        Win *w = &g_win[i];
        memset(w, 0, sizeof(Win));
        w->state = W_HIDDEN;
        w->ws = g_ws;
        w->pid = pid;
        w->cid = cid;
        w->x = (m[2] & 255) | m[3] << 8;
        w->y = (m[4] & 255) | m[5] << 8;
        w->w = m[6] & 255;
        w->h = (m[7] & 255) + TH;
        if (w->w < 16) w->w = 16;          // (the title, its three boxes)
        if (w->w > VW) w->w = VW;       // (in Mode 0 it may be wider than the desktop)
        if (w->h > DH) w->h = DH;
        w->x += x0;                     // the program's places are the screen's
        w->y += y0;
        if (w->x + w->w > DW) w->x = DW - w->w;
        if (w->x < 0) w->x = 0;
        if (w->y + w->h > DH) w->y = DH - w->h;
        scpy(w->title, m + 8, 26);
        w->kf = -1;
        tell(pid, 'w', cid, 0, 0, 0);
        return;
    }
    int i = win_of(pid, m[2]);
    if (i < 0)
        return;
    Win *w = &g_win[i];
    if (k == 'M') {                     // a menu: "Title|item|item..."
        if (w->nmenu == 4)
            return;
        m[n] = 0;
        tput(0x4000 + i * 256 + w->nmenu * 64, m + 3, strlen(m + 3) + 1);
        if (!w->nmenu++) {
            w->h += MH;
            if (w->y + w->h > DH) w->y = DH - w->h;
            w->pb = 0;                  // (a picture of the new size)
        }
        w->stale = 1;
        if (w->state == W_SHOWN)
            redraw_win(i);
        return;
    }
    if (k != 'R' && k != 'E' && k != 'Q'
        && (k == 'L' || k == 'B' || k == 'F' || k == 'I' || k == 'G' || k == 'N' || k == 'Y' || k == 'C')) {
        if (w->nctl == NC)
            return;
        Ctl *c = &w->ctl[w->nctl];
        memset(c, 0, sizeof(Ctl));
        c->kind = k == 'L' ? C_LABEL : k == 'B' ? C_BUTTON : k == 'F' ? C_FIELD
                  : k == 'G' ? C_GRID : k == 'N' ? C_ICON : k == 'Y' ? C_SCROLL : k == 'C' ? C_IMAGE : C_LIST;
        c->id = m[3];
        c->x = m[4];
        c->y = m[5];
        c->w = m[6];
        c->sel = -1;
        if (k == 'I') {
            int b;
            for (b = 0; b < NLB && g_lbown[b]; b++)
                ;
            if (b == NLB)
                return;
            g_lbown[b] = 1;
            c->lb = b;
            c->down = m[7];
        } else if (k == 'N') {          // an icon: its number
            c->n = c->w;
            c->w = 2;
        } else if (k == 'C') {          // a picture of w bytes by h lines (ctl_image): a store for it;
            int h = m[7] & 255;         // its lines are shown as they come (top: how many have)
            if (c->w < 1 || c->w > DW || h < 1 || h > 200 || h > 16128 / c->w)
                return;
            c->down = h;
            c->lb = img_get(c->w * h);
            c->text[0] = 255;
            if (c->lb == NI) {          // (none: the box, at once)
                c->text[0] = 0;
                c->text[1] = h - 1;
            }
        } else if (k == 'Y') {          // a scroll bar: its height in lines
            c->down = c->w < 24 ? 24 : c->w;
            c->w = 2;
        } else if (k == 'G') {          // cols (w) x rows: its text in a slot of the text bank
            int b;
            for (b = 0; b < NG && g_gown[b]; b++)
                ;
            int rows = m[7] & 255;
            if (b == NG || c->w < 1 || c->w > 80 || rows < 1 || rows * c->w > 2048)
                return;
            g_gown[b] = 1;
            c->lb = b;
            c->down = rows;
            c->top = 255;
            grid_clean(c);              // (no rows to draw, no columns)
            c->text[2] = 0;             // (no icons in it yet)
            c->text[3] = 0;
            if (m[8] & 1) {             // styled (ctl_sgrid): its styles in a second slot, if any
                for (b = 0; b < NG && g_gown[b]; b++)
                    ;
                if (b < NG) {
                    g_gown[b] = 1;
                    c->text[3] = b + 1;
                }
            }
            grid_blank(c, 0, rows - 1);
        } else
            scpy(c->text, m + 7, TXT);
        if (k == 'F' && w->kf < 0 && !has_grid(w))     // the first field gets what is typed
            w->kf = w->nctl;                        // (with a grid: the program)
        w->nctl++;
        redraw_ctl(i, w->nctl - 1);
        return;
    }
    if (k == 'T' && !m[3]) {            // control 0: the window's title (win_title, desk 2.17)
        scpy(w->title, m + 4, 26);
        w->stale = 1;
        if (w->state == W_SHOWN)
            redraw_win(i);
        taskbar();
        return;
    }
    int j;
    for (j = 0; j < w->nctl && w->ctl[j].id != m[3]; j++)
        ;
    if (k == 'K') {                     // the keys: to field m[3], 0 to the program
        keys_to(i, j < w->nctl && w->ctl[j].kind == C_FIELD ? j : -1);
        return;
    }
    if (j < w->nctl && w->ctl[j].kind == C_GRID
        && (k == 'R' || k == 'E' || k == 'U' || k == 'H' || k == 'V' || k == 'Z')) {
        Ctl *c = &w->ctl[j];
        int rows = c->down & 255, r = m[4] & 255;
        int sat = c->text[3] ? TB_GRID + ((c->text[3] & 255) - 1) * 2048 : 0;   // its styles
        if (k == 'R' && r < rows) {     // text at row, column
            int col = m[5] & 255;
            m[n] = 0;
            if (col < c->w) {
                // pic.asm's rtext: the text into the bank; a styled grid's is UTF-8, a cell a
                // character, plain again, Greek letters GA_GREEK (plan items 128, 168: it came by
                // a buffer of desk's, in four calls)
                int at = r * c->w + col;
                if (sat)
                    g_more = 2;
                int len = desk_call(g_pic + 59, g_tbank, TB_GRID + c->lb * 2048 + at, sat ? sat + at : 0,
                                    (int)(m + 6), c->w - col);
                if (len >> 8)
                    c->text[2] = 1;         // (an icon in it: its cells are looked at when drawn)
                grid_part(c, r, r, col, col + (len & 255));
            }
        } else if (k == 'U') {          // the cursor (row 255: none)
            if (g_more == 2)
                g_more = 0;
            if ((c->top & 255) < rows)  // (its cell: the cursor is the character inverted)
                grid_part(c, c->top & 255, c->top & 255, c->n & 255, (c->n & 255) + 1);
            c->top = r;
            c->n = m[5];
            if (r < rows)
                grid_part(c, r, r, m[5] & 255, (m[5] & 255) + 1);
        } else if (k == 'H') {          // the row chosen (255: none)
            if (c->sel >= 0 && c->sel < rows)
                grid_dirty(c, c->sel, c->sel);
            c->sel = r < rows ? r : -1;
            if (r < rows)
                grid_dirty(c, r, r);
        } else if (k == 'V') {          // up by r rows, blank ones below
            g_more = 1;
            if (r < 1 || r > rows)
                r = rows;
            int at = TB_GRID + c->lb * 2048, n = (rows - r) * c->w;
            if (n) {                    // (pic.asm's tmove)
                desk_call(g_pic + 27, g_tbank, at + r * c->w, at, n, 0);
                if (sat)
                    desk_call(g_pic + 27, g_tbank, sat + r * c->w, sat, n, 0);
            }
            if (r < rows && grid_up(i, c, r)) {
                // its pixels moved up with the text: what was to be drawn again moved with
                // them, and so did the cursor's and the chosen row's colours (drawn again)
                int d0 = c->text[0] & 255, d1 = c->text[1] & 255;
                grid_clean(c);
                if (d0 <= d1 && d1 >= r)
                    grid_dirty(c, d0 > r ? d0 - r : 0, d1 - r);
                int t = c->top & 255;
                if (t < rows && t >= r)
                    grid_dirty(c, t - r, t - r);
                if (c->sel >= r && c->sel < rows)
                    grid_dirty(c, c->sel - r, c->sel - r);
                grid_blank(c, rows - r, rows - 1);
            } else {
                grid_blank(c, rows - r, rows - 1);
                grid_dirty(c, 0, rows - 1);
            }
        } else if (k == 'Z')
            grid_blank(c, 0, rows - 1);
        else if (k == 'E' && sat && r < rows) {    // styles of row r: runs of column, count, style
            if (g_more == 2)
                g_more = 0;                 // (pic.asm's sty: the runs straight into the bank; what a
            desk_call(g_pic + 15, g_tbank, sat + r * c->w, (int)(m + 6), (m[5] & 255) | c->w << 8, n - 6);
            grid_dirty(c, r, r);            // message does not hold is not read)
        }
        w->dirty |= 1 << j;
        g_dirty = 1;
        return;
    }
    if (j < w->nctl && k == 'Q' && w->ctl[j].kind == C_IMAGE) {       // a picture's bytes: line, column
        Ctl *c = &w->ctl[j];
        int line = m[4] & 255, col = m[5] & 255, len = n - 6;
        if (c->lb == NI || line >= (c->down & 255) || col >= c->w || len < 1)
            return;
        if (len > c->w - col)
            len = c->w - col;
        pput(g_wb[g_ib[c->lb] - 1], g_iat[c->lb] + line * c->w + col, m + 6, len, 1);
        if (line < (c->text[0] & 255))
            c->text[0] = line;
        if (line > (c->text[1] & 255))
            c->text[1] = line;
        if (line >= (c->top & 255))
            c->top = line + 1;
        w->dirty |= 1 << j;
        g_dirty = 1;
        return;
    }
    if (j < w->nctl && k == 'J' && w->ctl[j].kind == C_SCROLL) {      // top, total, shown
        memcpy(w->ctl[j].text, m + 4, 6);
        w->dirty |= 1 << j;
        g_dirty = 1;
        return;
    }
    if (j < w->nctl && (k == 'T' || k == 'A' || k == 'Z')) {
        Ctl *c = &w->ctl[j];
        if (k == 'T')
            scpy(c->text, m + 4, TXT);
        else if (k == 'A' && c->kind == C_LIST && c->n < LMAX)
            scpy(item(c, c->n++), m + 4, ITW);
        else if (k == 'Z') {
            c->n = 0;
            c->top = 0;
            c->sel = -1;
        }
        w->dirty |= 1 << j;             // (a list filled line by line is drawn once)
        g_dirty = 1;
        return;
    }
    if (k == 'S') {
        if (w->state == W_AWAY || w->min)       // (on another desktop, or minimized: it stays so)
            return;
        w->ws = g_ws;
        w->state = W_SHOWN;
        if (pid == g_lpid) {            // the program started from the menu is there
            g_lpid = 0;
            wait_set();
        }
        focus(i);
    } else if (k == 'X')
        close_win(i);
}

// ---- the start menu -----------------------------------------------------------------------
// The programs of the start menu are kept in the text bank, after the grids' slots (#7C00): NAPP
// records of AREC bytes, in the order of their names: the name (21 bytes, a 0 after it unless it is
// 21 long), the icon + 1 (0: none; the third line of its file in /usr/share/desk/apps), the
// category (the fourth line, one of g_cat; none: Other), and where the file is in the directory
// (the how-manieth readdir gives). Launched, the file is read again for its second line, the
// program and its arguments.
enum { TB_APPS = 0x7C00, AREC = 24, NAPP = 32, NCAT = 8, E_CAT = 64, E_LEAVE = 100, AN = 21 };
int g_napps;
char g_arec[AREC];
char g_cat[NCAT][12];                   // the categories
int g_ncat;
char g_cord[NCAT];                      // they, in the order of their names

char *app(int k)                        // record k, into g_arec
{
    tget(TB_APPS + k * AREC, g_arec, AREC);
    return g_arec;
}

void app_str(char *to, int at, int n)   // a field of g_arec, with a 0
{
    memcpy(to, g_arec + at, n);
    to[n] = 0;
}

int app_cmp(const char *a, const char *b)       // two names of AN bytes at most
{
    for (int k = 0; k < AN; k++) {
        if (a[k] != b[k])
            return (a[k] & 255) - (b[k] & 255);
        if (!a[k])
            break;
    }
    return 0;
}

// the icons' names, for the third line of a program's file in /usr/share/desk/apps
const char *g_inames = " up down left right close folder file terminal notepad settings tasks info hello"
                       " ok warn disk home leave window play sheet doc mail web ";

int icon_named(char *n)                 // icon + 1, 0 none
{
    char w[16];
    int len = strlen(n);
    if (!len || len > 13)
        return 0;
    w[0] = ' ';
    strcpy(w + 1, n);
    strcat(w, " ");
    int k = 0;                          // the words of g_inames, counted from 1
    for (const char *p = g_inames; *p; p++)
        if (*p == ' ' && p[1]) {
            k++;
            if (!memcmp(p, w, len + 2))
                return k;
        }
    return 0;
}

// The entries are read again only when cpk's list of what is installed (/var/lib/cpk/status, in
// the root file system: its stat is quick) is not as it was the last time: on an SD card the
// directory is a command to the M4 Board for every name, and even reading the names alone at
// every opening made the menu slow (plan item 123)
unsigned g_akey[3];                     // the list's size, time and date when they were read

void read_apps()
{
    char name[16], path[48], b[100];
    struct stat st;
    if (stat("/var/lib/cpk/status", &st) < 0)
        memset(&st, 0, sizeof st);
    if (g_napps && st.st_size == g_akey[0] && st.st_time == g_akey[1] && st.st_date == g_akey[2])
        return;
    g_akey[0] = st.st_size;
    g_akey[1] = st.st_time;
    g_akey[2] = st.st_date;
    int d;
    d = opendir("/usr/share/desk/apps");
    g_napps = g_ncat = 0;
    int di = -1;                        // where the file is in the directory
    while (d >= 0 && g_napps < NAPP && readdir(d, name)) {
        di++;
        if (name[0] == '.')
            continue;
        strcpy(path, "/usr/share/desk/apps/");
        strcat(path, name);
        int fd = open(path, O_RDONLY, 0);
        if (fd < 0)
            continue;
        int n = read(fd, b, 99);
        close(fd);
        if (n <= 0)
            continue;
        b[n] = 0;
        char *nl = strchr(b, '\n');
        if (!nl)
            continue;
        *nl = 0;
        char *e = strchr(nl + 1, '\n'), *cat = "Other";
        int icon = 0;
        if (e) {
            *e = 0;
            char *f = strchr(e + 1, '\n');
            if (f) {
                *f = 0;
                char *g = strchr(f + 1, '\n');
                if (g)
                    *g = 0;
                if (f[1])
                    cat = f + 1;
            }
            icon = icon_named(e + 1);
        }
        int c = 0;                      // its category: one already seen, or a new one
        while (c < g_ncat && strcmp(g_cat[c], cat))
            c++;
        if (c == g_ncat) {
            if (g_ncat == NCAT)
                c = NCAT - 1;           // (more than NCAT: the last takes the rest)
            else
                scpy(g_cat[g_ncat++], cat, 12);
        }
        char rec[AREC];
        memset(rec, 0, AREC);
        int n2 = strlen(b);
        memcpy(rec, b, n2 < AN ? n2 : AN);
        rec[AN] = icon;
        rec[AN + 1] = c;
        rec[AN + 2] = di;
        int at = g_napps;               // in the order of their names
        while (at > 0 && app_cmp(app(at - 1), rec) > 0) {
            tput(TB_APPS + at * AREC, g_arec, AREC);
            at--;
        }
        tput(TB_APPS + at * AREC, rec, AREC);
        g_napps++;
    }
    for (int k = 0; k < g_ncat; k++) {  // the categories in the order of their names
        int at = k;
        while (at > 0 && strcmp(g_cat[(int)g_cord[at - 1]], g_cat[k]) > 0) {
            g_cord[at] = g_cord[at - 1];
            at--;
        }
        g_cord[at] = k;
    }
    if (d >= 0)
        close(d);
}

int menu_new()                          // a window for a menu, -1 none free
{
    int i;
    for (i = 0; i < NW && g_win[i].state != W_FREE; i++)
        ;
    if (i == NW)
        return -1;
    Win *w = &g_win[i];
    memset(w, 0, sizeof(Win));
    w->state = W_MENU;
    return i;
}

void menu_show(int i)
{
    g_menu = i;
    z_top(i);
    redraw_win(i);
    taskbar();
}

// A menu of programs (the start menu, a category's): W_MENU, kf PM, its entries in ctl[0].text (a
// program's record, E_CAT + a category, E_LEAVE), ctl[0].n of them; ctl[0].w columns (two when one
// does not fit in two thirds of the screen's height), ctl[0].y rows shown, ctl[0].down: a last row
// with arrows that scroll it, ctl[0].top the first row shown, ctl[0].sel the entry chosen.
int g_smenu = -1;                       // a category's menu open: the start menu's window
int g_quit;

void pm_text(int e, char *t, int *icon) // an entry's text, its icon + 1
{
    if (e == E_LEAVE) {
        strcpy(t, "Leave the desktop");
        *icon = I_LEAVE + 1;
    } else if (e >= E_CAT) {
        strcpy(t, g_cat[e - E_CAT]);
        *icon = I_FOLDER + 1;
    } else {
        app(e);
        app_str(t, 0, AN);
        *icon = g_arec[AN];
    }
}

int pm_open(const char *ent, int n, int x, int y)       // its window (-1: none); y -1: over the taskbar
{
    int i = menu_new();
    if (i < 0)
        return -1;
    Win *w = &g_win[i];
    Ctl *c = &w->ctl[0];
    w->kf = PM;
    memcpy(c->text, ent, n);
    c->n = n;
    int maxr = (2 * 200 / 3 - 4) / 10;  // the rows of two thirds of the screen
    int cols = n > maxr && !g_m0 ? 2 : 1, rows = (n + cols - 1) / cols, sc = 0;  // (Mode 0: one)
    if (rows > maxr) {
        rows = maxr - 1;
        sc = 1;
    }
    c->w = cols;
    c->y = rows;
    c->down = sc;
    c->top = 0;
    c->sel = -1;
    w->w = 24 * cols;
    w->h = 10 * (rows + sc) + 4;
    w->x = x;
    w->y = y < 0 || y + w->h > y0 + VH ? y0 + VH - w->h : y;
    return i;
}

void menu_open()                        // the start menu: the categories, or (one) the programs
{
    read_apps();
    char ent[NAPP + NCAT + 1];
    int n = 0;
    if (g_ncat > 1)
        for (int k = 0; k < g_ncat; k++)
            ent[n++] = E_CAT + g_cord[k];
    else
        for (int k = 0; k < g_napps; k++)
            ent[n++] = k;
    ent[n++] = E_LEAVE;
    int i = pm_open(ent, n, x0, -1);
    if (i >= 0)
        menu_show(i);
}

void cat_open(int si, int c, int row)   // category c's menu, beside the start menu's row
{
    char ent[NAPP];
    int n = 0;
    for (int k = 0; k < g_napps; k++)
        if (app(k)[AN + 1] == c)
            ent[n++] = k;
    Win *s = &g_win[si];
    int i = pm_open(ent, n, g_m0 ? 16 : s->x + s->w, s->y + 2 + 10 * row);     // (Mode 0: over the end
                                                                            // of the start menu)
    if (i < 0)
        return;
    g_smenu = si;
    menu_show(i);
}

void draw_pm(Win *w)
{
    Ctl *c = &w->ctl[0];
    bfill(w->x, w->y, w->w, w->h, P0);
    bframe(w->x, w->y, w->w, w->h);
    char t[AN + 1];
    int icon;
    for (int r = 0; r < c->y; r++)
        for (int k = 0; k < c->w; k++) {
            int idx = (c->top + r) * c->w + k;
            if (idx >= c->n)
                break;
            int x = w->x + 24 * k, y = w->y + 3 + 10 * r;
            pm_text(c->text[idx] & 255, t, &icon);
            pens(1, 0);
            if (idx == c->sel) {
                bfill(x + 1, y - 1, 22, 10, P2);
                pens(1, 2);
            }
            if (icon) {
                bicon(x + 1, y, icon - 1);
                btext(x + 4, y, t, 19);
            } else
                btext(x + 2, y, t, 21);
        }
    pens(1, 0);
    if (c->down) {                      // the arrows: up on the left, down on the right
        int y = w->y + 3 + 10 * c->y;
        bicon(w->x + 1, y, I_UP);
        bicon(w->x + w->w - 3, y, I_DOWN);
    }
}

void launch(int k);

void pm_click(int i, int x, int y)      // a click in a menu of programs
{
    Win *w = &g_win[i];
    Ctl *c = &w->ctl[0];
    int r = (y - w->y - 2) / 10, k = (x - w->x) / 24;
    if (r < 0 || k < 0 || k >= c->w)
        return;
    if (c->down && r == c->y) {         // scrolled a row
        int t = c->top + (x - w->x < w->w / 2 ? -1 : 1), last = (c->n + c->w - 1) / c->w - c->y;
        if (t > last)
            t = last;
        if (t < 0)
            t = 0;
        c->top = t;
        redraw_win(i);
        return;
    }
    int idx = (c->top + r) * c->w + k;
    if (r >= c->y || idx >= c->n)
        return;
    int e = c->text[idx] & 255;
    c->sel = idx;
    redraw_win(i);
    if (e >= E_CAT && e < E_LEAVE) {
        cat_open(i, e - E_CAT, r);
        return;
    }
    menu_close();
    if (e == E_LEAVE)
        g_quit = 1;
    else
        launch(e);
}

// menu m of window o drops from its title, at column x of the desktop
void menu_drop(int o, int m, int x)
{
    int i = menu_new();
    if (i < 0)
        return;
    Win *w = &g_win[i];
    char t[64];
    tget(0x4000 + o * 256 + m * 64, t, 64);
    t[63] = 0;
    char *p = strchr(t, '|');
    int wide = 8;
    while (p && w->nctl < NC) {
        char *e = strchr(p + 1, '|');
        if (e)
            *e = 0;
        scpy(w->ctl[w->nctl].text, p + 1, 20);
        int n = strlen(w->ctl[w->nctl].text) + 3;
        if (n > wide)
            wide = n;
        w->nctl++;
        p = e;
    }
    if (!w->nctl) {
        w->state = W_FREE;
        return;
    }
    w->cid = o + 1;
    w->kf = m;
    w->w = wide;
    w->h = 10 * w->nctl + 4;
    w->x = x + wide > DW ? DW - wide : x;
    w->y = g_win[o].y + TH + MH - 1;
    if (w->y + w->h > DH)
        w->y = DH - w->h;
    menu_show(i);
}

void menu_close()                       // the menu open (and the start menu behind a category's)
{
    if (g_menu < 0)
        return;
    int i = g_menu, si = g_smenu;
    g_menu = g_smenu = -1;
    close_win(i);
    if (si >= 0)
        close_win(si);
}

// ---- input --------------------------------------------------------------------------------
int g_drag = -1, g_dx, g_dy;            // a window being moved, and where it was taken
int g_press = -1, g_pctl = -1;          // a button held down

int hit(int x, int y)                   // the window at that place of the desktop, -1 none
{
    for (int k = g_nz - 1; k >= 0; k--) {
        Win *w = &g_win[g_z[k]];
        if (w->state >= W_SHOWN && x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h)
            return g_z[k];
    }
    return -1;
}

void launch(int k)
{
    char cmd[100], path[48], name[16];
    strcpy(path, "/usr/share/desk/apps/");
    int d = opendir(path), di = app(k)[AN + 2];        // its file: the di-th of the directory
    if (d < 0)
        return;
    for (int i = 0; i <= di; i++)
        if (!readdir(d, name))
            name[0] = 0;
    close(d);
    if (!name[0])
        return;
    strcat(path, name);
    int fd = open(path, O_RDONLY, 0), n = fd >= 0 ? read(fd, cmd, 99) : 0;
    if (fd >= 0)
        close(fd);
    cmd[n > 0 ? n : 0] = 0;
    char *nl = strchr(cmd, '\n');      // its second line
    if (!nl)
        return;
    memmove(cmd, nl + 1, strlen(nl + 1) + 1);
    nl = strchr(cmd, '\n');
    if (nl)
        *nl = 0;
    run(cmd);
}

// ---- four desktops ------------------------------------------------------------------------
// Each the screen's size; a window is on one of them (Win.ws), and the ones on the others are
// W_AWAY: not drawn, not hit, not on the taskbar. Their pictures are drawn again when they come back.
void focus_top()                        // the keyboard to the window in front, if any
{
    for (int k = g_nz - 1; k >= 0; k--)
        if (g_win[g_z[k]].state == W_SHOWN) {
            focus2(g_z[k], 1);
            return;
        }
    taskbar();
}

void ws_set(int d)                      // desktop d on the screen
{
    if (d == g_ws)
        return;
    menu_close();
    for (int i = 0; i < NW; i++) {
        Win *w = &g_win[i];
        if (w->state == W_SHOWN && w->ws != d)
            w->state = W_AWAY;
        else if (w->state == W_AWAY && w->ws == d)
            w->state = W_SHOWN;
    }
    g_ws = d;
    g_focus = -1;
    redraw(0, 0, DW, DH);
    focus_top();
}

void ws_move(int i)                     // window i to the next desktop (the box beside its close box)
{
    Win *w = &g_win[i];
    menu_close();
    w->ws = (w->ws + 1) & 3;
    w->state = W_AWAY;
    if (g_focus == i)
        g_focus = -1;
    redraw(w->x, w->y, w->w, w->h);
    focus_top();
}

void win_min(int i)                     // window i minimized: its button on the taskbar brings it back
{
    Win *w = &g_win[i];
    menu_close();
    w->state = W_HIDDEN;
    w->min = 1;
    if (g_focus == i)
        g_focus = -1;
    redraw(w->x, w->y, w->w, w->h);
    focus_top();
}

void click(int down)
{
    int sx = g_ux, sy = py;             // (the pointer's column, of four pixels of the mode: ptr_show)
    if (!down) {
        if (g_drag >= 0) {
            Win *w = &g_win[g_drag];
            int nx = x0 + sx - g_dx, ny = y0 + sy - g_dy;
            int lo = DW - w->w, hi = 0; // (one wider than the desktop: from its left end to its right)
            if (lo > 0) {
                hi = lo;
                lo = 0;
            }
            if (nx < lo) nx = lo;
            if (nx > hi) nx = hi;
            if (ny < 0) ny = 0;
            if (ny + w->h > DH) ny = DH - w->h;
            int ox = w->x, oy = w->y;
            w->x = nx;
            w->y = ny;
            if ((nx != ox || ny != oy) && g_shown) {    // (not moved: nothing to draw)
                // It is in front and whole on the screen: its pixels move there (a copy a byte;
                // both places were made again from the pictures, three), then what it leaves is
                // drawn: a strip above or below, and one beside
                int dx = nx - ox, dy = ny - oy, ww = w->w, hh = w->h;
                if (ww > DW)            // (not whole on it: from its picture)
                    redraw(nx, ny, ww, hh);
                else {
                    ptr_hide();
                    pmove(nx + (ny << 8), ox + (oy << 8), ww, hh, dy > 0 || !dy && dx > 0);
                    ptr_show();
                }
                int ay = dy < 0 ? -dy : dy, ax = dx < 0 ? -dx : dx;
                if (ay >= hh || ax >= ww)
                    redraw(ox, oy, ww, hh);
                else {
                    if (ay)
                        redraw(ox, dy > 0 ? oy : ny + hh, ww, ay);
                    if (ax)
                        redraw(dx > 0 ? ox : nx + ww, dy > 0 ? ny : oy, ax, hh - ay);
                }
            }
            g_drag = -1;
        }
        if (g_press >= 0) {
            Win *w = &g_win[g_press];
            Ctl *c = &w->ctl[g_pctl];
            c->down = 0;
            redraw_in(g_press, w->x + c->x, ctop(w) + c->y, c->w, ctl_h(c));
            int x = x0 + sx, y = y0 + sy;
            if (hit(x, y) == g_press && x >= w->x + c->x && x < w->x + c->x + c->w
                && y >= ctop(w) + c->y && y < ctop(w) + c->y + ctl_h(c))
                tell(w->pid, 'c', w->cid, c->id, 0, 0);
            g_press = -1;
        }
        return;
    }
    if (sy >= TBY) {                    // the taskbar
        if (sx < 9) {
            int was = g_menu >= 0 && !g_win[g_menu].cid;
            menu_close();
            if (!was)
                menu_open();
            return;
        }
        if (sx >= g_tbd && sx < g_tbd + 8) {    // a desktop
            ws_set((sx - g_tbd) / 2);
            return;
        }
        int x = 10;
        for (int k = 0; k < NW && x + g_tbw <= g_tbd; k++) {
            Win *w = &g_win[k];
            if (!on_bar(w))
                continue;
            if (sx >= x && sx < x + g_tbw) {
                menu_close();
                w->state = W_SHOWN;
                w->min = 0;
                focus(k);
                return;
            }
            x += g_tbw + 1;
        }
        return;
    }
    int x = x0 + sx, y = y0 + sy, i = hit(x, y);
    if (g_menu >= 0 && i != g_menu) {
        if (g_smenu >= 0 && i == g_smenu) {     // back in the start menu: the category's goes
            int m = g_menu;
            g_menu = g_smenu;
            g_smenu = -1;
            close_win(m);
        } else
            menu_close();
    }
    if (i < 0)
        return;
    Win *w = &g_win[i];
    if (w->state == W_MENU && w->kf == PM) {
        pm_click(i, x, y);
        return;
    }
    if (w->state == W_MENU) {
        int k = (y - w->y - 2) / 10;
        if (k < 0 || k >= w->nctl)
            return;
        w->ctl[k].down = 1;
        redraw_win(i);
        int o = w->cid - 1, m = w->kf;
        menu_close();
        if (o >= 0) {                   // a window's menu: its program is told
            Win *ow = &g_win[o];
            if (ow->pid)
                tell(ow->pid, 'm', ow->cid, m, k, 0);
        }
        return;
    }
    if (i != g_focus)
        focus(i);
    if (y < w->y + TH) {
        if (x >= w->x + w->w - 4) {     // the close box: the program decides
            if (w->pid)
                tell(w->pid, 'q', w->cid, 0, 0, 0);
            else
                close_win(i);
            return;
        }
        if (x >= w->x + w->w - 7) {     // to the next desktop
            ws_move(i);
            return;
        }
        if (x >= w->x + w->w - 10) {    // minimize
            win_min(i);
            return;
        }
        g_drag = i;
        g_dx = sx - (w->x - x0);
        g_dy = sy - (w->y - y0);
        return;
    }
    if (w->nmenu && y < w->y + TH + MH) {      // the menu bar: a menu drops
        int mx = w->x + 1;
        for (int m = 0; m < w->nmenu; m++) {
            char t[14];
            int n = menu_title(i, m, t) + 2;
            if (x >= mx && x < mx + n) {
                menu_drop(i, m, mx);
                return;
            }
            mx += n;
        }
        return;
    }
    for (int k = 0; k < w->nctl; k++) {
        Ctl *c = &w->ctl[k];
        int cx = w->x + c->x, cy = ctop(w) + c->y;
        if (c->kind == C_LABEL || x < cx || x >= cx + c->w || y < cy || y >= cy + ctl_h(c))
            continue;
        if (c->kind == C_GRID) {        // a grid: the program is told where, and gets the keys
            keys_to(i, -1);
            char at[2];
            at[0] = (x - cx) + 1;
            at[1] = 0;
            tell(w->pid, 'g', w->cid, c->id, (y - cy) / 7, at);
        } else if (c->kind == C_SCROLL) {      // the program is told what is asked: up, down, a page
            int a = bar_hit(y - cy, c->down, get16(c->text), get16(c->text + 2), get16(c->text + 4));
            if (a)
                tell(w->pid, 'y', w->cid, c->id, a, 0);
        } else if (c->kind == C_BUTTON || c->kind == C_ICON) {
            c->down = 1;
            g_press = i;
            g_pctl = k;
            redraw_ctl(i, k);
        } else if (c->kind == C_FIELD)          // typing goes there now
            keys_to(i, k);
        else if (c->n > c->down && x >= cx + c->w - 3) {       // a list's scroll bar
            int a = bar_hit(y - cy - 1, ctl_h(c) - 2, c->top, c->n, c->down);
            if (!a)
                return;
            int page = c->down > 1 ? c->down - 1 : 1;
            int top = c->top + (a == 1 ? -1 : a == 2 ? 1 : a == 3 ? -page : page);
            if (top > c->n - c->down)
                top = c->n - c->down;
            if (top < 0)
                top = 0;
            c->top = top;
            redraw_ctl(i, k);
        } else {                                // a line of a list: chosen
            int at = c->top + (y - cy - 1) / 9;
            if (at >= c->n || at == c->sel)
                return;
            c->sel = at;
            redraw_ctl(i, k);
            tell(w->pid, 's', w->cid, c->id, at, 0);
        }
        return;
    }
}

// a key typed: into the field of the window in front, else to its program, with the others
// typed since the last pass (cursor keys come as ESC [ A and so on)
char g_keys[12];
int g_nkeys, g_kwin;

void keys_send()
{
    if (!g_nkeys)
        return;
    Win *w = &g_win[g_kwin];
    g_keys[g_nkeys] = 0;
    if (w->state == W_SHOWN && w->pid && tell(w->pid, 'k', w->cid, 0, g_keys[0], g_keys) < 0 && errno == EAGAIN)
        return;                         // the program is busy: the keys wait for the next turn
    g_nkeys = 0;
}

void key(int c)
{
    if (c == 27 && g_menu >= 0) {
        menu_close();
        return;
    }
    if (g_focus < 0 || g_win[g_focus].state != W_SHOWN)
        return;
    Win *w = &g_win[g_focus];
    if (w->kf >= 0) {
        Ctl *f = &w->ctl[w->kf];
        int n = strlen(f->text);
        if (c == 13 || c == 10) {
            tell(w->pid, 'e', w->cid, f->id, 0, f->text);
            return;
        }
        if ((c == 127 || c == 8) && n) {
            while (n > 1 && (f->text[n - 1] & 0xC0) == 0x80)  // (a character of UTF-8 whole)
                n--;
            f->text[n - 1] = 0;
        } else if (c >= 32 && c != 127 && n < TXT - 2 - (c >= 0xC0) * 2) {     // (UTF-8: Greek)
            f->text[n] = c;
            f->text[n + 1] = 0;
        } else
            return;
        redraw_ctl(g_focus, w->kf);
        return;
    }
    if (!w->pid || !c)
        return;
    if (g_nkeys && g_kwin != g_focus) {
        keys_send();
        g_nkeys = 0;                    // (what the other one did not take is lost)
    }
    g_kwin = g_focus;
    if (g_nkeys == 10 || c == 27 && g_nkeys > 7)       // (ESC [ x in one message: a cursor key
        keys_send();                                    // cut in two would be ESC, then [ and x)
    if (g_nkeys == 10)                  // ten keys waiting already: no more
        return;
    g_keys[g_nkeys++] = c;
    if (g_nkeys == 10)
        keys_send();
}

// the end: every program is told, the screen given back
void leave()
{
    for (int i = 0; i < NW; i++)
        if (g_win[i].state != W_FREE && g_win[i].pid) {
            int pid = g_win[i].pid;
            char m[1];
            m[0] = 'Q';
            desk_sys(6, m, 0, (1 << 8) | pid);
            for (int j = i; j < NW; j++)
                if (g_win[j].pid == pid)
                    g_win[j].state = W_FREE;
        }
    desk_sys(10, 0, 0, 0);
    desk_sys(5, 0, 0, 0);
    gfx_close();
    ttymode(0, COOKED);
}

void clock_text()
{
    struct lc_time t;
    gettime(&t);
    g_clock[0] = '0' + t.hour / 10;
    g_clock[1] = '0' + t.hour % 10;
    g_clock[2] = ':';
    g_clock[3] = '0' + t.minute / 10;
    g_clock[4] = '0' + t.minute % 10;
    g_clock[5] = 0;
}

int win_banks(int nb)                   // banks for the windows' pictures that leave 256K free
{
    char mem[64];                       // (here, not in main: main's frame stays all the time)
    if (sysinfo(SI_MEM, 0, mem) < 0)
        return 0;
    int n = ((((mem[4] & 255) | (mem[5] & 255) << 8) >> 2) - 256 - nb * 16) / 16;
    return n > NWB ? NWB : n < 0 ? 0 : n;
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)      // (-s, the screen's size, is what there is now)
        if (!strcmp(argv[i], "-k"))
            return load(i + 1 < argc && !strcmp(argv[i + 1], "-f"));
    read_rc();
    if (desk_sys(4, 0, 0, 4 << 8) < 0) {
        printf("desk: no desktop module (desk -k as root, with 1MB of RAM)\n");
        return 1;
    }
    int nb = 1;                         // the text bank, and for the windows' pictures as many
    g_nwb = win_banks(nb);              // as leave 256K free
    while (desk_sys(9, g_bank, 0, (nb + g_nwb) << 8) < 0)
        if (!g_nwb--) {
            printf("desk: no memory for the desktop (a bank)\n");
            desk_sys(5, 0, 0, 0);
            return 1;
        }
    desk_sys(8, 0, 0, 1);
    if (setup_pic()) {
        leave();
        return 1;
    }
    if (gfx_open(g_m0 ? 0 : 1) < 0) {
        printf("desk: the desktop runs on a console, in the foreground\n");
        desk_sys(10, 0, 0, 0);
        desk_sys(5, 0, 0, 0);
        return 1;
    }
    gfx_inks(g_inks);
    ttymode(0, 1 << TL_NDELAY);         // the keys, without waiting for them
    ptr_make();
    clock_text();
    taskbar();                          // (first: the desktop takes a while)
    redraw(0, 0, DW, DH);
    ptr_show();
    read_apps();                        // (now, with the desktop on the screen, not at the first
                                        // click on the start button: plan item 133)
    char keys[10], m[64];
    int oldb = 0, held = 0;
    long tclock = jiffies();
    while (!g_quit) {
        // Asleep while nothing happens: a message, the mouse or a key wakes it (the desktop's
        // module and the kernel, in_wake); a jiffy at a time while anything goes on. (Asleep, it
        // leaves the machine to the programs: a turn of this loop takes some 7 ms.) The joystick
        // wakes it as a key does (the kernel, for every key that goes down: plan item 138; it was
        // looked at five times a second, and each look took the pages of a program that lies over
        // desk's): five seconds at a time, for the clock's minute and the programs that ended
        // (a second at a time still cut a program over desk in pieces). A jiffy only while a key or
        // the button is held (the pointer moved by keys), a window dragged or something waits to
        // be drawn, and for two turns after: twenty-five turns after every key cost 120 ms.
        int wait = held || oldb || g_drag >= 0 || g_dirty ? 1 : 250;
        int n = desk_sys(7, m, wait, 0), busy = 0, was = g_dirty;
        int more = 0;
        long t0 = 0;
        g_more = 0;
        // Messages that come right after something was drawn are a program still sending (rows
        // one after the other): drawn as each came, every row cost a turn of its own, some 50 ms,
        // and whether they came together was luck (Terminal's cat 208 or 242 frames). desk waits
        // a jiffy for the next, a fifth of a second at most (plan item 148).
        int hold = n > 1 && jiffies() - g_drawn < 2;
        for (; n > 1; busy++) {         // (30 at most a turn: the 30th taken is the last, else
            message(m, n);              // one taken from the mailbox would be lost)
            if ((busy & 3) == 3)        // (the mouse: a system call, not after every message)
                ptr_poll();
            if (busy == 29)
                break;
            n = desk_sys(7, m, 0, 0);
            // A grid scrolled (a terminal's screen) is followed by its new rows, a message each,
            // from a program that got no turn yet: drawn at once, the grid was drawn empty and
            // then again as the rows came (plan item 131). desk waits for them, a jiffy at a time
            // while they come, five without any at most. The same for the styles of a styled
            // grid's row, a fifth of a second at most (rows that keep coming are shown meanwhile).
            if (n <= 1 && (g_more == 2 || hold)) {
                if (!t0)
                    t0 = jiffies();
                if (jiffies() - t0 >= 10)
                    g_more = hold = 0;
            }
            if (n <= 1 && (g_more ? more < 5 : hold && !more)) {
                more++;
                n = desk_sys(7, m, 1, 0);
            } else if (n > 1)
                more = 0;
        }
        if (g_dirty && !was)
            g_dsince = jiffies();
        // What the messages changed is drawn at once when they were few (a key typed: a row and
        // the cursor), else when they stop coming (a program that fills a list sends a line at a
        // time: drawn once, not once a line), or five times a second while they keep coming
        if (g_dirty && (busy < 8 || jiffies() - g_dsince >= 10)) {
            g_dirty = 0;                // (a pointer that steps: an index into g_win multiplies)
            Win *w = g_win;
            for (int i = 0; i < NW; i++, w++)
                if (w->dirty) {
                    int d = w->dirty;
                    w->dirty = 0;
                    for (int k = 0, bit = 1; k < NC; k++, bit <<= 1)    // (1 << k is a loop on a Z80)
                        if (d & bit) {
                            redraw_ctl(i, k);
                            ptr_poll();
                        }
                }
            g_drawn = jiffies();
        }
        int st = gfx_state();
        if (st == 1) {
            g_shown = 0;
            g_ptr_on = 0;
            continue;
        }
        if (g_remode) {                 // the other mode (Settings): the same holder may open the
            g_remode = 0;               // screen again; the windows start at the left, where one
            gfx_open(g_m0 ? 0 : 1);     // wider than the desktop begins
            ((char *)g_pic)[33] = g_m0;
            ptr_make();
            for (int i = 0; i < NW; i++)
                g_win[i].x = 0;
        }
        if (!g_shown) {                 // back from another console: the picture as it is
            g_shown = 1;
            gfx_inks(g_inks);
            redraw(0, 0, DW, DH);
            taskbar();
            ptr_show();
        }
        char kb[8];
        int nk = read(0, kb, 8);
        for (int k = 0; k < nk; k++)
            if (kb[k] == 27 && g_menu >= 0 && k + 2 < nk && kb[k + 1] == '[')
                k += 2;                 // a cursor key (ESC [ x): it moves the pointer to the menu's
            else                        // lines, and is not the ESC that closes the menu
                key(kb[k] & 255);
        if (g_nkeys)                    // (plan item 132: a turn of this loop called into three
            keys_send();                // other parts of the program whether or not there was
        g_moved = 0;                    // anything for them: half a millisecond each)
        int mp[3];
        gfx_mouse(mp);                  // (ptr_poll, here)
        g_mb = (g_mb & 0xFF00) | mp[2];
        if (mp[0] || mp[1])
            ptr_move(mp[0], -mp[1]);
        gfx_keys(keys);
        int down = memcmp(keys, g_nokeys, 10);  // (most turns no key is down: ten gfx_key less)
        if (down) {                     // the cursor keys and the joystick move it too, COPY and fire click
            int step = held > 10 ? 4 : 2, dx = 0, dy = 0;
            if (gfx_key(keys, KEY_LEFT) || gfx_key(keys, KEY_JOY_LEFT)) dx -= step;
            if (gfx_key(keys, KEY_RIGHT) || gfx_key(keys, KEY_JOY_RIGHT)) dx += step;
            if (gfx_key(keys, KEY_UP) || gfx_key(keys, KEY_JOY_UP)) dy -= step;
            if (gfx_key(keys, KEY_DOWN) || gfx_key(keys, KEY_JOY_DOWN)) dy += step;
            held = dx || dy ? held + 1 : 0;
            if (dx || dy)
                ptr_move(dx, dy);
        } else
            held = 0;
        int b = (g_mb & 1) || (down && (gfx_key(keys, KEY_COPY) || gfx_key(keys, KEY_FIRE1)
                || gfx_key(keys, KEY_FIRE2)));
        if (!b && !oldb && (g_mb & 0x100)) {        // pressed and let go while this was busy
            click(1);
            click(0);
        } else if (b != oldb)
            click(b);
        g_mb &= 0xFF;
        oldb = b;
        long now = jiffies();
        if (now - tclock >= 50) {       // the clock, once a second
            tclock = now;
            wait_check();
            int mm = g_clock[4];
            clock_text();
            if (mm != g_clock[4])
                taskbar();
        }
    }
    leave();
    return 0;
}
