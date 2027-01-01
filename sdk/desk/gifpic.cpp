// gifpic.cpp - a GIF's picture as a picture of the desktop (plan item 169)
//
//      gifpic [-w pixels] [-h lines] [-p pens] [-m mode] in.gif out.pic
//
// The first picture of a GIF file (87a or 89a, interlaced or not, up to 1024 pixels wide), made
// smaller by a whole number, 1 to 8, until it fits -w by -h pixels (224 by 140; what is still
// more is cut off), in the four pens of the desktop: a cell of the smaller picture takes the
// light of its pixels, (red + 2 green + blue) / 4, and becomes one of four levels of it, with a
// threshold that goes round a square of 4 x 4 so that 16 shades show. The levels are the pens in
// the order of their light: -p 1320 (the desktop's own: black, blue, orange, yellow), or what
// ~/.deskrc says the pens are (a colour of the CPC is the lighter the higher its number). A
// transparent colour is the lightest pen, the desktop's paper.
//
// out.pic: 'L', 'P', the bytes of a line, the lines; then the lines, four pixels a byte as
// Mode 1 has them: what desk.h's image_put takes. Web (sdk/desk/web.cpp) runs gifpic for an
// image of a page and shows what it wrote.
//
// In Mode 0 (-m 0, or "mode 0" in ~/.deskrc: the desktop in Mode 0, plan items 170 and 175) the
// picture is in colour, in Mode 0's sixteen pens. A pixel of Mode 0 is twice as wide as it is
// high, so a cell takes twice as many pixels across as down (2 x 1 to 16 x 8) and the picture
// fits -w by -h of those pixels (152 by 140). A cell's red, green and blue each become 0, half
// or full through the same thresholds: one of the CPC's 27 colours. Pens 0 to 3 are the
// desktop's (its four colours); pens 4 to 15 get the twelve other colours the picture has most
// of, and a colour without a pen takes the nearest one. The decoding is done once: the colours
// go to out.pic~, a byte a pixel, and are read back when the pens are known.
// out.pic: 'L', '0', the bytes of a line (two a column of four pixels), the lines, the colours
// of pens 4 to 15; then the lines, two pixels a byte as Mode 0 has them (deskimg.h's
// ctl_image16 and image_put).
//
// In Mode 2 (-m 2, plan item 171) the picture is in the screen's two pens: the same cells as in
// Mode 1, each two pixels of Mode 2, which is half as wide: ink or paper by the cell's light
// against a threshold of each pixel's own (17 shades). out.pic: 'L', '2', the bytes of a line,
// the lines; then the lines, eight pixels a byte (ctl_image2).
// The mode is that of the desktop on the screen: /tmp/.deskmode, which desk writes (each of its
// four desktops has its own, plan item 177), or ~/.deskrc's first with no desktop running.
//
// The loops that matter are the library's, in assembly (gif.h, sdk/lib/libx.asm): the LZW, the
// pixels added into cells, the cells into pens. The 4096 codes' tables are 16K of its memory.
//
//      on the PC:   tools/lcc.py sdk/desk/gifpic.cpp -o GIFPIC --pages 76
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gif.h>

enum { MAXW = 1024, MAXCELLS = 320, FB = 512 };

char g_fb[FB];                          // the file, 512 bytes at a time
int g_fd, g_fn, g_fat;
char g_in[256];                         // a block of the picture's data
char g_row[MAXW];                       // a row of pixels
enum { HALF = 160 };                    // the cells that the library's routines take at a time (they count to 255)
enum { M0CELLS = MAXCELLS / 2 };        // Mode 0 has 160 pixels across
unsigned short g_sums[MAXCELLS + M0CELLS];      // the cells of a line of the smaller picture (Mode 0:
                                        // three of M0CELLS, the red, the green, the blue)
char g_out[MAXCELLS / 4];               // and its bytes
char *g_sh[3];                          // each colour's share of a cell, as gif_acc wants it: 512 bytes
                                        // that begin a page (Mode 0: three, of the red, the green, the
                                        // blue). Until the shares are worked out, the first 256 bytes of
                                        // each are the colours' light (or red, green, blue) as they are.
char g_more[1024 + 255];                // the second and the third of them (the first is on the heap,
                                        // after LZW's tables: with these there too gifpic would want
                                        // more pages than lie beside Web's, which starts it)
