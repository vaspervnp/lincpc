/* LinCPC SDK - ed25519.h: Ed25519 signatures (RFC 8032), the host key of an sshd (plan item 23,
   ssh.md section 7, step 2). Needs x25519.h (the field) and sha512.h.

       unsigned char a[32], prefix[32], pub[32], sig[64];
       ed25519_key(a, prefix, pub, seed);          // from the 32 byte secret: the key, its public half
       ed25519_sign(sig, msg, n, a, prefix, pub);  // RFC 8032: what any Ed25519 signs

   An sshd cannot spend a scalar multiplication while a client waits, so it prepares the nonce
   while it is idle, from 64 random bytes, and only adds at the login:

       ed25519_nonce(r, R, random64);              // r mod L, R = [r]B: about three minutes
       ed25519_finish(sig, R, r, msg, n, a, pub);  // then: two SHA-512s and a product mod L

   A signature with a random r is as good as RFC 8032's (r = SHA-512(prefix, msg)) when r is
   secret and used once; a verifier cannot tell them apart. The scalar multiplication is not of
   constant time (it adds only for the bits that are 1): it runs before anyone can watch it, for
   a nonce, and once, for the public key.

   Points are in extended coordinates (X, Y, Z, T with x = X/Z, y = Y/Z, xy = T/Z), the formulas
   of Hisil, Wong, Carter and Dawson (2008) for a = -1: an addition is 9 products, a doubling 4
   products and 4 squares. Scalars mod L = 2^252 + 27742317777372353535851937790883648493 are
   bytes, reduced by the products of fe_mulw (sc_reduce; TweetNaCl's way with 32-bit longs took
   5 s a signature on a CPC). */
#ifndef ED25519_H
#define ED25519_H
#include "x25519.h"
#include "sha512.h"

struct ge {
    fe x;
    fe y;
    fe z;
    fe t;
};

fe ed_d2 = {0xF159, 0x26B2, 0x9B94, 0xEBD6, 0xB156, 0x8283, 0x149A, 0x00E0,     /* 2d */
            0xD130, 0xEEF3, 0x80F2, 0x198E, 0xFCE7, 0x56DF, 0xD9DC, 0x2406};
fe ed_bx = {0xD51A, 0x8F25, 0x2D60, 0xC956, 0xA7B2, 0x9525, 0xC760, 0x692C,     /* the base point */
            0xDC5C, 0xFDD6, 0xE231, 0xC0A4, 0x53FE, 0xCD6E, 0x36D3, 0x2169};
fe ed_by = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,     /* 4/5 */
            0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};

/* r = p + q (r may be p or q) */
void ge_add(struct ge *r, struct ge *p, struct ge *q)
{
    fe a, b, c, d, t, e, f, g, h;
    fe_sub(a, p->y, p->x);
    fe_sub(t, q->y, q->x);
    fe_mul(a, a, t);
    fe_add(b, p->y, p->x);
    fe_add(t, q->y, q->x);
    fe_mul(b, b, t);
    fe_mul(c, p->t, q->t);
    fe_mul(c, c, ed_d2);
    fe_mul(d, p->z, q->z);
    fe_add(d, d, d);
    fe_sub(e, b, a);
    fe_sub(f, d, c);
    fe_add(g, d, c);
    fe_add(h, b, a);
    fe_mul(r->x, e, f);
    fe_mul(r->y, g, h);
    fe_mul(r->t, e, h);
    fe_mul(r->z, f, g);
}

/* r = 2p: with A = X^2, B = Y^2, C = 2Z^2 the formulas' E, F, G, H are -e, -f, -g and -h here,
   which leaves the products as they are */
void ge_dbl(struct ge *r, struct ge *p)
{
    fe a, b, c, e, f, g, h;
    fe_sqr(a, p->x);
    fe_sqr(b, p->y);
    fe_sqr(c, p->z);
    fe_add(c, c, c);
    fe_add(h, a, b);
    fe_add(e, p->x, p->y);
    fe_sqr(e, e);
    fe_sub(e, h, e);
    fe_sub(g, a, b);
    fe_add(f, c, g);
    fe_mul(r->x, e, f);
    fe_mul(r->y, g, h);
    fe_mul(r->t, e, h);
    fe_mul(r->z, f, g);
}

/* r = s B, s 32 bytes little endian */
void ge_base_mul(struct ge *r, unsigned char *s)
{
    struct ge b;
    int i, on = 0;
    fe_init();
    fe_copy(b.x, ed_bx);
    fe_copy(b.y, ed_by);
    fe_set(b.z, 1);
    fe_mul(b.t, ed_bx, ed_by);
    fe_set(r->x, 0);
    fe_set(r->y, 1);
    fe_set(r->z, 1);
    fe_set(r->t, 0);
    for (i = 255; i >= 0; i--) {
        if (on)
            ge_dbl(r, r);
        if ((s[i >> 3] >> (i & 7)) & 1) {
            ge_add(r, r, &b);
            on = 1;
        }
    }
}

/* the point as 32 bytes: y, with the lowest bit of x on top */
void ge_pack(unsigned char *out, struct ge *p)
{
    fe zi, x, y;
    unsigned char xb[32];
    fe_inv(zi, p->z);
    fe_mul(x, p->x, zi);
    fe_mul(y, p->y, zi);
    fe_pack(out, y);
    fe_pack(xb, x);
    out[31] = out[31] ^ ((xb[0] & 1) << 7);
}

/* numbers mod L in bytes, little endian. 2^256 = 16 (L - c) = -16c (mod L), and 16c has 129 bits:
   a number of 512 bits is folded onto its low 256 bits twice, then once more at 2^252 with c,
   by products of fe_mulw; a multiple of L added first keeps every step above 0 */
