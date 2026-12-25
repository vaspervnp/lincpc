// png.cpp - for the PC: what sdk/lib/libx.asm has for shot.cpp in assembler, byte for byte the same in what it writes
// (tests/mcp.py compares the two). There is what the state holds.

static int z_rev(int c)                 // the bits of a byte the other way round: deflate's codes begin at the top
{
    int r = 0, i;
    for (i = 0; i < 8; i++)
        r = r << 1 | c >> i & 1;
    return r;
}

static int pen(int mode, int b, int n)  // the pen of dot n of a byte
{
    b <<= n;
    if (mode)
        return b >> 7 & 1 | b >> 2 & 2;
    return b >> 7 & 1 | b >> 2 & 2 | b >> 3 & 4 | b << 2 & 8;
}

static int z_wide(int c, int k)         // byte k of the picture's for the screen's byte c
{
    if (s_z[Z_W] == 1)
        return c;
    if (s_z[Z_W] == 2)
        return pen(1, c, 2 * k) * 0x50 | pen(1, c, 2 * k + 1) * 5;
    return pen(0, c, k >> 1) * 0x11;
}

void png_put(char *z, int bits, int n)
{
    int v = z[2] | bits << z[3];
    n += z[3];
    while (n >= 8) {
        *z_at() = v;
        z_to(z_at() + 1);
        v >>= 8;
        n -= 8;
    }
    z[2] = v;
    z[3] = n;
}

static void z_lit(char *z, int c)
{
    if (c < 144)
        png_put(z, z_rev(0x30 + c), 8);
    else
        png_put(z, z_rev(c) << 1 | 1, 9);       // (0x190 + c - 144: nine bits, the top one 1, the rest c itself)
}

static void z_copy(char *z, int n, int code, int more, int bits)        // n bytes (3 up) from so far back
{
    int k, l, e;
    while (n) {
        k = n > 256 ? n < 259 ? 253 : 256 : n;  // (never one or two left over)
        n -= k;
        l = k - 3;
        for (e = 0; l >> e > 7; e++)
            ;
        k = e * 4 + (l >> e) + 1;       // (the code's number, 257 up, less 256)
        if (k < 24)
            png_put(z, z_rev(k) >> 1, 7);
        else
            png_put(z, z_rev(0xC0 + k - 24), 8);
        if (e)
            png_put(z, l & (1 << e) - 1, e);
        png_put(z, code, 5);
        if (bits)
            png_put(z, more, bits);
    }
}

void png_flush(char *z)
{
    if (z_get(Z_OWED))
        z_copy(z, z_get(Z_OWED), z[Z_FAR], z[Z_FAR + 1], z[Z_FAR + 2]);
    z_set(Z_OWED, 0);
}

int png_line(char *z)
{
    char *cur = g_body + z_get(Z_CUR), *old = g_body + z_get(Z_OLD);
    int i = 0, k, c, j, w = z[Z_W], differs = 0;
    while (i < 80) {
        c = cur[i];
        if (old[i] == c) {
            for (k = i + 1; k < 80 && cur[k] == old[k]; k++)
                ;
            if (z_get(Z_OWED) || k == 80 || k - i >= z[Z_MIN]) {
                z_set(Z_OWED, z_get(Z_OWED) + (k - i) * w);
                i = k;
                continue;
            }
        }
        differs = 1;
        png_flush(z);
        for (j = 0; j < w; j++)
            z_lit(z, z_wide(c, j));
        for (k = i + 1; k < 80 && cur[k] == c; k++)
            ;
        k -= ++i;
        if (k >= z[Z_MIN + 1]) {
            z_copy(z, k * w, z[Z_NEAR], 0, 0);
            i += k;
        }
    }
    return differs;
}

static u32 z_s1, z_s2;                  // (the state's places for them are the assembler's)
void png_sums(char *z)
{
    char *cur = g_body + z_get(Z_CUR);
    z_s1 = z_s2 = 0;
    for (int i = 0; i < 80 * z[Z_W]; i++) {
        z_s1 += z_wide(cur[i / z[Z_W]], i % z[Z_W]);
        z_s2 += z_s1;
    }
}

void png_adler(char *z)
{
    u32 a = z_get(Z_A), b = z_get(Z_B);
    for (int i = 0; i < 2; i++) {
        b = (b + a * (80 * z[Z_W] + 1) + z_s2) % 65521;
        a = (a + z_s1) % 65521;
    }
    z_set(Z_A, a);
    z_set(Z_B, b);
}

void crc32(const char *p, int n, char *crc)
{
    u32 v = crc[0] | crc[1] << 8 | crc[2] << 16 | (u32)crc[3] << 24;
    while (n--) {
        v ^= *p++;
        for (int k = 0; k < 8; k++)
            v = v & 1 ? v >> 1 ^ 0xEDB88320 : v >> 1;
    }
    for (int i = 0; i < 4; i++, v >>= 8)
        crc[i] = v;
}

void base64(const char *p, int threes, char *to)
{
    const char *abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (; threes--; p += 3) {
        *to++ = abc[p[0] >> 2];
        *to++ = abc[(p[0] & 3) << 4 | p[1] >> 4];
        *to++ = abc[(p[1] & 15) << 2 | p[2] >> 6];
        *to++ = abc[p[2] & 63];
    }
}