char g_pat[4];                          // the levels' pens, as gif_pack wants them
int g_w, g_h, g_s, g_wo, g_ho, g_wb;    // the picture; how much smaller; the smaller one
int g_sx;                               // the pixels of a cell across: g_s, twice that in Mode 0
int g_m0;                               // 1: sixteen pens, for Mode 0
int g_m2;                               // 1: two pens, for Mode 2: a cell is two pixels of a byte
int g_inv;                              // 255: of those two, pen 0 is the darker
char g_ink[4] = {25, 0, 15, 2};         // the colours of the desktop's pens 0 to 3
char g_ink16[16], g_left[27];           // Mode 0: the pens' colours; each colour's pen, as gif_m0 wants it
int g_lace, g_fdo;
int g_cnt, g_yo, g_yi, g_pass, g_done;

int fill()
{
    g_fn = read(g_fd, g_fb, FB);
    g_fat = 0;
    if (g_fn <= 0) {
        g_fn = 0;
        return -1;
    }
    return 0;
}

int fbyte()                             // the file's next byte, -1 at its end
{
    if (g_fat == g_fn && fill() < 0)
        return -1;
    return g_fb[g_fat++] & 255;
}

int fget(char *to, int n)               // its next n bytes: 0, or -1 when it ends before
{
    while (n) {
        if (g_fat == g_fn && fill() < 0)
            return -1;
        int k = g_fn - g_fat < n ? g_fn - g_fat : n;
        memcpy(to, g_fb + g_fat, k);
        g_fat += k;
        to += k;
        n -= k;
    }
    return 0;
}

int fail(const char *why)
{
    write(2, "gifpic: ", 8);
    write(2, why, strlen(why));
    write(2, "\n", 1);
    return 1;
}

int colours(int n)                      // a table of n colours: the light of each (Mode 0: its red, green, blue)
{
    char c[3];
    for (int i = 0; i < n; i++) {
        if (fget(c, 3) < 0)
            return -1;
        if (g_m0) {
            g_sh[0][i] = c[0];
            g_sh[1][i] = c[1];
            g_sh[2][i] = c[2];
        } else
            g_sh[0][i] = ((c[0] & 255) + 2 * (c[1] & 255) + (c[2] & 255)) >> 2;
    }
    return 0;
}

void seek(int fd, unsigned at)
{
#ifdef __LINCPC__
    lseek(fd, at);
#else
    lseek(fd, at, SEEK_SET);
#endif
}

int find(const char *s, const char *w)  // where w is in s, -1 nowhere
{
    int n = strlen(w);
    for (int i = 0; s[i]; i++)
        if (!memcmp(s + i, w, n))
            return i;
    return -1;
}

char g_bits[4] = {0x00, 0x10, 0x01, 0x11};      // a pen as the last pixel of a byte

// ~/.deskrc, which the desktop's Settings write: "pens a b c d", the colours of pens 0 to 3, into
// g_ink; -> the mode of the desktop on the screen (1 without one)
int deskrc()
{
    char *b = g_row, path[64];          // (the row's 1024 bytes: no picture is being read yet)
    int n, i, mode = 1;
    path[0] = 0;
    int fd = open("/etc/passwd", O_RDONLY, 0);
    if (fd >= 0) {                      // the home directory: the sixth field of the user's line
        n = read(fd, b, 1023);
        close(fd);
        b[n > 0 ? n : 0] = 0;
        char *l = b;
        while (*l) {
            char *f = l, *c = l;
            int k = 0, uid = -1;
            for (; *c && *c != '\n'; c++)
                if (*c == ':') {
                    k++;
                    if (k == 2)
                        uid = atoi(c + 1);
                    if (k == 5)
                        f = c + 1;
                }
            if (k >= 6 && uid == (int)getuid()) {
                for (k = 0; k < 48 && f[k] && f[k] != ':'; k++)
                    path[k] = f[k];
                path[k] = 0;
                break;
            }
            if (!*c)
                break;
            l = c + 1;
        }
    }
    strcat(path, "/.deskrc");
    int at;
    fd = open(path, O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, b, 200);
        close(fd);
        b[n > 0 ? n : 0] = 0;
        at = find(b, "pens ");
        if (at >= 0) {
            char *p = b + at + 5;
            for (i = 0; i < 4; i++) {
                while (*p == ' ')
                    p++;
                if (*p < '0' || *p > '9')
                    break;
                n = atoi(p);
                if (n <= 26)
                    g_ink[i] = n;
                while (*p >= '0' && *p <= '9')
                    p++;
            }
        }
        at = find(b, "mode ");          // (the first desktop's: with no desktop running)
        if (at >= 0 && (at == 0 || b[at - 1] == '\n'))
            mode = atoi(b + at + 5);
    }
    // the desktop on the screen has its own mode (plan item 177): /tmp/.deskmode, which desk writes
    fd = open("/tmp/.deskmode", O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, b, 40);
        close(fd);
        b[n > 0 ? n : 0] = 0;
        if (!memcmp(b, "mode ", 5))
            mode = atoi(b + 5);
    }
    return mode;
}

