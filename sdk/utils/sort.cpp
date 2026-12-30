// sort.cpp - the lines of files in order (plan item 230)
//
//      sort [-r] [-n] [-u] [-f] [-t C] [-k N] [-o FILE] [FILE]...      (- or none: what comes in)
//
// What does not fit in memory is sorted in pieces, which go to /tmp and are laid together, six at a time.
//
//      tools/lcc.py sdk/utils/sort.cpp -o SORT --pages 68
#include "out.h"

enum { ROOM = 13000, LINE = 512, WAYS = 6, PIECE = 256, PLACES = 2 * sizeof(char *) };
char *g_room;                           // the lines from the start on, each with its 0, their places from the end down
int g_used, g_lines;
char **g_at;                            // where line i begins: g_at[-1 - i]
int g_back, g_number, g_once, g_fold, g_field, g_tab, g_rc;
int g_first, g_next;                    // the pieces in /tmp: from this number up to that one
const char *g_o;
char g_name[24], g_last[LINE];
int g_haslast;

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// ---- which of two is first -----------------------------------------------------------------------
const char *key(const char *s)          // where the part of s begins by which it is sorted
{
    int n;
    for (n = 1; n < g_field && *s; n++)
        if (g_tab) {
            while (*s && *s != g_tab)
                s++;
            if (*s)
                s++;
        } else {
            while (*s == ' ' || *s == '\t')
                s++;
            while (*s && *s != ' ' && *s != '\t')
                s++;
        }
    if (g_field > 1 && !g_tab)
        while (*s == ' ' || *s == '\t')
            s++;
    return s;
}

int digits(const char *s)
{
    int n = 0;
    while (s[n] >= '0' && s[n] <= '9')
        n++;
    return n;
}

int numbers(const char *a, const char *b)       // as numbers, however long, with a point or without
{
    int na = 0, nb = 0, la, lb, d;
    while (*a == ' ' || *a == '\t')
        a++;
    while (*b == ' ' || *b == '\t')
        b++;
    if (*a == '-')
        na = 1, a++;
    if (*b == '-')
        nb = 1, b++;
    while (*a == '0')
        a++;
    while (*b == '0')
        b++;
    la = digits(a);
    lb = digits(b);
    d = la != lb ? la - lb : memcmp(a, b, la);
    if (!d) {
        a += la;
        b += lb;
        if (*a == '.')
            a++;
        if (*b == '.')
            b++;
        for (; !d && ((*a >= '0' && *a <= '9') || (*b >= '0' && *b <= '9'));) {
            int x = *a >= '0' && *a <= '9' ? *a++ : '0', y = *b >= '0' && *b <= '9' ? *b++ : '0';
            la |= x != '0';             // (-0 is 0)
            lb |= y != '0';
            d = x - y;
        }
    }
    if (!la)
        na = 0;
    if (!lb)
        nb = 0;
    return na != nb ? nb - na : na ? -d : d;
}

int g_plain;                            // by the whole line, letter for letter: what is asked for most

int order(const char *a, const char *b)         // under 0: a is before b
{
    const char *x = a, *y = b;
    int d;
    if (g_plain)
        return strcmp(a, b);
    if (g_field > 1) {
        x = key(a);
        y = key(b);
    }
    if (g_number)
        d = numbers(x, y);
    else if (g_fold) {
        while (*x && low(*x) == low(*y))
            x++, y++;
        d = low(*x) - low(*y);
    } else
        d = strcmp(x, y);
    if (!d && !g_once && (g_number || g_fold || g_field > 1))
        d = strcmp(a, b);
    return g_back ? -d : d;
}

// ---- the lines in memory -------------------------------------------------------------------------
// Merged from pairs upwards; the pointers' second half is room for that. Lines that are equal stay as they came.
void sort_lines()
{
    char **a = g_at - g_lines, **b = a - g_lines, **t;
    int n = g_lines, w, i, j, k, ie, je, at;
    for (i = 0, j = n - 1; i < j; i++, j--) {       // (they lie from the end down: turned round)
        char *s = a[i];
        a[i] = a[j];
        a[j] = s;
    }
    for (w = 1; w < n; w += w) {
        for (at = 0; at < n; at += w + w) {
            i = at;
            ie = at + w < n ? at + w : n;
            j = ie;
            je = ie + w < n ? ie + w : n;
            k = at;
            if (j < je && order(a[j - 1], a[j]) > 0)        // (else they are in order, as much often is)
                while (i < ie && j < je)
                    b[k++] = order(a[j], a[i]) < 0 ? a[j++] : a[i++];
            while (i < ie)
                b[k++] = a[i++];
            while (j < je)
                b[k++] = a[j++];
        }
        t = a;
        a = b;
        b = t;
    }
    g_at = a;                           // (from here on line i is g_at[i])
}

