// diff.cpp - what is different between two files (plan item 230)
//
//      diff [-u] [-q] [-i] [-b] OLD NEW
//      -u  three lines around each change, as patches have them; -q  only whether; -i  capitals as small letters;
//      -b  blanks, however many, as one. 0: the same, 1: different, 2: something went wrong
//
// Of each line 31 bits are kept, a sum of its letters; the shortest way from one file to the other is E. Myers' of
// 1986, from both ends at once, which needs room for the lines but not for the way. Then both are read again, once,
// and written out as the way says.
//
//      tools/lcc.py sdk/utils/diff.cpp -o DIFF --pages 72
#include "out.h"

enum { MOST = 2400, LINE = 400, AROUND = 3, PATIENCE = 220 };
unsigned *g_sum, *g_more;               // of line i of the old file; the new one's are behind them. g_more's lowest bit: changed
int g_na, g_nb;                         // lines
int g_openA, g_openB;                   // the last line has no end
int g_u, g_q, g_fold, g_blanks;
int g_fd[MOST + 4], *g_bd;              // how far it gets on each diagonal, from the front and from the back
char g_line[LINE + 2];

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// ---- reading, line by line -----------------------------------------------------------------------
struct In {
    int fd, at, n, end;                 // end: the line that came last had none
    char b[256];
};
In g_a, g_b;

int next(In *f, char *to, int *part)    // the next line, or the next LINE bytes of it (part: 1): its length, -1 at the end
{
    int len = 0, k;
    char *s, *nl;
    for (;;) {
        if (f->at == f->n) {
            f->n = read(f->fd, f->b, sizeof f->b);
            f->at = 0;
            if (f->n <= 0) {
                f->n = 0;
                if (!len && !*part)
                    return -1;          // (end stays what the last line made it)
                f->end = 1;
                *part = 0;
                return len;
            }
        }
        s = f->b + f->at;
        nl = (char *)memchr(s, '\n', f->n - f->at);
        k = nl ? nl - s : f->n - f->at;
        if (k > LINE - len)
            k = LINE - len;
        memcpy(to + len, s, k);
        len += k;
        f->at += k;
        if (nl && to[len] != '\n' && f->b[f->at] == '\n') {
            f->at++;
            f->end = 0;
            *part = 0;
            return len;
        }
        if (len == LINE) {
            *part = 1;
            return len;
        }
    }
}

int same_blanks(char *s, int n)         // blanks as one, none at the end; capitals small: the length that is left
{
    int i, k = 0;
    for (i = 0; i < n; i++) {
        int c = g_fold ? low(s[i]) : s[i];
        if (g_blanks && (c == ' ' || c == '\t' || c == '\r')) {
            if (k && s[k - 1] == ' ')
                continue;
            c = ' ';
        }
        s[k++] = c;
    }
    if (g_blanks && k && s[k - 1] == ' ')
        k--;
    return k;
}

int sums(const char *name, int at, int *open_)  // the lines of a file from place `at` on: how many, or -1
{
    int n = 0, len, part;
    unsigned s, m;
    In *f = &g_a;
    f->fd = open(name, O_RDONLY, 0);
    f->at = f->n = f->end = 0;
    if (f->fd < 0) {
        complain("diff", name, 0);
        return -1;
    }
    for (;;) {
        s = m = 0;
        part = 0;
        do {
            len = next(f, g_line, &part);
            if (len < 0)
                break;
            if (g_fold || g_blanks)
                len = same_blanks(g_line, len);
            s = s * 7 + memsum(g_line, len);
            m = m * 5 + (memsum(g_line + (len >> 1), len - (len >> 1)) ^ len << 9);
        } while (part);
        if (len < 0)
            break;
        if (at + n == MOST) {
            complain("diff", name, "too many lines (2400 in both files together)");
            close(f->fd);
            return -1;
        }
        g_sum[at + n] = s;
        g_more[at + n] = (m & 0x7FFF) << 1;
        n++;
    }
    *open_ = f->end;
    if (f->end)                         // (a line without its end is not the same as one with it)
        g_more[at + n - 1] ^= 0x8000;
    close(f->fd);
    return n;
}

// ---- the shortest way ----------------------------------------------------------------------------
int eq(int a, int b) { return g_sum[a] == g_sum[g_na + b] && g_more[a] >> 1 == g_more[g_na + b] >> 1; }

int g_x, g_y;                           // where the two ends met

