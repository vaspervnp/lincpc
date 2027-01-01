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
#pragma first flush has home u16 memk load setup_pic number_after read_rc leave win_banks clock_text launch reap play run autostart
// And each part begins with these (plan item 199): left to the linker, a function that grew pushed
// the ones after it into the next part (tools/mklx.py; build/desk/DESK.map says what is where)
#pragma part gfx_at draw_win ptr_show app_cmp click
#include "pic.h"
#include "font4.h"
#include "font8.h"
#include "icons.h"

int desk_sys(int op, const void *p, int de, int bc);
int desk_call(int address, int a, int b, int c, int d, int e);

const char *g_mod = "/usr/lib/desk/kmod.bin";

// ---- the module: desk -k --------------------------------------------------------------------
extern char g_band[];
#define g_buf g_band                    // (128 bytes of it: `desk -k` draws nothing)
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
    char *m = (char *)malloc(1500);     // (1,259 bytes since plan item 197; 1,200 was the room,
    int n = fd < 0 ? -1 : read(fd, m, 1500);    //  and a module cut short reset the machine)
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
// In Mode 2 (plan item 171) a pixel is half as wide and the screen has two pens: the 80 columns
// of Mode 1, each of eight pixels. The band's bytes are Mode 2's then, and so are the pictures of
// the windows drawn in it: the text from a font of eight pixels a cell (tools/mkfont8.py), the
// rest from what is said in Mode 1's pens, which pic.asm turns into ink, paper and dots.
// Each of the four desktops has its mode (plan item 177: "mode a b c d" in ~/.deskrc; one number
// is all four's): the screen is in the mode of the desktop on it, g_wm[g_ws].
char g_wm[4] = {1, 1, 1, 1};
int g_m0;                               // 1: the screen is in Mode 0
int g_m2;                               // 1: in Mode 2
int g_dw = VW;
int g_tbw = 13, g_tbd = VW - 15;        // the taskbar: a window's button, where the desktops' are
int g_remode;                           // 1: the screen is to be opened in another mode: another
                                        // desktop came, or this one's changed (the main loop does)
#define DW g_dw
char g_bank[16];                        // the text bank, the windows' pictures', the screen's,
                                        // &bank_set, &cur_bank
int g_tbank;                            // the text bank: what grids and menus hold
int g_dict;                             // the bank with the menus' words in another language (plan item 248: word, tr),
char g_lang[3];                         // 0: they stay as they are; "lang el" in ~/.deskrc
enum { NWB = 4 };                       // banks for the windows' own pictures, at most
char g_wb[NWB];
int g_nwb;
int g_pic;                              // the routines (pic.asm) in memory
enum { x0 = 0, y0 = 0 };                // where the screen is on the desktop: the same place
int g_bg = P1;                          // the desktop's byte: one pen (~/.deskrc: background)
int g_shown = 1;                        // the picture is on the screen (not another console)
// What lies behind the windows may be a picture (plan item 261): ~/.wallpaper, 80 bytes a line in the
// desktop's pens as gifpic and desklook write it. It has one of the banks of g_wb for itself.
int g_wall;                             // which (from 1), 0: there is no picture, the desktop is one colour
// The screen saver (plan item 261): after g_save minutes without a key or the mouse (~/.deskrc: saver N)
// desksaver has the screen. The desktop goes on taking messages meanwhile, as on another console: what
// works in a window goes on working.
int g_save, g_rest;                     // the minutes, 0 never; those that have passed
int g_spid;                             // its process

void pput(int bank, int at, const char *from, int w, int h)
{
    desk_call(g_pic + 3, bank, at, (int)from, w, h);
}

int g_con;                              // the corners of a window being moved are on the screen
void corners_off();                     // (plan item 173, below: off before the screen is drawn on)

void pmove(int at, int from, int w, int h, int back)
{
    if (g_con)
        corners_off();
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

extern int bx, by, bw, bh;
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
    if (g_lang[0])                      // (the menus' words)
        g_dict = g_bank[nb++] & 255;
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
    *(int **)(q + 74) = &bx;            // the band, for rect and box: its four words in a row (tests/desk.py looks)
    *(char **)(q + 76) = g_band;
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
    // Its size (plan item 172): the user's, by its right edge, its bottom or its corner; half the
    // desktop, when its title is let go at a side of it; the whole of it (the box in its title).
    char big;                           // 1: at a side or full size; rx, ry, rw, rh: as it was
    char cut;                           // 1: not the size its program gave it: a control that does
                                        // not fit is not drawn (of a grid, the cells that do are)
    int rx;
    char ry, rw, rh;
    char zt;                            // its program is still to be told its size (it was busy)
    char zw;                            // its size changed and it is not drawn yet: 1 its program was
                                        // told, 2 the program placed its controls, 3 and sends what
                                        // is in them (plan item 179)
    char deaf;                          // its program did not answer a size: drawn at once
    char adapt;                         // its program lays it out for its size and said so (win_adapt,
                                        // plan item 174): it fits a desktop of 40 columns. + 2: it
                                        // selects text (win_select, plan item 190: grid_held). + 4: it
                                        // is asked before its desktop's mode changes (win_draws, plan
                                        // item 199); + 8: its program draws in a picture's store itself
    char fw;                            // the width it had before it was made a desktop's (0: it was not)
                                        // (512 bytes: g_win[i] is a shift, not a call of __mul)
};
Win g_win[NW];
int g_ws;                               // the desktop on the screen, 0-3 (four of the screen's size: a
                                        // window remembers which it is on, nothing more is kept)

int g_dirty;                            // some window has dirty controls (the main loop looks only then)
long g_zt, g_zlast;                     // a window waits to be drawn in its new size (Win.zw): since
                                        // when, and its program's last message (plan item 179)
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
// g_isz bytes; one stays while its window is open (a window's own picture gives way to it). Since
// plan item 199 a program may draw in one itself (Paint: deskdraw.h; the control's text[5] is not
// 0): it is told where the store is, it says which part it changed ('q': img_part), and the
// control shows some of its columns: text[4] the first byte of a line shown, w how many columns.
enum { NI = 4 };
int img_lines(Ctl *c, int all);
char g_ib[NI];
int g_iat[NI], g_isz[NI];
// A picture in the sixteen pens of Mode 0 (ctl_image16, plan item 175; the control's n is 1) is kept
// as the screen has it, two pixels a byte, two bytes a column. No band can hold it: band_show puts
// it on the screen itself once the band is there (show16). Its control's sel is the bytes of a line.
char g_iw[NI], g_ic[NI];                // a store's picture: its window, and its control there
int g_n16;                              // how many are in sixteen pens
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

// The measures of the mode of the desktop on the screen, and pic.asm's flags and font for it. As
// soon as that mode is another: what is drawn from then on, into the windows' own pictures too, is
// the new mode's, while the screen stays as it is (g_shown is 0) until the main loop opens it.
void mode_now()
{
    int m = g_wm[g_ws];
    g_m0 = m == 0;
    g_m2 = m == 2;
    g_dw = g_m0 ? VW / 2 : VW;
    g_tbw = g_m0 ? 7 : 13;
    g_tbd = g_dw - 15;
    if (g_pic)
        desk_call(g_pic + 56, g_m0, g_m2, (int)(g_m2 ? font8 : font4), 0, 0);
    g_pfg = -1;                         // (the pens of the text are the mode's)
}

// /tmp/.deskmode says which desktop is on the screen and its mode ("mode 1", "desk 2"): Settings
// shows and sets that one's; gifpic makes a picture for it
void mode_tell()
{
    char t[16];
    strcpy(t, "mode 0\ndesk 1\n");
    t[5] += g_wm[g_ws];
    t[12] += g_ws;
    int fd = open("/tmp/.deskmode", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, t, 14);
        close(fd);
    }
}


void pens(int fg, int bg);

// a rectangle of one byte, what the band holds of it (pic.asm's rect; y also says where Mode 2's dots are)
void bfill(int x, int y, int w, int h, int byte)
{
    desk_call(g_pic + 68, x, y, w, h, byte & 255);
}

// that, with a black line around it: a button, a field, a list (pic.asm's box: plan item 243)
void bbox(int x, int y, int w, int h, int byte)
{
    desk_call(g_pic + 71, x, y, w, h, byte);
}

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

// ---- the menus' language (plan item 248) ---------------------------------------------------------
// What programs give as a title, a menu, a button or a label is looked up here, so they know nothing of it, and those
// that are written later are in that language as far as its list has their words. tools/mklang.py makes the list, which is
// in a bank of its own; its Greek letters are single bytes from 128 on, else half of a label would have no room.
void dget(int at, char *to, int n) { desk_call(g_pic + 12, g_dict, at, (int)to, n, 0); }

void dict_load()
{
    char b[200];
    int fd, n, at = 0x4000;
    strcpy(b, "/usr/share/desk/lang/");
    strcat(b, g_lang);
    fd = open(b, O_RDONLY, 0);
    while (fd >= 0 && at < 0x7F00 && (n = read(fd, b, 200)) > 0) {
        if (at == 0x4000 && memcmp(b, "LG\1", 3))
            break;
        pput(g_dict, at, b, n, 1);
        at += n;
    }
    if (fd >= 0)
        close(fd);
    if (at < 0x4300)
        g_dict = 0;
}

int word(char *s, int size)             // s in the other language, if the list has it: 1. Numbers stay in their places
{
    char k[64], was[64], e[72], *d = was, *t;
    int n = 0, h, h2, at, all = strlen(s), m = all;
    if (all > 61)
        return 0;
    strcpy(was, s);
    while (m && s[m - 1] == ' ')        // (blanks behind it, which wipe out what was longer, stay)
        m--;
    for (t = s; t < s + m; t++)
        if (*t < '0' || *t > '9')
            k[n++] = *t;
        else if (t == s || t[-1] < '0' || t[-1] > '9')
            k[n++] = '#';
    if (n < 2)
        return 0;
    h = memsum(k, n);
    h2 = memsum(k + 1, n - 1);
    dget(0x4004 + (h & 255) * 2, (char *)&at, 2);
    for (; at; at += e[0]) {
        dget(at, e, 70);
        if (!e[0])
            return 0;
        if (e[1] == (h >> 8 & 255) && e[2] == (h2 & 255) && e[3] == (h2 >> 8 & 255) && e[4] == n)
            break;
    }
    if (!at)
        return 0;
    for (n = 0, t = e + 5; *t && n < size - 1; t++) {
        if (*t == '#') {
            while (*d && (*d < '0' || *d > '9'))
                d++;
            if (*d) {
                while (*d >= '0' && *d <= '9' && n < size - 1)
                    s[n++] = *d++;
                continue;
            }
        }
        s[n++] = *t;
    }
    while (m < all && n < all && n < size - 1)
        s[n++] = ' ';
    s[n] = 0;
    return 1;
}

void tr(char *s, int size)              // the same; of "Paint - x.scr" and "Windows: Black" each half by itself
{
    char a[60], b[60], *p = s;
    int n;
    if (!g_dict || !*s || word(s, size))
        return;
    for (; *p && memcmp(p, ": ", 2) && memcmp(p, " - ", 3); p++)
        ;
    n = p - s;
    if (!*p || !n || strlen(s) > 57)
        return;
    strcpy(b, p);
    memcpy(a, s, n);
    a[n] = 0;
    if (word(a, size) | word(b + (*p == ':' ? 2 : 3), 40)) {
        scpy(s, a, size);
        n = strlen(s);
        scpy(s + n, b, size - n);
    }
}

