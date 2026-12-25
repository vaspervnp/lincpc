// shot.cpp - the screen as a PNG, in base 64, made and sent a pixel line at a time: neither the
// screen nor the picture is ever whole in this program's memory
//
// The picture is 640 x 400 in every mode, with as many bits a dot as the mode has: a Mode 1 dot is two
// across, a Mode 0 dot four, and every line comes twice. So it has the shape it has on a monitor, letters
// large enough to be read, and one measure for the places of the mouse.
//
// PNG's data is a zlib stream. It is written with deflate's fixed codes, and what is looked for is what a
// screen has: bytes that are those of the line above (the second of each two lines is that from end to end), and
// one byte many times over. No filter: a line's first byte is 0. The work on the bytes is sdk/lib/libx.asm's
// (png_line and its kin); png.cpp has the same in C++, for the PC.

enum { IDAT = 384, WORST = 400 };       // a piece of the picture's data has this many bytes or a line's more
enum { Z_OUT = 0, Z_OWED = 4, Z_W = 6, Z_MIN = 7, Z_NEAR = 9, Z_FAR = 10, Z_CUR = 13, Z_OLD = 15, Z_A = 17, Z_B = 19, Z_N = 40 };
// where these lie: over the client's message (g_body), which is done with by then
static char *s_z;                       // the state of png_line (libx.asm says what is where),
static char *s_out;                     // a piece: its length, its name, its data

static u16 z_get(int at) { return s_z[at] | s_z[at + 1] << 8; }
static void z_set(int at, u16 v)
{
    s_z[at] = v;
    s_z[at + 1] = v >> 8;
}
#ifdef __LINCPC__                       // (a place in memory has two bytes, on the PC eight: there it is one in g_body)
static char *z_at() { return (char *)z_get(Z_OUT); }
static void z_ptr(int at, char *p) { z_set(at, (u16)p); }
#else
static char *z_at() { return g_body + z_get(Z_OUT); }
static void z_ptr(int at, char *p) { z_set(at, p - g_body); }
#endif
static void z_to(char *p) { z_ptr(Z_OUT, p); }
#ifndef __LINCPC__
#include "png.cpp"
#endif

// ---- base 64 ----
static char b_3[3];                     // bytes that make no four characters yet
static int b_n;

static void b_put(const char *p, int n)
{
    int k;
    char *to;
    while (n && b_n) {
        b_3[b_n++] = *p++;
        n--;
        if (b_n == 3) {
            to = o_room(4, &k);
            base64(b_3, 1, to);
            o_more(4);
            b_n = 0;
        }
    }
    while (n >= 3) {
        to = o_room(4, &k);
        k >>= 2;
        if (k > n / 3)
            k = n / 3;
        base64(p, k, to);
        o_more(k * 4);
        p += k * 3;
        n -= k * 3;
    }
    while (n--)
        b_3[b_n++] = *p++;
}

static void b_end()                     // one or two bytes that are left
{
    int k, n = b_n;
    char *to;
    if (!n)
        return;
    b_put("\0\0", 3 - n);               // (which writes them, and what is too much becomes =)
    to = o_room(0, &k);
    to[-1] = '=';
    if (n == 1)
        to[-2] = '=';
}

static void piece(char *p, int n)       // a piece of the PNG: p: four bytes for its length, its name, then n bytes
{
    char c[4], x[4];
    int i;
    p[0] = p[1] = 0;
    p[2] = n >> 8;
    p[3] = n;
    memset(c, 255, 4);
    crc32(p + 4, n + 4, c);
    for (i = 0; i < 4; i++)
        x[i] = ~c[3 - i];
    b_put(p, n + 8);
    b_put(x, 4);
}

static void data(int least)             // the data that waits, if it is that much
{
    int n = z_at() - s_out - 8;
    if (n < least)
        return;
    memcpy(s_out + 4, "IDAT", 4);
    piece(s_out, n);
    z_to(s_out + 8);
}

