/* LinCPC SDK - chacha.h: ChaCha20 (RFC 8439, with the 64-bit nonce and counter of the original,
   as OpenSSH's chacha20-poly1305@openssh.com uses it) and Poly1305, for an sshd.

       chacha_block(out, key, nonce, counter);      // 64 bytes of key stream
       poly1305(tag, msg, n, key);                  // a 16 byte tag with a 32 byte one-time key */
#ifndef CHACHA_H
#define CHACHA_H

unsigned long rol32(unsigned long x, int n)
{
    return (x << n) | (x >> (32 - n));
}

unsigned long chacha_le32(unsigned char *p)
{
    return p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

void chacha_qr(unsigned long *x, int a, int b, int c, int d)
{
    x[a] += x[b]; x[d] = rol32(x[d] ^ x[a], 16);
    x[c] += x[d]; x[b] = rol32(x[b] ^ x[c], 12);
    x[a] += x[b]; x[d] = rol32(x[d] ^ x[a], 8);
    x[c] += x[d]; x[b] = rol32(x[b] ^ x[c], 7);
}

/* 64 bytes of key stream: key 32 bytes, nonce 8, block counter (low 32 bits; the high are 0) */
void chacha_block(unsigned char *out, unsigned char *key, unsigned char *nonce, unsigned long counter)
{
    unsigned long s[16], x[16];
    int i;
    s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
    for (i = 0; i < 8; i++)
        s[4 + i] = chacha_le32(key + 4 * i);
    s[12] = counter;
    s[13] = 0;
    s[14] = chacha_le32(nonce);
    s[15] = chacha_le32(nonce + 4);
    for (i = 0; i < 16; i++)
        x[i] = s[i];
    for (i = 0; i < 10; i++) {
        chacha_qr(x, 0, 4, 8, 12); chacha_qr(x, 1, 5, 9, 13);
        chacha_qr(x, 2, 6, 10, 14); chacha_qr(x, 3, 7, 11, 15);
        chacha_qr(x, 0, 5, 10, 15); chacha_qr(x, 1, 6, 11, 12);
        chacha_qr(x, 2, 7, 8, 13); chacha_qr(x, 3, 4, 9, 14);
    }
    for (i = 0; i < 16; i++) {
        x[i] += s[i];
        out[4 * i] = x[i];
        out[4 * i + 1] = x[i] >> 8;
        out[4 * i + 2] = x[i] >> 16;
        out[4 * i + 3] = x[i] >> 24;
    }
}

/* Poly1305 in 17 limbs of 8 bits, as TweetNaCl has it: h = (h + block) * r mod 2^130 - 5 */
void poly1305_add(unsigned long *h, unsigned long *c)
{
    unsigned long u = 0;
    int j;
    for (j = 0; j < 17; j++) {
        u = u + h[j] + c[j];
        h[j] = u & 255;
        u = u >> 8;
    }
}

void poly1305(unsigned char *out, unsigned char *m, unsigned n, unsigned char *k)
{
    unsigned long x[17], r[17], h[17], c[17], g[17], u, s;
    int i, j;
    for (j = 0; j < 17; j++)
        r[j] = h[j] = 0;
    for (j = 0; j < 16; j++)
        r[j] = k[j];
    r[3] &= 15; r[4] &= 252; r[7] &= 15; r[8] &= 252; r[11] &= 15; r[12] &= 252; r[15] &= 15;
    while (n > 0) {
        for (j = 0; j < 17; j++)
            c[j] = 0;
        for (j = 0; j < 16 && j < n; j++)
            c[j] = m[j];
        c[j] = 1;
        m += j;
        n -= j;
        poly1305_add(h, c);
        for (i = 0; i < 17; i++) {
            x[i] = 0;
            for (j = 0; j < 17; j++)
                x[i] += h[j] * (j <= i ? r[i - j] : 320 * r[i + 17 - j]);
        }
        for (i = 0; i < 17; i++)
            h[i] = x[i];
        u = 0;
        for (j = 0; j < 16; j++) {
            u += h[j];
            h[j] = u & 255;
            u >>= 8;
        }
        u += h[16];
        h[16] = u & 3;
        u = 5 * (u >> 2);
        for (j = 0; j < 16; j++) {
            u += h[j];
            h[j] = u & 255;
            u >>= 8;
        }
        u += h[16];
        h[16] = u;
    }
    for (j = 0; j < 17; j++)
        g[j] = h[j];
    for (j = 0; j < 17; j++)
        c[j] = 0;
    c[0] = 5;
    c[16] = 252;
    poly1305_add(h, c);                 /* h - p: negative (bit 7 of the top) if h < p */
    s = -(h[16] >> 7);
    for (j = 0; j < 17; j++)
        h[j] ^= s & (g[j] ^ h[j]);
    for (j = 0; j < 16; j++)
        c[j] = k[j + 16];
    c[16] = 0;
    poly1305_add(h, c);
    for (j = 0; j < 16; j++)
        out[j] = h[j];
}

#endif
