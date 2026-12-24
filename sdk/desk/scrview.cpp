// scrview.cpp - a CPC screen from a file on the whole screen, and its colours (plan item 200)
//
//      scrview file.scr            the picture alone, in its mode and its colours: a key or a button ends
//      scrview -c file.scr         its colours: a screen in Mode 0 with the pens of the picture's mode
//                                  (2, 4 or 16), each to have any of the 27; SPACE shows the picture
//      -0, -1, -2                  the mode, for a file that does not say it (else Mode 1)
//
//      on the PC:   tools/lcc.py sdk/desk/scrview.cpp -o SCRVIEW -I build/desk --pages 30
//
// Paint runs it (Image: Whole screen, Colours), the desktop lends it the screen; on a console it runs
// as well. The colours chosen are the picture's: they are written into the file, where scr.h says, and
// nothing else has them. The desktop's stay as they were, Settings has those.
//
// The screen of colours is in Mode 0 whatever the picture's mode, since that has sixteen pens: a
// picture of Mode 2 or 1 leaves 14 or 12 of them, and two are this program's own, black and white. A
// picture of Mode 0 leaves none: the letters are then in the two of its pens that differ most, and
// in two others as soon as those two come near each other.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>
#include <lincpc.h>
#define U_BUF 512
#include "scr.h"
#include "font4.h"                      // the desktop's letters, 4 x 8: 40 to a line of Mode 0

int g_fd, g_at, g_mode, g_pens;         // the file, where the screen is in it; the picture's mode, its pens
char g_ink[17], g_was[16];              // their colours (then the border's), as they are and as they were
char g_pal[17];                         // this screen's
int g_pen;                              // the pen that is chosen
int g_dark, g_light;                    // the pens of the paper and the letters
char g_buf[2000];

// ---- the keys and the mouse --------------------------------------------------------------------
enum { K_UP = 128, K_DOWN, K_RIGHT, K_LEFT };
char g_kb[16];
int g_kn, g_kp;
int g_px = 140, g_py = 112;             // the pointer, in Mode 1's pixels
int g_btn = 1;                          // the button was down at the last look
int g_click, g_moved;

int typed()                             // the next character, 0: none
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

int key()                               // the next key: a character, K_UP to K_LEFT; 0: none
{
    int c = typed();
    if (c != 27)
        return c;
    if (typed() != '[')                 // (ESC alone, or ESC [ and a letter)
        return 27;
    c = typed();
    return c >= 'A' && c <= 'D' ? K_UP + c - 'A' : 0;
}

void mouse()                            // g_moved, g_click: what it did since the last look
{
    int m[3];
    gfx_mouse(m);
    g_moved = m[0] || m[1];
    g_px += m[0];
    g_py -= m[1];
    if (g_px < 0) g_px = 0;
    if (g_px > 309) g_px = 309;
    if (g_py < 0) g_py = 0;
    if (g_py > 190) g_py = 190;
    g_click = !g_btn && (m[2] & 0x101) != 0;
    g_btn = m[2] & 1;
}

// ---- the picture alone -------------------------------------------------------------------------
void draw_picture()                     // (the file has the lines in eight parts, as the screen's memory)
{
    for (int r = 0; r < 8; r++) {
        lseek(g_fd, g_at + r * 2048);
        read(g_fd, g_buf, 2000);
        for (int c = 0; c < 25; c++)
            gfx_blit(gfx_at(0, c * 8 + r), g_buf + c * 80, 80, 1);
    }
}

void picture()                          // until a key or a button
{
    gfx_open(g_mode);
    gfx_inks(g_ink);
    draw_picture();
    while (key())
        ;
    do {
        if (gfx_wait())
            draw_picture();             // (the user was on another console)
        mouse();
    } while (!key() && !g_click);
}

// ---- the pointer: an arrow, 5 pixels by 9 lines, that covers what is saved first ---------------
const char *g_arrow = "o....oo...o#o..o##o.o###oo##oooo#o...o#o...o.";
char g_spr[2][54];                      // at an even pixel and at an odd one: a mask and a byte, in pairs
char g_under[27];
int g_shown, g_ux, g_uy;

