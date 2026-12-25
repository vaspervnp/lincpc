/* LinCPC SDK - x25519.h: Curve25519 Diffie-Hellman (RFC 7748), for an sshd (plan item 23, ssh.md).

       unsigned char shared[32];
       x25519(shared, my_secret, their_public);    // both 32 bytes, little endian
       x25519(my_public, my_secret, x25519_base);  // a public key

   A number of the field (mod p = 2^255 - 19) is 16 limbs of 16 bits, little endian: the size a
   Z80 adds and multiplies in. Numbers are kept below 2^256, not fully reduced, until fe_pack.
   fe_mul and fe_sqr are where the time goes: a scalar multiplication is 255 steps of 5
   multiplications, 4 squarings and a product by a24, then an inversion (254 squarings and 11
   multiplications): 1287 fe_mul, 1274 fe_sqr and 255 short fe_mul in all. */
#ifndef X25519_H
#define X25519_H

#ifdef __LINCPC__
typedef unsigned limb;                  /* 16 bits: lcc's int */
#else
typedef unsigned short limb;            /* the same on a PC (g++ -m32: long has 32 bits, as on the CPC) */
#endif
typedef limb fe[16];

unsigned char x25519_base[32] = {9};

void fe_copy(limb *r, limb *a)
{
    int i;
    for (i = 0; i < 16; i++)
        r[i] = a[i];
}

void fe_set(limb *r, limb v)
{
    int i;
    r[0] = v;
    for (i = 1; i < 16; i++)
        r[i] = 0;
}

#ifdef FE_MUL_ASM
void fe_adda(limb *r, limb *a, limb *b);   /* in the library (libc.asm): _fe_adda, _fe_suba */
void fe_suba(limb *r, limb *a, limb *b);
#define fe_add fe_adda
#define fe_sub fe_suba
#else
/* r = a + b: a carry out of the top is 2^256 = 38 (mod p) */
void fe_add(limb *r, limb *a, limb *b)
{
    int i;
    unsigned long c = 0;
    for (i = 0; i < 16; i++) {
        c = c + a[i] + b[i];
        r[i] = (limb)c;
        c = c >> 16;
    }
    while (c) {
        c = c * 38;
        for (i = 0; i < 16 && c; i++) {
            c = c + r[i];
            r[i] = (limb)c;
            c = c >> 16;
        }
    }
}

/* r = a - b: a borrow out of the top takes 2^256, so 38 more comes off */
void fe_sub(limb *r, limb *a, limb *b)
{
    int i;
    long c = 0;
    for (i = 0; i < 16; i++) {
        c = c + a[i] - b[i];
        r[i] = (limb)c;
        c = c >> 16;                    /* 0 or -1 */
    }
    while (c) {
        c = -38L;
        for (i = 0; i < 16 && c; i++) {
            c = c + r[i];
            r[i] = (limb)c;
            c = c >> 16;
        }
    }
}
#endif

#ifdef FE_MUL_ASM
/* fe_mul and fe_sqr in the library (libc.asm: _fe_mula, _fe_sqra; plan item 211): the multiples
   v * b for v = 1 to 15 are made first, then the product is the sum of them, one for each nibble
   of a, at its byte: 14 additions of 33 bytes and two for each byte of a. They need 5 pages on a
   page boundary (fe_qtab, as fe_init finds them; fe_qpage says where): 15 multiples in 4 pages,
   and a page for the sum and a copy of a. fe_mul skips the top bytes of a that are 0: put the
   short number first (a24 * e: 6 additions instead of 64). A square is a product of a and a.
   fe_mulx(r, a) is r = a * b with the b of the product before (of a square: its a), whose
   multiples are still there: a product without the 14 additions. */
void fe_mula(limb *r, limb *a, limb *b);
void fe_sqra(limb *r, limb *a);
void fe_mulxa(limb *r, limb *a);
void fe_mulwa(unsigned char *r, unsigned char *a, unsigned char *b);
#define fe_mul fe_mula
#define fe_sqr fe_sqra
#define fe_mulx fe_mulxa
#define fe_mulw fe_mulwa
unsigned char fe_qtab[255 + 1280];
unsigned char fe_qpage;

void fe_init()
{
    if (!fe_qpage)
        fe_qpage = (((unsigned)fe_qtab + 255) & 0xFF00) >> 8;
}
#else
void fe_init()
{
}

fe fe_last;                             /* the b of the last product, for fe_mulx */

/* r = a * b: 256 products of 16 bits into 32 limbs, then the top half times 38 onto the bottom */
void fe_mul(limb *r, limb *a, limb *b)
{
    limb t[32];
    int i, j;
    unsigned long c;
    limb ai;
    if (b != fe_last)
        fe_copy(fe_last, b);
    for (i = 0; i < 32; i++)
        t[i] = 0;
    for (i = 0; i < 16; i++) {
        c = 0;
        ai = a[i];
        for (j = 0; j < 16; j++) {
            c = c + (unsigned long)ai * b[j] + t[i + j];
            t[i + j] = (limb)c;
            c = c >> 16;
        }
        t[i + 16] = (limb)c;
    }
    c = 0;
    for (i = 0; i < 16; i++) {
        c = c + t[i] + (unsigned long)t[i + 16] * 38;
        r[i] = (limb)c;
        c = c >> 16;
    }
    while (c) {
        c = c * 38;
        for (i = 0; i < 16 && c; i++) {
            c = c + r[i];
            r[i] = (limb)c;
            c = c >> 16;
        }
    }
}

void fe_sqr(limb *r, limb *a)
{
    fe_mul(r, a, a);
}

