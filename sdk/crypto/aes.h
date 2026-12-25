/* LinCPC SDK - aes.h: AES-128 (FIPS 197) and GHASH, the parts of AES-GCM (aes128-gcm@openssh.com),
   for an sshd whose client does not offer ChaCha20 (Bitvise's default since 9.43; ssh.md).

       aes128_key(rk, key);             // 176 bytes of round keys from a 16 byte key
       aes128_block(rk, in, out);       // one block of 16 bytes
       ghash_mul(x, h);                 // x = x * h in GF(2^128), as GCM defines it
       ghash_table(tab, h);             // or: 304 bytes for h, once a key,
       ghash_mul4(x, tab);              // and x = x * h by them, 4 bits at a time (Shoup)
       ghash_table8(tab8, h);           // or 4640 bytes at the start of a page,
       ghash_mul8(x, tab8);             // 8 bits at a time: twice as fast again
       aes128_ctr(rk, cb, p, n);        // p ^= the key stream from the counter block cb (GCM)
       ghash8_blocks(x, c, n, tab8);    // x = (x ^ a block of c) * h, block after block

   Everything is bytes: what a Z80 is quick at, unlike ChaCha20's and Poly1305's 32-bit words.
   With AES_ASM defined, a block is the C library's _aes128_blka and ghash_mul4 its _ghash_mula
   (libc.asm); the S-box then sits at the start of a page, the table of x * 2 in the next one. */
#ifndef AES_H
#define AES_H

#ifdef AES_ASM
unsigned char aes_tabs[255 + 512];
unsigned char *aes_sbox;
void aes128_blka(unsigned char *rk, unsigned char *in, unsigned char *out, unsigned char *tab);
void ghash_mula(unsigned char *x, unsigned char *tab);
void ghash_mul8a(unsigned char *x, unsigned char *tab);
void aes128_ctra(unsigned char *rk, unsigned char *cb, unsigned char *p, int n, unsigned char *tab);
void ghash8_blocksa(unsigned char *x, unsigned char *c, int n, unsigned char *tab);
#else
unsigned char aes_sbox[256];
#endif

unsigned char aes_xt(unsigned char x)  /* x * 2 in GF(2^8) */
{
    return (x << 1) ^ (x & 128 ? 0x1B : 0);
}

void aes_init()                         /* the S-box, from the inverses and the affine map */
{
    unsigned char p = 1, q = 1, x;
#ifdef AES_ASM
    int i;
    if (aes_sbox)
        return;
    aes_sbox = (unsigned char *)(((unsigned)aes_tabs + 255) & ~255);
    for (i = 0; i < 256; i++)
        aes_sbox[256 + i] = (i << 1) ^ (i & 128 ? 0x1B : 0);
#else
    if (aes_sbox[0])
        return;
#endif
    do {
        p = p ^ (p << 1) ^ (p & 128 ? 0x1B : 0);        /* p * 3 */
        q ^= q << 1; q ^= q << 2; q ^= q << 4;          /* q / 3 */
        if (q & 128)
            q ^= 0x09;
        x = q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4);
        aes_sbox[p] = x ^ 0x63;
    } while (p != 1);
    aes_sbox[0] = 0x63;
}

void aes128_key(unsigned char *rk, unsigned char *key)
{
    unsigned char rc = 1, t0, t1, t2, t3;
    int i;
    aes_init();
    for (i = 0; i < 16; i++)
        rk[i] = key[i];
    for (i = 16; i < 176; i += 4) {
        t0 = rk[i - 4]; t1 = rk[i - 3]; t2 = rk[i - 2]; t3 = rk[i - 1];
        if (i % 16 == 0) {
            unsigned char u = t0;
            t0 = aes_sbox[t1] ^ rc; t1 = aes_sbox[t2]; t2 = aes_sbox[t3]; t3 = aes_sbox[u];
            rc = aes_xt(rc);
        }
        rk[i] = rk[i - 16] ^ t0; rk[i + 1] = rk[i - 15] ^ t1;
        rk[i + 2] = rk[i - 14] ^ t2; rk[i + 3] = rk[i - 13] ^ t3;
    }
}