void arrow()
{
    int d = gfx_pen(0, g_dark), l = gfx_pen(0, g_light);
    for (int s = 0; s < 2; s++) {
        char *to = g_spr[s];
        for (int y = 0; y < 9; y++)
            for (int x = -s; x < 6 - s; x += 2) {
                int mask = 0, b = 0;
                for (int k = 0; k < 2; k++) {
                    int c = x + k < 0 || x + k > 4 ? '.' : g_arrow[y * 5 + x + k], m = k ? 0x55 : 0xAA;
                    if (c == '.')
                        mask |= m;
                    else
                        b |= (c == 'o' ? d : l) & m;
                }
                *to++ = mask;
                *to++ = b;
            }
    }
}

void hide()
{
    if (g_shown)
        gfx_blit(gfx_at(g_ux, g_uy), g_under, 3, 9);
    g_shown = 0;
}

void show()
{
    g_ux = g_px >> 2;
    g_uy = g_py;
    gfx_save(gfx_at(g_ux, g_uy), g_under, 3, 9);
    gfx_blitm(gfx_at(g_ux, g_uy), g_spr[g_px >> 1 & 1], 3, 9);
    g_shown = 1;
}

// ---- the screen of colours ---------------------------------------------------------------------
// In bytes across (two pixels) and lines. The line at the top says which pen has which colour; the
// pens at the left, the picture at a quarter of its size at the right, the 27 colours, the keys.
enum { X_PENS = 1, Y_PENS = 12, W_PENS = 36, H_PENS = 100, X_PIC = 39, Y_PIC = 12, X_COL = 1, Y_COL = 116,
       W_COL = 26, Y_KEYS = 190 };
const char *g_keys[4] = {"RET OK", "SPACE Preview", "R Reset", "ESC Cancel"};
const char g_code[4] = {13, ' ', 'r', 27};

// A letter is eight rows of four pixels, two bytes each on the screen. g_two has them for every row
// that the font can have (its four bits are there twice: 17 times the row), in the pens g_tf and g_tb.
// 13 letters at a time are put together and go to the screen as one piece.
int g_two[256];
int g_tf = -1, g_tb;
enum { PIECE = 13 };
int g_strip[PIECE * 8];
const unsigned char *g_gl;              // (globals, and the eight rows written out: a fifth of the time
int *g_out;                             // of a loop with locals, and the names of the colours are 351)

void text(int x, int y, const char *s, int fg, int bg)  // in the desktop's narrow letters
{
    if (fg != g_tf || bg != g_tb) {
        int f = gfx_pen(0, fg), b = gfx_pen(0, bg);
        for (int k = 0; k < 16; k++) {
            int m = (k & 8 ? 0xAA : 0) | (k & 4 ? 0x55 : 0), n = (k & 2 ? 0xAA : 0) | (k & 1 ? 0x55 : 0);
            g_two[k * 17] = (b ^ (f ^ b) & m) | (b ^ (f ^ b) & n) << 8;
        }
        g_tf = fg;
        g_tb = bg;
    }
    while (*s) {
        g_out = g_strip;
        while (*s && g_out < g_strip + PIECE) {
            g_gl = font4 + (*s++ - 32) * 8;
            g_out[0] = g_two[g_gl[0]];
            g_out[PIECE] = g_two[g_gl[1]];
            g_out[PIECE * 2] = g_two[g_gl[2]];
            g_out[PIECE * 3] = g_two[g_gl[3]];
            g_out[PIECE * 4] = g_two[g_gl[4]];
            g_out[PIECE * 5] = g_two[g_gl[5]];
            g_out[PIECE * 6] = g_two[g_gl[6]];
            g_out[PIECE * 7] = g_two[g_gl[7]];
            g_out++;
        }
        int w = (char *)g_out - (char *)g_strip;
        if (w == PIECE * 2)
            gfx_blit(gfx_at(x, y), (char *)g_strip, w, 8);
        else
            for (int r = 0; r < 8; r++)
                gfx_blit(gfx_at(x, y + r), (char *)(g_strip + r * PIECE), w, 1);
        x += w;
    }
}