// the gate array's colours #40 to #5F as the firmware numbers them: 9 x green + 3 x red + blue, each 0, 1 or 2
static const char s_colour[32] = {
    13, 13, 19, 25, 1, 7, 10, 16, 7, 25, 24, 26, 6, 8, 15, 17,
    1, 19, 18, 20, 0, 2, 9, 11, 4, 22, 21, 23, 3, 5, 12, 14};

void shot(Screen *s)
{
    char head[60], *line[2];
    int y, i, k, w = s->mode == 0 ? 4 : s->mode == 1 ? 2 : 1, pens = s->mode == 0 ? 16 : s->mode == 1 ? 4 : 2, len = 80 * w + 1;
    s_z = g_body;
    line[0] = s_z + Z_N;
    line[1] = line[0] + 80;
    s_out = line[1] + 80;
    b_n = 0;
    memcpy(head + 4, "\x89PNG\r\n\x1a\n", 8);
    b_put(head + 4, 8);
    memcpy(head + 4, "IHDR\0\0\2\x80\0\0\1\x90\0\3\0\0\0", 17);    // 640 x 400, a palette
    head[16] = w == 4 ? 4 : w;          // bits a dot
    piece(head, 13);
    memcpy(head + 4, "PLTE", 4);
    for (i = 0, k = 8; i < pens; i++) {
        y = s_colour[s->ink[i] & 31];
        head[k++] = y / 3 % 3 * 255 / 2;
        head[k++] = y / 9 * 255 / 2;
        head[k++] = y % 3 * 255 / 2;
    }
    piece(head, pens * 3);
    memset(s_z, 0, Z_N);
    s_out[8] = 0x78;                    // zlib's two bytes
    s_out[9] = 1;
    z_to(s_out + 10);
    s_z[Z_W] = w;
    s_z[Z_MIN] = w == 1 ? 4 : w == 2 ? 2 : 1;
    s_z[Z_MIN + 1] = w == 1 ? 3 : w == 2 ? 2 : 1;
    s_z[Z_NEAR] = w == 1 ? 0 : w == 2 ? 16 : 24;        // (distances 1, 2, 4: codes 0, 1, 3, their five bits turned round;
    s_z[Z_FAR] = w == 1 ? 6 : w == 2 ? 14 : 1;          // 81, 161, 321: codes 12, 14, 16, with 5 to 7 bits more)
    s_z[Z_FAR + 1] = w == 1 ? 16 : w == 2 ? 32 : 64;
    s_z[Z_FAR + 2] = w == 1 ? 5 : w == 2 ? 6 : 7;
    z_set(Z_A, 1);
    png_put(s_z, 3, 3);                 // the only block, with the fixed codes
    png_put(s_z, 0x0C, 8);              // the first line's 0 (the others' is one more byte as above)
    for (y = 0; y < 200 && !g_broken; y++) {
        z_ptr(Z_CUR, line[y & 1]);
        z_ptr(Z_OLD, line[~y & 1]);
        pf_line(y, line[y & 1]);
        if (y)
            z_set(Z_OWED, z_get(Z_OWED) + 1);
        else
            for (i = 0; i < 80; i++)    // (above the first line there is none: nothing is as in this one)
                line[1][i] = ~line[0][i];
        if (png_line(s_z))
            png_sums(s_z);
        png_adler(s_z);
        if (z_get(Z_OWED) > 20000)
            png_flush(s_z);
        z_set(Z_OWED, z_get(Z_OWED) + len);     // and the line once more
        data(IDAT);
    }
    png_flush(s_z);
    png_put(s_z, 0, 7);
    if (s_z[3])
        png_put(s_z, 0, 8 - s_z[3]);
    s_out = z_at();                     // Adler's sums, b first, high bytes first
    s_out[0] = s_z[Z_B + 1];
    s_out[1] = s_z[Z_B];
    s_out[2] = s_z[Z_A + 1];
    s_out[3] = s_z[Z_A];
    z_to(s_out + 4);
    s_out = line[1] + 80;
    data(0);
    memcpy(head + 4, "IEND", 4);
    piece(head, 0);
    b_end();
}
