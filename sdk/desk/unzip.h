// unzip.h - a zip's directory, and its parts inflated as they are read (RFC 1951): what xlsx, docx
// (through ooxml.h) and unzip share. The including program defines what ooxml.h says. With ZIP_LARGE,
// ZPOS long and ZSEEK lseekl the zip may be larger than 64K, and each entry has its CRC.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#ifndef __LINCPC__
#include <sys/stat.h>
#endif

#ifndef ZPOS                            // (places in the zip, sizes: long for a zip larger than 64K, on the
#define ZPOS unsigned                   // SD card)
#define ZSEEK lseek
#endif

void SEEK(int fd, ZPOS p)
{
#ifdef __LINCPC__
    ZSEEK(fd, p);
#else
    lseek(fd, p, SEEK_SET);
#endif
}

char *num(int n, char *s)               // n in decimal (n >= 0)
{
    char b[8];
    int k = 0;
    do
        b[k++] = '0' + n % 10;
    while (n /= 10);
    for (int i = 0; i < k; i++)
        s[i] = b[k - 1 - i];
    s[k] = 0;
    return s;
}

int hex(const char *s)
{
    int v = 0;
    for (; *s; s++)
        v = v * 16 + (*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

// ---------------------------------------------------------------- output, errors
char g_ob[256];
int g_on, g_ofd = 1;

void oflush()
{
    if (g_on)
        write(g_ofd, g_ob, g_on);
    g_on = 0;
}

void oc(int c)
{
    if (g_on == 256)
        oflush();
    g_ob[g_on++] = c;
}

void os(const char *s)
{
    while (*s)
        oc(*s++);
}

char g_tmp[3][24];                      // the files of /tmp: what was inflated (a ring), the strings,
                                        // where each starts

const char *g_prog, *g_notzip;

void fail(const char *a, const char *b)
{
    oflush();
    write(2, g_prog, strlen(g_prog));
    write(2, ": ", 2);
    write(2, a, strlen(a));
    if (b) {
        write(2, ": ", 2);
        write(2, b, strlen(b));
    }
    write(2, "\n", 1);
    for (int i = 0; i < 3; i++)
        unlink(g_tmp[i]);
    exit(1);
}

unsigned get2(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

void put2(char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

// ---------------------------------------------------------------- inflate (RFC 1951)
int g_zfd;                              // the zip
ZPOS g_left;                            // bytes of the entry not yet read
#ifdef ZIP_ASM
// The loop over the codes is inflate.asm's (its state is in it, at the places Z_IN to Z_DIST); here are
// the file, the blocks, their tables, and the copies from further back than the window: what came is kept
// in a file, a ring of 32K, when it is more than the window holds.
#include "inflateb.h"
int desk_call(int address, int a, int b, int c, int d, int e);
#ifndef WIN
enum { WIN = 4096 };                    // whole pages; the last WIN bytes put out are in memory
#endif
enum { RING = 32768, NIB = 512, Z_RUN = 0, Z_BITS = 3, Z_SYM = 6, Z_BEGIN = 9, Z_PUT = 12, Z_IN = 15, Z_LIM = 17,
       Z_OUT = 19, Z_WB = 21, Z_WE = 22, Z_PG = 23, Z_TOT = 24, Z_LT = 25, Z_DT = 26, Z_LX = 27, Z_DX = 29, Z_FAR = 31,
       Z_LEN = 33, Z_DIST = 35 };
int z_at;                               // where inflate.asm's code is
char g_zm[255 + 1024 + WIN];            // from a whole page on: the two tables, two pages each, the window
char *z_tab, *z_w, *z_we;               // they, and the window's end
char g_ib[NIB + 16];
char *z_ie;                             // the input's end in it
int g_lx[9 + 288], g_dx[9 + 32];        // the codes longer than eight bits (inflate.asm says how)
char *z_take, *z_put;                   // up to where what came was given away, and written into the ring
unsigned z_done;                        // so much is in the ring (counting on past 64K)
int z_ring, g_xfd = -1;                 // 1: the ring is needed; its file
char g_far[258];
int g_block = -1;                       // the block: -1 none yet, 0 stored, 1 codes; g_stored: its bytes left
int g_last, z_two;                      // z_two: so many of its bytes are in inflate.asm's bits
ZPOS g_stored;
char *g_zp;                             // what is there to be taken (z_next, ibyte)
int g_zn;

int z_get(int k)
{
    return *(int *)(z_at + k);
}

void z_set(int k, int v)
{
    *(int *)(z_at + k) = v;
}

void z_fill()                           // input for the next step: all of it, or 32 bytes at least
{
    char *in = (char *)z_get(Z_IN);
    int n = z_ie - in, k;
    if (n < 32 && g_left) {
        if (n > 0)
            memmove(g_ib, in, n);
        else
            n = 0;
        k = g_left < NIB - n ? (int)g_left : NIB - n;
        k = read(g_zfd, g_ib + n, k);
        if (k <= 0)
            fail("cannot read the file", 0);
        g_left -= k;
        z_ie = g_ib + n + k;
        memset(z_ie, 0, 16);            // (past the last byte: zeroes, for the last code)
        z_set(Z_IN, (int)g_ib);
    }
    z_set(Z_LIM, (int)z_ie + (g_left ? -8 : 3));
}

int bits(int n)                         // n bits (up to 16), first bit lowest
{
    z_fill();
    return desk_call(z_at + Z_BITS, n, 0, 0, 0, 0);
}

char *b_len, *b_p, *b_e;                // (globals: these loops are most of a small part's time)
int b_l, b_step;
void build(int which, char *len, int n) // the tables of n codes with these lengths; which: 0 the first, 1 the second
{
    int count[16], offs[16], *x = which ? g_dx : g_lx, k, code = 0, rev = 0, index = 0;
    char *tab = z_tab + which * 512;
    memset(count, 0, 32);
    memset(tab, 0, 256);
    for (b_len = len, b_e = len + n; b_len < b_e; b_len++)
        count[*b_len]++;
    count[0] = offs[1] = 0;
    for (k = 1; k < 15; k++)
        offs[k + 1] = offs[k] + count[k];
    for (k = 0; k < n; k++)
        if (len[k])
            x[9 + offs[len[k]]++] = k;
    for (b_l = 1, b_step = 2; b_l <= 8; b_l++, b_step <<= 1) {
        int top = b_step >> 1;
        for (k = count[b_l]; k; k--) {
            int sym = x[9 + index++], b = b_l | (sym >> 8 ? 128 : 0);
            for (b_p = tab + rev, b_e = tab + 256; b_p < b_e; b_p += b_step) {
                *b_p = b;
                b_p[256] = sym;
            }
            int m = top;                // the next code: they are counted from their first bit, which is
            while (rev & m) {           // the lowest here
                rev ^= m;
                m >>= 1;
            }
            rev |= m;
        }
        code = code + count[b_l] << 1;
    }
    x[0] = code >> 1;
    x[1] = index;
    memcpy((char *)(x + 2), (char *)(count + 9), 14);
}

const char c_order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
char g_len[320];

void fixed()
{
    memset(g_len, 8, 288);
    memset(g_len + 144, 9, 112);
    memset(g_len + 256, 7, 24);
    build(0, g_len, 288);
    memset(g_len, 5, 30);
    build(1, g_len, 30);
}

void dynamic()
{
    int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
    if (nlen > 286 || ndist > 30)
        fail("the file is damaged (a table)", 0);
    for (int i = 0; i < 19; i++)
        g_len[(int)c_order[i]] = i < ncode ? bits(3) : 0;
    build(0, g_len, 19);
    int i = 0;
    while (i < nlen + ndist) {
        z_fill();
        int s = desk_call(z_at + Z_SYM, 0, 0, 0, 0, 0);
        if (s < 0)
            fail("the file is damaged (a code)", 0);
        if (s < 16)
            g_len[i++] = s;
        else {
            int v = 0, n;
            if (s == 16) {
                if (!i)
                    fail("the file is damaged (a repeat)", 0);
                v = g_len[i - 1];
                n = 3 + bits(2);
            } else if (s == 17)
                n = 3 + bits(3);
            else
                n = 11 + bits(7);
            if (i + n > nlen + ndist)
                fail("the file is damaged (a repeat)", 0);
            memset(g_len + i, v, n);
            i += n;
        }
    }
    build(0, g_len, nlen);
    build(1, g_len + nlen, ndist);
}

void ringfile()
{
    if (g_xfd < 0)
        g_xfd = open(g_tmp[0], O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_xfd < 0)
        fail("cannot write", g_tmp[0]);
}

void wflush()                           // what came, into the ring
{
    char *out = (char *)z_get(Z_OUT);
    ringfile();
    while (z_put != out) {
        int n = (out > z_put ? out : z_we) - z_put;
        unsigned r = z_done & (RING - 1);
        if (n > RING - r)
            n = RING - r;
        SEEK(g_xfd, r);
        if (write(g_xfd, z_put, n) != n)
            fail("no room for", g_tmp[0]);
        z_done += n;
        z_put += n;
        if (z_put == z_we)
            z_put = z_w;
    }
}

void further()                          // a copy from further back than the window
{
    int len = z_get(Z_LEN) + 3, n;
    wflush();
    unsigned r = z_done - z_get(Z_DIST) & (RING - 1);
    n = RING - r < len ? (int)(RING - r) : len;
    SEEK(g_xfd, r);
    read(g_xfd, g_far, n);
    if (n < len) {
        SEEK(g_xfd, 0);
        read(g_xfd, g_far + n, len - n);
    }
    desk_call(z_at + Z_PUT, (int)g_far, len, 0, 0, 0);
}

void stored()                           // some of a block that is stored as it is
{
    char *out = (char *)z_get(Z_OUT), *in = (char *)z_get(Z_IN);
    int n = z_we - out;
    if (n > 1024)
        n = 1024;
    if (n > g_stored)
        n = (int)g_stored;
    if (z_two) {                        // (two bytes lie among the bits)
        z_two--;
        g_far[0] = desk_call(z_at + Z_BITS, 8, 0, 0, 0, 0);
        desk_call(z_at + Z_PUT, (int)g_far, 1, 0, 0, 0);
        g_stored--;
        return;
    }
    int k = z_ie - in;
    if (k > 0) {                        // from the input that was read
        if (n > k)
            n = k;
        memcpy(out, in, n);
        z_set(Z_IN, (int)in + n);
    } else {                            // from the file, straight to its place
        if (n > g_left)
            n = (int)g_left;
        n = n ? read(g_zfd, out, n) : 0;
        if (n <= 0)
            fail("a part of the file ends early", 0);
        g_left -= n;
    }
    g_stored -= n;
    int tot = *(char *)(z_at + Z_TOT) + (((int)out & 255) + n >> 8);
    *(char *)(z_at + Z_TOT) = tot > 128 ? 128 : tot;
    out += n;
    z_set(Z_OUT, (int)(out == z_we ? z_w : out));
}

int z_next()                            // so many bytes more, at g_zp; 0 at the end
{
    for (;;) {
        char *out = (char *)z_get(Z_OUT);
        if (z_take == z_we)
            z_take = z_w;
        if (z_take != out) {
            int n = (out > z_take ? out : z_we) - z_take;
            g_zp = z_take;
            z_take += n;
            return n;
        }
        if (z_ring && (out < z_put ? out + WIN - z_put : out - z_put) >= WIN / 2)
            wflush();
        if (g_block == 1) {
            z_fill();
            *(char *)(z_at + Z_PG) = 4;
            int r = desk_call(z_at + Z_RUN, 0, 0, 0, 0, 0);
            if (r == 0 && !g_left)
                fail("a part of the file ends early", 0);
            if (r == 2)
                g_block = -1;
            else if (r == 3)
                further();
            else if (r == 4)
                fail("the file is damaged (a code)", 0);
            continue;
        }
        if (g_block == 0) {
            if (g_stored) {
                stored();
                continue;
            }
            g_block = -1;
            if (!g_last) {              // (bits again)
                z_fill();
                desk_call(z_at + Z_BEGIN, 0, 0, 0, 0, 0);
            }
        }
        if (g_last)
            return 0;
        g_last = bits(1);               // the next block
        int type = bits(2);
        if (type == 0) {                // from a whole byte on
            bits(((char *)z_at)[Z_DIST + 4] & 7);
            g_stored = (unsigned)bits(16);
            bits(16);
            z_two = g_stored < 2 ? (int)g_stored : 2;
            g_block = 0;
        } else if (type == 1) {
            fixed();
            g_block = 1;
        } else if (type == 2) {
            dynamic();
            g_block = 1;
        } else
            fail("the file is damaged (a block)", 0);
    }
}

int ibyte()                             // the next byte inflated, -1 at the end
{
    if (!g_zn && (g_zn = z_next()) == 0)
        return -1;
    g_zn--;
    return *g_zp++;
}

void z_open(ZPOS size, int method)      // an entry that comes to so many bytes; the file is at its first
{
    if (!z_at) {
        z_at = (int)inflate_code;
        char *h = (char *)z_at - 1;
        for (int i = 0; i < inflate_nrel; i++) {
            h += inflate_gap[i];
            *(unsigned *)h += z_at;
        }
        z_tab = (char *)((int)g_zm + 255 & 0xFF00);
        z_w = z_tab + 1024;
        z_we = z_w + WIN;
        *(char *)(z_at + Z_WB) = (int)z_w >> 8;
        *(char *)(z_at + Z_WE) = (int)z_we >> 8;
        *(char *)(z_at + Z_LT) = (int)z_tab >> 8;
        *(char *)(z_at + Z_DT) = ((int)z_tab >> 8) + 2;
        z_set(Z_LX, (int)g_lx);
        z_set(Z_DX, (int)g_dx);
        z_set(Z_FAR, WIN - 258);
    }
    z_take = z_put = z_w;
    z_set(Z_OUT, (int)z_w);
    *(char *)(z_at + Z_TOT) = 0;
    z_done = 0;
    z_ring = size > WIN - 258;
    z_ie = g_ib;
    z_set(Z_IN, (int)g_ib);
    g_zn = 0;
    g_last = z_two = 0;
    g_block = -1;
    if (method == 0) {
        g_block = 0;
        g_last = 1;
        g_stored = g_left;
        z_ring = 0;
    } else {
        z_fill();
        desk_call(z_at + Z_BEGIN, 0, 0, 0, 0, 0);
    }
}
#else
char g_ib[128];
int g_ip, g_in;
unsigned g_bb;                          // bits not yet used, from bit 0
int g_bc;

int zbyte()
{
    if (g_ip == g_in) {
        if (!g_left)
            fail("a part of the file ends early", 0);
        int n = g_left < 128 ? (int)g_left : 128;
        g_in = read(g_zfd, g_ib, n);
        if (g_in <= 0)
            fail("cannot read the file", 0);
        g_left -= g_in;
        g_ip = 0;
    }
    return g_ib[g_ip++] & 255;
}

int bits(int n)                         // n bits (up to 8), first bit lowest
{
    while (g_bc < n) {
        g_bb |= zbyte() << g_bc;
        g_bc += 8;
    }
    int v = g_bb & ((1 << n) - 1);
    g_bb >>= n;
    g_bc -= n;
    return v;
}

int bitsw(int n)                        // up to 16
{
    if (n <= 8)
        return bits(n);
    int lo = bits(8);
    return lo | bits(n - 8) << 8;
}

// What is inflated goes to the reader of XML as it comes (ibyte). A copy from not too far back
// is taken from g_win; from further (deflate goes 32K back) from a file of 32K that keeps what
// came, in a ring.
enum { WIN = 4096, RING = 32768 };
char g_win[WIN];                        // the last WIN bytes put out
unsigned g_out;                         // bytes put out (counting on past 64K)
unsigned g_done;                        // of them, written to the ring's file
int g_big;                              // more than 64K came
int g_xfd = -1;                         // the ring's file (once it is needed)
char g_far[258];                        // a copy from the file
int g_clen, g_cfar;                     // a copy under way: bytes left; from g_far (its next)
unsigned g_cdist;

void wflush()
{
    if (g_xfd < 0)
        g_xfd = open(g_tmp[0], O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_xfd < 0)
        fail("cannot write", g_tmp[0]);
    while (g_done != g_out) {
        unsigned at = g_done & (WIN - 1);
        unsigned n = g_out - g_done;
        if (n > WIN - at)
            n = WIN - at;
        unsigned r = g_done & (RING - 1);
        if (n > RING - r)
            n = RING - r;
        SEEK(g_xfd, r);
        write(g_xfd, g_win + at, n);
        g_done += n;
    }
}

int outb(int c)
{
    g_win[g_out++ & (WIN - 1)] = c;
    if ((g_out & 1023) == 0) {          // (a part shorter than the window needs no file)
        if (g_out >= WIN - 1024 || g_big)
            wflush();
        if (!g_out)
            g_big = 1;
    }
    return c & 255;
}

void copy(unsigned dist, int len)
{
    if (!g_big && dist > g_out)
        fail("the file is damaged (a distance)", 0);
    g_clen = len;
    g_cdist = dist;
    g_cfar = -1;
    if (dist > WIN - 1024) {            // from the file
        wflush();
        unsigned r = (g_out - dist) & (RING - 1);
        int n = len;
        if (n > (int)(RING - r))
            n = RING - r;
        SEEK(g_xfd, r);
        read(g_xfd, g_far, n);
        if (n < len) {
            SEEK(g_xfd, 0);
            read(g_xfd, g_far + n, len - n);
        }
        g_cfar = 0;
    }
}

struct Huff {
    short count[16];
    unsigned fast[256];                 // the next 8 bits: the symbol + 1 | its length << 12, 0 longer
    short sym[288];                     // (the distances' table has 32 of them: a Dist)
};
struct Dist {
    short count[16];
    unsigned fast[256];
    short sym[32];
};
Huff g_lh;
Dist g_dhd;
#define g_dh ((Huff *)&g_dhd)

void build(Huff *h, const char *len, int n)
{
    short offs[16];
    for (int i = 0; i < 16; i++)
        h->count[i] = 0;
    for (int i = 0; i < n; i++)
        h->count[len[i] & 15]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++)
        offs[i + 1] = offs[i] + h->count[i];
    for (int i = 0; i < n; i++)
        if (len[i])
            h->sym[offs[len[i] & 15]++] = i;
    for (int i = 0; i < 256; i++)
        h->fast[i] = 0;        // the codes of up to 8 bits, looked up at once
    int code = 0, index = 0;
    for (int l = 1; l <= 8; l++) {
        int cnt = h->count[l];
        for (int i = 0; i < cnt; i++) {
            int c = code + i, r = 0;    // (the code's bits come first bit first)
            for (int b = 0; b < l; b++)
                r |= ((c >> b) & 1) << (l - 1 - b);
            unsigned e = (h->sym[index + i] + 1) | l << 12;
            for (int k = r; k < 256; k += 1 << l)
                h->fast[k] = e;
        }
        index += cnt;
        code = (code + cnt) << 1;
    }
}

int decode(Huff *h)
{
    while (g_bc <= 8 && (g_ip < g_in || g_left)) {
        g_bb |= zbyte() << g_bc;
        g_bc += 8;
    }
    if (g_bc >= 8) {
        unsigned e = h->fast[g_bb & 255];
        if (e) {
            int l = e >> 12;
            g_bb >>= l;
            g_bc -= l;
            return (e & 0x1FF) - 1;
        }
    }
    int code = 0, first = 0, index = 0;
    short *cnt = h->count + 1;
    for (int len = 1; len < 16; len++) {
        if (!g_bc) {
            g_bb = zbyte();
            g_bc = 8;
        }
        code |= g_bb & 1;
        g_bb >>= 1;
        g_bc--;
        int count = *cnt++;
        if (code - count < first)
            return h->sym[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    fail("the file is damaged (a code)", 0);
    return 0;
}

const short c_lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                            35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const char c_lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                          3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
const unsigned c_dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                               257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                               8193, 12289, 16385, 24577 };
const char c_dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                          7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
const char c_order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

char g_len[320];

void fixed()
{
    int i = 0;
    for (; i < 144; i++)
        g_len[i] = 8;
    for (; i < 256; i++)
        g_len[i] = 9;
    for (; i < 280; i++)
        g_len[i] = 7;
    for (; i < 288; i++)
        g_len[i] = 8;
    build(&g_lh, g_len, 288);
    for (i = 0; i < 30; i++)
        g_len[i] = 5;
    build(g_dh, g_len, 30);
}

void dynamic()
{
    int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
    if (nlen > 286 || ndist > 30)
        fail("the file is damaged (a table)", 0);
    for (int i = 0; i < 19; i++)
        g_len[(int)c_order[i]] = i < ncode ? bits(3) : 0;
    build(&g_lh, g_len, 19);
    int i = 0;
    while (i < nlen + ndist) {
        int s = decode(&g_lh);
        if (s < 16)
            g_len[i++] = s;
        else {
            int v = 0, n;
            if (s == 16) {
                if (!i)
                    fail("the file is damaged (a repeat)", 0);
                v = g_len[i - 1];
                n = 3 + bits(2);
            } else if (s == 17)
                n = 3 + bits(3);
            else
                n = 11 + bits(7);
            if (i + n > nlen + ndist)
                fail("the file is damaged (a repeat)", 0);
            while (n--)
                g_len[i++] = v;
        }
    }
    build(&g_lh, g_len, nlen);
    build(g_dh, g_len + nlen, ndist);
}

int g_block = -1;                       // the block: -1 none yet, 0 stored, 1 codes; g_stored: its bytes left
int g_last;
ZPOS g_stored;

int ibyte()                             // the next byte inflated, -1 at the end
{
    for (;;) {
        if (g_clen) {
            g_clen--;
            if (g_cfar >= 0)
                return outb(g_far[g_cfar++]);
            return outb(g_win[(g_out - g_cdist) & (WIN - 1)]);
        }
        if (g_block == 1) {
            int s = decode(&g_lh);
            if (s < 256)
                return outb(s);
            if (s > 256) {
                s -= 257;
                if (s >= 29)
                    fail("the file is damaged (a length)", 0);
                int len = c_lbase[s] + bits(c_lext[s]);
                int d = decode(g_dh);
                if (d >= 30)
                    fail("the file is damaged (a distance)", 0);
                copy(c_dbase[d] + bitsw(c_dext[d]), len);
                continue;
            }
            g_block = -1;
        } else if (g_block == 0) {
            if (g_stored) {
                g_stored--;
                return outb(g_bc ? bits(8) : zbyte());
            }
            g_block = -1;
        }
        if (g_last)                     // the next block
            return -1;
        g_last = bits(1);
        int type = bits(2);
        if (type == 0) {                // to a whole byte (bytes read ahead stay)
            g_bb >>= g_bc & 7;
            g_bc -= g_bc & 7;
            g_stored = bits(8);
            g_stored |= bits(8) << 8;
            bits(8);
            bits(8);
            g_block = 0;
        } else if (type == 1) {
            fixed();
            g_block = 1;
        } else if (type == 2) {
            dynamic();
            g_block = 1;
        } else
            fail("the file is damaged (a block)", 0);
    }
}
#endif

// ---------------------------------------------------------------- the zip's directory
struct Entry {
    ZPOS at, csize, size;
    int method;
#ifdef ZIP_LARGE
    unsigned long crc;
#endif
};
const char *g_file;
void found(const char *name, Entry *e);

int pre(const char *s, const char *p)
{
    while (*p)
        if (*s++ != *p++)
            return 0;
    return 1;
}

void directory()                        // each part: found(its name, where it is)
{
    char b[300];
    struct stat st;
    if (stat(g_file, &st))
        fail("cannot read the file", 0);
    ZPOS size = st.st_size;
#ifdef ZIP_LARGE
    size += (long)st.st_sizehi << 16;
#endif
    ZPOS from = size > 280 ? size - 280 : 0;
    SEEK(g_zfd, from);
    int n = read(g_zfd, b, 280);
    int i = n - 22;
    while (i >= 0 && !(b[i] == 'P' && b[i + 1] == 'K' && b[i + 2] == 5 && b[i + 3] == 6))
        i--;
    if (i < 0)
        fail(g_notzip, "no zip directory");
    int count = get2(b + i + 10);
#ifdef ZIP_LARGE
    ZPOS at = *(long *)(b + i + 16);
#else
    if (get2(b + i + 18) || get2(b + i + 14))
        fail("too large", 0);
    unsigned at = get2(b + i + 16);
#endif
    while (count--) {
        SEEK(g_zfd, at);
        if (read(g_zfd, b, 46) != 46 || b[0] != 'P' || b[1] != 'K' || b[2] != 1 || b[3] != 2)
            fail("the zip directory is damaged", 0);
        Entry e;
        e.method = get2(b + 10);
#ifdef ZIP_LARGE
        e.crc = *(unsigned long *)(b + 16);
        e.csize = *(long *)(b + 20);
        e.size = *(long *)(b + 24);
        e.at = *(long *)(b + 42);
#else
        e.csize = get2(b + 20);
        e.size = get2(b + 24);
        if (get2(b + 22))
            fail("too large", 0);
        e.at = get2(b + 42);
#endif
        int nl = get2(b + 28);
        at += 46 + nl + get2(b + 30) + get2(b + 32);
        char name[64];
        int k = nl >= 0 && nl < 63 ? nl : 63;   // (a damaged zip may say anything)
        read(g_zfd, name, k);
        name[k] = 0;
        found(name, &e);
    }
}

int g_stream;                           // 1: the XML comes from the entry (ibyte), 0: from g_rfd

void open_entry(Entry *e)               // the entry is read from now on, inflated
{
    char h[30];
    SEEK(g_zfd, e->at);
    if (read(g_zfd, h, 30) != 30 || h[0] != 'P' || h[1] != 'K' || h[2] != 3 || h[3] != 4)
        fail("the zip is damaged", 0);
    SEEK(g_zfd, e->at + 30 + get2(h + 26) + get2(h + 28));
    g_left = e->csize;
    if (e->method && e->method != 8)
        fail("a part is compressed in a way not known here", 0);
#ifdef ZIP_ASM
    z_open(e->size, e->method);
#else
    g_ip = g_in = 0;
    g_bb = 0;
    g_bc = 0;
    g_out = g_done = 0;
    g_big = 0;
    g_clen = 0;
    g_last = 0;
    g_block = -1;
    if (e->method == 0) {
        g_block = 0;
        g_last = 1;
        g_stored = e->csize;
    }
#endif
    g_stream = 1;
}