unsigned char ed_c16[32] = {0xd0, 0x3e, 0x5d, 0xcf, 0xa5, 0x31, 0x26, 0x81, 0x65, 0xcd, 0x79, 0x2f, 0xea, 0x9d,
                            0xef, 0x4d, 0x01};                              /* 16c */
unsigned char ed_c[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9,
                          0xde, 0x14};                                      /* c = L - 2^252 */
unsigned char ed_k1[49] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xa0, 0x7d, 0xba, 0x9e, 0x4b, 0x63,
                           0x4c, 0x02, 0xcb, 0x9a, 0xf3, 0x5e, 0xd4, 0x3b, 0xdf, 0x9b, 0x02, 0, 0, 0, 0, 0, 0,
                           0, 0, 0, 0, 0, 0, 0, 0, 0, 0x02};                /* 2^133 L */
unsigned char ed_k2[33] = {0, 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde,
                           0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};   /* 2^8 L */
unsigned char ed_lb[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9,
                           0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};          /* L */
unsigned char ed_zero[32];

/* r = x + k - p over n bytes (x has nx of them; r may be x): 1, or 0 when it is below 0 */
int sc_addsub(unsigned char *r, unsigned char *x, int nx, unsigned char *k, unsigned char *p, int n)
{
    unsigned t, cy = 1;                 /* (the carry plus 1: -1, 0 or 1 is 0, 1 or 2) */
    int i;
    for (i = 0; i < n; i++) {
        t = (i < nx ? x[i] : 0) + k[i] + 255 + cy - p[i];
        r[i] = (unsigned char)t;
        cy = t >> 8;
    }
    return cy;
}

void sc_reduce(unsigned char *r, unsigned char *x)     /* r = x mod L, x 64 bytes */
{
    unsigned char p[64], y[49], b[32];
    int i;
    fe_mulw(p, ed_c16, x + 32);
    sc_addsub(y, x, 32, ed_k1, p, 49);  /* y = x mod 2^256 + 2^133 L - 16c (x >> 256): below 2^387 */
    for (i = 0; i < 32; i++)
        b[i] = i < 17 ? y[32 + i] : 0;
    fe_mulw(p, ed_c16, b);
    sc_addsub(y, y, 32, ed_k2, p, 33);  /* the same with 2^8 L: below 2^262 */
    b[0] = (y[31] >> 4) | (y[32] << 4);
    b[1] = y[32] >> 4;
    b[2] = 0;
    for (i = 3; i < 32; i++)
        b[i] = 0;
    y[31] = y[31] & 15;
    fe_mulw(p, b, ed_c);                /* (the short one first) */
    sc_addsub(y, y, 32, ed_lb, p, 32);  /* y mod 2^252 + L - c (y >> 252): below 2L */
    if (!sc_addsub(r, y, 32, ed_zero, ed_lb, 32))
        for (i = 0; i < 32; i++)        /* (below L already) */
            r[i] = y[i];
}

void ed_hash(unsigned char *out, unsigned char *a, unsigned char *b, unsigned char *m, unsigned n)
{                                       /* out = SHA-512(a, b, m): a and b 32 bytes each, or 0 */
    struct sha512 s;
    sha512_init(&s);
    if (a)
        sha512_add(&s, a, 32);
    if (b)
        sha512_add(&s, b, 32);
    sha512_add(&s, m, n);
    sha512_done(&s, out);
}

/* the key from the 32 byte secret seed: the scalar a, the prefix for RFC 8032's nonces, the
   public key A = aB */
void ed25519_key(unsigned char *a, unsigned char *prefix, unsigned char *pub, unsigned char *seed)
{
    unsigned char h[64];
    struct ge p;
    int i;
    ed_hash(h, 0, 0, seed, 32);
    h[0] = h[0] & 248;
    h[31] = (h[31] & 127) | 64;
    for (i = 0; i < 32; i++) {
        a[i] = h[i];
        prefix[i] = h[32 + i];
    }
    ge_base_mul(&p, a);
    ge_pack(pub, &p);
}

/* a nonce: r = rnd mod L (rnd 64 bytes), R = rB packed */
void ed25519_nonce(unsigned char *r, unsigned char *R, unsigned char *rnd)
{
    struct ge p;
    sc_reduce(r, rnd);
    ge_base_mul(&p, r);
    ge_pack(R, &p);
}

/* the signature R, S of m with the prepared nonce: S = r + SHA-512(R, A, m) a mod L */
void ed25519_finish(unsigned char *sig, unsigned char *R, unsigned char *r, unsigned char *m, unsigned n,
                    unsigned char *a, unsigned char *pub)
{
    unsigned char h[64], k[32], x[64];
    unsigned c = 0;
    int i;
    ed_hash(h, R, pub, m, n);
    sc_reduce(k, h);
    fe_mulw(x, k, a);
    for (i = 0; i < 64; i++) {          /* + r: below 2^512 */
        c = c + x[i] + (i < 32 ? r[i] : 0);
        x[i] = (unsigned char)c;
        c = c >> 8;
    }
    for (i = 0; i < 32; i++)
        sig[i] = R[i];
    sc_reduce(sig + 32, x);
}

/* RFC 8032's signature: the nonce from the prefix and the message */
void ed25519_sign(unsigned char *sig, unsigned char *m, unsigned n, unsigned char *a, unsigned char *prefix,
                  unsigned char *pub)
{
    unsigned char h[64], r[32], R[32];
    ed_hash(h, prefix, 0, m, n);
    ed25519_nonce(r, R, h);
    ed25519_finish(sig, R, r, m, n, a, pub);
}
#endif