// Lines xo to xl of the old and yo to yl of the new file, which differ at both ends: a point on the shortest way.
// Diagonal d is x - y; it lies at d + off in the tables
void middle(int xo, int xl, int yo, int yl)
{
    int dmin = xo - yl, dmax = xl - yo, fmid = xo - yo, bmid = xl - yl, off = 1 - dmin;
    int fmin = fmid, fmax = fmid, bmin = bmid, bmax = bmid, odd = (fmid - bmid) & 1, c, d, x, y;
    int *fd = g_fd + off, *bd = g_bd + off;
    fd[fmid] = xo;
    bd[bmid] = xl;
    for (c = 1;; c++) {
        if (fmin > dmin)
            fd[--fmin - 1] = -1;
        else
            ++fmin;
        if (fmax < dmax)
            fd[++fmax + 1] = -1;
        else
            --fmax;
        for (d = fmax; d >= fmin; d -= 2) {
            x = fd[d - 1] < fd[d + 1] ? fd[d + 1] : fd[d - 1] + 1;
            for (y = x - d; x < xl && y < yl && eq(x, y); x++, y++)
                ;
            fd[d] = x;
            if (odd && bmin <= d && d <= bmax && bd[d] <= x) {
                g_x = x;
                g_y = y;
                return;
            }
        }
        if (bmin > dmin)
            bd[--bmin - 1] = 0x7FFF;
        else
            ++bmin;
        if (bmax < dmax)
            bd[++bmax + 1] = 0x7FFF;
        else
            --bmax;
        for (d = bmax; d >= bmin; d -= 2) {
            x = bd[d - 1] < bd[d + 1] ? bd[d - 1] : bd[d + 1] - 1;
            for (y = x - d; xo < x && yo < y && eq(x - 1, y - 1); x--, y--)
                ;
            bd[d] = x;
            if (!odd && fmin <= d && d <= fmax && x <= fd[d]) {
                g_x = x;
                g_y = y;
                return;
            }
        }
        if (c >= PATIENCE) {            // files that have little in common: where the front is furthest will do
            int best = -1;
            for (d = fmax; d >= fmin; d -= 2) {
                x = fd[d] < xl ? fd[d] : xl;
                y = x - d;
                if (yl < y) {
                    x = yl + d;
                    y = yl;
                }
                if (x + y > best) {
                    best = x + y;
                    g_x = x;
                }
            }
            g_y = best - g_x;
            return;
        }
    }
}

void way(int xo, int xl, int yo, int yl)
{
    while (xo < xl && yo < yl && eq(xo, yo))
        xo++, yo++;
    while (xo < xl && yo < yl && eq(xl - 1, yl - 1))
        xl--, yl--;
    if (xo == xl)
        while (yo < yl)
            g_more[g_na + yo++] |= 1;
    else if (yo == yl)
        while (xo < xl)
            g_more[xo++] |= 1;
    else {
        middle(xo, xl, yo, yl);
        int x = g_x, y = g_y;
        way(xo, x, yo, y);
        way(x, xl, y, yl);
    }
}

// ---- written out ---------------------------------------------------------------------------------
int g_ra, g_rb;                         // lines read of each

void lines(In *f, int *read_, int from, int to, const char *mark)       // lines from .. to, each with its mark; those before are passed over
{
    int part, len;
    for (; *read_ < to && !o_bad; (*read_)++) {
        part = 0;
        if (*read_ >= from)
            o_text(mark);
        do {
            len = next(f, g_line, &part);
            if (*read_ >= from && len > 0)
                o_put(g_line, len);
        } while (part);
        if (*read_ >= from)
            o_text(f->end ? "\n\\ No newline at end of file\n" : "\n");
    }
}

void range(int from, int to)            // normal form: 5 or 5,7 (of nothing: the line before)
{
    o_int(from < to ? from + 1 : from);
    if (to - from > 1) {
        o_put(",", 1);
        o_int(to);
    }
}

void urange(const char *sign, int from, int to)         // -u: from 1, how many
{
    o_text(sign);
    o_int(from < to ? from + 1 : from);
    if (to - from != 1) {
        o_put(",", 1);
        o_int(to - from);
    }
}

int chg_a(int i) { return i < g_na && g_more[i] & 1; }
int chg_b(int i) { return i < g_nb && g_more[g_na + i] & 1; }

