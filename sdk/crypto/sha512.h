/* LinCPC SDK - sha512.h: SHA-512 (FIPS 180-4), for Ed25519 (RFC 8032): an sshd's host key signs with it.

       struct sha512 s;
       sha512_init(&s);
       sha512_add(&s, data, n);         // as often as there is more
       sha512_done(&s, digest);         // 64 bytes

   A 64-bit word is two unsigned longs, the low one first: in memory, a little-endian 64-bit number.
   With SHA_ASM defined, a block is the C library's _sha512_blka (libc.asm), many times faster than
   the C++ below, which has to make 64-bit arithmetic out of 32-bit halves; like the game routines
   it is not in the library of cc. */
#ifndef SHA512_H
#define SHA512_H

struct sha512 {
    unsigned long h[16];                /* 8 words of 64 bits: low half, high half */
    unsigned char buf[128];
    unsigned n;                         /* bytes in buf */
    unsigned long len;                  /* bytes so far (a message below 512M) */
};

void sha512_init(struct sha512 *s)
{
    s->h[0] = 0xf3bcc908; s->h[1] = 0x6a09e667;
    s->h[2] = 0x84caa73b; s->h[3] = 0xbb67ae85;
    s->h[4] = 0xfe94f82b; s->h[5] = 0x3c6ef372;
    s->h[6] = 0x5f1d36f1; s->h[7] = 0xa54ff53a;
    s->h[8] = 0xade682d1; s->h[9] = 0x510e527f;
    s->h[10] = 0x2b3e6c1f; s->h[11] = 0x9b05688c;
    s->h[12] = 0xfb41bd6b; s->h[13] = 0x1f83d9ab;
    s->h[14] = 0x137e2179; s->h[15] = 0x5be0cd19;
    s->n = 0;
    s->len = 0;
}

#ifdef SHA_ASM
void sha512_blka(unsigned long *h, unsigned char *p, unsigned char *work);
unsigned char sha512_work[1344];        /* W[80] and the working variables */

void sha512_block(struct sha512 *s, unsigned char *p)
{
    sha512_blka(s->h, p, sha512_work);
}
#else
unsigned long sha512_k[160] = {
    0xd728ae22, 0x428a2f98, 0x23ef65cd, 0x71374491, 0xec4d3b2f, 0xb5c0fbcf,
    0x8189dbbc, 0xe9b5dba5, 0xf348b538, 0x3956c25b, 0xb605d019, 0x59f111f1,
    0xaf194f9b, 0x923f82a4, 0xda6d8118, 0xab1c5ed5, 0xa3030242, 0xd807aa98,
    0x45706fbe, 0x12835b01, 0x4ee4b28c, 0x243185be, 0xd5ffb4e2, 0x550c7dc3,
    0xf27b896f, 0x72be5d74, 0x3b1696b1, 0x80deb1fe, 0x25c71235, 0x9bdc06a7,
    0xcf692694, 0xc19bf174, 0x9ef14ad2, 0xe49b69c1, 0x384f25e3, 0xefbe4786,
    0x8b8cd5b5, 0x0fc19dc6, 0x77ac9c65, 0x240ca1cc, 0x592b0275, 0x2de92c6f,
    0x6ea6e483, 0x4a7484aa, 0xbd41fbd4, 0x5cb0a9dc, 0x831153b5, 0x76f988da,
    0xee66dfab, 0x983e5152, 0x2db43210, 0xa831c66d, 0x98fb213f, 0xb00327c8,
    0xbeef0ee4, 0xbf597fc7, 0x3da88fc2, 0xc6e00bf3, 0x930aa725, 0xd5a79147,
    0xe003826f, 0x06ca6351, 0x0a0e6e70, 0x14292967, 0x46d22ffc, 0x27b70a85,
    0x5c26c926, 0x2e1b2138, 0x5ac42aed, 0x4d2c6dfc, 0x9d95b3df, 0x53380d13,
    0x8baf63de, 0x650a7354, 0x3c77b2a8, 0x766a0abb, 0x47edaee6, 0x81c2c92e,
    0x1482353b, 0x92722c85, 0x4cf10364, 0xa2bfe8a1, 0xbc423001, 0xa81a664b,
    0xd0f89791, 0xc24b8b70, 0x0654be30, 0xc76c51a3, 0xd6ef5218, 0xd192e819,
    0x5565a910, 0xd6990624, 0x5771202a, 0xf40e3585, 0x32bbd1b8, 0x106aa070,
    0xb8d2d0c8, 0x19a4c116, 0x5141ab53, 0x1e376c08, 0xdf8eeb99, 0x2748774c,
    0xe19b48a8, 0x34b0bcb5, 0xc5c95a63, 0x391c0cb3, 0xe3418acb, 0x4ed8aa4a,
    0x7763e373, 0x5b9cca4f, 0xd6b2b8a3, 0x682e6ff3, 0x5defb2fc, 0x748f82ee,
    0x43172f60, 0x78a5636f, 0xa1f0ab72, 0x84c87814, 0x1a6439ec, 0x8cc70208,
    0x23631e28, 0x90befffa, 0xde82bde9, 0xa4506ceb, 0xb2c67915, 0xbef9a3f7,
    0xe372532b, 0xc67178f2, 0xea26619c, 0xca273ece, 0x21c0c207, 0xd186b8c7,
    0xcde0eb1e, 0xeada7dd6, 0xee6ed178, 0xf57d4f7f, 0x72176fba, 0x06f067aa,
    0xa2c898a6, 0x0a637dc5, 0xbef90dae, 0x113f9804, 0x131c471b, 0x1b710b35,
    0x23047d84, 0x28db77f5, 0x40c72493, 0x32caab7b, 0x15c9bebc, 0x3c9ebe0a,
    0x9c100d4c, 0x431d67c4, 0xcb3e42b6, 0x4cc5d4be, 0xfc657e2a, 0x597f299c,
    0x3ad6faec, 0x5fcb6fab, 0x4a475817, 0x6c44198c};