void tr_menu(char *s, int size)         // "File|Open|Quit", each; as it was when they have no room
{
    char o[64], w[40], *p = s, *q;
    int n;
    if (!g_dict || word(s, size))       // (a menu may be in the list as a whole: with shorter words)
        return;
    o[0] = 0;
    for (;;) {
        for (q = p; *q && *q != '|'; q++)
            ;
        n = q - p;
        if (n > 38)
            return;
        memcpy(w, p, n);
        w[n] = 0;
        tr(w, 40);
        if (strlen(o) + strlen(w) + 2 > size)
            return;
        strcat(o, w);
        if (!*q)
            break;
        strcat(o, "|");
        p = q + 1;
    }
    strcpy(s, o);
}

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
        u8next(&s);                     // a character with no glyph: a ?
        desk_call(g_pic + 41, (int)at, (int)"?", 1 | rows << 8, line | r0 << 8, (int)g_tab);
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
    bbox(x, y, w, h, 0x100);
}

void bicon(int x, int y, int k);

#define g_row ((char *)pic_gap + 240)   // a row of a grid's text, 82 bytes: behind the hourglass (HPTR) in what
enum { ROW_FITS = 1 / (pic_nrel >= 322) };      // setup_pic alone reads (desk's stack has little room: plan item 243)
enum { GA_GREEK = 16 };                 // in a styled grid's styles: the cell's character c is Greek
                                        // letter c - 32 (bit 7: inverse), from UTF-8 (grid_put)

// a grid: the rows that meet the band, by pic.asm's grows, from the text bank: the cells in their
// styles, the underlines, the icons, the chosen row and the cursor. Rows that are whole in the band
// go in one call; one that the band cuts (a window drawn in bands) in a call of its own, which
// draws the lines of it that the band holds. (All of this was C, a call to pic.asm for each run of
// cells of one style: 5 ms of C a row, and the cells with a style from a table at 300 microseconds
// each. A row of 56 cells with styles took desk 59 ms from message to screen, now 32: plan item 168.)
int g_gx1 = 32767, g_gy1 = 32767;       // where a grid ends: its window's frame, in a window that
                                        // is smaller than its program made it (draw_ctl)
