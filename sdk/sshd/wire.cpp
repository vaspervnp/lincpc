// wire.cpp - the encodings of RFC 4251: numbers of 32 bits big endian, strings with their
// length in front, name-lists; a payload is built in g_out and read from g_in.
#include "sshd.h"

unsigned char *g_out;
int g_on;
unsigned char *g_in;
int g_inn, g_at, g_bad;

void put32(unsigned char *p, long v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

long get32(unsigned char *p)
{
    return ((long)p[0] << 24) | ((long)p[1] << 16) | ((long)p[2] << 8) | p[3];
}

void out_begin(int msg)
{
    g_on = 0;
    out_byte(msg);
}

void out_byte(int b)
{
    if (g_on < TXMAX - 40)
        g_out[g_on++] = b;
}

void out_u32(long v)
{
    if (g_on < TXMAX - 44) {
        put32(g_out + g_on, v);
        g_on += 4;
    }
}

void out_bytes(const unsigned char *p, int n)
{
    if (n > 0 && g_on + n < TXMAX - 40) {
        memcpy(g_out + g_on, p, n);
        g_on += n;
    }
}

void out_str(const unsigned char *p, int n)
{
    out_u32(n);
    out_bytes(p, n);
}

void out_cstr(const char *s)
{
    out_str((const unsigned char *)s, strlen(s));
}

int in_byte()
{
    if (g_at >= g_inn) {
        g_bad = 1;
        return 0;
    }
    return g_in[g_at++];
}

long in_u32()
{
    long v;
    if (g_at + 4 > g_inn) {
        g_bad = 1;
        g_at = g_inn;
        return 0;
    }
    v = get32(g_in + g_at);
    g_at += 4;
    return v;
}

unsigned char *in_str(int *n)
{
    long len = in_u32();
    unsigned char *p;
    if (g_bad || len < 0 || len > g_inn - g_at) {
        g_bad = 1;
        g_at = g_inn;
        *n = 0;
        return 0;
    }
    p = g_in + g_at;
    *n = (int)len;
    g_at += (int)len;
    return p;
}

int in_is(const char *s)
{
    int n;
    unsigned char *p = in_str(&n);
    return p && n == (int)strlen(s) && memcmp(p, s, n) == 0;
}

int list_has(unsigned char *list, int n, const char *name)
{
    int k = strlen(name), i = 0, j;
    while (i < n) {
        j = i;
        while (j < n && list[j] != ',')
            j++;
        if (j - i == k && memcmp(list + i, name, k) == 0)
            return 1;
        i = j + 1;
    }
    return 0;
}

// base64 without line breaks, for a key's fingerprint (to: 4/3 n + 1)
void b64(char *to, unsigned char *p, int n)
{
    const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    long v;
    int i, k = 0;
    for (i = 0; i < n; i += 3) {
        v = (long)p[i] << 16;
        if (i + 1 < n)
            v = v | ((long)p[i + 1] << 8);
        if (i + 2 < n)
            v = v | p[i + 2];
        to[k++] = a[(int)(v >> 18) & 63];
        to[k++] = a[(int)(v >> 12) & 63];
        if (i + 1 < n)
            to[k++] = a[(int)(v >> 6) & 63];
        if (i + 2 < n)
            to[k++] = a[(int)v & 63];
    }
    to[k] = 0;                          // (OpenSSH's fingerprints leave out the = at the end)
}