/* r = x turned right by n bits (0 < n < 64); x and r: low half, high half */
void s512_ror(unsigned long *r, unsigned long *x, int n)
{
    unsigned long lo = x[0], hi = x[1], t;
    if (n >= 32) {
        t = lo; lo = hi; hi = t;
        n -= 32;
    }
    if (n) {
        r[0] = (lo >> n) | (hi << (32 - n));
        r[1] = (hi >> n) | (lo << (32 - n));
    } else {
        r[0] = lo;
        r[1] = hi;
    }
}

void s512_add(unsigned long *r, unsigned long *x)     /* r += x */
{
    unsigned long lo = r[0] + x[0];
    r[1] = r[1] + x[1] + (lo < r[0]);
    r[0] = lo;
}

/* r = ror(x, a) ^ ror(x, b) ^ (c > 0 ? ror(x, c) : x >> -c) */
void s512_sig(unsigned long *r, unsigned long *x, int a, int b, int c)
{
    unsigned long t[2];
    s512_ror(r, x, a);
    s512_ror(t, x, b);
    r[0] ^= t[0];
    r[1] ^= t[1];
    if (c > 0) {
        s512_ror(t, x, c);
    } else {
        c = -c;
        t[0] = (x[0] >> c) | (x[1] << (32 - c));
        t[1] = x[1] >> c;
    }
    r[0] ^= t[0];
    r[1] ^= t[1];
}

void sha512_block(struct sha512 *s, unsigned char *p)
{
    unsigned long w[160], v[16], t1[2], t2[2], t[2], *a, *b, *c, *d, *e, *f, *g, *h;
    int i, j;
    for (i = 0; i < 16; i++) {
        w[2 * i + 1] = ((unsigned long)p[8 * i] << 24) | ((unsigned long)p[8 * i + 1] << 16) |
                       ((unsigned long)p[8 * i + 2] << 8) | p[8 * i + 3];
        w[2 * i] = ((unsigned long)p[8 * i + 4] << 24) | ((unsigned long)p[8 * i + 5] << 16) |
                   ((unsigned long)p[8 * i + 6] << 8) | p[8 * i + 7];
    }
    for (i = 16; i < 80; i++) {
        s512_sig(w + 2 * i, w + 2 * (i - 2), 19, 61, -6);
        s512_add(w + 2 * i, w + 2 * (i - 7));
        s512_sig(t, w + 2 * (i - 15), 1, 8, -7);
        s512_add(w + 2 * i, t);
        s512_add(w + 2 * i, w + 2 * (i - 16));
    }
    for (i = 0; i < 16; i++)
        v[i] = s->h[i];
    for (i = 0; i < 80; i++) {          /* a = v[(16 - 2i) mod 16] ...: the words move, not the values */
        j = (16 - 2 * (i & 7)) & 15;
        a = v + j; b = v + ((j + 2) & 15); c = v + ((j + 4) & 15); d = v + ((j + 6) & 15);
        e = v + ((j + 8) & 15); f = v + ((j + 10) & 15); g = v + ((j + 12) & 15); h = v + ((j + 14) & 15);
        s512_sig(t1, e, 14, 18, 41);
        s512_add(t1, h);
        t[0] = (e[0] & f[0]) ^ (~e[0] & g[0]);
        t[1] = (e[1] & f[1]) ^ (~e[1] & g[1]);
        s512_add(t1, t);
        s512_add(t1, sha512_k + 2 * i);
        s512_add(t1, w + 2 * i);
        s512_sig(t2, a, 28, 34, 39);
        t[0] = (a[0] & b[0]) ^ (a[0] & c[0]) ^ (b[0] & c[0]);
        t[1] = (a[1] & b[1]) ^ (a[1] & c[1]) ^ (b[1] & c[1]);
        s512_add(t2, t);
        s512_add(d, t1);
        h[0] = t1[0];                   /* h becomes the new a: the old h is not needed any more */
        h[1] = t1[1];
        s512_add(h, t2);
    }
    for (i = 0; i < 8; i++)
        s512_add(s->h + 2 * i, v + ((16 - 2 * (80 & 7) + 2 * i) & 15));
}
#endif

void sha512_add(struct sha512 *s, unsigned char *p, unsigned n)
{
    s->len = s->len + n;
    while (n) {
        if (s->n == 0 && n >= 128) {    /* a whole block: from where it is */
            sha512_block(s, p);
            p += 128;
            n -= 128;
            continue;
        }
        s->buf[s->n++] = *p++;
        n--;
        if (s->n == 128) {
            sha512_block(s, s->buf);
            s->n = 0;
        }
    }
}

void sha512_done(struct sha512 *s, unsigned char *out)
{
    unsigned long bits = s->len << 3;
    int i;
    s->buf[s->n++] = 0x80;
    if (s->n > 112) {
        while (s->n < 128)
            s->buf[s->n++] = 0;
        sha512_block(s, s->buf);
        s->n = 0;
    }
    while (s->n < 124)
        s->buf[s->n++] = 0;
    for (i = 0; i < 4; i++)
        s->buf[124 + i] = bits >> (24 - 8 * i);
    sha512_block(s, s->buf);
    for (i = 0; i < 64; i++)            /* word i >> 3, big endian: its high half first */
        out[i] = s->h[2 * (i >> 3) + ((i & 4) ? 0 : 1)] >> (24 - 8 * (i & 3));
}

#endif