void normal()
{
    int a = 0, b = 0, ae, be;
    for (;;) {
        while (a < g_na && !chg_a(a) && !chg_b(b))
            a++, b++;
        if (!chg_a(a) && !chg_b(b))
            return;
        for (ae = a; chg_a(ae); ae++)
            ;
        for (be = b; chg_b(be); be++)
            ;
        range(a, ae);
        o_put(a == ae ? "a" : b == be ? "d" : "c", 1);
        range(b, be);
        o_put("\n", 1);
        lines(&g_a, &g_ra, a, ae, "< ");
        if (a < ae && b < be)
            o_text("---\n");
        lines(&g_b, &g_rb, b, be, "> ");
        a = ae;
        b = be;
    }
}

void unified(const char *old, const char *new_)
{
    int a = 0, b = 0, ae, be, x, y, gap;
    o_text("--- ");
    o_text(old);
    o_text("\n+++ ");
    o_text(new_);
    o_put("\n", 1);
    for (;;) {
        while (a < g_na && !chg_a(a) && !chg_b(b))
            a++, b++;
        if (!chg_a(a) && !chg_b(b))
            return;
        x = a;                          // the piece's end: until more than six lines are the same
        y = b;
        ae = a;
        be = b;
        for (gap = 0; gap <= 2 * AROUND && (x < g_na || y < g_nb);)
            if (chg_a(x) || chg_b(y)) {
                x += chg_a(x);
                y += chg_b(y);
                ae = x;
                be = y;
                gap = 0;
            } else
                x++, y++, gap++;
        x = a - AROUND < 0 ? a : AROUND;            // (as many before it, as many behind)
        if (x > b)
            x = b;
        y = g_na - ae < AROUND ? g_na - ae : AROUND;
        a -= x;
        b -= x;
        o_text("@@ ");
        urange("-", a, ae + y);
        o_put(" ", 1);
        urange("+", b, be + y);
        o_text(" @@\n");
        ae += y;
        be += y;
        while (a < ae || b < be)
            if (chg_a(a)) {
                for (x = a; x < ae && chg_a(x); x++)
                    ;
                lines(&g_a, &g_ra, a, x, "-");
                a = x;
            } else if (chg_b(b)) {
                for (y = b; y < be && chg_b(y); y++)
                    ;
                lines(&g_b, &g_rb, b, y, "+");
                b = y;
            } else {
                for (x = a, y = b; x < ae && !chg_a(x) && !chg_b(y); x++, y++)
                    ;
                lines(&g_a, &g_ra, a, x, " ");
                a = x;
                b = y;
            }
        if (o_bad)
            return;
    }
}

int main(int argc, char **argv)
{
    const char *file[2], *p;
    int n = 0, i, bad = 0;
    file[0] = file[1] = 0;
    for (i = 1; i < argc; i++)
        if (argv[i][0] == '-' && argv[i][1]) {
            for (p = argv[i] + 1; *p; p++)
                if (*p == 'u')
                    g_u = 1;
                else if (*p == 'q')
                    g_q = 1;
                else if (*p == 'i')
                    g_fold = 1;
                else if (*p == 'b')
                    g_blanks = 1;
                else
                    bad = 1;
        } else if (n < 2)
            file[n++] = argv[i];
        else
            bad = 1;
    if (bad || n < 2) {
        o_text("usage: diff [-u] [-q] [-i] [-b] OLD NEW\n");
        o_flush();
        return 2;
    }
    g_sum = (unsigned *)malloc((MOST + 1) * sizeof(unsigned));
    g_more = (unsigned *)malloc((MOST + 1) * sizeof(unsigned));
    g_bd = (int *)malloc((MOST + 4) * sizeof(int));
    if (!g_sum || !g_more || !g_bd) {
        complain("diff", "memory", "none is free");
        return 2;
    }
    g_na = sums(file[0], 0, &g_openA);
    if (g_na < 0)
        return 2;
    g_nb = sums(file[1], g_na, &g_openB);
    if (g_nb < 0)
        return 2;
    way(0, g_na, 0, g_nb);
    for (n = i = 0; i < g_na + g_nb; i++)
        n |= g_more[i] & 1;
    if (!n)
        return 0;
    if (g_q) {
        o_text("Files ");
        o_text(file[0]);
        o_text(" and ");
        o_text(file[1]);
        o_text(" differ\n");
        o_flush();
        return 1;
    }
    g_a.fd = open(file[0], O_RDONLY, 0);
    g_b.fd = open(file[1], O_RDONLY, 0);
    g_a.at = g_a.n = g_a.end = 0;
    if (g_a.fd < 0 || g_b.fd < 0) {
        complain("diff", file[g_a.fd >= 0], 0);
        return 2;
    }
    if (g_u)
        unified(file[0], file[1]);
    else
        normal();
    o_flush();
    return 1;
}