void give(const char *s)                // a line of the result
{
    if (g_once) {
        if (g_haslast && !order(g_last, s))
            return;
        strcpy(g_last, s);
        g_haslast = 1;
    }
    o_text(s);
    o_put("\n", 1);
}

const char *piece(int n)                // the name of piece n
{
    char *p;
    strcpy(g_name, "/tmp/sort");
    itoa(getpid(), g_name + 9);
    p = g_name + strlen(g_name);
    *p++ = '.';
    itoa(n, p);
    return g_name;
}

int create(const char *name)            // what is written goes there from now on: 0, or -1
{
    o_flush();
    o_fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (o_fd >= 0)
        return 0;
    complain("sort", name, 0);
    g_rc = 2;
    return -1;
}

int written(const char *name)           // and no more: 0, or -1
{
    o_flush();
    close(o_fd);
    o_fd = 1;
    if (!o_bad)
        return 0;
    complain("sort", name, "no room for it");
    g_rc = 2;
    return -1;
}

void begin()
{
    g_used = g_lines = 0;
    g_at = (char **)(g_room + ROOM);
}

int spill()                             // what is in memory becomes a piece: 0, or -1
{
    int i;
    sort_lines();
    if (create(piece(g_next)) < 0)
        return -1;
    for (i = 0; i < g_lines; i++) {
        o_text(g_at[i]);
        o_put("\n", 1);
    }
    begin();
    return written(piece(g_next++));
}

int take(int fd, const char *name)      // the lines of a file: 0, or -1
{
    char b[PIECE];
    int n, i, len = 0, rest;
    char *to = g_room + g_used;
    for (;;) {
        n = read(fd, b, PIECE);
        if (n < 0) {
            complain("sort", name, 0);
            g_rc = 2;
            return 0;
        }
        for (i = 0; i < n || (!n && len);) {
            if (n) {
                char *nl = (char *)memchr(b + i, '\n', n - i);
                rest = (nl ? nl - b : n) - i;
                if (len + rest >= LINE) {
                    complain("sort", name, "a line of more than 510 characters");
                    g_rc = 2;
                    return -1;
                }
                if (g_used + len + rest + 1 + PLACES * (g_lines + 2) > ROOM) {       // (a line in the middle goes along)
                    char part[LINE];
                    memcpy(part, to, len);
                    if (spill() < 0)
                        return -1;
                    to = g_room;
                    memcpy(to, part, len);
                }
                memcpy(to + len, b + i, rest);
                len += rest;
                i += rest;
                if (!nl)
                    continue;
                i++;
            }
            to[len] = 0;                // (a last line without its end is a line)
            g_at[-1 - g_lines] = to;
            g_lines++;
            g_used += len + 1;
            to = g_room + g_used;
            len = 0;
        }
        if (!n)
            return 0;
    }
}

// ---- the pieces laid together --------------------------------------------------------------------
struct Way {
    int fd, at, n;
    char b[PIECE], line[LINE];
};
Way *g_way[WAYS];

int more(Way *w)                        // its next line: 1, or 0 at its end
{
    int len = 0, k;
    for (;;) {
        if (w->at == w->n) {
            w->n = read(w->fd, w->b, PIECE);
            w->at = 0;
            if (w->n <= 0) {
                close(w->fd);
                w->fd = -1;
                return 0;
            }
        }
        char *s = w->b + w->at, *nl = (char *)memchr(s, '\n', w->n - w->at);
        k = nl ? nl - s : w->n - w->at;
        memcpy(w->line + len, s, k);
        len += k;
        w->at += k;
        if (nl) {
            w->at++;
            w->line[len] = 0;
            return 1;
        }
    }
}