void draw_title()                       // "Pen 12 of Mode 0: Bright white, ink 26"
{
    char t[48];
    strcpy(t, " Pen ");
    u_num(t, g_pen);
    strcat(t, " of Mode ");
    u_num(t, g_mode);
    strcat(t, ": ");
    strcat(t, scr_colour[g_ink[g_pen]]);
    strcat(t, ", ink ");
    u_num(t, g_ink[g_pen]);
    int n = strlen(t);
    while (n < 40)
        t[n++] = ' ';
    t[40] = 0;
    text(0, 1, t, g_dark, g_light);
}

int across()                            // so many pens beside each other: 4 x 4, 2 x 2, 1 x 2
{
    return g_pens == 16 ? 4 : g_pens >> 1;
}

void draw_pen(int p)                    // its number and its colour, on the letters' pen if it is chosen
{
    int n = across(), w = W_PENS / n, h = n == 4 ? 25 : 50, on = p == g_pen;
    int x = X_PENS + p % n * w, y = Y_PENS + p / n * h, l = gfx_pen(0, g_light), b = gfx_pen(0, p);
    char t[4];
    t[0] = 0;
    gfx_fill(gfx_at(x, y), on ? l : gfx_pen(0, g_dark), w - 1, h - 2);
    text(x + 1, y + 1, u_num(t, p), on ? g_dark : g_light, on ? g_light : g_dark);
    gfx_fill(gfx_at(x + 1, y + 9), l, w - 3, h - 12);           // (a line around it, or black on black is
    gfx_fill(gfx_at(x + 1, y + 10), l & 0xAA | b & 0x55, 1, h - 14);    // not seen)
    gfx_fill(gfx_at(x + 2, y + 10), b, w - 5, h - 14);
    gfx_fill(gfx_at(x + w - 3, y + 10), b & 0xAA | l & 0x55, 1, h - 14);
}

void draw_colour(int k)
{
    char t[16];
    int on = k == g_ink[g_pen];
    strcpy(t, " ");
    strcat(t, scr_colour[k]);
    for (int n = strlen(t); n < 14; n++)
        t[n] = n < 13 ? ' ' : 0;
    text(X_COL + k % 3 * W_COL, Y_COL + k / 3 * 8, t, on ? g_dark : g_light, on ? g_light : g_dark);
}

// The picture at a quarter of its size: of the 2, 4 or 8 pixels of a byte one, of every two lines one,
// and not always the same one: a dither, of which every second would be all the one pen or all the
// other, stays a mixture. g_left and g_right have what a pixel, wherever it is in its byte, is as the
// left one and as the right one of a byte of Mode 0. It comes a few lines at a time, while the keys
// and the mouse are looked at already, and every fourth line first: these are together in the file.
char g_left[256], g_right[256], g_dst[40];
int g_row = 100;                        // so many of its lines are drawn
char *g_from, *g_to, g_m0, g_m1, g_m2, g_m3;    // (globals: draw_line's time is this loop's)

void small()                            // it is to be drawn
{
    int n = 2 << g_mode;
    for (int k = 0; k < n; k++)
        for (int p = 0; p < g_pens; p++) {
            int b = gfx_bit(g_mode, k, p);
            g_left[b] = gfx_bit(0, 0, p);
            g_right[b] = gfx_bit(0, 1, p);
        }
    g_row = 0;
}

const char g_eighth[4] = {0, 2, 5, 7};  // of eight lines the four that are taken

void draw_line()                        // a line of it
{
    int c = g_row % 25, y = c * 4 + g_row / 25;
    int all = g_mode == 0 ? 0xAA : g_mode == 1 ? 0x88 : 0x80, n = (2 << g_mode) - 1;
    if (!c) {
        lseek(g_fd, g_at + g_eighth[y] * 2048);
        read(g_fd, g_buf, 2000);
        g_from = g_buf;
    }
    g_row++;
    g_m0 = all >> (y & n);
    g_m1 = all >> (y + 3 & n);
    g_m2 = all >> (y + 6 & n);
    g_m3 = all >> (y + 9 & n);
    for (g_to = g_dst; g_to != g_dst + 40; g_to += 2) {
        g_to[0] = g_left[g_from[0] & g_m0] | g_right[g_from[1] & g_m1];
        g_to[1] = g_left[g_from[2] & g_m2] | g_right[g_from[3] & g_m3];
        g_from += 4;
    }
    gfx_blit(gfx_at(X_PIC, Y_PIC + y), g_dst, 40, 1);
}

