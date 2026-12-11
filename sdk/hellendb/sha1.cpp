// sha1.cpp - SHA-1 of a short message: what a MariaDB password check is made of
#include "hdb.h"

static u32 rol(u32 x, int n)
{
    return (x << n) | (x >> (32 - n));
}

void sha1(const char *data, int len, char *out)        // len is 55 at most: one block
{
    u32 w[16];
    u32 h[5];
    u32 a, b, c, d, e, f, k, t;
    char blk[64];
    int i;
    memset(blk, 0, 64);
    memcpy(blk, data, len);
    blk[len] = 0x80;
    blk[62] = (len * 8) >> 8;
    blk[63] = (len * 8) & 255;
    for (i = 0; i < 16; i++)
        w[i] = ((u32)blk[4 * i] << 24) | ((u32)blk[4 * i + 1] << 16) | ((u32)blk[4 * i + 2] << 8) | (u32)blk[4 * i + 3];
    h[0] = 0x67452301;
    h[1] = 0xEFCDAB89;
    h[2] = 0x98BADCFE;
    h[3] = 0x10325476;
    h[4] = 0xC3D2E1F0;
    a = h[0];
    b = h[1];
    c = h[2];
    d = h[3];
    e = h[4];
    for (i = 0; i < 80; i++) {
        if (i >= 16) {
            t = w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15];
            w[i & 15] = rol(t, 1);
        }
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDC;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6;
        }
        t = rol(a, 5) + f + e + k + w[i & 15];
        e = d;
        d = c;
        c = rol(b, 30);
        b = a;
        a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    for (i = 0; i < 5; i++) {
        out[4 * i] = (int)((h[i] >> 24) & 255);
        out[4 * i + 1] = (int)((h[i] >> 16) & 255);
        out[4 * i + 2] = (int)((h[i] >> 8) & 255);
        out[4 * i + 3] = (int)(h[i] & 255);
    }
}