void aes128_block(unsigned char *rk, unsigned char *in, unsigned char *out)
{
#ifdef AES_ASM
    aes128_blka(rk, in, out, aes_sbox);
}
#else
    unsigned char s[16], t[16], a, b, c, d, e;
    int r, i;
    for (i = 0; i < 16; i++)
        s[i] = in[i] ^ rk[i];
    for (r = 1; r <= 10; r++) {
        for (i = 0; i < 16; i++)        /* SubBytes and ShiftRows */
            t[i] = aes_sbox[s[(i + 4 * (i & 3)) & 15]];
        if (r < 10)
            for (i = 0; i < 16; i += 4) {               /* MixColumns */
                a = t[i]; b = t[i + 1]; c = t[i + 2]; d = t[i + 3];
                e = a ^ b ^ c ^ d;
                t[i] = a ^ e ^ aes_xt(a ^ b);
                t[i + 1] = b ^ e ^ aes_xt(b ^ c);
                t[i + 2] = c ^ e ^ aes_xt(c ^ d);
                t[i + 3] = d ^ e ^ aes_xt(d ^ a);
            }
        for (i = 0; i < 16; i++)
            s[i] = t[i] ^ rk[16 * r + i];
    }
    for (i = 0; i < 16; i++)
        out[i] = s[i];
}
#endif

/* x = x * h in GCM's GF(2^128): bit 0 is the top bit of byte 0; a shift right, 0xE1 into the top */
void ghash_mul(unsigned char *x, unsigned char *h)
{
    unsigned char z[16], v[16], c;
    int i, j, k;
    for (i = 0; i < 16; i++) {
        z[i] = 0;
        v[i] = h[i];
    }
    for (i = 0; i < 16; i++)
        for (j = 7; j >= 0; j--) {
            if ((x[i] >> j) & 1)
                for (k = 0; k < 16; k++)
                    z[k] ^= v[k];
            c = v[15] & 1;
            for (k = 15; k > 0; k--)
                v[k] = (v[k] >> 1) | (v[k - 1] << 7);
            v[0] = v[0] >> 1;
            if (c)
                v[0] ^= 0xE1;
        }
    for (i = 0; i < 16; i++)
        x[i] = z[i];
}

/* the table for ghash_mul4: M[n] = n * h for the 16 nibbles n (M[8] is h; halving shifts right and
   folds 0xE1 in), the words that reduce the 4 bits a shift right drops, and room for the sum */
unsigned ghash_last4[16] = {0x0000, 0x1c20, 0x3840, 0x2460, 0x7080, 0x6ca0, 0x48c0, 0x54e0,
                            0xe100, 0xfd20, 0xd940, 0xc560, 0x9180, 0x8da0, 0xa9c0, 0xb5e0};

void ghash_half(unsigned char *r, unsigned char *v)   /* r = v / x: one shift right */
{
    unsigned char c = v[15] & 1;
    int k;
    for (k = 15; k > 0; k--)
        r[k] = (v[k] >> 1) | (v[k - 1] << 7);
    r[0] = v[0] >> 1;
    if (c)
        r[0] ^= 0xE1;
}

void ghash_table(unsigned char *tab, unsigned char *h)
{
    int i, j, k;
    for (k = 0; k < 16; k++) {
        tab[k] = 0;
        tab[128 + k] = h[k];
    }
    ghash_half(tab + 64, tab + 128);
    ghash_half(tab + 32, tab + 64);
    ghash_half(tab + 16, tab + 32);
    for (i = 2; i <= 8; i += i)
        for (j = 1; j < i; j++)
            for (k = 0; k < 16; k++)
                tab[16 * (i + j) + k] = tab[16 * i + k] ^ tab[16 * j + k];
    for (i = 0; i < 16; i++) {
        tab[256 + 2 * i] = ghash_last4[i] >> 8;
        tab[257 + 2 * i] = ghash_last4[i];
    }
}

/* x = x * h by the table of h: from the last byte to the first, low nibble and then high,
   Z = Z >> 4 (the 4 bits that drop reduced into Z's first two bytes), Z ^= M[nibble] */
