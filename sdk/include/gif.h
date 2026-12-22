/* LinCPC SDK - gif.h: the loops of reading a GIF picture (plan item 169)

   LZW, and the pixels of a row into the four pens of Mode 1. In LinCPC they are assembly
   (sdk/lib/libx.asm: a statement of C is 0.15 ms on a Z80, and a picture has tens of thousands
   of pixels); on the PC they are the C below, and tests/gif.py wants the same bytes from both.
   sdk/desk/gifpic.cpp is the program around them. */
#ifndef GIF_H
#define GIF_H

#ifdef __LINCPC__
extern int lzw_used, lzw_made;

/* bits: how many bits a pixel's code has (2-8: the byte before a picture's data). tables: 16384
   bytes for the 4096 codes (the code each continues, its last pixel, and the pixels of a code
   that wait to be written) */
void lzw_start(int bits, char *tables);

/* decodes on: nin bytes of the picture's data at in, pixels to out, until the data is used up,
   the room is, or the picture ends -> 0 (lzw_used bytes of in were taken, lzw_made pixels
   written: come again with more of either), 1 the end code came, -1 this is not LZW's */
int lzw_run(const char *in, int nin, char *out, int nout);

/* a row of pixels into n cells of s pixels each: to each cell's sum the shares of its pixels are
   added. lum: 512 bytes that begin a page (an address whose low byte is 0): the low bytes of the
   256 colours' shares, then the high ones; a share is the colour's luminance x 256 / the pixels
   a cell takes in all, so that the high byte of a cell's sum is its luminance */
void gif_acc(const char *px, int n, unsigned short *sums, const char *lum, int s);

/* n cells of line y into bytes of Mode 1, four pixels each (the last filled up with pen 0), and
   their sums cleared. A cell's luminance becomes one of four levels by a threshold that goes
   round a square of 4 x 4 pixels (16 shades show). pat: for each level its pen's bits as the last
   pixel of a byte has them: 0x00, 0x10, 0x01, 0x11 for pens 0 to 3 */
void gif_pack(unsigned short *sums, int n, char *out, int y, const char *pat);

/* For the sixteen pens of Mode 0 (plan item 175). n cells of line y, each with the sums of its
   red, green and blue (gif_acc with a table of each), become the CPC's colours, 0-26: 9 x green
   + 3 x red + blue, each 0, 1 or 2 through the same thresholds (250 and more is 2). The sums
   are cleared; gif_cnt[colour] counts the cells of each colour, for choosing the pens. */
extern unsigned short gif_cnt[27];
void gif_c27(unsigned short *r, unsigned short *g, unsigned short *b, int n, char *out, int y);

/* n pixels, a code each, into bytes of Mode 0, two pixels a byte: left[code] is the code's pen as
   the left pixel of a byte has it (pen bits 0, 2, 1, 3 in bits 7, 5, 3, 1). An odd last pixel has
   pen 0 beside it. */
void gif_m0(const char *codes, int n, char *out, const char *left);

/* For the two pens of Mode 2 (plan item 171). n cells of line y into bytes of Mode 2: two pixels
   a cell, four cells a byte (the last filled up with pen 0), the sums cleared. Each of a cell's
   two pixels has its own threshold of the square of 4 x 4 pixels: under it ink (pen 1, a bit
   set). inv: 255 turns the pens round (pen 0 is the darker of the desktop's two). */
void gif_mono(unsigned short *sums, int n, char *out, int y, int inv);

#else
/* ---- the same in C (the PC) ---- */
static int lzw_used, lzw_made;
static unsigned char *lz_t;
static int lz_c0, lz_cs, lz_clear, lz_avail, lz_old, lz_new, lz_mask, lz_fc;
static int lz_sp, lz_nv, lz_off;
static unsigned char lz_f[3];

static void lz_reset(void)
{
    lz_cs = lz_c0;
    lz_mask = (1 << lz_cs) - 1;
    lz_avail = lz_clear + 2;
    lz_old = -1;
}

static void lzw_start(int bits, char *tables)
{
    lz_t = (unsigned char *)tables;
    lz_c0 = bits + 1;
    lz_clear = 1 << bits;
    lz_sp = 16384;
    lz_nv = lz_off = 0;
    lz_reset();
}

