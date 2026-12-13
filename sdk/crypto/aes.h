/* LinCPC SDK - aes.h: AES-128 (FIPS 197) and GHASH, the parts of AES-GCM (aes128-gcm@openssh.com),
   for an sshd whose client does not offer ChaCha20 (Bitvise's default since 9.43; ssh.md).

       aes128_key(rk, key);             // 176 bytes of round keys from a 16 byte key
       aes128_block(rk, in, out);       // one block of 16 bytes
       ghash_mul(x, h);                 // x = x * h in GF(2^128), as GCM defines it

   Everything is bytes: what a Z80 is quick at, unlike ChaCha20's and Poly1305's 32-bit words. */
#ifndef AES_H
#define AES_H

unsigned char aes_sbox[256];

unsigned char aes_xt(unsigned char x)  /* x * 2 in GF(2^8) */
{
    return (x << 1) ^ (x & 128 ? 0x1B : 0);
}

void aes_init()                         /* the S-box, from the inverses and the affine map */
{
    unsigned char p = 1, q = 1, x;
    if (aes_sbox[0])
        return;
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

#endif