int together(int from, int n, int last)         // n pieces into one, or into the result: 0, or -1
{
    int i, best, live = 0;
    for (i = 0; i < n; i++) {
        g_way[i]->at = g_way[i]->n = 0;
        g_way[i]->fd = open(piece(from + i), O_RDONLY, 0);
        if (g_way[i]->fd < 0) {
            complain("sort", g_name, 0);
            g_rc = 2;
            return -1;
        }
        live += more(g_way[i]);
    }
    for (; live && !o_bad;) {
        best = -1;
        for (i = 0; i < n; i++)
            if (g_way[i]->fd >= 0 && (best < 0 || order(g_way[i]->line, g_way[best]->line) < 0))
                best = i;
        if (last)
            give(g_way[best]->line);
        else {
            o_text(g_way[best]->line);
            o_put("\n", 1);
        }
        live -= !more(g_way[best]);
    }
    for (i = 0; i < n; i++) {
        if (g_way[i]->fd >= 0)
            close(g_way[i]->fd);
        unlink(piece(from + i));
    }
    return 0;
}

int merge()                             // until six are left, and those into the result
{
    int i, n, end;
    char *p = g_room;                   // (the lines' room is free now)
    for (i = 0; i < WAYS; i++) {
        g_way[i] = (Way *)p;
        p += sizeof(Way);
    }
    while (g_next - g_first > WAYS)
        for (end = g_next; g_first < end; g_first += n) {
            n = end - g_first < WAYS ? end - g_first : WAYS;
            if (create(piece(g_next)) < 0 || together(g_first, n, 0) < 0 || written(piece(g_next)) < 0)
                return -1;
            g_next++;
        }
    if (g_o && create(g_o) < 0)
        return -1;
    n = together(g_first, g_next - g_first, 1);
    g_first = g_next;
    return n;
}

int usage()
{
    o_text("usage: sort [-r] [-n] [-u] [-f] [-t C] [-k N] [-o FILE] [FILE]...\n");
    o_flush();
    return 2;
}

int main(int argc, char **argv)
{
    int i, fd, files = 0, bad = 0;
    const char *a, *v;
    g_room = (char *)malloc(ROOM);
    if (!g_room) {
        complain("sort", "memory", "none is free");
        return 2;
    }
    begin();
    for (i = 1; i < argc; i++) {        // the options first, wherever they are
        a = argv[i];
        if (a[0] != '-' || !a[1])
            continue;
        argv[i] = 0;
        for (a++; *a; a++)
            if (*a == 'r')
                g_back = 1;
            else if (*a == 'n')
                g_number = 1;
            else if (*a == 'u')
                g_once = 1;
            else if (*a == 'f')
                g_fold = 1;
            else if (*a == 't' || *a == 'k' || *a == 'o') {
                v = a[1] ? a + 1 : i + 1 < argc ? argv[i + 1] : 0;
                if (!v)
                    return usage();
                if (!a[1])
                    argv[++i] = 0;
                if (*a == 't')
                    g_tab = v[0] == '\\' && v[1] == 't' ? '\t' : v[0];
                else if (*a == 'k')
                    g_field = atoi(v);
                else
                    g_o = v;
                break;
            } else
                return usage();
    }
    g_plain = !g_back && !g_number && !g_fold && g_field < 2;
    for (i = 1; i < argc && !bad; i++)
        if ((a = argv[i]) != 0) {
            files++;
            fd = strcmp(a, "-") ? open(a, O_RDONLY, 0) : 0;
            if (fd < 0) {
                complain("sort", a, 0);
                g_rc = 2;
                continue;
            }
            bad = take(fd, a);
            if (fd)
                close(fd);
        }
    if (!files)
        bad = take(0, "-");
    if (!bad && g_next && g_lines)
        bad = spill();
    if (!bad && g_next)
        bad = merge();
    else if (!bad) {
        sort_lines();
        if (!g_o || create(g_o) == 0)
            for (i = 0; i < g_lines; i++)
                give(g_at[i]);
    }
    if (g_o && o_fd != 1)
        written(g_o);
    o_flush();
    for (; g_first < g_next; g_first++)
        unlink(piece(g_first));
    return g_rc;
}
