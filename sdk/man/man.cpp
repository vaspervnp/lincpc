// man.cpp - the manual pages (plan item 230)
//
//      man NAME            the page of a command
//      man -k WORD         the pages with that word in their name or title
//      man                 all of them
//
// The pages are in /usr/share/man/man.db, which tools/mkman.py makes of sdk/man/pages.txt; a package may bring one
// of its own as /usr/share/man/NAME, in the same form: a paragraph is a line, which is broken here at the width of
// the terminal; a line that begins with a space stays as it is; WHAT, a TAB and a text are an option and what it does.
//
//      tools/lcc.py sdk/man/man.cpp -o MAN --pages 16
#include "../utils/out.h"

enum { LONG = 1000 };
#ifdef __LINCPC__
const char *DB = "/usr/share/man/man.db", *DIR_ = "/usr/share/man/";
#else
const char *DB = getenv("MANDB"), *DIR_ = "man/";
#endif
int g_rows, g_cols = 80;                // the terminal's size (0 rows: none, no pages)
int g_used, g_page;                     // lines written, and where the screen is full
int g_keys = -1, g_stop;
char g_in[256], g_line[LONG];
int g_fd, g_at, g_n;

int get()                               // the next byte of the file, -1 at its end
{
    if (g_at == g_n) {
        g_n = read(g_fd, g_in, sizeof g_in);
        g_at = 0;
        if (g_n <= 0) {
            g_n = 0;
            return -1;
        }
    }
    return g_in[g_at++] & 255;
}

int line()                              // a line of it: its length, -1 at the end
{
    int n = 0, c;
    while ((c = get()) >= 0 && c != '\n')
        if (n < LONG - 1)
            g_line[n++] = c;
    g_line[n] = 0;
    return n || c >= 0 ? n : -1;
}

// ---- a screen at a time --------------------------------------------------------------------------
void blanks(int n)
{
    while (n-- > 0)
        o_put(" ", 1);
}

void nl()                               // the line is written: a key, if the screen is full
{
    char c = 0;
    o_put("\n", 1);
    if (!g_rows || ++g_used < g_page)
        return;
    o_text(g_cols < 60 ? "-- SPACE, RETURN or q --" : "-- SPACE a page, RETURN a line, q leaves --");
    o_flush();
    ttymode(g_keys, 0);
    if (read(g_keys, &c, 1) != 1)
        c = 'q';
    ttymode(g_keys, COOKED);
    o_put("\r", 1);
    blanks(g_cols < 60 ? 24 : 43);
    o_put("\r", 1);
    if (c == 'q' || c == 'Q' || c == 27 || c == 3)
        g_stop = 1;
    g_page = g_used + (c == '\r' || c == '\n' ? 1 : g_rows);
}

void wrapped(const char *s, int col, int indent)        // s from column col on; its next lines begin at indent
{
    int n, w;
    while (*s && !g_stop) {
        w = g_cols - 1 - col;
        n = strlen(s);
        if (n > w) {
            for (n = w; n > 0 && s[n] != ' '; n--)
                ;
            if (!n)
                n = w;                  // (a word as long as the line)
        }
        o_put(s, n);
        s += n;
        while (*s == ' ')
            s++;
        nl();
        if (*s)
            blanks(col = indent);
    }
}

void show()                             // the line g_line of a page
{
    char *tab = strchr(g_line, '\t');
    int indent = g_cols < 60 ? 9 : 16, n;
    if (!g_line[0] || g_line[0] == ' ') {
        o_text(g_line);                 // (longer than a window: the terminal breaks it)
        if (g_line[0] && g_cols < 60)
            g_used += (strlen(g_line) - 1) / g_cols;
        nl();
    } else if (tab) {
        *tab = 0;
        n = strlen(g_line);
        o_text(g_line);
        if (n >= indent - 1) {
            nl();
            n = 0;
        }
        blanks(indent - n);
        wrapped(tab + 1, indent, indent);
    } else
        wrapped(g_line, 0, 0);
}

void heading(const char *name, const char *title)
{
    if (g_rows)
        o_text("\x1b[7m");
    o_put(" ", 1);
    o_text(name);
    o_text(" - ");
    o_text(title);
    o_put(" ", 1);
    if (g_rows)
        o_text("\x1b[0m");
    nl();
    nl();
}

// ---- the index -----------------------------------------------------------------------------------
char *g_f[5];                           // the fields of its line