// The pens from the darkest to the lightest. -p says them; else the colours of pens 0 to 3 do
// (g_ink: the desktop's own, or ~/.deskrc's): a colour's number is its place by light.
void pens(const char *order)
{
    char ord[4];
    int i, j;
    if (order && strlen(order) == 4) {
        for (i = 0; i < 4; i++)
            ord[i] = (order[i] - '0') & 3;
    } else {
        for (i = 0; i < 4; i++)         // the pens in the order of their colours
            ord[i] = i;
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3 - i; j++)
                if (g_ink[ord[j] & 3] > g_ink[ord[j + 1] & 3]) {
                    char t = ord[j];
                    ord[j] = ord[j + 1];
                    ord[j + 1] = t;
                }
    }
    for (i = 0; i < 4; i++)
        g_pat[i] = g_bits[ord[i] & 3];
}

// Mode 0: the sixteen pens. 0 to 3 are the desktop's; 4 to 15 the colours the picture has most of
// (gif_cnt) that are not among those; a colour without a pen has the nearest (a colour is 9 x
// green + 3 x red + blue, each 0 to 2: green counts 4, red 3, blue 2 a step, squared).
void palette()
{
    char has[27];
    int n = 4, c, p;
    memset(has, 0, 27);
    for (p = 0; p < 4; p++) {
        g_ink16[p] = g_ink[p];
        has[g_ink[p] & 31] = 1;
    }
    for (; n < 16; n++) {
        int best = -1;
        unsigned most = 0;
        for (c = 0; c < 27; c++)
            if (!has[c] && gif_cnt[c] > most) {
                most = gif_cnt[c];
                best = c;
            }
        if (best < 0)
            break;
        has[best] = 1;
        g_ink16[n] = best;
    }
    for (p = n; p < 16; p++)
        g_ink16[p] = 0;                 // (pens the picture has no use for: black)
    for (c = 0; c < 27; c++) {
        int pen = 0, near = 1000;
        for (p = 0; p < n; p++) {
            int k = g_ink16[p], dg = c / 9 - k / 9, dr = c / 3 % 3 - k / 3 % 3, db = c % 3 - k % 3;
            int d = 4 * dg * dg + 3 * dr * dr + 2 * db * db;
            if (d < near) {
                near = d;
                pen = p;
            }
        }
        g_left[c] = (pen & 1 ? 0x80 : 0) | (pen & 2 ? 0x08 : 0) | (pen & 4 ? 0x20 : 0) | (pen & 8 ? 0x02 : 0);
    }
}

void line(int y)                        // the cells are a line of the smaller picture: line y
{
    if (g_m0) {                         // (its colours, a byte a pixel, to the file of them)
        gif_c27(g_sums, g_sums + M0CELLS, g_sums + 2 * M0CELLS, g_wo, g_row, y);
        if (g_lace)
            seek(g_fdo, (unsigned)y * g_wo);
        write(g_fdo, g_row, g_wo);
        return;
    }
    if (g_m2)
        for (int k = 0; k < g_wo; k += HALF)
            gif_mono(g_sums + k, g_wo - k > HALF ? (int)HALF : g_wo - k, g_out + k / 4, y, g_inv);
    else
        for (int k = 0; k < g_wo; k += HALF)
            gif_pack(g_sums + k, g_wo - k > HALF ? (int)HALF : g_wo - k, g_out + k / 4, y, g_pat);
    if (g_lace)
        seek(g_fdo, 4 + y * g_wb);
    write(g_fdo, g_out, g_wb);
}

void acc()                              // a row's pixels into the cells
{
    for (int k = 0; k < g_wo; k += HALF)
        gif_acc(g_row + k * g_sx, g_wo - k > HALF ? (int)HALF : g_wo - k, g_sums + k, g_sh[0], g_sx);
    if (g_m0) {
        gif_acc(g_row, g_wo, g_sums + M0CELLS, g_sh[1], g_sx);
        gif_acc(g_row, g_wo, g_sums + 2 * M0CELLS, g_sh[2], g_sx);
    }
}

