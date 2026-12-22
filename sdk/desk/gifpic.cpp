// gifpic.cpp - a GIF's picture as a picture of the desktop (plan item 169)
//
//      gifpic [-w pixels] [-h lines] [-p pens] in.gif out.pic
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
unsigned short g_sums[MAXCELLS];        // the cells of a line of the smaller picture
char g_out[MAXCELLS / 4];               // and its bytes
unsigned char g_lum[256];               // each colour's light
char g_pat[4];                          // the levels' pens, as gif_pack wants them
char *g_share;                          // each colour's share of a cell (gif_acc)
int g_w, g_h, g_s, g_wo, g_ho, g_wb;    // the picture; how much smaller; the smaller one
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

int colours(int n)                      // a table of n colours: the light of each
{
    char c[3];
    for (int i = 0; i < n; i++) {
        if (fget(c, 3) < 0)
            return -1;
        g_lum[i] = ((c[0] & 255) + 2 * (c[1] & 255) + (c[2] & 255)) >> 2;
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

// The pens from the darkest to the lightest. -p says them; else ~/.deskrc's "pens a b c d", the
// colours of pens 0 to 3 (a colour's number is its place by light); else the desktop's own.
void pens(const char *order)
{
    char ord[4], b[1024], path[64];
    int ink[4], n, i, j;
    ord[0] = 1;
    ord[1] = 3;
    ord[2] = 2;
    ord[3] = 0;
    if (order && strlen(order) == 4) {
        for (i = 0; i < 4; i++)
            ord[i] = (order[i] - '0') & 3;
    } else {
        ink[0] = 25;
        ink[1] = 0;
        ink[2] = 15;
        ink[3] = 2;
        path[0] = 0;
        int fd = open("/etc/passwd", O_RDONLY, 0);
        if (fd >= 0) {                  // the home directory: the sixth field of the user's line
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
        fd = open(path, O_RDONLY, 0);
        if (fd >= 0) {
            n = read(fd, b, 200);
            close(fd);
            b[n > 0 ? n : 0] = 0;
            int at = find(b, "pens ");
            if (at >= 0) {
                char *p = b + at + 5;
                for (i = 0; i < 4; i++) {
                    while (*p == ' ')
                        p++;
                    if (*p < '0' || *p > '9')
                        break;
                    ink[i] = atoi(p);
                    while (*p >= '0' && *p <= '9')
                        p++;
                }
            }
        }
        for (i = 0; i < 4; i++)         // the pens in the order of their colours
            ord[i] = i;
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3 - i; j++)
                if (ink[ord[j] & 3] > ink[ord[j + 1] & 3]) {
                    char t = ord[j];
                    ord[j] = ord[j + 1];
                    ord[j + 1] = t;
                }
    }
    for (i = 0; i < 4; i++)
        g_pat[i] = g_bits[ord[i] & 3];
}

void line(int y)                        // the cells are a line of the smaller picture: line y
{
    gif_pack(g_sums, g_wo, g_out, y, g_pat);
    if (g_lace)
        seek(g_fdo, 4 + y * g_wb);
    write(g_fdo, g_out, g_wb);
}

char g_start[4] = {0, 4, 2, 1}, g_step[4] = {8, 8, 4, 2};      // an interlaced picture's four rounds

void row()                              // a row of the picture has come
{
    if (!g_lace) {                      // s rows make a line
        gif_acc(g_row, g_wo, g_sums, g_share, g_s);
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
        gif_acc(g_row, g_wo, g_sums, g_share, g_s);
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
    int maxw = 224, maxh = 140, a = 1;
    const char *order = 0;
    for (; a + 1 < argc && argv[a][0] == '-'; a += 2)
        if (argv[a][1] == 'w')
            maxw = atoi(argv[a + 1]);
        else if (argv[a][1] == 'h')
            maxh = atoi(argv[a + 1]);
        else if (argv[a][1] == 'p')
            order = argv[a + 1];
        else
            break;
    if (argc - a != 2 || maxw < 4 || maxw > MAXCELLS || maxh < 1 || maxh > 200)
        return fail("gifpic [-w pixels] [-h lines] [-p pens] in.gif out.pic");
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
    for (g_s = 1; g_s < 8 && (g_w / g_s > maxw || g_h / g_s > maxh); g_s++)
        ;
    g_wo = g_w / g_s;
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
    if (transparent >= 0)
        g_lum[transparent] = 255;
    char *tab = (char *)malloc(16384 + 512 + 255);
    if (!tab)
        return fail("no memory");
#ifdef __LINCPC__
    g_share = (char *)(((unsigned)(tab + 16384) + 255) & 0xFF00);   // (gif_acc: at the start of a page)
#else
    g_share = tab + 16384;
#endif
    unsigned div = g_lace ? g_s : g_s * g_s;
    for (int i = 0; i < 256; i++) {
        unsigned v = ((unsigned)g_lum[i] << 8) / div;
        g_share[i] = v;
        g_share[256 + i] = v >> 8;
    }
    pens(order);
    g_fdo = open(argv[a + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_fdo < 0)
        return fail("cannot write the picture");
    t[0] = 'L';
    t[1] = 'P';
    t[2] = g_wb;
    t[3] = g_ho;
    write(g_fdo, t, 4);
    memset(g_out, 0, sizeof g_out);
    if (g_lace)                         // (its lines are written as they come: all there first)
        for (int y = 0; y < g_ho; y++)
            write(g_fdo, g_out, g_wb);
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
        for (; g_yo < g_ho; g_yo++)
            write(g_fdo, g_out, g_wb);
    }
    close(g_fdo);
    close(g_fd);
    return r < 0 ? fail("the picture's data is damaged") : 0;
}
