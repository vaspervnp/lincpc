/* LinCPC SDK - sha256.h: SHA-256 (FIPS 180-4), for an sshd: the exchange's hash, HMAC-SHA-256.

       struct sha256 s;
       sha256_init(&s);
       sha256_add(&s, data, n);         // as often as there is more
       sha256_done(&s, digest);         // 32 bytes

   With SHA_ASM defined, a block is the C library's _sha256_blka (libc.asm), about 13 times faster
   than the C++ below; like the game routines it is not in the library of cc. */
#ifndef SHA256_H
#define SHA256_H

struct sha256 {
    unsigned long h[8];
    unsigned char buf[64];
    unsigned n;                         /* bytes in buf */
    unsigned long len;                  /* bytes so far (a message below 512M) */
};

void sha256_init(struct sha256 *s)
{
    s->h[0] = 0x6a09e667; s->h[1] = 0xbb67ae85; s->h[2] = 0x3c6ef372; s->h[3] = 0xa54ff53a;
    s->h[4] = 0x510e527f; s->h[5] = 0x9b05688c; s->h[6] = 0x1f83d9ab; s->h[7] = 0x5be0cd19;
    s->n = 0;
    s->len = 0;
}

#ifdef SHA_ASM
void sha256_blka(unsigned long *h, unsigned char *p, unsigned char *work);
unsigned char sha256_work[544];         /* W[64] and the working variables */

void sha256_block(struct sha256 *s, unsigned char *p)
{
    sha256_blka(s->h, p, sha256_work);
}
#else
unsigned long sha256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

unsigned long ror32(unsigned long x, int n)
{
    return (x >> n) | (x << (32 - n));
}

void sha256_block(struct sha256 *s, unsigned char *p)
{
    unsigned long w[64], a, b, c, d, e, f, g, h, t1, t2;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((unsigned long)p[4 * i] << 24) | ((unsigned long)p[4 * i + 1] << 16) |
               ((unsigned long)p[4 * i + 2] << 8) | p[4 * i + 3];
    for (i = 16; i < 64; i++)
        w[i] = (ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10)) + w[i - 7] +
               (ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 16];
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3];
    e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (i = 0; i < 64; i++) {
        t1 = h + (ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25)) + ((e & f) ^ (~e & g)) + sha256_k[i] + w[i];
        t2 = (ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d;
    s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
#endif

void sha256_add(struct sha256 *s, unsigned char *p, unsigned n)
{
    s->len = s->len + n;
    while (n) {
        if (s->n == 0 && n >= 64) {     /* a whole block: from where it is */
            sha256_block(s, p);
            p += 64;
            n -= 64;
            continue;
        }
        s->buf[s->n++] = *p++;
        n--;
        if (s->n == 64) {
            sha256_block(s, s->buf);
            s->n = 0;
        }
    }
}

void sha256_done(struct sha256 *s, unsigned char *out)
{
    unsigned long bits = s->len << 3;
    int i;
    s->buf[s->n++] = 0x80;
    if (s->n > 56) {
        while (s->n < 64)
            s->buf[s->n++] = 0;
        sha256_block(s, s->buf);
        s->n = 0;
    }
    while (s->n < 60)
        s->buf[s->n++] = 0;
    for (i = 0; i < 4; i++)
        s->buf[60 + i] = bits >> (24 - 8 * i);
    sha256_block(s, s->buf);
    for (i = 0; i < 32; i++)
        out[i] = s->h[i >> 2] >> (24 - 8 * (i & 3));
}

#endif