char g_start[4] = {0, 4, 2, 1}, g_step[4] = {8, 8, 4, 2};      // an interlaced picture's four rounds

void row()                              // a row of the picture has come
{
    if (!g_lace) {                      // s rows make a line
        acc();
        if (++g_cnt == g_s) {
            g_cnt = 0;
            line(g_yo);
            if (++g_yo == g_ho)
                g_done = 1;
        }
        return;
    }
    // interlaced: the rows come 8 apart, then those between them; every s-th one is a line
    int y = g_s == 1 ? g_yi : g_yi % g_s ? -1 : g_yi / g_s;
    if (y >= 0 && y < g_ho) {
        acc();
        line(y);
    }
    g_yi += g_step[g_pass];
    while (g_yi >= g_h) {
        if (++g_pass == 4) {
            g_done = 1;
            return;
        }
        g_yi = g_start[g_pass];
    }
}

int main(int argc, char **argv)
{
    int maxw = 0, maxh = 140, a = 1, mode = -1;
    const char *order = 0;
    for (; a + 1 < argc && argv[a][0] == '-'; a += 2)
        if (argv[a][1] == 'w')
            maxw = atoi(argv[a + 1]);
        else if (argv[a][1] == 'h')
            maxh = atoi(argv[a + 1]);
        else if (argv[a][1] == 'p')
            order = argv[a + 1];
        else if (argv[a][1] == 'm')
            mode = atoi(argv[a + 1]);
        else
            break;
    int rc = order ? 1 : deskrc();      // (-p: the pens are said, and the picture is Mode 1's)
    if (mode < 0)
        mode = rc;
    g_m0 = mode == 0;
    g_m2 = mode == 2;
    g_inv = g_ink[0] < g_ink[1] ? 255 : 0;      // (a colour's number is its place by light)
    if (!maxw)                          // (what a window of the desktop holds)
        maxw = g_m0 ? 152 : 224;
    if (argc - a != 2 || maxw < 4 || maxw > (g_m0 ? (int)M0CELLS : (int)MAXCELLS) || maxh < 1 || maxh > 200)
        return fail("gifpic [-w pixels] [-h lines] [-p pens] [-m mode] in.gif out.pic");
    char *tab = (char *)malloc(16384 + 512 + 255);      // LZW's tables, and the first table of shares
    if (!tab)
        return fail("no memory");
#ifdef __LINCPC__
    g_sh[0] = (char *)(((unsigned)(tab + 16384) + 255) & 0xFF00);   // (gif_acc: at the start of a page)
    g_sh[1] = (char *)(((unsigned)g_more + 255) & 0xFF00);
#else
    g_sh[0] = tab + 16384;
    g_sh[1] = g_more;
#endif
    g_sh[2] = g_sh[1] + 512;
    g_fd = open(argv[a], O_RDONLY, 0);
    if (g_fd < 0)
        return fail("no such file");
    char h[13], t[9];
    if (fget(h, 13) < 0 || memcmp(h, "GIF8", 4))
        return fail("not a GIF picture");
    int transparent = -1, c;
    if ((h[10] & 0x80) && colours(2 << (h[10] & 7)) < 0)
        return fail("the file ends too early");
    for (;;) {                          // what comes before the first picture
        c = fbyte();
        if (c == 0x2C)
            break;
        if (c != 0x21)
            return fail("no picture in it");
        int label = fbyte(), n;
        while ((n = fbyte()) > 0) {
            if (fget(g_in, n) < 0)
                return fail("the file ends too early");
            if (label == 0xF9 && n >= 4 && (g_in[0] & 1))
                transparent = g_in[3] & 255;
        }
    }
    if (fget(t, 9) < 0)
        return fail("the file ends too early");
    g_w = (t[4] & 255) | (t[5] & 255) << 8;
    g_h = (t[6] & 255) | (t[7] & 255) << 8;
    if ((t[8] & 0x80) && colours(2 << (t[8] & 7)) < 0)
        return fail("the file ends too early");
    g_lace = t[8] & 0x40;
    if (g_w < 1 || g_h < 1 || g_w > MAXW || g_h < 0)
        return fail("the picture is too large (1024 pixels across at most)");
    for (g_s = 1; g_s < 8 && (g_w / (g_s << g_m0) > maxw || g_h / g_s > maxh); g_s++)
        ;
    g_sx = g_s << g_m0;                 // (a pixel of Mode 0 is two wide)
    g_wo = g_w / g_sx;
    g_ho = g_h / g_s;
    if (g_wo > maxw)
        g_wo = maxw;
    if (g_ho > maxh)
        g_ho = maxh;
    if (g_wo < 1)                       // (a picture narrower or lower than the whole number)
        g_wo = 1;
    if (g_ho < 1)
        g_ho = 1;
    g_wb = (g_wo + 3) >> 2;
    if (g_m0)
        g_wb += g_wb;                   // (two bytes a column of four pixels)
    if (transparent >= 0) {             // the paper: pen 0
        int k = g_ink[0];
        g_sh[0][transparent] = 255;
        if (g_m0) {
            g_sh[0][transparent] = k / 3 % 3 * 255 / 2 + (k / 3 % 3 == 1);  // (0, 128 or 255)
            g_sh[1][transparent] = k / 9 * 255 / 2 + (k / 9 == 1);
            g_sh[2][transparent] = k % 3 * 255 / 2 + (k % 3 == 1);
        }
    }
    unsigned div = g_lace ? g_sx : g_sx * g_s;
    for (int k = 0; k < (g_m0 ? 3 : 1); k++)    // (Mode 0: a table of the red, the green, the blue)
        for (int i = 0; i < 256; i++) {
            unsigned v = ((unsigned)(g_sh[k][i] & 255) << 8) / div;
            g_sh[k][i] = v;
            g_sh[k][256 + i] = v >> 8;
        }
    pens(order);
    char tmp[80];
    const char *first = argv[a + 1];
    if (g_m0) {                         // the colours first, a byte a pixel, to out.pic~
        if (strlen(first) > 78)
            return fail("cannot write the picture");
        strcpy(tmp, first);
        strcat(tmp, "~");
        first = tmp;
    }
    g_fdo = open(first, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (g_fdo < 0)
        return fail("cannot write the picture");
    memset(g_out, 0, sizeof g_out);
    if (g_m0) {
        memset(g_row, g_ink[0], g_wo);  // (the paper's colour)
        if (g_lace)
            for (int y = 0; y < g_ho; y++)
                write(g_fdo, g_row, g_wo);
    } else {
        t[0] = 'L';
        t[1] = g_m2 ? '2' : 'P';
        t[2] = g_wb;
        t[3] = g_ho;
        write(g_fdo, t, 4);
        if (g_lace)                     // (its lines are written as they come: all there first)
            for (int y = 0; y < g_ho; y++)
                write(g_fdo, g_out, g_wb);
    }
    int bits = fbyte();
    if (bits < 2 || bits > 8)
        return fail("not a GIF picture's data");
    lzw_start(bits, tab);
    int have = 0, r = 0, n;
    while (!g_done && !r && (n = fbyte()) > 0 && fget(g_in, n) == 0) {
        int used = 0;
        while (used < n && !g_done) {
            r = lzw_run(g_in + used, n - used, g_row + have, g_w - have);
            used += lzw_used;
            have += lzw_made;
            if (have == g_w) {
                have = 0;
                row();
            }
            if (r)
                break;
        }
    }
    if (!g_lace) {                      // a picture that ends early: the lines it has not are paper
        memset(g_out, 0, sizeof g_out);
        memset(g_row, g_ink[0], g_wo);
        for (; g_yo < g_ho; g_yo++)
            if (g_m0)
                write(g_fdo, g_row, g_wo);
            else
                write(g_fdo, g_out, g_wb);
    }
    close(g_fd);
    if (g_m0) {                         // the pens are known now: the colours read back, the picture written
        palette();
        int out = open(argv[a + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out < 0) {
            close(g_fdo);
            unlink(tmp);
            return fail("cannot write the picture");
        }
        t[0] = 'L';
        t[1] = '0';
        t[2] = g_wb;
        t[3] = g_ho;
        write(out, t, 4);
        write(out, g_ink16 + 4, 12);
        seek(g_fdo, 0);
        for (int y = 0; y < g_ho; y++) {
            memset(g_out, 0, sizeof g_out);
            if (read(g_fdo, g_row, g_wo) != g_wo)
                break;
            gif_m0(g_row, g_wo, g_out, g_left);
            write(out, g_out, g_wb);
        }
        close(out);
        close(g_fdo);
        unlink(tmp);
    } else
        close(g_fdo);
    return r < 0 ? fail("the picture's data is damaged") : 0;
}
