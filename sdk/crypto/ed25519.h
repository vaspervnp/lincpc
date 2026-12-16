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
   products and 4 squares. Scalars mod L = 2^252 + 27742317777372353535851937790883648493 as in
   TweetNaCl, byte by byte in 32-bit longs. */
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
long ed_L[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};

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

/* r = x mod L, x 64 limbs (TweetNaCl's modL, with the carries spread first so that every limb is a
   byte and nothing passes 32 bits) */
void sc_modl(unsigned char *r, long *x)
{
    long carry;
    int i, j;
    for (i = 0; i < 63; i++) {
        x[i + 1] = x[i + 1] + (x[i] >> 8);
        x[i] = x[i] & 255;
    }
    for (i = 63; i >= 32; i--) {
        carry = 0;
        for (j = i - 32; j < i - 12; j++) {
            x[j] = x[j] + carry - 16 * x[i] * ed_L[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] = x[j] - carry * 256;
        }
        x[j] = x[j] + carry;
        x[i] = 0;
    }
    carry = 0;
    for (j = 0; j < 32; j++) {
        x[j] = x[j] + carry - (x[31] >> 4) * ed_L[j];
        carry = x[j] >> 8;
        x[j] = x[j] & 255;
    }
    for (j = 0; j < 32; j++)
        x[j] = x[j] - carry * ed_L[j];
    for (i = 0; i < 32; i++) {
        x[i + 1] = x[i + 1] + (x[i] >> 8);
        r[i] = x[i] & 255;
    }
}

void sc_reduce(unsigned char *r, unsigned char *h)     /* r = h mod L, h 64 bytes */
{
    long x[64];
    int i;
    for (i = 0; i < 64; i++)
        x[i] = h[i];
    sc_modl(r, x);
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
    unsigned char h[64], k[32];
    long x[64];
    int i, j;
    ed_hash(h, R, pub, m, n);
    sc_reduce(k, h);
    for (i = 0; i < 64; i++)
        x[i] = i < 32 ? r[i] : 0;
    for (i = 0; i < 32; i++)
        for (j = 0; j < 32; j++)
            x[i + j] = x[i + j] + (long)k[i] * a[j];
    for (i = 0; i < 32; i++)
        sig[i] = R[i];
    sc_modl(sig + 32, x);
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
