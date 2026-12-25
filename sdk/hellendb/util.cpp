// util.cpp - errors, numbers, strings, bytes, and the memory of a statement
#include "hdb.h"

int g_errno;
char g_errmsg[240];
char g_arena[ARENA];
int g_atop;

int failn(int code, const char *text, const char *arg, int n)
{
    char *o = g_errmsg;
    char *end = g_errmsg + 230;
    if (g_errno)
        return -1;                      // the first mistake is the one to report
    g_errno = code;
    while (*text && o < end) {
        if (text[0] == '%' && text[1] == 's') {
            while (n > 0 && *arg && o < end) {
                *o++ = *arg++;
                n--;
            }
            text += 2;
        } else
            *o++ = *text++;
    }
    *o = 0;
    return -1;
}

int fail(int code, const char *text, const char *arg)
{
    return failn(code, text, arg, arg ? (int)strlen(arg) : 0);
}

const char *sqlstate(int code)          // the five characters that clients show beside the number
{
    switch (code) {
    case 1045: return "28000";
    case 1046: return "3D000";
    case 1048: case 1052: case 1062: return "23000";
    case 1049: case 1059: case 1064: case 1066: case 1068: case 1075: case 1103: case 1118: case 1235:
    case 1305: return "42000";
    case 1050: return "42S01";
    case 1090: return "42000";
    case 1051: case 1146: return "42S02";
    case 1054: return "42S22";
    case 1060: return "42S21";
    case 1061: case 1072: case 1091: return "42000";
    case 1136: return "21S01";
    case 1264: case 1690: return "22003";
    case 1366: return "22007";
    case 1406: return "22001";
    }
    return "HY000";
}

int fmt_num(i32 v, char *out)
{
    char d[12];
    int i = 0;
    int n = 0;
    u32 u = (u32)v;
    if (v < 0) {
        u = 0 - u;
        out[n++] = '-';
    }
    do {
        d[i++] = '0' + (int)(u % 10);
        u = u / 10;
    } while (u);
    while (i)
        out[n++] = d[--i];
    out[n] = 0;
    return n;
}

// The number a string begins with, as MariaDB reads one. 1: the string is a
// number and nothing else, 0: it is not, 2: it does not fit in 32 bits.
int str_num(const char *p, int n, i32 *out)
{
    u32 u = 0;
    int neg = 0;
    int digits = 0;
    int big = 0;
    while (n > 0 && *p == ' ') {
        p++;
        n--;
    }
    if (n > 0 && (*p == '-' || *p == '+')) {
        neg = *p == '-';
        p++;
        n--;
    }
    while (n > 0 && *p >= '0' && *p <= '9') {
        if (u > 214748364 || (u == 214748364 && *p > '7' + neg))
            big = 1;
        else
            u = u * 10 + (*p - '0');
        digits++;
        p++;
        n--;
    }
    while (n > 0 && *p == ' ') {
        p++;
        n--;
    }
    if (big)
        u = neg ? 0x80000000 : 0x7FFFFFFF;
    *out = neg ? (i32)(0 - u) : (i32)u;
    if (big)
        return 2;
    return digits && n == 0;
}

static int low(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

int ieq(const char *p, int n, const char *word)
{
    while (n > 0) {
        if (low(*p) != low(*word))
            return 0;
        p++;
        word++;
        n--;
    }
    return *word == 0;
}

int cmp_str(const char *a, int an, const char *b, int bn)
{
    int i, ca, cb;
    while (an > 0 && a[an - 1] == ' ')
        an--;
    while (bn > 0 && b[bn - 1] == ' ')
        bn--;
    for (i = 0; i < an || i < bn; i++) {
        ca = i < an ? low(a[i]) : 0;
        cb = i < bn ? low(b[i]) : 0;
        if (ca != cb)
            return ca < cb ? -1 : 1;
    }
    return 0;
}

// % any run, _ any one character. A % first takes nothing; when what follows
// it does not fit, it takes one character more and that is tried again: one
// place to go back to is enough, the last %.
int like(const char *s, int sn, const char *pat, int pn)
{
    const char *star = 0;               // the pattern behind the last %
    const char *back = 0;               // and where in the string it was put to
    int starn = 0;
    int backn = 0;
    while (sn > 0) {
        if (pn > 0 && *pat == '%') {
            pat++;
            pn--;
            star = pat;
            starn = pn;
            back = s;
            backn = sn;
            continue;
        }
        if (pn > 1 && *pat == '\\' && low(pat[1]) == low(*s)) {
            pat += 2;
            pn -= 2;
            s++;
            sn--;
            continue;
        }
        if (pn > 0 && (pn == 1 || *pat != '\\') && (*pat == '_' || low(*pat) == low(*s))) {
            pat++;
            pn--;
            s++;
            sn--;
            continue;
        }
        if (!star)
            return 0;
        pat = star;
        pn = starn;
        back++;
        backn--;
        s = back;
        sn = backn;
    }
    while (pn > 0 && *pat == '%') {
        pat++;
        pn--;
    }
    return pn == 0;
}

unsigned get16(const char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

void put16(char *p, unsigned v)
{
    p[0] = v & 255;
    p[1] = (v >> 8) & 255;
}

i32 get32(const char *p)
{
    return (i32)((u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24));
}

void put32(char *p, i32 v)
{
    u32 u = (u32)v;
    p[0] = (int)(u & 255);
    p[1] = (int)((u >> 8) & 255);
    p[2] = (int)((u >> 16) & 255);
    p[3] = (int)((u >> 24) & 255);
}

char *arena_get(int n)
{
    char *p;
    n = (n + 1) & ~1;
    if (g_atop + n > ARENA) {
        fail(1037, "Out of memory: the statement needs more than this server has", 0);
        return 0;
    }
    p = g_arena + g_atop;
    g_atop += n;
    return p;
}