int entry()                             // the next page's line of the index into g_f: 0 at its end
{
    char *p = g_line;
    int i;
    if (line() <= 0)
        return 0;
    for (i = 0; i < 5; i++) {
        g_f[i] = p;
        while (*p && *p != '\t')
            p++;
        if (*p)
            *p++ = 0;
    }
    return 1;
}

int named(const char *names, const char *name)          // is it one of NAME,ALIAS,...?
{
    int n = strlen(name);
    for (;;) {
        if (!memcmp(names, name, n) && (!names[n] || names[n] == ','))
            return 1;
        names = strchr(names, ',');
        if (!names)
            return 0;
        names++;
    }
}

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int has(const char *s, const char *word)
{
    int i;
    for (; *s; s++) {
        for (i = 0; word[i] && low(s[i]) == low(word[i]); i++)
            ;
        if (!word[i])
            return 1;
    }
    return 0;
}

int page(const char *name)
{
    char path[48], title[56];
    long at;
    int left, n;
    if (strlen(name) < 15 && !strchr(name, '/')) {      // one of its own
        strcpy(path, DIR_);
        strcat(path, name);
        g_fd = strcmp(name, "man.db") ? open(path, O_RDONLY, 0) : -1;
        if (g_fd >= 0) {
            heading(name, "of its package");
            while (!g_stop && line() >= 0)
                show();
            return 0;
        }
    }
    g_fd = open(DB, O_RDONLY, 0);
    if (g_fd < 0) {
        complain("man", DB, 0);
        return 2;
    }
    g_at = g_n = 0;
    while (entry())
        if (named(g_f[0], name)) {
            at = atol(g_f[3]);
            left = atoi(g_f[4]);
            strcpy(title, g_f[2]);
            while (line() > 0)          // the index's end: the texts begin
                ;
            // (from what is read already to the page's own place)
            for (at -= g_n - g_at; at > 0; at -= g_n)
                if ((g_n = read(g_fd, g_in, sizeof g_in)) <= 0)
                    return 2;
            g_at = g_n + (int)at;
            heading(name, title);
            while (left > 0 && !g_stop && (n = line()) >= 0) {
                left -= n + 1;
                show();
            }
            return 0;
        }
    complain("man", name, "there is no page of that name (man -k WORD looks for one)");
    return 1;
}

int list(const char *word)              // all pages by groups, or those with the word
{
    char group[12];
    int col = 0, n, some = 0;
    group[0] = 0;
    g_fd = open(DB, O_RDONLY, 0);
    if (g_fd < 0) {
        complain("man", DB, 0);
        return 2;
    }
    while (!g_stop && entry()) {
        if (word) {
            if (!has(g_f[0], word) && !has(g_f[2], word))
                continue;
            some = 1;
            n = strlen(g_f[0]);
            o_text(g_f[0]);
            if (n < 15)
                blanks(15 - n);
            o_put(" ", 1);
            wrapped(g_f[2], n < 15 ? 16 : n + 1, 16);
            continue;
        }
        if (strcmp(group, g_f[1])) {
            if (col)
                nl();
            strcpy(group, g_f[1]);
            o_text(group);
            n = strlen(group);
            col = 0;
            if (g_cols < 60)
                nl();
            else {
                blanks(12 - n);
                col = 12;
            }
        }
        n = strlen(g_f[0]) + 1;
        if (col + n >= g_cols) {
            nl();
            blanks(g_cols < 60 ? 0 : 12);
            col = g_cols < 60 ? 0 : 12;
        }
        o_text(g_f[0]);
        o_put(" ", 1);
        col += n;
    }
    if (col && !g_stop)
        nl();
    if (word && !some) {
        complain("man", word, "no page has it");
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char info[64];
    int tty, r;
    if (isatty(1)) {
        g_keys = open("/dev/tty", O_RDONLY, 0);
        tty = ioctl(1, TIOCGTTY, 0);
        if (g_keys >= 0 && tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 2) {
            g_rows = info[2] - 1;
            if (info[1] > 20)
                g_cols = info[1];
        }
    }
    g_page = g_rows;
    if (argc < 2)
        r = list(0);
    else if (!strcmp(argv[1], "-k") && argc == 3)
        r = list(argv[2]);
    else if (argc == 2 && argv[1][0] != '-')
        r = page(argv[1]);
    else {
        o_text("usage: man NAME | man -k WORD | man\n");
        r = 2;
    }
    o_flush();
    return r;
}