void fe_mulx(limb *r, limb *a)          /* r = a * the b of the product before */
{
    fe_mul(r, a, fe_last);
}

/* r = a * b, numbers of 32 bytes, all 64 bytes of the product (Ed25519's numbers mod L); r apart
   from a and b. In the library it is the same work as fe_mul, with a short a as quick */
void fe_mulw(unsigned char *r, unsigned char *a, unsigned char *b)
{
    unsigned long c = 0;
    int i, k;
    for (k = 0; k < 64; k++) {
        for (i = 0; i < 32; i++)
            if (k - i >= 0 && k - i < 32)
                c = c + (unsigned long)a[i] * b[k - i];
        r[k] = (unsigned char)c;
        c = c >> 8;
    }
}
#endif

/* a fully reduced, as 32 bytes */
void fe_pack(unsigned char *out, limb *a)
{
    fe t, m;
    int i, k;
    long c;
    fe_copy(t, a);
    for (k = 0; k < 2; k++) {           /* below 2^256 < 3p: p comes off at most twice */
        c = 0;
        for (i = 0; i < 16; i++) {      /* m = t - p */
            c = c + t[i] - (i == 0 ? 0xFFED : i == 15 ? 0x7FFF : 0xFFFF);
            m[i] = (limb)c;
            c = c >> 16;
        }
        if (c == 0)                     /* no borrow: t >= p */
            fe_copy(t, m);
    }
    for (i = 0; i < 16; i++) {
        out[2 * i] = t[i];
        out[2 * i + 1] = t[i] >> 8;
    }
}

void fe_unpack(limb *r, unsigned char *in)
{
    int i;
    for (i = 0; i < 16; i++)
        r[i] = in[2 * i] | (in[2 * i + 1] << 8);
    r[15] = r[15] & 0x7FFF;
}

void fe_sqn(limb *r, limb *a, int n)    /* r = a^(2^n) */
{
    fe_copy(r, a);
    while (n--)
        fe_sqr(r, r);
}

/* r = 1 / a = a^(p-2): the usual chain of 254 squarings and 11 multiplications */
void fe_inv(limb *r, limb *a)
{
    fe z2, z9, z11, z5, z10, z20, z50, z100, t;
    fe_sqr(z2, a);
    fe_sqn(t, z2, 2);
    fe_mul(z9, t, a);
    fe_mul(z11, z9, z2);
    fe_sqr(t, z11);
    fe_mul(z5, t, z9);                  /* 2^5 - 1 */
    fe_sqn(t, z5, 5);
    fe_mul(z10, t, z5);                 /* 2^10 - 1 */
    fe_sqn(t, z10, 10);
    fe_mul(z20, t, z10);
    fe_sqn(t, z20, 20);
    fe_mul(t, t, z20);                  /* 2^40 - 1 */
    fe_sqn(t, t, 10);
    fe_mul(z50, t, z10);
    fe_sqn(t, z50, 50);
    fe_mul(z100, t, z50);
    fe_sqn(t, z100, 100);
    fe_mul(t, t, z100);                 /* 2^200 - 1 */
    fe_sqn(t, t, 50);
    fe_mul(t, t, z50);                  /* 2^250 - 1 */
    fe_sqn(t, t, 5);
    fe_mul(r, t, z11);                  /* 2^255 - 21 */
}

/* swap a and b when bit is 1, the same work either way */
void fe_cswap(limb *a, limb *b, int bit)
{
    limb m = -bit, t;
    int i;
    for (i = 0; i < 16; i++) {
        t = m & (a[i] ^ b[i]);
        a[i] = a[i] ^ t;
        b[i] = b[i] ^ t;
    }
}

fe x25519_a24 = {0xDB41, 1};            /* 121665 */

/* out = scalar * point: the Montgomery ladder of RFC 7748 */
void x25519(unsigned char *out, unsigned char *scalar, unsigned char *point)
{
    unsigned char k[32];
    fe x1, x2, z2, x3, z3, a, aa, b, bb, e, c, d, da, cb;
    int i, bit, swap = 0;
    fe_init();
    for (i = 0; i < 32; i++)
        k[i] = scalar[i];
    k[0] = k[0] & 248;
    k[31] = (k[31] & 127) | 64;
    fe_unpack(x1, point);
    fe_set(x2, 1);
    fe_set(z2, 0);
    fe_copy(x3, x1);
    fe_set(z3, 1);
    for (i = 254; i >= 0; i--) {
        bit = (k[i >> 3] >> (i & 7)) & 1;
        swap = swap ^ bit;
        fe_cswap(x2, x3, swap);
        fe_cswap(z2, z3, swap);
        swap = bit;
        fe_add(a, x2, z2);
        fe_sub(b, x2, z2);
        fe_add(c, x3, z3);
        fe_sub(d, x3, z3);
        fe_sqr(aa, a);
        fe_mulx(da, d);                 /* d * a: the multiples of a are there */
        fe_sqr(bb, b);
        fe_mulx(cb, c);                 /* c * b */
        fe_sub(e, aa, bb);
        fe_add(x3, da, cb);
        fe_sqr(x3, x3);
        fe_sub(z3, da, cb);
        fe_sqr(z3, z3);
        fe_mul(z3, z3, x1);
        fe_mul(x2, aa, bb);
        fe_mul(z2, x25519_a24, e);      /* (a24 first: it is short) */
        fe_add(z2, aa, z2);
        fe_mulx(z2, z2);                /* z2 * e */
    }
    fe_cswap(x2, x3, swap);
    fe_cswap(z2, z3, swap);
    fe_inv(z2, z2);
    fe_mul(x2, x2, z2);
    fe_pack(out, x2);
}

#endif