void paper(int x, int y, int w, int h)
{
    gfx_fill(gfx_at(x, y), gfx_pen(0, g_dark), w, h);
}

void draw_all()
{
    g_shown = 0;
    // the paper, where nothing else will lie: under the pens, and a byte or some lines at the sides
    paper(0, 9, X_PIC, Y_COL - 9);
    paper(X_PIC, 9, 80 - X_PIC, Y_PIC - 9);
    paper(X_PIC, Y_PIC + 100, 80 - X_PIC, Y_COL - Y_PIC - 100);
    paper(X_PIC + 40, Y_PIC, 1, 100);
    paper(0, Y_COL, 1, 200 - Y_COL);
    paper(79, Y_COL, 1, 200 - Y_COL);
    paper(1, Y_COL + 72, 78, 200 - Y_COL - 72);
    draw_title();
    gfx_fill(0, gfx_pen(0, g_light), 80, 1);
    for (int p = 0; p < g_pens; p++)
        draw_pen(p);
    for (int k = 0; k < 27; k++)
        draw_colour(k);
    for (int k = 0, x = 1; k < 4; k++) {
        int w = strlen(g_keys[k]) * 2;
        text(x, Y_KEYS, g_keys[k], g_dark, g_light);
        gfx_fill(gfx_at(x + w, Y_KEYS), gfx_pen(0, g_light), 1, 8);
        x += w + 2;
    }
    small();
    arrow();
}

// The colours on to the screen. 1: the letters are in other pens now, all is to be drawn
int palette()
{
    int d = 14, l = 15;
    memcpy(g_pal, g_ink, 16);
    if (g_pens < 16) {
        g_pal[14] = GFX_BLACK;
        g_pal[15] = GFX_BRIGHT_WHITE;
    } else {                            // (the numbers of the 27 go by how bright they are)
        d = g_dark;
        l = g_light;
        if (g_ink[l] < g_ink[d] + 9)
            for (int p = d = l = 0; p < 16; p++) {
                if (g_ink[p] < g_ink[d]) d = p;
                if (g_ink[p] > g_ink[l]) l = p;
            }
    }
    g_pal[16] = GFX_BLACK;
    gfx_inks(g_pal);
    int other = d != g_dark || l != g_light;
    g_dark = d;
    g_light = l;
    return other;
}

void enter()                            // this screen, from the picture's or at the start
{
    gfx_open(0);
    palette();
    draw_all();
}

void set_ink(int k)                     // the pen that is chosen has this colour
{
    int old = g_ink[g_pen];
    g_ink[g_pen] = k;
    if (palette())
        draw_all();
    else if (k != old) {
        draw_colour(old);
        draw_colour(k);
        draw_title();
    }
}

void set_pen(int p)
{
    int old = g_pen, was = g_ink[old];
    if (p == old || p >= g_pens)
        return;
    g_pen = p;
    draw_pen(old);
    draw_pen(p);
    if (g_ink[p] != was) {
        draw_colour(was);
        draw_colour(g_ink[p]);
    }
    draw_title();
}

int under(int x, int y)                 // a click: the key it stands for, 0 when it is done here
{
    if (y >= Y_KEYS - 1) {
        for (int k = 0, a = 1; k < 4; k++) {
            int w = strlen(g_keys[k]) * 2;
            if (x >= a && x < a + w)
                return g_code[k];
            a += w + 2;
        }
    } else if (y >= Y_COL) {
        int c = (x - X_COL) / W_COL, k = (y - Y_COL) / 8 * 3 + (c > 2 ? 2 : c);
        if (k < 27)
            set_ink(k);
    } else if (y >= Y_PENS && y < Y_PENS + H_PENS) {
        if (x >= X_PIC && x < X_PIC + 40) {     // the small picture: the pen that is there
            char b[1];
            int m = g_px & 2 ? 0x55 : 0xAA, p = 0;
            gfx_save(gfx_at(x, y), b, 1, 1);
            while (p < g_pens - 1 && (b[0] ^ gfx_pen(0, p)) & m)
                p++;
            set_pen(p);
        } else if (x >= X_PENS && x < X_PENS + W_PENS) {
            int n = across();
            set_pen((y - Y_PENS) / (n == 4 ? 25 : 50) * n + (x - X_PENS) / (W_PENS / n));
        }
    }
    return 0;
}