static int lzw_run(const char *in, int nin, char *out, int nout)
{
    int n0 = nin, o0 = nout, r = 0;
    for (;;) {
        if (lz_sp < 16384) {                    /* the pixels that wait */
            if (!nout)
                break;
            int k = 16384 - lz_sp < nout ? 16384 - lz_sp : nout;
            memcpy(out, lz_t + lz_sp, k);
            lz_sp += k;
            out += k;
            nout -= k;
            continue;
        }
        int need = (lz_off + lz_cs + 7) >> 3;
        while (lz_nv < need && nin) {
            lz_f[lz_nv++] = *in++;
            nin--;
        }
        if (lz_nv < need)
            break;
        int code = ((lz_f[0] | lz_f[1] << 8 | (long)lz_f[2] << 16) >> lz_off) & lz_mask;
        lz_off += lz_cs;
        while (lz_off >= 8) {
            lz_f[0] = lz_f[1];
            lz_f[1] = lz_f[2];
            lz_nv--;
            lz_off -= 8;
        }
        if (code == lz_clear) {
            lz_reset();
            continue;
        }
        if (code == lz_clear + 1) {
            r = 1;
            break;
        }
        if (lz_old < 0) {
            if (code >= lz_clear) {
                r = -1;
                break;
            }
            lz_old = lz_fc = code;
            lz_t[--lz_sp] = code;
            continue;
        }
        lz_new = code;
        if (code > lz_avail) {
            r = -1;
            break;
        }
        if (code == lz_avail) {
            lz_t[--lz_sp] = lz_fc;
            code = lz_old;
        }
        while (code >= lz_clear) {
            lz_t[--lz_sp] = lz_t[8192 + code];
            code = lz_t[2 * code] | lz_t[2 * code + 1] << 8;
        }
        lz_fc = code;
        lz_t[--lz_sp] = code;
        if (lz_avail < 4096) {
            lz_t[8192 + lz_avail] = lz_fc;
            lz_t[2 * lz_avail] = lz_old;
            lz_t[2 * lz_avail + 1] = lz_old >> 8;
            lz_avail++;
            if (lz_avail > lz_mask && lz_cs < 12) {
                lz_cs++;
                lz_mask = lz_mask * 2 + 1;
            }
        }
        lz_old = lz_new;
    }
    lzw_used = n0 - nin;
    lzw_made = o0 - nout;
    return r;
}

static void gif_acc(const char *px, int n, unsigned short *sums, const char *lum, int s)
{
    const unsigned char *p = (const unsigned char *)px, *l = (const unsigned char *)lum;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < s; j++, p++)
            sums[i] += l[*p] | l[256 + *p] << 8;
}

static void gif_pack(unsigned short *sums, int n, char *out, int y, const char *pat)
{
    static const unsigned char bay[16] = {8, 136, 40, 168, 200, 72, 232, 104, 56, 184, 24, 152, 248, 120, 216, 88};
    int byte = 0, k = 0;
    for (int i = 0; i < n; i++) {
        int l = sums[i] >> 8;
        sums[i] = 0;
        if (l >= 250)
            l = 255;
        byte = (byte << 1 | pat[(3 * l + bay[(y & 3) * 4 + (i & 3)]) >> 8]) & 255;
        if (++k == 4 || i == n - 1) {
            *out++ = byte << (4 - k);
            byte = k = 0;
        }
    }
}

static unsigned short gif_cnt[27];

static void gif_c27(unsigned short *r, unsigned short *g, unsigned short *b, int n, char *out, int y)
{
    static const unsigned char bay[16] = {8, 136, 40, 168, 200, 72, 232, 104, 56, 184, 24, 152, 248, 120, 216, 88};
    unsigned short *ch[3] = {g, r, b};
    for (int i = 0; i < n; i++) {
        int t = bay[(y & 3) * 4 + (i & 3)], c = 0;
        for (int k = 0; k < 3; k++) {
            int v = ch[k][i] >> 8;
            ch[k][i] = 0;
            c = c * 3 + (v >= 250 ? 2 : ((2 * v) >> 8) + ((((2 * v) & 255) + t) >> 8));
        }
        out[i] = c;
        gif_cnt[c]++;
    }
}

static void gif_mono(unsigned short *sums, int n, char *out, int y, int inv)
{
    static const unsigned char bay[16] = {8, 136, 40, 168, 200, 72, 232, 104, 56, 184, 24, 152, 248, 120, 216, 88};
    int byte = 0, k = 0;
    for (int i = 0; i < n; i++) {
        int l = sums[i] >> 8;
        sums[i] = 0;
        if (l >= 250)
            l = 255;
        const unsigned char *t = bay + (y & 3) * 4 + (i & 1) * 2;
        byte = (byte << 2 | (l + t[0] < 256) << 1 | (l + t[1] < 256)) & 255;
        if (++k == 4 || i == n - 1) {
            *out++ = ((byte ^ inv) << (2 * (4 - k))) & 255;
            byte = k = 0;
        }
    }
}

static void gif_m0(const char *codes, int n, char *out, const char *left)
{
    for (int i = 0; i < n; i += 2)
        *out++ = (left[codes[i] & 255] & 255) | (i + 1 < n ? (left[codes[i + 1] & 255] & 255) >> 1 : 0);
}
#endif
#endif