void ghash_mul4(unsigned char *x, unsigned char *tab)
{
#ifdef AES_ASM
    ghash_mula(x, tab);
#else
    unsigned char *z = tab + 288, *m;
    int i, k, n, half, rem;
    for (k = 0; k < 16; k++)
        z[k] = 0;
    for (i = 15; i >= 0; i--)
        for (half = 0; half < 2; half++) {
            n = half ? x[i] >> 4 : x[i] & 15;
            rem = z[15] & 15;
            for (k = 15; k > 0; k--)
                z[k] = (z[k] >> 4) | (z[k - 1] << 4);
            z[0] = z[0] >> 4;
            z[0] ^= tab[256 + 2 * rem];
            z[1] ^= tab[257 + 2 * rem];
            m = tab + 16 * n;
            for (k = 0; k < 16; k++)
                z[k] ^= m[k];
        }
    for (k = 0; k < 16; k++)
        x[k] = z[k];
#endif
}

/* 8 bits at a time: tab at the start of a page, 4640 bytes: M[n] = n * h for the 256 bytes n
   (pages 0-15), the reduction of the byte a shift by 8 drops (its high bytes in page 16, low bytes
   in page 17: each bit k of it folds 0xE100 >> (7 - k) in), Z (32 bytes: in the library Z moves
   down a byte instead of its bytes moving up) */
void ghash_table8(unsigned char *tab, unsigned char *h)
{
    int i, j, k;
    unsigned v;
    for (k = 0; k < 16; k++) {
        tab[k] = 0;
        tab[2048 + k] = h[k];
    }
    for (i = 64; i; i = i >> 1)
        ghash_half(tab + 16 * i, tab + 32 * i);
    for (i = 2; i < 256; i += i)
        for (j = 1; j < i; j++)
            for (k = 0; k < 16; k++)
                tab[16 * (i + j) + k] = tab[16 * i + k] ^ tab[16 * j + k];
    for (i = 0; i < 256; i++) {
        v = 0;
        for (k = 0; k < 8; k++)
            if ((i >> k) & 1)
                v = v ^ (0xE100 >> (7 - k));
        tab[4096 + i] = v >> 8;
        tab[4352 + i] = v;
    }
}

void ghash_mul8(unsigned char *x, unsigned char *tab)
{
#ifdef AES_ASM
    ghash_mul8a(x, tab);
#else
    unsigned char *z = tab + 4608, *m;
    int i, k, rem;
    for (k = 0; k < 16; k++)
        z[k] = 0;
    for (i = 15; i >= 0; i--) {
        rem = z[15];
        for (k = 15; k > 0; k--)
            z[k] = z[k - 1];
        z[0] = tab[4096 + rem];
        z[1] ^= tab[4352 + rem];
        m = tab + 16 * x[i];
        for (k = 0; k < 16; k++)
            z[k] ^= m[k];
    }
    for (k = 0; k < 16; k++)
        x[k] = z[k];
#endif
}

/* p ^= E(K, cb), E(K, cb + 1) ...: n bytes in whole blocks; the last 4 bytes of cb count up, big
   endian, as GCM's counter does (and are left one past the last block) */
void aes128_ctr(unsigned char *rk, unsigned char *cb, unsigned char *p, int n)
{
#ifdef AES_ASM
    if (n > 0)
        aes128_ctra(rk, cb, p, n, aes_sbox);
#else
    unsigned char ks[16];
    int i, k;
    for (i = 0; i < n; i += 16) {
        aes128_block(rk, cb, ks);
        for (k = 0; k < 16; k++)
            p[i + k] = p[i + k] ^ ks[k];
        for (k = 15; k >= 12; k--)
            if (++cb[k])
                break;
    }
#endif
}

/* for each block of c (n bytes, whole blocks): x ^= it, x = x * H by the table of ghash_table8 */
void ghash8_blocks(unsigned char *x, unsigned char *c, int n, unsigned char *tab)
{
#ifdef AES_ASM
    if (n > 0)
        ghash8_blocksa(x, c, n, tab);
#else
    int i, k;
    for (i = 0; i < n; i += 16) {
        for (k = 0; k < 16; k++)
            x[k] = x[k] ^ c[i + k];
        ghash_mul8(x, tab);
    }
#endif
}

#endif