int colours()                           // 1: they are to be kept
{
    enter();
    for (;;) {
        if (g_row < 100) {
            if (g_shown && g_ux > X_PIC - 3 && g_uy < Y_PIC + 100)
                hide();                 // (the pointer is on the small picture)
            for (int k = 0; k < 4; k++)
                draw_line();
        }
        if (g_moved || !g_shown) {
            hide();
            show();
        }
        if (g_row == 100 && gfx_wait())
            draw_all();
        mouse();
        int k = key(), c;
        if (!k && !g_click)
            continue;
        hide();
        if (!k)
            k = under(g_px >> 2, g_py);
        c = g_ink[g_pen];
        if (k == 13 || k == 10)
            return 1;
        if (k == 27 || k == 3)
            return 0;
        if (k == ' ') {
            picture();
            enter();
        } else if (k == 'r' || k == 'R') {      // the desktop's four, and Paint's own from 4 on
            scr_desk(g_ink);
            memcpy(g_ink + 4, scr_ink0, 12);
            palette();
            draw_all();
        } else if (k == 9)
            set_pen(g_pen + 1 < g_pens ? g_pen + 1 : 0);
        else if (k >= '0' && k <= '9')
            set_pen(k - '0');
        else if ((k | 32) >= 'a' && (k | 32) <= 'f')
            set_pen((k | 32) - 'a' + 10);
        else if (k == K_LEFT || k == K_RIGHT)
            set_ink((c + (k == K_LEFT ? 26 : 1)) % 27);
        else if (k == K_UP || k == K_DOWN)
            set_ink((c + (k == K_UP ? 24 : 3)) % 27);
    }
}

int main(int argc, char **argv)
{
    int edit = 0, mode = 1, keep = 0;
    const char *path = 0;
    for (int k = 1; k < argc; k++)
        if (argv[k][0] != '-')
            path = argv[k];
        else if (argv[k][1] == 'c')
            edit = 1;
        else if (argv[k][1] >= '0' && argv[k][1] <= '2')
            mode = argv[k][1] - '0';
    if (!path) {
        printf("usage: scrview [-c] [-0|-1|-2] file.scr\n");
        return 1;
    }
    scr_desk(g_ink);
    memcpy(g_ink + 4, scr_ink0, 12);
    g_fd = scr_open(path, &g_mode, g_ink);
    if (g_fd < 0) {
        printf("scrview: %s is no CPC screen (16K)\n", path);
        return 1;
    }
    g_at = scr_at;
    if (g_mode < 0)
        g_mode = mode;
    g_pens = g_mode == 0 ? 16 : g_mode == 1 ? 4 : 2;
    for (int k = 0; k < 16; k++)
        if (g_ink[k] > 26)              // (no colour: a file that something else wrote)
            g_ink[k] = GFX_BLACK;
    g_ink[16] = GFX_BLACK;
    memcpy(g_was, g_ink, 16);
    if (gfx_open(edit ? 0 : g_mode) < 0) {
        printf("scrview: only on the console, in the foreground\n");
        close(g_fd);
        return 1;
    }
    ttymode(0, 1 << TL_NDELAY);         // (the keys as they come, without waiting for one)
    if (edit)
        keep = colours();
    else
        picture();
    gfx_close();
    ttymode(0, COOKED);
    close(g_fd);
    if (keep && memcmp(g_ink, g_was, 16)) {
        int fd = open(path, O_WRONLY, 0);
        g_buf[0] = g_mode;
        memcpy(g_buf + 1, g_ink, 16);
        memcpy(g_buf + 17, "LCP", 3);
        if (fd < 0 || lseek(fd, g_at + SCR_SPARE) < 0 || write(fd, g_buf, 20) != 20 || close(fd) < 0) {
            printf("scrview: cannot write %s\n", path);
            return 1;
        }
    }
    return 0;
}