void draw_grid(Ctl *c, int x, int y)
{
    int cols = c->w, rows = c->down;
    int c0 = x < bx ? bx - x : 0, c1 = x + cols > bx + bw ? bx + bw - x : cols;
    if (x + c1 > g_gx1)
        c1 = g_gx1 - x;
    if (c0 >= c1)
        return;
    int rf = by > y ? (by - y) / 7 : 0, rl = (by + bh - 1 - y) / 7 + 1;   // (the rows that meet the
    if (rl > rows)                                                      // band: one, when a key
        rl = rows;                                                      // changed one)
    if (rl > (g_gy1 - y) / 7)           // (whole rows)
        rl = (g_gy1 - y) / 7;
    int par[14];
    par[2] = c1 - c0;
    par[5] = cols;
    par[6] = bw;
    par[8] = g_tbank;
    par[10] = c->text[2] ? (int)icons : 0;      // (characters 1-31: only in a grid that has had any)
    par[11] = (int)icon_mask;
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
    const unsigned char *d = icons + k * 14, *m = icon_mask + k * 7;     // (a byte a row: a bit a pixel)
    if (x >= bx && x + 2 <= bx + bw && y >= by && y + 7 <= by + bh) {    // all of it: pic.asm
        desk_call(g_pic + 47, (int)(g_band + (y - by) * bw + x - bx), (int)d, (int)m, bw, 0);
        return;
    }
    for (int r = 0; r < 7; r++, d += 2, m++) {
        int yy = y + r;
        if (yy < by || yy >= by + bh)
            continue;
        char *p = g_band + (yy - by) * bw + x - bx;
        if (x >= bx && x < bx + bw)     // (pic.asm's ib: in Mode 2 the byte is not the icon's own)
            desk_call(g_pic + 35, (int)p, (int)d, (*m >> 4) * 17, 0, 0);
        if (x + 1 >= bx && x + 1 < bx + bw)
            desk_call(g_pic + 35, (int)(p + 1), (int)(d + 1), (*m & 15) * 17, 0, 0);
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

// h lines of w bytes kept in a bank at `at`, `step` apart (a window's own picture, a program's),
// which are the rectangle at x, y of the desktop: what the band holds of them, into the band
void bcopy(int bank, int at, int step, int x, int y, int ww, int hh)
{
    int ax = x > bx ? x : bx, ay = y > by ? y : by;
    int ex = x + ww < bx + bw ? x + ww : bx + bw, ey = y + hh < by + bh ? y + hh : by + bh;
    if (ax >= ex || ay >= ey)
        return;
    set_stride(step);
    desk_call(g_pic + 12, bank, at + (ay - y) * step + (ax - x), (int)(g_band + (ay - by) * bw + (ax - bx)),
              (ex - ax) | bw << 8, ey - ay);
    set_stride(STRIDE);
}

int ctl_h(Ctl *c);

// A window whose size the user changed (plan item 172) may be smaller than what its program put
// in it. cut says so (cut_check): then a control that does not lie in it whole is not drawn and
// takes no click; of a grid the cells and the whole rows that fit are, and of a label its line.
// What is drawn for such a window is kept inside it (redraw_in), and the ways around drawing a
// window whole (a grid alone, a grid's pixels moved up) are not taken.
int ctl_whole(Win *w, Ctl *c)
{
    int cy = ctop(w) + c->y;
    if (c->kind == C_LABEL)             // (its text ends at the frame in any window)
        return cy + 9 <= w->y + w->h;
    return w->x + c->x + (c->kind == C_ICON ? 2 : c->w) <= w->x + w->w && cy + ctl_h(c) <= w->y + w->h;
}

void cut_check(Win *w)
{
    w->cut = 0;
    for (int k = 0; k < w->nctl; k++)
        if (!ctl_whole(w, &w->ctl[k]))
            w->cut = 1;
}

int ctl_fits(Win *w, Ctl *c)            // drawn, in a window that is cut
{
    int cx = w->x + c->x, cy = ctop(w) + c->y, ex = w->x + w->w, ey = w->y + w->h;
    if (c->kind == C_GRID)              // (its first cell)
        return cx + 1 < ex && cy + 8 <= ey;
    if (c->kind == C_LABEL)
        return cx + 1 < ex && cy + 9 <= ey;
    return ctl_whole(w, c);
}

void draw_ctl(Win *w, int k)
{
    Ctl *c = &w->ctl[k];
    int x = w->x + c->x, y = ctop(w) + c->y;
    if (c->kind == C_GRID) {
        g_gx1 = g_gy1 = 32767;
        if (w->cut) {
            g_gx1 = w->x + w->w - 1;
            g_gy1 = w->y + w->h - 1;
        }
        draw_grid(c, x, y);
        return;
    }
    if (c->kind == C_LABEL) {
        pens(1, 0);
        btext(x, y, c->text, w->w - c->x - 1);
    } else if (c->kind == C_BUTTON) {
        bbox(x, y, c->w, 12, c->down ? P2 : P0);
        int n = strlen(c->text);
        if (n > c->w - 1)
            n = c->w - 1;
        pens(1, c->down ? 2 : 0);
        btext(x + (n > c->w - 2 ? 1 : (c->w - n) / 2), y + 2, c->text, n);
        if (n > c->w - 2)               // (the last letter's blank pixel lies where the line is)
            bframe(x, y, c->w, 12);
    } else if (c->kind == C_ICON) {
        if (c->down)
            bfill(x, y, 2, 7, P2);
        bicon(x, y, c->n);
    } else if (c->kind == C_SCROLL) {
        draw_bar(x, y, c->down, get16(c->text), get16(c->text + 2), get16(c->text + 4));
        bframe(x, y, 2, c->down);
    } else if (c->kind == C_IMAGE) {    // a picture: the lines of it that have come, from the bank
        // (a box: no memory for it, or not a picture of this mode: four pens are Mode 1's and Mode
        // 0's, sixteen Mode 0's, two Mode 2's)
        int box = c->lb == NI || (c->n == 2 ? !g_m2 : c->n ? !g_m0 : g_m2);
        int vis = img_lines(c, box);    // (0: none of its lines show, image_view)
        if (vis && box)
            bframe(x, y, c->w, vis);
        else if (vis && c->n != 1)      // (sixteen pens: not in the band, show16)
            bcopy(g_wb[g_ib[c->lb] - 1], g_iat[c->lb] + c->text[2] * c->sel + c->text[4], c->sel, x, y, c->w, vis);
    } else if (c->kind == C_FIELD) {
        bbox(x, y, c->w, 12, P0);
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
        bbox(x, y, c->w, h, P0);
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

void draw_ctls(Win *w, int k)           // the controls from k on that meet the band
{
    int t = ctop(w), end = by + bh, n = w->nctl;
    Ctl *c = &w->ctl[k];                // (a pointer that steps: an index multiplies)
    for (; k < n; k++, c++) {
        int cy = t + c->y;
        if (cy >= end || cy + 9 <= by && cy + ctl_h(c) <= by)       // (none is lower than an icon's 7 lines)
            continue;
        int cx = w->x + c->x;
        if (cx >= bx + bw || cx + (c->kind == C_LABEL ? w->w - c->x : c->kind == C_ICON ? 2 : c->w) <= bx)
            continue;
        if (w->cut && !ctl_fits(w, c))
            continue;
        draw_ctl(w, k);
    }
}

int draw_over(Win *w)                   // the control that has every pixel of the band, and those over it: 1, drawn
{
    for (int k = w->nctl - 1; k >= 0; k--) {
        Ctl *c = &w->ctl[k];
        if (c->kind != C_GRID && c->kind != C_IMAGE)
            continue;
        int cx = w->x + c->x, cy = ctop(w) + c->y;
        if (cx > bx || cy > by || cx + c->w < bx + bw)
            continue;
        int h = c->down * 7;
        if (c->kind == C_IMAGE) {       // (a picture that shows, no box)
            if (c->lb == NI || (c->n == 2 ? !g_m2 : c->n ? !g_m0 : g_m2))
                continue;
            h = img_lines(c, 0);
        }
        if (cy + h >= by + bh) {
            draw_ctls(w, k);
            return 1;
        }
    }
    return 0;
}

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
        bbox(w->x, w->y, w->w, w->h, P0);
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
    // A band that lies in a grid (rows of it that changed) or in a picture: that one alone, which has
    // every pixel of it, and the controls that lie over it (a page's picture stands over its rows, a
    // chart over a sheet's), not the window under them (which was filled and framed first; and while
    // any window had a picture, every grid was drawn so: plan item 208).
    if (!w->cut && draw_over(w))
        return;
    if (w->y + TH > by) {               // the title bar (not when a row below it is drawn)
        int act = i == g_focus;
        bfill(w->x, w->y, w->w, TH, act ? P2 : P3);
        pens(act ? 1 : 0, act ? 2 : 3);
        int four = w->w >= 22;          // (a narrow one: the three)
        btext(w->x + 2, w->y + 1, w->title, w->w - (four ? 16 : 13));
        if (four) {                     // full size, or back from it and from a side
            bfill(w->x + w->w - 12, w->y + 1, 2, 8, P0);
            bicon(w->x + w->w - 12, w->y + 2, w->big ? I_WINDOW : I_UP);
        }
        bfill(w->x + w->w - 9, w->y + 1, 2, 8, P0);          // minimize
        bicon(w->x + w->w - 9, w->y + 2, I_DOWN);
        bfill(w->x + w->w - 6, w->y + 1, 2, 8, P0);          // to the next desktop
        bicon(w->x + w->w - 6, w->y + 2, I_RIGHT);
        bfill(w->x + w->w - 3, w->y + 1, 2, 8, P0);          // the close box
        bicon(w->x + w->w - 3, w->y + 2, I_CLOSE);
    }
    // The window's paper, but not under a grid that is over all the band's lines: it draws every
    // cell, and its rows were filled twice, most of a large window (plan item 179).
    int g0 = w->x + w->w, g1 = g0;
    if (!w->cut)
        for (int k = 0; k < w->nctl; k++) {
            Ctl *c = &w->ctl[k];
            int cy = ctop(w) + c->y;
            if (c->kind == C_GRID && cy <= by && cy + c->down * 7 >= by + bh && c->w > g1 - g0) {
                g0 = w->x + c->x;
                g1 = g0 + c->w;
            }
        }
    if (g0 > w->x)
        bfill(w->x, w->y + TH, g0 - w->x, w->h - TH, P0);
    if (g1 < w->x + w->w)
        bfill(g1, w->y + TH, w->x + w->w - g1, w->h - TH, P0);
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
    draw_ctls(w, 0);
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
    int at = 0x4000, moved = b + 1 != g_wall;
    if (!moved)
        return 0;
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
    // (Not a window that is most of all a picture its program draws in, which is kept already: every
    // part of it that changed left the window's own behind, and to be drawn whole: plan item 208)
    if (w->adapt & 8)
        for (int k = 0; k < w->nctl; k++) {
            Ctl *c = &w->ctl[k];
            if (c->kind == C_IMAGE && c->text[5] && c->w * (c->down & 255) > w->w * w->h / 2) {
                w->pb = 0;
                return 0;
            }
        }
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
    bcopy(g_wb[w->pb - 1], w->pat, w->w, w->x, w->y, w->w, w->h);
}

// ---- a rectangle of the desktop, drawn into the picture and shown -------------------------
int g_ptr_on;
int g_ux, g_uy;                         // where the pointer is shown: its byte across, its line
void ptr_hide();
void ptr_show();
void ptr_poll();
void band_show(int more, int fill);
void show16();

// the desktop's own byte: its pen; in Mode 2 a grey (pen 3's) unless it is the paper, since the
// windows' titles are ink there and the desktop comes in ink (the text's pen)
int bg_pen()
{
    return g_m2 && g_bg ? P3 : g_bg;
}

// What is behind the windows, in columns x to x + w - 1 of the band: the picture or the colour (Mode 2
// has no picture in four pens; Mode 0 shows the middle of it, half the columns)
void behind(int x, int w)
{
    if (w <= 0)
        return;
    if (g_wall && !g_m2)
        bcopy(g_wb[g_wall - 1], 0x4000 + (by << 6) + (by << 4) + x + (g_m0 ? 20 : 0), 80, x, by, w, bh);
    else
        bfill(x, by, w, bh, bg_pen());
}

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
    for (int k = 0; k < g_nz; k++) {   // (pictures to copy from: up to date first, but for a small part of
        Win *o = &g_win[g_z[k]];        // one, which is drawn without it: a menu that closed)
        if (o->stale && w * h > o->w * o->h / 2 && o->state >= W_SHOWN
            && o->x < x + w && x < o->x + o->w && o->y < y + h && y < o->y + o->h)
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
            int one = !g_wall || g_m2;
            if (!one)
                behind(bx, bw);
            band_show(yy + lines < y + h, one);
            continue;
        }
        if (k0 < 0) {                   // the desktop: one colour (the pen's byte is the mode's:
            // pic.asm's rfill), but not under the window that is over most of the band's columns
            // on all of its lines, which is drawn over it: a desktop with a large window on it had
            // the colour put under nearly all of it first (plan item 179)
            int c0 = bx + bw, c1 = c0;
            for (int k = 0; k < g_nz; k++) {
                Win *o = &g_win[g_z[k]];
                if (o->state < W_SHOWN || o->y > by || o->y + o->h < by + bh)
                    continue;
                int a = o->x > bx ? o->x : bx, e = o->x + o->w < bx + bw ? o->x + o->w : bx + bw;
                if (e - a > c1 - c0) {
                    c0 = a;
                    c1 = e;
                }
            }
            behind(bx, c0 - bx);
            behind(c1, bx + bw - c1);
            k0 = 0;
        }
        for (int k = k0; k < g_nz; k++) {
            int j = g_z[k];
            if (g_win[j].state < W_SHOWN)
                continue;
            if (g_win[j].pb && !g_win[j].stale)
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
    if (g_con)
        corners_off();
    int on = g_ptr_on && g_ux < bx - x0 + bw && bx - x0 < g_ux + 3 && g_uy < by - y0 + bh
             && by - y0 < g_uy + 10;
    if (on)
        ptr_hide();
    if (fill)
        desk_call(g_pic, bx + (by << 8), bg_pen(), bw, bh, 0);
    else
        desk_call(g_pic + 50, bx + (by << 8), (int)g_band, bw, bh, bw);
    if (g_n16 && !fill)                 // (pictures in sixteen pens: over the band, on the screen)
        show16();
    if (on)
        ptr_show();
    if (more)
        ptr_poll();
}

// The pictures in sixteen pens (Mode 0, plan item 175), where the band that was just shown holds
// them: each from its bank straight on to the screen (pic.asm's nshow), then what lies in front
// of it shown again from the band, which has the windows as they lie over one another. One that a
// window in front covers whole (in that band) is left alone.
void show16()
{
    for (int k = 0; k < NI; k++) {
        int i = g_iw[k];
        Win *w = &g_win[i];
        Ctl *c = &w->ctl[g_ic[k] & 15];
        if (!g_ib[k] || c->n != 1 || !g_m0 || w->state != W_SHOWN || w->cut && !ctl_whole(w, c))
            continue;
        int x = w->x + c->x, y = ctop(w) + c->y, ex = x + c->w, ey = y + img_lines(c, 0);
        int ax = x > bx ? x : bx, ay = y > by ? y : by;
        if (ex > bx + bw) ex = bx + bw;
        if (ey > by + bh) ey = by + bh;
        if (ax >= ex || ay >= ey)
            continue;
        int z = 0, z0, over = 0;
        while (g_z[z] != i)
            z++;
        z0 = z + 1;
        for (z = z0; z < g_nz; z++) {
            Win *o = &g_win[g_z[z]];
            if (o->state >= W_SHOWN && o->x <= ax && o->y <= ay && o->x + o->w >= ex && o->y + o->h >= ey)
                over = 1;
        }
        if (over)
            continue;
        desk_call(g_pic + 30, g_wb[g_ib[k] - 1],
                  g_iat[k] + (ay - y + c->text[2]) * c->sel + c->text[4] + ((ax - x) << 1),
                  ax + (ay << 8), ((ex - ax) << 1) | c->sel << 8, ey - ay);
        for (z = z0; z < g_nz; z++) {   // what is in front of it: from the band again
            Win *o = &g_win[g_z[z]];
            if (o->state < W_SHOWN)
                continue;
            int cx = o->x > ax ? o->x : ax, cy = o->y > ay ? o->y : ay;
            int dx = o->x + o->w < ex ? o->x + o->w : ex, dy = o->y + o->h < ey ? o->y + o->h : ey;
            if (cx < dx && cy < dy)
                desk_call(g_pic + 50, cx + (cy << 8), (int)(g_band + (cy - by) * bw + cx - bx), dx - cx, dy - cy, bw);
        }
    }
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

// the lines of the next band of window w, from line y of the desktop on, `lines` at most: one that ends in a
// grid's rows ends with a row. (A row that a band cuts is drawn twice, its lines in two calls and its icons a
// byte at a time: a tenth of the time that Files' window took: plan item 243.)
int band_end(Win *w, int y, int lines)
{
    if (w->state != W_SHOWN)
        return lines;
    int t = ctop(w);
    Ctl *c = w->ctl;
    for (int k = 0; k < w->nctl; k++, c++)
        if (c->kind == C_GRID) {
            int cy = t + c->y, n = y + lines - cy;
            if (n > 7 && n < c->down * 7) {
                n %= 7;
                return n < lines ? lines - n : lines;
            }
        }
    return lines;
}

// a part of window i changed
void redraw_in(int i, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    if (w->cut) {                       // (a control larger than its window: what lies in it)
        if (x + ww > w->x + w->w) ww = w->x + w->w - x;
        if (y + hh > w->y + w->h) hh = w->y + w->h - y;
        if (ww <= 0 || hh <= 0)
            return;
    }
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
        for (int yy = y; yy < y + hh; yy += bh) {
            bx = x;
            by = yy;
            bw = ww;
            bh = y + hh - yy <= lines ? y + hh - yy : band_end(w, yy, lines);
            draw_win(i);
            if (got && !w->stale) {
                set_stride(w->w);
                pput(g_wb[w->pb - 1], w->pat + (by - w->y) * w->w + (bx - w->x), g_band, bw, bh);
                set_stride(STRIDE);
            }
            band_show(yy + bh < y + hh, 0);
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
// columns each: 13, 7 in Mode 0), the four desktops (8), the clock (5 and a column). Drawn in pieces, each in
// the band, and only those that are not on the screen already: all of it took 85 ms, and a program that starts
// had it drawn three times (plan item 243). g_tbar: what each piece shows; taskbar(1): none is there any more.
int g_tbar[8];                          // the start button, the windows' (four at most), the desktops, the clock

int tb_new(int k, int sum, int x, int w)        // piece k at column x: is it another than it was? the band for it, then
{
    if (g_tbar[k] == sum)               // (0: not drawn yet)
        return 0;
    g_tbar[k] = sum;
    bx = x;
    by = 0;
    bw = w;
    bh = TBH;
    bfill(x, 0, w, TBH, P0);
    bfill(x, 0, w, 1, P1);              // (the bar's top line)
    return 1;
}

void tb_show()
{
    if (g_shown) {
        int on = g_ptr_on && g_uy > TBY - 10 && g_ux < bx + bw && bx < g_ux + 3;
        if (on)
            ptr_hide();
        desk_call(g_pic + 50, bx + (TBY << 8), (int)g_band, bw, TBH, bw);
        if (on)
            ptr_show();
    }
}

void taskbar(int all)
{
    if (all)
        memset(g_tbar, 0, sizeof g_tbar);
    int st = g_menu >= 0 && !g_win[g_menu].cid, x = 10, k = 0;
    if (tb_new(0, 2 + st, 0, 10)) {
        bfill(0, 1, 9, 10, st ? P1 : P2);
        pens(st ? 0 : 1, st ? 1 : 2);
        btext(1, 2, "LinCPC", 6);
        tb_show();
    }
    Win *w = g_win;
    for (int i = 1; x + g_tbw <= g_tbd; i++, x += g_tbw + 1) {
        while (k < NW && !on_bar(w)) {
            k++;
            w++;
        }
        int act = k == g_focus, sum = 1;        // (no window: empty)
        if (k < NW) {
            sum = 2 + k * 2 + act;
            for (char *t = w->title; *t; t++)
                sum = sum * 3 + *t;
            sum |= !sum;
        }
        if (tb_new(i, sum, x, x + 2 * g_tbw + 1 > g_tbd ? g_tbd - x : g_tbw + 1)) {
            if (k < NW) {
                bbox(x, 1, g_tbw, 10, act ? P1 : P0);
                pens(act ? 0 : 1, act ? 1 : 0);
                btext(x + 1, 2, w->title, g_tbw - 2);
            }
            tb_show();
        }
        if (k < NW) {
            k++;
            w++;
        }
    }
    if (tb_new(6, g_ws + 1, g_tbd, 9)) {       // the desktops, 1-4: the one on the screen black
        for (int d = 0; d < 4; d++) {
            int on = d == g_ws, dx = g_tbd + 2 * d;
            bbox(dx, 1, 2, 10, on ? P1 : P0);
            pens(on ? 0 : 1, on ? 1 : 0);
            char n[2] = {(char)('1' + d), 0};
            btext(dx, 2, n, 1);
        }
        tb_show();
    }
    if (tb_new(7, g_clock[4] + g_clock[3] * 10 + (g_clock[1] + g_clock[0] * 10) * 60, DW - 6, 6)) {
        pens(1, 0);
        btext(DW - 6, 2, g_clock, 5);
        tb_show();
    }
}

// ---- the pointer --------------------------------------------------------------------------
int px = 160, py = 100;                 // on the screen, in pixels
// The arrow and the hourglass, six pixels by ten lines, two bits a pixel from bit 15 down: 0 the
// screen as it is, 1 paper, 2 ink (as strings of ".01" they were 180 bytes of desk's memory, which
// is its stack's: plan item 179). The arrow:  1.....  11....  101...  1001..  10001.  100001  100111
// 101...  11....  1.....   The hourglass:  111111  100001  100001  010010  001100  001100  010010
// 110011  111111  111111
int g_arrow[10] = {0x8000, 0xA000, 0x9800, 0x9600, 0x9580, 0x9560, 0x96A0, 0x9800, 0xA000, 0x8000};
int g_hglass[10] = {0xAAA0, 0x9560, 0x9560, 0x6590, 0x5A50, 0x5A50, 0x6590, 0xA5A0, 0xAAA0, 0xAAA0};
char g_ptr[4][60];                      // four shifts: 3 bytes x 10 lines of mask and picture
                                        // (In Mode 0, of two pixels a byte: two shifts of 4 bytes x
                                        // 10 lines, in the same room.) The same of the hourglass are
#define HPTR ((char *)pic_gap)          // where pic.asm's gaps were, which setup_pic alone reads (the
                                        // first 240 bytes of them: desk's stack has little room)
int g_wait;                             // the hourglass is shown
char g_under[40];
int g_us;                               // the pointer's byte on the screen (g_ux: its column)

// (A pixel at a time, its byte and its bits kept as they go: with a division and a remainder for
// every pixel of every byte this was 0.4 to 0.65 s at each change of the screen's mode, most of the
// second a desktop of another mode took to come: plan item 179.)
void ptr_make1(int *shape, char *out)
{
    int ppb = g_m0 ? 2 : 4, nb = g_m0 ? 8 : 6, m = g_m0 ? 0xAA : g_m2 ? 0xC0 : 0x88;     // pixels a byte, bytes
    int one = g_m2 ? 0xC0 : 0x80;       // across (a mask and a picture each), the first pixel's bits (in
    for (int s = 0; s < ppb; s++)       // Mode 2 a pixel of the pointer is two of the screen's)
        for (int r = 0; r < 10; r++) {
            int row = shape[r];
            for (int b = 0; b < nb; b += 2) {
                out[b] = 0xFF;
                out[b + 1] = 0;
            }
            int b = 0, j = 0, mk = m, on = one;
            for (int i = -s; i < 6; i++) {      // (the s pixels before it: the shift)
                if (i >= 0) {
                    if (row & 0xC000) {
                        out[b] &= ~mk;
                        if (row & 0x8000)
                            out[b + 1] |= on;
                    }
                    row <<= 2;
                }
                if (++j == ppb) {
                    j = 0;
                    b += 2;
                    mk = m;
                    on = one;
                } else {
                    mk >>= 1;
                    on >>= 1;
                    if (g_m2) {
                        mk >>= 1;
                        on >>= 1;
                    }
                }
            }
            out += nb;                  // (shift after shift, line after line)
        }
}

void ptr_make()
{
    ptr_make1(g_arrow, g_ptr[0]);
    ptr_make1(g_hglass, HPTR);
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
        const char *p = g_wait ? HPTR : g_ptr[0];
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
    g_rest = 0;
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

void wall_load();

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
    int mode = 1;
    g_lang[0] = 0;
    for (char *p = b; *p; p++)
        if (!memcmp(p, "lang ", 5) && p > b && p[-1] == '\n' && p[5] >= 'a')
            memcpy(g_lang, p + 5, 2);   // (the menus' language, at the desktop's start)
    for (int k = 0; k < 4; k++) {       // (a desktop with no number: the one before's)
        int v = number_after(b, "mode ", &at);
        if (v >= 0 && v <= 2)
            mode = v;
        g_wm[k] = mode;
    }
    at = 0;
    g_save = number_after(b, "saver ", &at);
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

// The lines of a picture that show (image_view, plan item 182: a picture inside a page that
// scrolls): from its line text[2] on, text[3] of them at most; of the lines that have come or,
// with `all`, of those it has.
int img_lines(Ctl *c, int all)
{
    int n = ((all ? c->down : c->top) & 255) - (c->text[2] & 255), m = c->text[3] & 255;
    return n < 0 ? 0 : n > m ? m : n;
}

int ctl_h(Ctl *c)                       // a control's height in lines
{
    return c->kind == C_LIST ? c->down * 9 + 2 : c->kind == C_GRID ? c->down * 7
           : c->kind == C_IMAGE ? img_lines(c, 1) : c->kind == C_SCROLL ? c->down & 255
           : c->kind == C_ICON ? 7 : c->kind == C_LABEL ? 8 : 12;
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
    if (c->kind == C_IMAGE) {           // a picture: the lines that came, of those that show
        int f = c->text[2] & 255, y1 = c->text[1] & 255, last = f + img_lines(c, 1) - 1;
        y0 = c->text[0] & 255;
        c->text[0] = 255;
        c->text[1] = 0;
        if (y0 < f)
            y0 = f;
        if (y1 > last)
            y1 = last;
        hh = y1 - y0 + 1;
        if (hh < 1)
            return;
        y0 -= f;
    }
    if (c->kind == C_SCROLL && c->text[7]) {
        y0 = c->text[6] & 255;
        hh = (c->text[7] & 255) - y0;
        c->text[7] = 0;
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
    for (int r = r0; r <= r1; r++)
        tput(TB_GRID + c->lb * 2048 + r * c->w, g_row, c->w);
    memset(g_row, 0, c->w);             // (plain styles)
    if (c->text[3])
        for (int q = r0; q <= r1; q++)
            tput(TB_GRID + ((c->text[3] & 255) - 1) * 2048 + q * c->w, g_row, c->w);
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
        } else if (!w->zw)              // (one that waits for its program to lay it out: then)
            redraw_win(i);
    }
    taskbar(0);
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
        } else if (w->ctl[k].kind == C_IMAGE && w->ctl[k].lb < NI) {
            g_ib[w->ctl[k].lb] = 0;
            g_n16 -= w->ctl[k].n == 1;
        }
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
        taskbar(0);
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

// How long the desktop sleeps when nothing goes on: to the clock's next minute (plan item 197).
// It was five seconds at a time, for the clock and for the programs that ended; but a program
// whose memory lies over the desktop's (sb, a game's compiler, anything large in a Terminal)
// stands still while the two change places, half a second there and back: a tenth of its time.
// When the minute began is known from the clock's seconds (g_tmin, clock_text), and the sleep
// ends a tenth of a second into the next. While a program started from the menu has shown no
// window yet (its hourglass ends after thirty seconds), five seconds as before. A key, the mouse
// and a message wake it as always, and so does the end of a program of its own (the module has
// it sleep on its own process, which the kernel wakes then). A key that came, or a program that
// ended, while the desktop was at work woke nobody: the module does not let it sleep on those,
// its receive comes back at once with nothing, and such a turn takes what ended (g_none).
//
// All of it with a module that wakes the desktop for a key that waits and for the end of its
// programs (g_modv: what the module answers when the desktop says it is the server, 1 since
// this item). With an older one, which stays in the kernel until the system starts again when
// the package was upgraded from a Terminal window, the sleeps are the old ones: a tenth of a
// second after anything that came (some), five seconds at most.
long g_tmin;
int g_modv;
int g_none;                             // this turn's wait brought no message

// What this program started and has ended is taken off the system's table: an ended program
// keeps its line there until the one that started it asks, and nothing here asked (plan item
// 183: twenty programs started from the menu, and no more would start). One that showed no
// window (a shell with a script: desk_run) ends the wait for it here, too, and one that ended
// with the hourglass on is no longer at work. Once a second while the desktop is awake, and in
// every turn whose wait brought no message: the time ran out, or the end of a program woke it.
void reap()
{
    int zp;
    while ((zp = waitpid(0, WNOHANG)) > 0) {
        if (zp == g_lpid)
            g_lpid = 0;
        if (zp == g_spid)
            g_spid = 0;
        busy_set(zp, 0);                // (and wait_set)
    }
}

int nap(int some)
{
    if (g_none)
        reap();
    if (g_modv < 1)
        return some ? 5 : 250;
    if (g_lpid)
        return 250;
    long left = g_tmin + 3005 - jiffies();
    if (left > 3005 || left < 5)        // (a clock that was set, or a minute that is late)
        return left < 5 ? 5 : 250;
    return (int)left;
}

// a program and its arguments, started: the hourglass until its window is there. (The start
// menu's, and what a program asks for with desk_run: started by the desktop, it does not lie
// over the desktop's memory as a program's own child would, plan item 165.)
void run(char *cmd);                    // (with main: this part of the program is full)

void fit_mode(int i);
void img_msg(int i, char *m, int n);    // (with main too)
void ws_move(int i);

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
        int bg = g_bg + g_wall;
        char old[4];
        memcpy(old, g_wm, 4);
        read_rc();
        wall_load();
        for (int j = 0; j < NW; j++) {  // a desktop with a window whose drawing would be lost: its
            Win *d = &g_win[j];         // program is asked, and the mode stays until it agrees (then
            int s = d->ws;              // it lets go, win_draws, and has ~/.deskrc read again: item 199)
            if (d->state != W_FREE && d->adapt & 4 && old[s] != g_wm[s]) {
                tell(d->pid, 'M', d->cid, 0, g_wm[s], 0);
                g_wm[s] = old[s];
            }
        }
        int here = old[g_ws] != g_wm[g_ws];
        if (here) {                     // the one on the screen: nothing more is drawn in the old
            menu_close();               // mode, and the main loop opens the screen in the new, as
            ptr_hide();                 // when the user comes back from another console
            g_shown = 0;
            g_remode = 1;
            mode_now();
        }
        for (int d = 0; d < 4; d++)     // a desktop in another mode: its windows start at the left,
            if (old[d] != g_wm[d])      // where one wider than the desktop begins, and are drawn
                for (int j = 0; j < NW; j++)    // anew (a picture is of the mode it was drawn in);
                    if (g_win[j].ws == d) {     // one whose program lays it out takes the desktop's
                        g_win[j].x = 0;         // width, or the one it had (fit_mode)
                        g_win[j].stale = 1;
                        fit_mode(j);
                        if (g_win[j].adapt & 8)     // (its picture is of the old mode: it is told)
                            tell(g_win[j].pid, 'M', g_win[j].cid, 2, g_wm[d], 0);
                    }
        if (here)
            return;
        gfx_inks(g_inks);
        if (bg != g_bg || g_wall)       // another background: the desktop's picture again (the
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
        tr(m + 8, 26);
        scpy(w->title, m + 8, 26);
        w->kf = -1;
        tell(pid, 'w', cid, 0, 0, 0);
        return;
    }
    int i = win_of(pid, m[2]);
    if (i < 0)
        return;
    Win *w = &g_win[i];
    if (w->zw) {                        // (its size changed: drawn when its program is quiet)
        g_zlast = jiffies();
        if (w->zw == 2 && k != 'p')
            w->zw = 3;
    }
    if (k == 'a' || k == 'b') {         // win_adapt: its program lays it out for the size it is given
        w->adapt |= k - 96;             // (1); win_select (2): it is told of a grid held (plan
        return;                         // item 190: grid_held)
    }
    if (k == 'd') {                     // win_draws (4): it is asked before its desktop's mode is
        w->adapt ^= 4;                  // another; once more: no longer (plan item 199)
        return;
    }
    if (k == 'n') {                     // win_next: to the next desktop, as the box in its title
        ws_move(i);
        return;
    }
    if (k == 'M') {                     // a menu: "Title|item|item..."
        if (w->nmenu == 4)
            return;
        m[n] = 0;
        tr_menu(m + 3, 61);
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
    if (k == 'C' || k == 'v' || k == 'q' || k == 'i') {     // a picture made, where one shows, which
                                        // part of one its program changed, the colours of pens 4-15
        img_msg(i, m, n);
        return;
    }
    if (k != 'R' && k != 'E' && k != 'Q'
        && (k == 'L' || k == 'B' || k == 'F' || k == 'I' || k == 'G' || k == 'N' || k == 'Y')) {
        if (w->nctl == NC)
            return;
        Ctl *c = &w->ctl[w->nctl];
        memset(c, 0, sizeof(Ctl));
        c->kind = k == 'L' ? C_LABEL : k == 'B' ? C_BUTTON : k == 'F' ? C_FIELD
                  : k == 'G' ? C_GRID : k == 'N' ? C_ICON : k == 'Y' ? C_SCROLL : C_LIST;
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
        } else {
            if (k != 'F')
                tr(m + 7, TXT);
            scpy(c->text, m + 7, TXT);
        }
        if (k == 'F' && w->kf < 0 && !has_grid(w))     // the first field gets what is typed
            w->kf = w->nctl;                        // (with a grid: the program)
        w->nctl++;
        redraw_ctl(i, w->nctl - 1);
        return;
    }
    if (k == 'T' && !m[3]) {            // control 0: the window's title (win_title, desk 2.17)
        tr(m + 4, 26);
        scpy(w->title, m + 4, 26);
        if (w->state == W_SHOWN)        // (the whole window was drawn: 0.4 s, at every card that Solitaire counts)
            redraw_in(i, w->x, w->y, w->w, TH);
        else
            w->stale = 1;
        taskbar(0);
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
        if (c->lb == NI || line >= (c->down & 255) || col >= c->sel || len < 1)
            return;
        if (len > c->sel - col)
            len = c->sel - col;
        pput(g_wb[g_ib[c->lb] - 1], g_iat[c->lb] + line * c->sel + col, m + 6, len, 1);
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
        Ctl *c = &w->ctl[j];
        // Of the bar what the thumb leaves and comes to is drawn: lines text[6] to text[7] (0: all of it;
        // it was, 2 columns by 112 lines or so, at every line that a text scrolled: plan item 208)
        int l0, l1, a0 = bar_thumb(c->down & 255, get16(c->text), get16(c->text + 2), get16(c->text + 4), &l0);
        memcpy(c->text, m + 4, 6);
        int a1 = bar_thumb(c->down & 255, get16(c->text), get16(c->text + 2), get16(c->text + 4), &l1);
        l0 += a0;
        l1 += a1;
        if (a0 == a1 && l0 == l1)
            return;
        if (a1 < a0)
            a0 = a1;
        if (l1 > l0)
            l0 = l1;
        if (!(w->dirty & 1 << j)) {
            c->text[6] = a0;
            c->text[7] = l0;
        } else if (c->text[7]) {        // (it waits to be drawn already)
            if (a0 < (c->text[6] & 255))
                c->text[6] = a0;
            if (l0 > (c->text[7] & 255))
                c->text[7] = l0;
        }
        w->dirty |= 1 << j;
        g_dirty = 1;
        return;
    }
    if (j < w->nctl && k == 'p') {      // ctl_place: the control there, that large (a program lays
        Ctl *c = &w->ctl[j];            // its window out again for the size the user gave it)
        int cw = m[6] & 255, ch = m[7] & 255;
        c->x = m[4];
        c->y = m[5];
        if (c->kind == C_GRID) {        // its cells are where its width puts them: empty, and the
            if (cw && ch && cw <= VW && cw * ch <= 2048) {      // program puts its text again
                c->w = cw;
                c->down = ch;
                c->top = 255;
                c->sel = -1;
                grid_blank(c, 0, ch - 1);
                grid_clean(c);
            }
        } else if (c->kind == C_SCROLL) {
            c->down = ch < 24 ? 24 : ch;
            c->text[7] = 0;
        } else if (c->kind == C_LIST) {
            c->w = cw;
            c->down = ch;
        } else if (c->kind == C_BUTTON || c->kind == C_FIELD)
            c->w = cw;
        w->dirty = 0x8000;              // (the whole window, when the messages stop)
        g_dirty = 1;
        w->deaf = 0;
        if (w->zw == 1)                 // (its size changed: its rows come next)
            w->zw = 2;
        return;
    }
    if (j < w->nctl && (k == 'T' || k == 'A' || k == 'Z')) {
        Ctl *c = &w->ctl[j];
        if (k == 'T') {
            if (c->kind != C_FIELD)
                tr(m + 4, TXT);
            scpy(c->text, m + 4, TXT);
        }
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
        int ow = w->w;
        fit_mode(i);                    // (wider than this desktop: its width, and its program told)
        w->state = W_SHOWN;
        if (w->w != ow) {               // drawn when the program has laid it out (the main loop)
            w->zw = 1;
            w->dirty = 0x8000;
            g_dirty = 1;
            g_zt = g_zlast = jiffies();
        }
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
enum { TB_APPS = 0x7C00, AREC = 24, NAPP = 42, NCAT = 8, E_CAT = 64, E_LEAVE = 100, AN = 21 };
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

// The picture behind the windows, from its file (the band is free while nothing is drawn). It takes the
// last bank in which no program has a picture; the windows that had theirs there are drawn without.
void wall_load()
{
    char path[64];
    int y = 0, n, k, b;
    home(path);
    strcat(path, "/.wallpaper");
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0 || read(fd, path, 4) != 4 || path[0] != 'L' || path[2] != VW)
        g_wall = 0;
    else {
        for (b = g_nwb; b > 1 && !g_wall; b--) {        // (one bank is the windows' at least)
            for (k = 0; k < NI && g_ib[k] != b; k++)
                ;
            if (k == NI)
                g_wall = b;
        }
        for (k = 0; k < NW; k++)
            if (g_wall && g_win[k].pb == g_wall)
                g_win[k].pb = 0;
        while (g_wall && y < VH) {
            n = 0;
            while (n < BUFSZ && (k = read(fd, g_band + n, BUFSZ - n)) > 0)
                n += k;
            if (!n)
                break;
            k = n / VW;
            pput(g_wb[g_wall - 1], 0x4000 + y * VW, g_band, VW, k < VH - y ? k : VH - y);
            y += BUFSZ / VW;
        }
    }
    if (fd >= 0)
        close(fd);
}

// the icons' names, for the third line of a program's file in /usr/share/desk/apps
const char *g_inames = " up down left right close folder file terminal notepad settings tasks info hello"
                       " ok warn disk home leave window play sheet doc mail web paint music cards mine"
                       " slides calendar chess zip ";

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
    char name[16], path[48], b[140], cat[12];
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
        memset(b + n, 0, 40);           // (a word may become longer)
        strcpy(cat, "Other");
        char *nl = strchr(b, '\n');
        if (!nl)
            continue;
        *nl = 0;
        char *e = strchr(nl + 1, '\n');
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
                    scpy(cat, f + 1, 12);
            }
            icon = icon_named(e + 1);
        }
        tr(cat, 12);
        tr(b, AN + 1);                  // (before they are put in order)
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
    taskbar(0);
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
        tr(t, AN + 1);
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
int g_size = -1, g_sw, g_sh;            // one whose size is being changed: its width, its height
int g_zowed;                            // a program was busy when its window's size changed

void size_tell()                        // the programs that were not told yet: 'z', the window's
{                                       // columns and the lines under its title and menus
    g_zowed = 0;
    for (int i = 0; i < NW; i++) {
        Win *w = &g_win[i];
        if (w->state == W_FREE || !w->zt)
            continue;
        if (w->pid && tell(w->pid, 'z', w->cid, w->w, w->h - (ctop(w) - w->y), 0) < 0 && errno == EAGAIN)
            g_zowed = 1;                // (its mailbox is full: at the main loop's next turn)
        else
            w->zt = 0;
    }
}

// Window i at (x, y), ww columns by hh lines (plan item 172): no smaller than its title and a line
// under it, no larger than a desktop, and on the desktop. Its picture is of the new size, and its
// program is told how large its inside is now ('z': EV_SIZE; one that does not know it goes on as
// it was, and what does not fit in its window is not drawn).
// a place and a size as a window may have them: r[0] to r[3], its x, y, columns and lines
void fit(int i, int *r)
{
    Win *w = &g_win[i];
    int least = ctop(w) - w->y + 9;
    if (r[2] < 16) r[2] = 16;
    if (r[2] > VW) r[2] = VW;
    if (r[3] < least) r[3] = least;
    if (r[3] > DH) r[3] = DH;
    if (r[0] + r[2] > DW) r[0] = DW - r[2];
    if (r[0] < 0) r[0] = 0;
    if (r[1] + r[3] > DH) r[1] = DH - r[3];
    if (r[1] < 0) r[1] = 0;
}

void win_size(int i, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    int ox = w->x, oy = w->y, ow = w->w, oh = w->h, r[4];
    r[0] = x;
    r[1] = y;
    r[2] = ww;
    r[3] = hh;
    fit(i, r);
    x = r[0];
    y = r[1];
    ww = r[2];
    hh = r[3];
    if (x == ox && y == oy && ww == ow && hh == oh)
        return;
    menu_close();
    w->x = x;
    w->y = y;
    w->w = ww;
    w->h = hh;
    cut_check(w);
    w->pb = 0;                          // (a picture of the new size)
    w->stale = 1;
    if (w->state != W_SHOWN) {          // (not on the screen: fit_mode, for one that is on another
        w->zt = 1;                      // desktop or is not shown yet)
        size_tell();
        return;
    }
    // What it leaves: the strips of where it was that it is not over now (all of where it was, the
    // window in it, was drawn before the window itself: plan item 179).
    if (x >= ox + ow || x + ww <= ox || y >= oy + oh || y + hh <= oy)
        redraw(ox, oy, ow, oh);
    else {
        int t = y > oy ? y : oy, b = y + hh < oy + oh ? y + hh : oy + oh;      // (the lines both have)
        if (y > oy)
            redraw(ox, oy, ow, y - oy);
        if (y + hh < oy + oh)
            redraw(ox, y + hh, ow, oy + oh - y - hh);
        if (x > ox)
            redraw(ox, t, x - ox, b - t);
        if (x + ww < ox + ow)
            redraw(x + ww, t, ox + ow - x - ww, b - t);
    }
    // The window itself: a program that lays its window out for the size (EV_SIZE) places its
    // controls and sends its rows again, and the window drawn now was drawn again then, and its
    // rows a third time as they came: 2.5 s for a Notepad made the whole desktop. So it waits for
    // its program (the main loop: a fifth of a second for the controls, then until the program is
    // quiet) and is drawn once. One whose program did not answer the last time is drawn now.
    w->zt = 1;
    if (w->pid && (w->adapt || !w->deaf)) {
        w->zw = 1;
        w->dirty = 0x8000;
        g_dirty = 1;
        g_zt = g_zlast = jiffies();
    } else
        redraw_win(i);
    size_tell();
}

// A window wider than its desktop (one in Mode 0 has 40 columns) takes the desktop's width, if its
// program lays it out for its size (win_adapt: it is told, as when the user gives it a size), and
// the width it had when it comes to a desktop with room for that (plan item 174). The window of a
// program that does not is left as it is: its title moves it from end to end.
void fit_mode(int i)
{
    Win *w = &g_win[i];
    int dw = g_wm[w->ws] ? VW : VW / 2, ww = w->w, f = w->fw & 255;
    if (!w->adapt || w->state == W_FREE)
        return;
    if (ww > dw) {
        if (!f)
            w->fw = ww;
        ww = dw;
    } else if (f && f <= dw && ww == VW / 2 && !w->big) {
        ww = f;
        w->fw = 0;
    } else
        return;
    win_size(i, ww > dw ? 0 : w->x, w->y, ww, w->h);
}

void win_big(int i, int x, int y, int ww, int hh)   // at a side or full size: as it was is kept
{
    Win *w = &g_win[i];
    if (!w->big) {
        w->rx = w->x;
        w->ry = w->y;
        w->rw = w->w;
        w->rh = w->h;
        w->big = 1;
    }
    win_size(i, x, y, ww, hh);
}

void win_full(int i)                    // the box in its title: the whole desktop, or as it was
{
    Win *w = &g_win[i];
    if (w->big) {
        w->big = 0;
        win_size(i, w->rx, w->ry & 255, w->rw & 255, w->rh & 255);
    } else
        win_big(i, 0, 0, DW, DH);
}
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
    taskbar(0);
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
    int mode = g_wm[g_ws];
    g_ws = d;
    g_focus = -1;
    mode_tell();
    if (mode != g_wm[d]) {              // a desktop in another mode: the main loop opens the screen
        ptr_hide();                     // in it and draws the desktop
        g_shown = 0;
        g_remode = 1;
        mode_now();
    } else
        redraw(0, 0, DW, DH);
    focus_top();
}

void ws_move(int i)                     // window i to the next desktop (the box beside its close box)
{
    Win *w = &g_win[i];
    menu_close();
    int mode = g_wm[w->ws], ox = w->x, ow = w->w, to = (w->ws + 1) & 3;
    if (w->adapt & 4 && mode != g_wm[to]) {     // (its program is asked first: win_draws)
        tell(w->pid, 'M', w->cid, 1, g_wm[to], 0);
        return;
    }
    w->ws = to;
    w->state = W_AWAY;
    if (mode != g_wm[w->ws]) {          // a desktop of another mode: its picture is not that one's,
        w->stale = 1;                   // and it may not fit where it was
        if (w->x + w->w > (g_wm[w->ws] ? VW : VW / 2))
            w->x = 0;
        fit_mode(i);                    // (or it takes that desktop's width)
        if (w->adapt & 8)
            tell(w->pid, 'M', w->cid, 2, g_wm[to], 0);
    }
    if (g_focus == i)
        g_focus = -1;
    redraw(ox, w->y, ow, w->h);         // (where it was: it was drawn where the window had been put)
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

// ---- the corners of a window being moved or sized (plan item 173) ---------------------------
// While the button is held on a title or on an edge, the window stays as it is and four corners
// show where it will be when the button is let go: under the pointer, the half or the quarter of
// the desktop at a side of the screen, the size an edge gives it. They are on the screen alone,
// in XOR (pic.asm's sxor: twice puts back what was there): put on when a turn of the main loop
// ends, taken off before anything else draws on the screen (a band, pixels moved), and both with
// the pointer hidden, which keeps what lies under it.
// (Here, with what is done when the button is let go, and not beside band_show, which they come
// off for: in that part of the program they pushed the pointer's routines into the next one, and
// a call between parts is a fifth of a millisecond.)
int g_kx, g_ky, g_kw, g_kh;             // where they are (the desktop's columns and lines)

void corners_xor()
{
    // an arm across of three columns and two lines; one down of eight lines, as wide as two of
    // Mode 1's pixels: half a byte there, a pixel of Mode 0 (in the desktop's four pens), half a
    // byte of Mode 2 (where sxor takes every other pixel of the mask: a grey would stay grey)
    int hb = g_m0 ? 6 : 3, hm = g_m0 ? 0xCC : 0xFF;
    int lm = g_m0 ? 0x88 : g_m2 ? 0xF0 : 0xCC, rm = g_m0 ? 0x144 : g_m2 ? 0x0F : 0x33;
    int x1 = g_kx + g_kw - 1, ya = g_ky << 8, yb = (g_ky + g_kh - 2) << 8;
    if (g_kx >= 0 && g_kx + 3 <= DW) {  // (of a window wider than the desktop: the ends that are on it)
        desk_call(g_pic + 65, g_kx + ya, hm, hb, 2, 0);
        desk_call(g_pic + 65, g_kx + ya + 0x200, lm, 1, 8, 0);
        desk_call(g_pic + 65, g_kx + yb, hm, hb, 2, 0);
        desk_call(g_pic + 65, g_kx + yb - 0x800, lm, 1, 8, 0);
    }
    if (x1 < DW && x1 >= 2) {
        desk_call(g_pic + 65, x1 - 2 + ya, hm, hb, 2, 0);
        desk_call(g_pic + 65, x1 + ya + 0x200, rm, 1, 8, 0);
        desk_call(g_pic + 65, x1 - 2 + yb, hm, hb, 2, 0);
        desk_call(g_pic + 65, x1 + yb - 0x800, rm, 1, 8, 0);
    }
}

void corners_off()
{
    if (!g_con)
        return;
    int on = g_ptr_on;
    if (on)
        ptr_hide();
    if (g_shown)
        corners_xor();
    g_con = 0;
    if (on)
        ptr_show();
}

void corners_at(int x, int y, int w, int h)     // on, there (as they are, if they are there)
{
    if (g_con && x == g_kx && y == g_ky && w == g_kw && h == g_kh)
        return;
    int on = g_ptr_on;
    if (on)
        ptr_hide();
    if (g_con)
        corners_xor();
    g_kx = x;
    g_ky = y;
    g_kw = w;
    g_kh = h;
    corners_xor();
    g_con = 1;
    if (on)
        ptr_show();
}

// Where the window whose title or edge is held would be if the button were let go now: r[0] to
// r[3]. An edge (3): that wide, that high, on the desktop. A title at a side of the screen (taken
// elsewhere and brought there) (1): that half of the desktop, the left, the right, the top, the
// bottom, as Windows does, and at a corner that quarter; the sides are the pointer's last two
// pixels, as the top is two lines, and not for a window wider than the desktop, Mode 0's, whose
// title moves it from end to end. A window that was at a side or full size, let go elsewhere (2):
// its own size again, there. Else (0): where the title takes it. The corners show it while the
// button is held (plan item 173), and click() does it when it is let go.
int drop(int *r)
{
    int sx = g_ux, sy = py;
    if (g_size >= 0) {
        Win *w = &g_win[g_size];
        r[0] = w->x;
        r[1] = w->y;
        r[2] = g_sw ? x0 + sx - w->x + 1 : w->w;
        r[3] = g_sh ? y0 + sy - w->y + 1 : w->h;
        if (r[3] > DH - w->y)
            r[3] = DH - w->y;
        fit(g_size, r);
        return 3;
    }
    Win *w = &g_win[g_drag];
    int ax = g_dx + w->x - x0, ay = g_dy + w->y - y0;   // (where it was taken)
    int l = px <= 1 && ax > 0 && w->w <= DW, rt = px >= 318 && ax < DW - 1 && w->w <= DW;
    int u = sy <= 1 && ay > 1, d = sy >= 198, hw = DW >> 1, hh = DH >> 1;
    if (l || rt || u || d) {
        r[0] = rt ? DW - hw : 0;
        r[1] = d ? DH - hh : 0;
        r[2] = l || rt ? hw : DW;
        r[3] = u || d ? hh : DH;
        fit(g_drag, r);
        return 1;
    }
    if (w->big && (sx != ax || sy != ay)) {
        r[2] = w->rw & 255;
        r[3] = w->rh & 255;
        r[0] = x0 + sx - (r[2] >> 1);
        r[1] = y0 + sy - g_dy;
        fit(g_drag, r);
        return 2;
    }
    int lo = DW - w->w, hi = 0;         // (one wider than the desktop: from its left end to its right)
    if (lo > 0) {
        hi = lo;
        lo = 0;
    }
    r[0] = x0 + sx - g_dx;
    r[1] = y0 + sy - g_dy;
    r[2] = w->w;
    r[3] = w->h;
    if (r[0] < lo) r[0] = lo;
    if (r[0] > hi) r[0] = hi;
    if (r[1] < 0) r[1] = 0;
    if (r[1] + r[3] > DH) r[1] = DH - r[3];
    return 0;
}

// A grid held (plan item 190): while the button stays down after a click on a grid, the program
// of a window that selects text (win_select) is told each cell the pointer comes to ('h': EV_DRAG),
// and the one it is at when the button is let go. Above or left of the grid: its first row or
// column; below or right of it: a row or a column past its last, which the program takes for the last.
int g_gw = -1, g_gk, g_gr, g_gc;        // the window, its control, the cell told last
int g_shift;                            // 2: SHIFT is down (the main loop's look at the keys)

// A picture its program draws in (plan item 199) is told the pixel, not the cell: the line in it, and
// across it the pointer's own pixels, Mode 1's (0-319) in every mode, as two characters of six bits
// + 1; and where the button was let go, always ('u': EV_UP).
int grid_tell(int kind)                 // 1: told, or nothing new
{
    Win *w = &g_win[g_gw];
    Ctl *c = &w->ctl[g_gk];
    int img = c->kind == C_IMAGE, row = py - ctop(w) - c->y, col = g_ux - w->x - c->x;
    if (img)
        col = px - ((w->x + c->x) << (g_m0 ? 3 : 2));
    if (row < 0)
        row = 0;
    if (col < 0)
        col = 0;
    if (!img)
        row /= 7;
    if (kind == 'h' && row == g_gr && col == g_gc)
        return 1;
    char at[3];
    at[0] = col + 1;
    at[1] = at[2] = 0;
    if (img) {
        at[0] = (col >> 6) + 1;
        at[1] = (col & 63) + 1;
    }
    if (tell(w->pid, kind, w->cid, c->id, row, at) < 0) // (its mailbox is full: at the next turn)
        return 0;
    g_gr = row;
    g_gc = col;
    return 1;
}

int grid_held(int b)                    // 1: the program knows where the pointer is (b: the button)
{
    Win *w = &g_win[g_gw];
    int img = w->ctl[g_gk].kind == C_IMAGE;
    if (!img && !(w->adapt & 2))        // (its program did not ask: win_select)
        return 1;
    return grid_tell(img && !b ? 'u' : 'h');
}

void click_right()                      // the right button on a grid, or on a picture that is drawn in, of the
{                                       // window in front: its program is told ('r': EV_RIGHT, plan item 202)
    int x = x0 + g_ux, y = y0 + py, i = hit(x, y);
    if (i < 0 || i != g_focus || g_menu >= 0 || g_gw >= 0)
        return;
    Win *w = &g_win[i];
    for (int k = 0; k < w->nctl; k++) {
        Ctl *c = &w->ctl[k];
        int cx = w->x + c->x, cy = ctop(w) + c->y;
        if (c->kind != C_GRID && !(c->kind == C_IMAGE && c->text[5]) || x < cx || x >= cx + c->w || y < cy
            || y >= cy + ctl_h(c) || w->cut && !ctl_fits(w, c))
            continue;
        g_gw = i;
        g_gk = k;
        grid_tell('r');
        g_gw = -1;
        return;
    }
}

void click(int down)
{
    int sx = g_ux, sy = py;             // (the pointer's column, of four pixels of the mode: ptr_show)
    if (!down) {
        int r[4];
        if (g_size >= 0) {              // an edge let go: that wide, that high (drop)
            int i = g_size;
            Win *w = &g_win[i];
            drop(r);
            g_size = -1;
            if (r[2] != w->w || r[3] != w->h) {
                w->big = 0;
                win_size(i, r[0], r[1], r[2], r[3]);
            }
        }
        if (g_drag >= 0) {              // a title let go: at a side of the screen, its own size again
            int i = g_drag, k = drop(r);        // elsewhere, or moved (below)
            if (k) {
                g_drag = -1;
                if (k == 1)
                    win_big(i, r[0], r[1], r[2], r[3]);
                else {
                    g_win[i].big = 0;
                    win_size(i, r[0], r[1], r[2], r[3]);
                }
            }
        }
        if (g_drag >= 0) {
            Win *w = &g_win[g_drag];
            int nx = r[0], ny = r[1];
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
        if (w->w >= 22 && x >= w->x + w->w - 13) {      // full size, or as it was
            win_full(i);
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
    // Its frame at the right or at the bottom: its size, where the button is let go (the corner,
    // the frame's last six lines and last two columns, both). No control is there.
    g_sw = x >= w->x + w->w - 1;
    g_sh = y >= w->y + w->h - 1;
    if (g_sw || g_sh) {
        if (y >= w->y + w->h - 6)
            g_sh = 1;
        if (x >= w->x + w->w - 2)
            g_sw = 1;
        g_size = i;
        return;
    }
    for (int k = 0; k < w->nctl; k++) {
        Ctl *c = &w->ctl[k];
        int cx = w->x + c->x, cy = ctop(w) + c->y;
        if (c->kind == C_LABEL || x < cx || x >= cx + c->w || y < cy || y >= cy + ctl_h(c))
            continue;
        if (w->cut && !ctl_fits(w, c))  // (not drawn: not there)
            continue;
        if (c->kind == C_GRID || c->kind == C_IMAGE && c->text[5]) {
            keys_to(i, -1);             // a grid, a picture that is drawn in: the program is told
            g_gw = i;                   // where, and gets the keys; held from there: grid_held
            g_gk = k;
            grid_tell('g');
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
    if (y >= w->y + w->h - 3) {         // just above the bottom frame, and no control there: its
        g_sw = x >= w->x + w->w - 2;    // height (the frame alone is a line)
        g_sh = 1;
        g_size = i;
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
    // (with them, as the control: 2 when SHIFT is down, which the console's keys do not say: a
    // program that selects text takes a cursor key so, plan item 190)
    if (w->state == W_SHOWN && w->pid && tell(w->pid, 'k', w->cid, g_shift, g_keys[0], g_keys) < 0 && errno == EAGAIN)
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
            int pid = g_win[i].pid, draws = g_win[i].adapt & 8;
            char m[1];
            m[0] = 'Q';
            desk_sys(6, m, 0, (1 << 8) | pid);
            // (one that draws in the desktop's memory, which goes now: until it is gone itself, three
            // seconds at most)
            for (int t = 0; draws && t < 150 && (desk_sys(6, m, 0, (1 << 8) | pid) >= 0 || errno == EAGAIN); t++)
                msleep(20);
            for (int j = i; j < NW; j++)
                if (g_win[j].pid == pid)
                    g_win[j].state = W_FREE;
        }
    desk_sys(10, 0, 0, 0);
    desk_sys(5, 0, 0, 0);
    unlink("/tmp/.deskmode");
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
    g_tmin = jiffies() - t.second * 50; // when this minute began: the next one is 3000 jiffies on (nap)
}

int win_banks(int nb)                   // banks for the windows' pictures that leave 256K free
{
    char mem[64];                       // (here, not in main: main's frame stays all the time)
    if (sysinfo(SI_MEM, 0, mem) < 0)
        return 0;
    int n = ((((mem[4] & 255) | (mem[5] & 255) << 8) >> 2) - 248 - nb * 16) / 16;      // (248: desk itself grew by some K: with 1MB there are four as before)
    return n > NWB ? NWB : n < 0 ? 0 : n;
}

// A program started: from the start menu, or for another program (desk_run). "!command" is
// started with no console: a program has the desktop's as its input and output otherwise, and a
// shell that runs a command there sets the line's modes for it (the desktop's own keys then wait
// for RETURN: plan item 183). No hourglass for such a one: it shows no window.
// A picture's messages (deskimg.h). 'C': a picture of w columns by h lines, in a control of its
// own (ctl_image: a store for it; its lines are shown as they come, top: how many have) or, when
// the control named is a picture already, in that one again (image_again: the store it had goes;
// a program that shows one picture after another in the same window has ten controls). Its kind:
// 0 four pens, 1 sixteen (ctl_image16: two bytes a column, and the colours of pens 4 to 15 after
// it), 2 Mode 2's own bytes (ctl_image2). 'v' (image_view, plan item 182): where it stands now and
// which of its lines show, text[2] the first and text[3] how many at most (0: none); what it
// covered and what it covers are drawn again.
// A picture whose program draws in its store itself (deskdraw.h, plan item 199: Paint) is made with
// 4 added to its kind, and the program is told where the store is ('i': its desktop's mode, the
// bank's byte (0: no memory), the address, those of the kernel's bank_set and cur_bank). 'v' has
// two bytes more for it: the first byte of a line shown and how many columns. 'q': a part of it
// changed (column, line, columns, lines, the store's own), shown at once. 'i': the colours of pens
// 4 to 15, without another picture.

// A part of a picture (columns and lines of its store), as it is there now, on to the screen. Where
// no window is in front of it the bytes go from the bank straight to the screen (pic.asm's nshow,
// which only sixteen pens had: a store's bytes are the screen's in every mode); the window's own
// picture is then behind (stale: drawn again when something copies from it).
void img_part(int i, Ctl *c, int x, int y, int ww, int hh)
{
    Win *w = &g_win[i];
    int s16 = c->n == 1, vis = img_lines(c, 1);
    x -= c->text[4] >> s16;
    y -= c->text[2];
    if (x < 0) { ww += x; x = 0; }
    if (y < 0) { hh += y; y = 0; }
    if (x + ww > c->w) ww = c->w - x;
    if (y + hh > vis) hh = vis - y;
    if (ww <= 0 || hh <= 0 || c->lb == NI)
        return;
    if (w->state != W_SHOWN || w->zw || !g_shown) {
        w->stale = 1;
        return;
    }
    int sx = w->x + c->x + x, sy = ctop(w) + c->y + y;
    if (w->cut || sx < 0 || sx + ww > DW || sy + hh > DH || c->n != (g_m0 ? 1 : g_m2 ? 2 : 0)
        || !in_front(i, sx, sy, ww, hh)) {
        redraw_in(i, sx, sy, ww, hh);
        return;
    }
    w->stale = 1;
    if (g_con)
        corners_off();
    int on = g_ptr_on && g_ux < sx + ww && sx < g_ux + 3 && g_uy < sy + hh && sy < g_uy + 10;
    if (on)
        ptr_hide();
    desk_call(g_pic + 30, g_wb[g_ib[c->lb] - 1],
              g_iat[c->lb] + (y + c->text[2]) * c->sel + c->text[4] + (x << s16),
              sx + (sy << 8), (ww << s16) | c->sel << 8, hh);
    if (on)
        ptr_show();
}

void img_msg(int i, char *m, int n)
{
    Win *w = &g_win[i];
    int j;
    if (m[1] == 'i') {
        memcpy(g_inks + 4, m + 3, 12);
        gfx_inks(g_inks);
        return;
    }
    for (j = 0; j < w->nctl && w->ctl[j].id != m[3]; j++)
        ;
    Ctl *c = &w->ctl[j];
    int fresh = j == w->nctl;
    if (fresh ? m[1] != 'C' || j == NC : c->kind != C_IMAGE)
        return;
    if (m[1] == 'q') {
        img_part(i, c, m[4], m[5], m[6], m[7]);
        return;
    }
    int ox = c->x, oy = c->y, ow = c->w, oh = fresh ? 0 : img_lines(c, 1);
    if (m[1] == 'C') {
        int h = m[7] & 255, kind = n > 8 ? m[8] & 3 : 0, draws = n > 8 ? m[8] & 4 : 0;
        if (!fresh && c->lb < NI) {     // the picture it had
            g_ib[c->lb] = 0;
            g_n16 -= c->n == 1;
        }
        memset(c, 0, sizeof(Ctl));
        c->kind = C_IMAGE;
        c->id = m[3];
        c->w = m[6];
        c->lb = NI;
        c->sel = c->w;                  // the bytes of a line: two a column in sixteen pens
        if (kind == 1)
            c->sel += c->w;
        c->text[3] = 255;               // (all its lines show)
        if (c->w < 1 || c->w > VW || h < 1 || h > 200 || h > 16128 / c->sel) {
            if (fresh)
                return;
            c->w = 1;                   // (the control stays, with nothing in it)
        } else {
            c->down = h;
            c->lb = img_get(c->sel * h);
            c->text[0] = 255;
            if (c->lb == NI) {          // (none: the box, at once)
                c->text[0] = 0;
                c->text[1] = h - 1;
            } else {
                g_iw[c->lb] = i;        // (whose the store is: show16)
                g_ic[c->lb] = j;
                c->n = kind;
                if (kind == 1) {        // sixteen pens: the colours of pens 4 to 15 are this picture's
                    g_n16++;
                    for (int p = 0; p < 12; p++)
                        g_inks[4 + p] = (m[9 + p] & 255) > 26 ? 0 : m[9 + p];
                    gfx_inks(g_inks);
                }
            }
        }
        if (fresh)
            w->nctl++;
        if (draws) {
            char r[12];
            r[0] = 'i';
            r[1] = m[2];
            r[2] = m[3];
            r[3] = g_wm[w->ws];
            r[4] = 0;
            if (c->lb < NI) {
                r[4] = g_wb[g_ib[c->lb] - 1];
                *(int *)(r + 5) = g_iat[c->lb];
                memcpy(r + 7, (char *)g_pic + 18, 4);
            }
            desk_sys(6, r, 0, (11 << 8) | w->pid);
            c->text[5] = 1;             // (its lines show from the first 'v' on)
            w->adapt |= 8;
        }
    } else {
        c->text[2] = m[6];
        c->text[3] = m[7];
        if (n > 8) {
            c->text[4] = m[8];
            c->w = m[9];
        }
        if (c->text[5])
            c->top = c->down;
    }
    c->x = m[4];
    c->y = m[5];
    if (m[1] == 'v' && (ow != c->w || oh != img_lines(c, 1)))
        cut_check(w);                   // (it was wider than the window, say, when that was looked at)
    if (w->state != W_SHOWN || w->zw) { // (on another desktop or minimized: its picture is behind;
        w->stale = 1;                   // its size changed: it is drawn whole soon)
        return;
    }
    if (m[1] == 'v' && ox == c->x && oy == c->y && ow == c->w && oh == img_lines(c, 1)) {
        img_part(i, c, c->text[4] >> (c->n == 1), c->text[2], c->w, oh);    // (scrolled)
        return;
    }
    int nx = c->x, ny = c->y, nw = c->w, nh = img_lines(c, 1);
    if (m[1] == 'v' && oh && nh && ox < nx + nw && nx < ox + ow && oy < ny + nh && ny < oy + oh) {
        ow += ox;                       // (a little further, most often: both places in one)
        oh += oy;
        nw += nx;
        nh += ny;
        if (ox < nx) nx = ox;
        if (oy < ny) ny = oy;
        nw = (ow > nw ? ow : nw) - nx;
        nh = (oh > nh ? oh : nh) - ny;
        oh = 0;
    }
    if (oh)
        redraw_in(i, w->x + ox, ctop(w) + oy, ow, oh);
    if (m[1] == 'C')
        redraw_ctl(i, j);
    else if (nh)
        redraw_in(i, w->x + nx, ctop(w) + ny, nw, nh);
}

// "=command" (plan item 192): a program that takes the whole screen, a game. The desktop gives the
// screen and the console back, a shell runs the command there (a program of 96 pages may lie over
// the desktop's memory, but not over that of the program that starts it: the shell is small),
// and the desktop sleeps until it ends: asleep it takes no turn, and the game keeps the memory it
// lies over. Then the keys typed meanwhile are dropped and the main loop takes the screen again
// and draws everything.
void play(char *cmd)
{
    char arg[112];
    int st, p;
    strcpy(arg, "-c \"");
    strcat(arg, cmd);
    strcat(arg, "\"");
    gfx_close();
    ttymode(0, COOKED);
    int pid = spawn("/bin/sh", arg);
    while (pid > 0 && (p = wait(&st)) != pid && p > 0)
        ;
    ttymode(0, 1 << TL_NDELAY);
    while (read(0, arg, 100) > 0)
        ;
    g_remode = 1;
    g_shown = g_ptr_on = 0;
}

// The screen saver comes. Not by play: that waits for the program's end, and everybody who has something
// to say to the desktop would wait with it.
void saver()
{
    g_rest = 0;
    gfx_close();
    g_spid = spawn("/usr/bin/desksaver", "");
    if (g_spid < 0)                     // (it is not installed)
        g_spid = g_save = 0;
    g_remode = 1;
    g_shown = g_ptr_on = 0;
}

void run(char *cmd)
{
    int quiet = *cmd == '!';
    char fds[4];
    if (*cmd == '=') {
        play(cmd + 1);
        return;
    }
    cmd += quiet;
    char *sp = strchr(cmd, ' ');
    if (sp)
        *sp++ = 0;
    fds[0] = fds[1] = fds[2] = 255;
    fds[3] = 0;
    int pid = quiet ? spawnfd(cmd, sp ? sp : "", fds) : spawn(cmd, sp ? sp : "");
    if (pid > 0 && !quiet) {
        g_lpid = pid;
        g_ltime = jiffies();
        wait_set();
    }
}

// What starts with the desktop (plan item 205): the first line of each file of /usr/share/desk/auto is
// a program and its arguments, run without a console. The calendar's reminders wait so.
void autostart()
{
    char name[16], b[72];
    int d = opendir("/usr/share/desk/auto");
    if (d < 0)
        return;
    while (readdir(d, name)) {
        if (name[0] == '.')
            continue;
        strcpy(b, "/usr/share/desk/auto/");
        strcat(b, name);
        int fd = open(b, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b + 1, 70);
        if (fd >= 0)
            close(fd);
        if (n <= 0)
            continue;
        b[n + 1] = 0;
        char *nl = strchr(b + 1, '\n');
        if (nl)
            *nl = 0;
        b[0] = '!';
        run(b);
    }
    close(d);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)      // (-s, the screen's size, is what there is now)
        if (!strcmp(argv[i], "-k")) {
            int st = load(i + 1 < argc && !strcmp(argv[i + 1], "-f"));
            // /etc/rc runs this at boot. With "Desktop at boot" on (Settings: /etc/deskboot) the
            // first console's login is the desktop's from here on: desklogin (plan item 185).
            int fd = st ? -1 : open("/etc/deskboot", O_RDONLY, 0);
            if (fd >= 0) {
                close(fd);
                run((char *)"!/usr/bin/desklogin");
            }
            return st;
        }
    read_rc();
    if (desk_sys(4, 0, 0, 4 << 8) < 0) {
        printf("desk: no desktop module (desk -k as root, with 1MB of RAM)\n");
        return 1;
    }
    int nb = 1 + (g_lang[0] != 0);      // the text bank, one for the menus' words, and for the windows' pictures as many
    g_nwb = win_banks(nb);              // as leave 256K free
    while (desk_sys(9, g_bank, 0, (nb + g_nwb) << 8) < 0)
        if (!g_nwb--) {
            printf("desk: no memory for the desktop (a bank)\n");
            desk_sys(5, 0, 0, 0);
            return 1;
        }
    g_modv = desk_sys(8, 0, 0, 1);
    if (setup_pic()) {
        leave();
        return 1;
    }
    if (g_dict)
        dict_load();
    wall_load();
    mode_now();
    mode_tell();
    if (gfx_open(g_wm[0]) < 0) {
        printf("desk: the desktop runs on a console, in the foreground\n");
        desk_sys(10, 0, 0, 0);
        desk_sys(5, 0, 0, 0);
        return 1;
    }
    gfx_inks(g_inks);
    ttymode(0, 1 << TL_NDELAY);         // the keys, without waiting for them
    ptr_make();
    clock_text();
    taskbar(1);                         // (first: the desktop takes a while)
    redraw(0, 0, DW, DH);
    ptr_show();
    read_apps();                        // (now, with the desktop on the screen, not at the first
                                        // click on the start button: plan item 133)
    autostart();
    char keys[10], m[64];
    int oldb = 0, oldr = 0, held = 0, quiet = 5;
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
        // A key or a move of the mouse that comes at the end of a turn, after the look at them and
        // before the sleep, wakes nobody: it waited for the whole sleep, five seconds when nothing
        // else happened (a letter typed just as the last one was drawn showed with the next). So the
        // long sleep came after a short one, a tenth of a second (plan item 193). Since item 197 the
        // module does not let the desktop sleep on a key that waits (src/desk/kmod.asm, dk_recv),
        // and the short sleep is the mouse's alone: after messages and keys it was a wake too many
        // for a large program that lies over this one's memory. The long sleep is nap()'s.
        int wait = held || oldb || g_drag >= 0 || g_size >= 0 || g_dirty || g_zowed || g_gw >= 0 ? 1 : quiet;
        int n = desk_sys(7, m, wait, 0), busy = 0, was = g_dirty;
        int some = n > 1;               // something came in this turn: a message, a key
        g_none = !some;
        if (g_zowed)
            size_tell();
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
                    // Its size changed (win_size) and its program lays it out: not drawn before
                    // the controls are placed, a fifth of a second at most (then its program does
                    // not do that: drawn at once from now on, unless it said it does: win_adapt),
                    // nor while its rows still come: until
                    // three jiffies pass without a message of it (eight before the first row: a
                    // page laid out for the width takes a while), a second at most.
                    if (w->zw) {                // (1: ten jiffies without a word of its program;
                        long now = jiffies();   // one that is still sending what it began with
                        int q = w->zw == 1 ? 10 : w->zw == 2 ? 8 : 3;   // has not read its size yet)
                        if (now - g_zlast < q && now - g_zt < 50) {
                            g_dirty = 1;
                            continue;
                        }
                        if (w->zw == 1 && !w->adapt)
                            w->deaf = 1;
                        w->zw = 0;
                    }
                    int d = w->dirty;
                    w->dirty = 0;
                    if (d < 0) {        // (its controls were placed again: all of it)
                        cut_check(w);
                        if (w->state == W_SHOWN)
                            redraw_win(i);
                        else
                            w->stale = 1;
                        continue;
                    }
                    for (int k = 0, bit = 1; k < NC; k++, bit <<= 1)    // (1 << k is a loop on a Z80)
                        if (d & bit) {
                            redraw_ctl(i, k);
                            ptr_poll();
                        }
                }
            g_drawn = jiffies();
        }
        if (g_spid) {                   // the screen is the saver's
            reap();
            quiet = 10;
            if (g_spid)
                continue;
            while (read(0, m, 64) > 0)  // (the key that ended it is nobody's)
                ;
        }
        int st = gfx_state();
        if (st == 1) {
            g_shown = 0;
            g_ptr_on = 0;
            continue;
        }
        if (g_remode) {                 // another mode (a desktop of another, or Settings; mode_now
            gfx_open(g_wm[g_ws]);       // was then): the same holder may open the screen again
            ptr_make();
            mode_tell();
            g_remode = 0;
        }
        if (!g_shown) {                 // back from another console: the picture as it is
            g_shown = 1;
            g_con = 0;                  // (a held window's corners went with the screen)
            gfx_inks(g_inks);
            redraw(0, 0, DW, DH);
            taskbar(1);
            ptr_show();
        }
        char kb[8];
        int nk = read(0, kb, 8);
        if (nk > 0) {
            some = 1;
            g_rest = 0;
        }
        gfx_keys(keys);
        g_shift = gfx_key(keys, KEY_SHIFT) ? 2 : 0;     // (before the keys: they are sent with it)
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
        if (g_gw >= 0 && (grid_held(b) && !b || b && !oldb))   // a grid held: where the pointer is
            g_gw = -1;                              // now (let go, or pressed anew: no longer)
        if (!b && !oldb && (g_mb & 0x100)) {        // pressed and let go while this was busy
            click(1);
            click(0);
        } else if (b != oldb)
            click(b);
        if (g_mb & 0x202) {             // the right button, once for each time it goes down
            if (!oldr)
                click_right();
            oldr = g_mb & 2;
        } else
            oldr = 0;
        g_mb &= 0xFF;
        oldb = b;
        quiet = mp[0] | mp[1] | g_mb ? 5 : nap(some);
        long now = jiffies();
        if (now - tclock >= 50) {       // the clock, once a second
            tclock = now;
            wait_check();
            reap();                     // (what ended; in turns that nothing came in, too: nap)
            int mm = g_clock[4];
            clock_text();
            if (mm != g_clock[4]) {
                taskbar(0);
                if (g_save > 0 && ++g_rest > g_save)     // (the first of them was not a whole one)
                    saver();
            }
        }
        if (g_drag >= 0 || g_size >= 0) {       // a window held by its title or an edge: its corners
            int r[4];                           // where it would be now (plan item 173). None while
            drop(r);                            // it would stay as it is: a click on a title, to
            Win *w = &g_win[g_drag >= 0 ? g_drag : g_size];     // bring a window to the front,
            if (g_shown && (r[0] != w->x || r[1] != w->y || r[2] != w->w || r[3] != w->h))  // shows none
                corners_at(r[0], r[1], r[2], r[3]);
            else if (g_con)
                corners_off();
        } else if (g_con)
            corners_off();
    }
    leave();
    return 0;
}
