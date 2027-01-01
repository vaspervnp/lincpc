// epub.cpp - epub: the text of a book (.epub) for the reader, bookwin.cpp (plan item 247)
//
//      epub -i FILE OUT                            what is in the book
//      epub -p FILE AT CSIZE SIZE METHOD PIECE OUT a part of it as text, PIECE times 40000 bytes from its beginning on
//
//      on the PC:   tools/lcc.py sdk/desk/epub.cpp -o EPUB -I build/desk --pages 86
//
// A book is a zip: META-INF/container.xml names the package file, which has the title, the files and their order; the
// contents are in an .ncx file or, in newer books, on a page (nav). -i writes lines of 96 bytes: the title; the writer; "N
// parts"; then a line for each part in its order: where it lies in the zip, its size there, its size, how it is packed
// (10, 10, 10 and 2 figures), and from byte 32 on its title, if the contents have one.
//
// -p inflates a page of XHTML and writes its text as it comes, so that the first lines can be read while the rest is made. A
// line begins with what it is (T_ below); in it \1 begins strong letters, \2 slanted ones, \3 plain ones. The last line is \x18:
// more in the next piece, or \x19: the end. Letters that the desktop has not become ones that it has (letters.h).
#ifdef __LINCPC__
#define ZIP_LARGE
#define ZPOS long
#define ZSEEK lseekl
#define ZIP_ASM
enum { WIN = 10240 };
#define WIN WIN
#endif
#include "unzip.h"
#include "letters.h"
#ifdef __LINCPC__
#include "hop.h"
#else
#define lseekl(fd, at) lseek(fd, at, SEEK_SET)
unsigned memsum(const char *s, int n)
{
    unsigned v = 0;
    while (n-- > 0)
        v = (v * 33 + (*s++ & 255)) & 0xFFFF;
    return v;
}
#endif

enum { T_TEXT = 16, T_BREAK, T_HEAD, T_SUB, T_QUOTE, T_ITEM, T_PRE, T_RULE, T_MORE, T_END };
enum { ITEMS = 256, PARTS = 256, PATH = 160, TAG = 512, LINE = 96 };
#define PIECE 40000L

void found(const char *, Entry *) { }   // (directory of unzip.h is not used: names are cut short there)

// ---- the bytes of an entry -------------------------------------------------------------------------------
#ifndef ZIP_ASM
char pc_b[512], *g_zp;
int g_zn;
int z_next()
{
    int n = 0, c;
    while (n < 300 && (c = ibyte()) >= 0)
        pc_b[n++] = c;
    g_zp = pc_b;
    return n;
}
#endif
int g_over;                             // the entry is at its end

int more()                              // the next bytes at g_zp, g_zn of them: 0 at the end
{
    g_zn = g_over ? 0 : z_next();
    if (!g_zn)
        g_over = 1;
    return g_zn;
}

int get()                               // one: -1 at the end
{
    if (!g_zn && !more())
        return -1;
    g_zn--;
    return *g_zp++ & 255;
}

void begin(Entry *e)
{
    g_zn = g_over = 0;
    open_entry(e);
}

// ---- the zip's directory ------------------------------------------------------------------------------------
long g_dat;                             // where its next record is
int g_dleft;                            // so many are left
char g_db[512];
int g_dn, g_dp;                         // the bytes in g_db, the next

void dir_open()
{
    struct stat st;
    long size, from;
    int n, i;
    if (stat(g_file, &st) < 0)
        fail("cannot read the file", 0);
    size = st.st_size;
#ifdef __LINCPC__
    size += (long)st.st_sizehi << 16;
#endif
    from = size > 500 ? size - 500 : 0;
    lseekl(g_zfd, from);
    n = read(g_zfd, g_db, 500);
    for (i = n - 22; i >= 0 && memcmp(g_db + i, "PK\5\6", 4); i--)
        ;
    if (i < 0)
        fail("not a book (.epub)", 0);
    g_dleft = get2(g_db + i + 10);
    g_dat = (long)get2(g_db + i + 16) | (long)get2(g_db + i + 18) << 16;
    g_dn = g_dp = 0;
    lseekl(g_zfd, g_dat);
}

long four(const char *p) { return (long)get2(p) | (long)get2(p + 2) << 16; }

const char *dir_next(Entry *e)          // the next entry, its name: 0 at the end
{
    char *b;
    int n, k, skip;
    if (!g_dleft--)
        return 0;
    if (g_dn - g_dp < 46 + PATH) {      // (a record whole in the buffer)
        memmove(g_db, g_db + g_dp, g_dn - g_dp);
        g_dn -= g_dp;
        g_dp = 0;
        k = read(g_zfd, g_db + g_dn, 512 - g_dn);
        if (k > 0)
            g_dn += k;
    }
    b = g_db + g_dp;
    if (g_dn - g_dp < 46 || memcmp(b, "PK\1\2", 4))
        fail("the zip's directory is damaged", 0);
    e->method = get2(b + 10);
    e->csize = four(b + 20);
    e->size = four(b + 24);
    e->at = four(b + 42);
    n = get2(b + 28);
    skip = 46 + n + get2(b + 30) + get2(b + 32);
    k = n < 0 || n > PATH - 1 ? PATH - 1 : n;
    if (k > g_dn - g_dp - 46)
        k = g_dn - g_dp - 46;
    memmove(b, b + 46, k);              // (the name with a 0 behind it)
    b[k] = 0;
    g_dat += skip;
    if (skip <= g_dn - g_dp)
        g_dp += skip;
    else {                              // (a long comment or extra field)
        g_dn = g_dp = 0;
        lseekl(g_zfd, g_dat);
    }
    return b;
}

int entry_of(const char *path, Entry *e)        // the entry of that name: 0 when there is none
{
    const char *n;
    dir_open();
    while ((n = dir_next(e)) != 0)
        if (!strcmp(n, path))
            return 1;
    return 0;
}

// ---- XML ------------------------------------------------------------------------------------------------------
char g_tag[TAG];                        // a tag as it stands between < and >, cut at its end

int tag()                               // the tag whose < was read: 0 at the end of the file
{
    int n = 0, c, q = 0;
    while ((c = get()) >= 0) {
        if (q)
            q = c == q ? 0 : q;
        else if (c == '>')
            break;
        else if (c == '"' || c == '\'')
            q = g_tag[0] == '!' ? 0 : c;
        if (n < TAG - 1)
            g_tag[n++] = c;
        if (n == 3 && !memcmp(g_tag, "!--", 3)) {       // a comment: to its -->
            int k = 0;
            while ((c = get()) >= 0 && (c != '>' || k < 2))
                k = c == '-' ? k + 1 : 0;
            break;
        }
    }
    g_tag[n] = 0;
    return c >= 0;
}

int is(const char *name)                // is that the tag's name (without a prefix)?
{
    const char *p = g_tag, *q;
    for (q = p; *q > ' ' && *q != '/' ; q++)
        if (*q == ':')
            p = q + 1;
    if (*g_tag == '/')
        for (p = q = g_tag + 1; *q > ' '; q++)
            if (*q == ':')
                p = q + 1;
    int n = strlen(name);
    return !memcmp(p, name, n) && (p[n] <= ' ' || p[n] == '/');
}

int value(const char *name, char *to, int size) // an attribute, with &amp; and %20 read: 0 when it is not there
{
    const char *p = g_tag;
    int n = strlen(name), q, k = 0;
    to[0] = 0;
    for (; *p; p++) {
        if (*p == '"' || *p == '\'') {  // (past the values)
            for (q = *p++; *p && *p != q; p++)
                ;
            if (!*p)
                return 0;
            continue;
        }
        if (*p > ' ' || memcmp(p + 1, name, n) || (p[n + 1] != '=' && p[n + 1] != ' '))
            continue;
        for (p += n + 1; *p && *p != '"' && *p != '\''; p++)
            ;
        if (!*p)
            return 0;
        for (q = *p++; *p && *p != q && k < size - 1; p++)
            if (*p == '%' && p[1] && p[2]) {
                char h[3];
                h[0] = p[1];
                h[1] = p[2];
                h[2] = 0;
                to[k++] = hex(h);
                p += 2;
            } else if (!memcmp(p, "&amp;", 5)) {
                to[k++] = '&';
                p += 4;
            } else
                to[k++] = *p;
        to[k] = 0;
        return 1;
    }
    return 0;
}

// what stands behind a &: the character's number, 0 if it has no meaning
#pragma behind entity e_names
const char e_names[] = "amp\0&\0lt\0<\0gt\0>\0quot\0\"\0apos\0'\0nbsp\0 \0mdash\0-\0ndash\0-\0lsquo\0'\0rsquo\0'\0sbquo\0'\0ldquo\0\"\0rdquo\0\"\0bdquo\0\"\0"
                       "laquo\0\"\0raquo\0\"\0bull\0*\0middot\0.\0ensp\0 \0emsp\0 \0thinsp\0 \0times\0x\0";

unsigned entity()
{
    char e[10];
    const char *p;
    int n = 0, c;
    while ((c = get()) >= 0 && c != ';' && n < 9 && c > ' ')
        e[n++] = c;
    e[n] = 0;
    if (e[0] == '#')
        return e[1] == 'x' || e[1] == 'X' ? hex(e + 2) : atoi(e + 1);
    if (!strcmp(e, "hellip"))
        return 0x2026;
    if (!strcmp(e, "shy"))
        return 0xAD;
    for (p = e_names; *p; p += strlen(p) + 3)
        if (!strcmp(p, e))
            return p[strlen(p) + 1];
    return '?';
}

// ---- letters ------------------------------------------------------------------------------------------------------
#pragma behind plain l_latin
#pragma behind plain l_greek
int plain(unsigned cp, char *to)        // the character as letters that the desktop has: so many bytes
{
    int c = '?';
    to[1] = to[2] = '.';
    if (cp < 32 || cp == 0xAD || (cp >= 0x200B && cp < 0x2010) || cp == 0xFEFF || cp == 0x2060)
        return 0;
    if (cp < 127)
        c = cp;
    else if (cp >= 0x1F00 && cp < 0x2000) {
        c = l_greek[cp - 0x1F00];
        cp = c ? 0x380 + c : '?';
        c = '?';
    }
    if (cp >= 0x380 && cp < 0x400) {
        to[0] = 0xC0 | cp >> 6;
        to[1] = 0x80 | (cp & 63);
        return 2;
    }
    if (cp >= 0xC0 && cp < 0x180)
        c = l_latin[cp - 0xC0];
    else if (cp == 0xA0 || (cp >= 0x2000 && cp < 0x200B) || cp == 0x202F || cp == 0x3000)
        c = ' ';
    else if (cp == 0xAB || cp == 0xBB || (cp >= 0x201C && cp < 0x2020) || cp == 0x2033)
        c = '"';
    else if (cp >= 0x2010 && cp < 0x2016)
        c = '-';
    else if ((cp >= 0x2018 && cp < 0x201C) || cp == 0x2032 || cp == 0xB4 || cp == 0x384)
        c = '\'';
    else if (cp == 0x2022 || cp == 0xB7 || cp == 0x387 || cp == 0x2219)
        c = cp == 0x2022 ? '*' : '.';
    else if (cp == 0x2026) {
        to[0] = '.';
        return 3;
    }
    to[0] = c;
    return 1;
}

const char *strstr_(const char *s, const char *what)
{
    int n = strlen(what);
    for (; *s; s++)
        if (!memcmp(s, what, n))
            return s;
    return 0;
}

void lnum(long v, int wide, char *to)   // v in decimal, `wide` bytes
{
    memset(to, ' ', wide);
    do {
        to[--wide] = '0' + (int)(v % 10);
        v /= 10;
    } while (v && wide);
}

// ---- -i: what is in the book ------------------------------------------------------------------------------------
// A path is known by 32 bits made of it
unsigned long mark(const char *s)
{
    unsigned a = memsum(s, strlen(s)), b = 7;
    for (; *s; s++)
        b = (b << 1 | (b >> 15 & 1)) ^ (*s & 255);
    return (unsigned long)a << 16 | (b & 0xFFFF);
}

void path_of(const char *base, const char *href, char *to)      // href, as it stands in the file base
{
    int n = 0, k;
    if (*href != '/')
        for (k = 0; base[k]; k++)
            if (base[k] == '/')
                n = k + 1;
    memcpy(to, base, n);
    while (*href) {
        if (href[0] == '/') {
            href++;
            continue;
        }
        if (href[0] == '.' && href[1] == '/') {
            href += 2;
            continue;
        }
        if (href[0] == '.' && href[1] == '.' && href[2] == '/') {
            href += 3;
            if (n)
                n--;
            while (n && to[n - 1] != '/')
                n--;
            continue;
        }
        while (*href && *href != '#' && *href != '/' && n < PATH - 2)
            to[n++] = *href++;
        if (*href != '/')
            break;
        to[n++] = '/';
    }
    to[n] = 0;
}

int g_info;                              // the file that is written
unsigned long g_id[ITEMS], g_href[ITEMS];       // the package's files: their ids, their paths
int g_nitem;
char g_part[PARTS];                     // the parts in their order: which of the files
char g_has[PARTS];                      // 1: it has a title, 2: the zip has it
int g_npart, g_near;                    // g_near: the part that was named last

void put_line(int k, int at, const char *s, int n)      // s into line k of OUT, from byte at on
{
    lseekl(g_info, (long)k * LINE + at);
    if (write(g_info, s, n) != n)
        fail("no room for what is in the book", 0);
}

void text_to(char *to, int size, const char *end)      // the text up to the tag end, as plain letters and single blanks
{
    int n = 0, c, k, sp = 0;
    char b[4];
    unsigned cp;
    to[0] = 0;
    while ((c = get()) >= 0) {
        if (c == '<') {
            if (!tag() || (g_tag[0] == '/' && is(end)))
                break;
            continue;
        }
        cp = c;
        if (c == '&')
            cp = entity();
        else if (c >= 0xC0) {
            k = c >= 0xE0 ? 2 : 1;
            cp = c & (c >= 0xE0 ? 15 : 31);
            while (k--)
                cp = cp << 6 | (get() & 63);
            if (c >= 0xF0)
                cp = '?';
        }
        if (cp <= ' ' || cp == 0xA0) {
            sp = n > 0;
            continue;
        }
        k = plain(cp, b);
        if (n + k + sp < size) {
            if (sp && k)
                to[n++] = ' ';
            memcpy(to + n, b, k);
            n += k;
            sp = 0;
            to[n] = 0;
        }
    }
}

void titled(const char *base, const char *href, const char *title)      // the contents say so
{
    char p[PATH];
    unsigned long m;
    int k, i;
    path_of(base, href, p);
    m = mark(p);
    for (i = 0, k = g_near; i < g_npart; i++, k = k + 1 == g_npart ? 0 : k + 1)    // (they come in their order)
        if (g_href[g_part[k] & 255] == m) {
            g_near = k;
            if (!(g_has[k] & 1) && title[0]) {
                g_has[k] |= 1;
                put_line(3 + k, 32, title, strlen(title));
            }
            return;
        }
}

void info()
{
    char opf[PATH], ncx[PATH], nav[PATH], t[PATH], u[PATH];
    Entry e, n;
    const char *s;
    unsigned long m;
    int k, i;
    memset(u, ' ', LINE);               // three lines, the book's
    u[LINE - 1] = '\n';
    for (k = 0; k < 3; k++)
        write(g_info, u, LINE);
    if (!entry_of("META-INF/container.xml", &e))
        fail("not a book (.epub)", 0);
    begin(&e);
    opf[0] = ncx[0] = nav[0] = 0;
    while (!opf[0] && (k = get()) >= 0)
        if (k == '<' && tag() && is("rootfile"))
            value("full-path", opf, PATH);
    if (!opf[0] || !entry_of(opf, &e))
        fail("the book has no package file", 0);
    begin(&e);
    while ((k = get()) >= 0) {
        if (k != '<')
            continue;
        if (!tag())
            break;
        if (is("title") && g_tag[0] != '/' && !(g_has[0] & 4)) {
            text_to(u, LINE - 2, "title");
            put_line(0, 0, u, strlen(u));
            g_has[0] |= 4;
        } else if (is("creator") && g_tag[0] != '/' && !(g_has[0] & 8)) {
            text_to(u, LINE - 2, "creator");
            put_line(1, 0, u, strlen(u));
            g_has[0] |= 8;
        } else if (is("item")) {
            value("href", t, PATH);
            path_of(opf, t, u);
            if (value("properties", t, PATH) && strstr_(t, "nav"))
                strcpy(nav, u);
            value("media-type", t, PATH);
            if (strstr_(t, "dtbncx"))
                strcpy(ncx, u);
            if (strstr_(t, "html") && g_nitem < ITEMS) {
                g_href[g_nitem] = mark(u);
                value("id", t, PATH);
                g_id[g_nitem++] = mark(t);
            }
        } else if (is("itemref") && value("idref", t, PATH)) {
            m = mark(t);
            for (i = 0; i < g_nitem && g_id[i] != m; i++)
                ;
            if (i < g_nitem && g_npart < PARTS)
                g_part[g_npart++] = i;
        }
    }
    if (!g_npart)
        fail("the book has no text", 0);
    g_has[0] = 0;
    memset(u, ' ', LINE);
    u[LINE - 1] = '\n';
    for (k = 0; k < g_npart; k++)
        put_line(3 + k, 0, u, LINE);
    num(g_npart, t);
    put_line(2, 0, t, strlen(t));
    dir_open();                         // where the parts lie
    while ((s = dir_next(&n)) != 0) {
        m = mark(s);
        for (k = 0; k < g_npart; k++)
            if (g_href[g_part[k] & 255] == m) {
                lnum(n.at, 10, t);
                lnum(n.csize, 10, t + 10);
                lnum(n.size, 10, t + 20);
                lnum(n.method, 2, t + 30);
                put_line(3 + k, 0, t, 32);
                g_has[k] |= 2;
            }
    }
    // the contents: <navPoint> <navLabel><text>title</text></navLabel> <content src="file#place"/>, or <a href>title</a>
    if (ncx[0] && entry_of(ncx, &e)) {
        begin(&e);
        u[0] = 0;
        while ((k = get()) >= 0) {
            if (k != '<' || !tag())
                continue;
            if (is("text") && g_tag[0] != '/')
                text_to(u, LINE - 33, "text");
            else if (is("content") && value("src", t, PATH))
                titled(ncx, t, u);
        }
    } else if (nav[0] && entry_of(nav, &e)) {
        begin(&e);
        while ((k = get()) >= 0) {
            if (k != '<' || !tag())
                continue;
            if (is("a") && g_tag[0] != '/' && value("href", t, PATH)) {
                text_to(u, LINE - 33, "a");
                titled(nav, t, u);
            }
        }
    }
}

// ---- -p: a part as text ---------------------------------------------------------------------------------------------
long g_all;                             // so many bytes were made, with those of the pieces before
long g_from;
int g_kind, g_open;                     // what the next line is; 1: a line is begun
int g_sp;                               // a blank is due
int g_style, g_bold, g_slant;           // the letters' style in the file; how deep in <b>, in <i>
int g_pre, g_skip, g_quote, g_list, g_item;     // in <pre>; in what is not text; lists in lists, their numbers
int g_num[6];
char g_stops[512], *g_stop;             // hop's table

void put(const char *s, int n)
{
    int k;
    if (g_all < g_from) {               // (a piece before this one)
        g_all += n;
        if (g_all <= g_from)
            return;
        k = (int)(g_all - g_from);
        s += n - k;
        n = k;
    } else
        g_all += n;
    while (n) {
        k = 256 - g_on;
        if (k > n)
            k = n;
        memcpy(g_ob + g_on, s, k);
        g_on += k;
        s += k;
        n -= k;
        if (g_on == 256)
            oflush();
    }
}

void put1(int c)
{
    if (g_all++ >= g_from)
        oc(c);
}

void line()                             // the line ends, if one is begun
{
    if (g_open) {
        put1('\n');
        g_open = 0;
        if (g_all >= g_from + PIECE) {
            oc(T_MORE);
            oc('\n');
            oflush();
            exit(0);
        }
    }
    g_sp = 0;
}

void letters()                            // text comes: a line begins, or a blank is before it; its style
{
    int w = g_bold ? 1 : g_slant ? 2 : 3;
    if (!g_open) {
        put1(g_kind);
        g_open = 1;
        g_style = 3;
        g_sp = 0;
        if (g_item) {                   // (of a list: its dot or its number)
            if (g_list && g_num[g_list - 1] > 0) {
                char t[8];
                num(g_num[g_list - 1]++, t);
                put(t, strlen(t));
                put(". ", 2);
            } else
                put("- ", 2);
            g_item = 0;
        }
    }
    if (w != g_style) {
        if (g_sp)
            put1(' ');
        g_sp = 0;
        put1(w);
        g_style = w;
    }
    if (g_sp) {
        put1(' ');
        g_sp = 0;
    }
}

void kind()                             // what a line in here is
{
    g_kind = g_pre ? T_PRE : g_quote ? T_QUOTE : T_TEXT;
}

#pragma behind block b_names
const char b_names[] = "p\0div\0h1\0h2\0h3\0h4\0h5\0h6\0li\0blockquote\0tr\0table\0ul\0ol\0dl\0dt\0dd\0pre\0section\0article\0aside\0header\0footer\0figure\0"
                       "figcaption\0nav\0main\0body\0hr\0br\0address\0center\0";

int block(const char *n)                // is it a tag that begins a line? Its number from 1 on
{
    const char *p = b_names;
    for (int k = 1; *p; k++) {
        if (!strcmp(p, n))
            return k;
        p += strlen(p) + 1;
    }
    return 0;
}

enum { B_H1 = 3, B_H6 = 8, B_LI, B_QUOTE, B_TR, B_UL = 13, B_OL, B_PRE = 18, B_HR = 29, B_BR };

void mind(int end, const char *n, int empty)    // a tag: n its name in small letters
{
    int b = block(n);
    if (!strcmp(n, "head") || !strcmp(n, "style") || !strcmp(n, "script") || !strcmp(n, "svg") || !strcmp(n, "math")) {
        if (!empty)
            g_skip = end ? (g_skip ? g_skip - 1 : 0) : g_skip + 1;
        return;
    }
    if (g_skip)
        return;
    if (!b) {
        if (!strcmp(n, "b") || !strcmp(n, "strong"))
            g_bold += empty ? 0 : end ? (g_bold ? -1 : 0) : 1;
        else if (!strcmp(n, "i") || !strcmp(n, "em") || !strcmp(n, "cite"))
            g_slant += empty ? 0 : end ? (g_slant ? -1 : 0) : 1;
        else if ((!strcmp(n, "td") || !strcmp(n, "th")) && end)
            g_sp = g_open;
        else if (!strcmp(n, "img")) {
            letters();
            put("[picture]", 9);
        }
        return;
    }
    if (b == B_BR) {
        if (end)
            return;
        if (!g_open)
            letters();                    // (an empty line)
        line();
        g_kind = g_kind == T_TEXT ? T_BREAK : g_kind;
        return;
    }
    line();
    if (b == B_HR) {
        if (!end) {
            put1(T_RULE);
            g_open = 1;
            line();
        }
        return;
    }
    if (b == B_QUOTE && !empty)
        g_quote += end ? (g_quote ? -1 : 0) : 1;
    if (b == B_PRE && !empty)
        g_pre = !end;
    if ((b == B_UL || b == B_OL) && !empty) {
        if (end)
            g_list -= g_list > 0;
        else if (g_list < 6)
            g_num[g_list++] = b == B_OL;
    }
    if (!(g_item && !end && b <= 2)) {  // (<li><p>: the same line)
        kind();
        g_item = 0;
    }
    if (b == B_LI && !end) {
        g_kind = T_ITEM;
        g_item = 1;
    }
    if (b >= B_H1 && b <= B_H6 && !end)
        g_kind = b < B_H1 + 2 ? T_HEAD : T_SUB;
}

void quick()                            // a tag whose < was read, its attributes passed over
{
    char n[12];
    int k = 0, c, end = 0, last = 0;
    char *p;
    c = get();
    if (c == '!' || c == '?') {
        g_tag[0] = c;
        c = get();
        if (c == '-' && get() == '-') {
            for (k = 0; (c = get()) >= 0 && (c != '>' || k < 2); )
                k = c == '-' ? k + 1 : 0;
            return;
        }
        while (c >= 0 && c != '>')
            c = get();
        return;
    }
    if (c == '/') {
        end = 1;
        c = get();
    }
    if (c <= ' ' || c == '=')           // (no tag: a script's "less than")
        return;
    for (; c > ' ' && c != '>' && c != '/'; c = get())
        if (c == ':')
            k = 0;
        else if (k < 11)
            n[k++] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    n[k] = 0;
    while (c >= 0 && c != '>') {
        last = c;
        if (!g_zn && !more())
            break;
        p = (char *)memchr(g_zp, '>', g_zn);
        if (!p) {
            last = g_zp[g_zn - 1];
            g_zn = 0;
            continue;
        }
        if (p != g_zp)
            last = p[-1];
        g_zn -= p + 1 - g_zp;
        g_zp = p + 1;
        break;
    }
    mind(end, n, last == '/');
}

#pragma behind run hop_code
char *run(char *p, char *end)           // the next byte from p on that is more than a letter of the desktop's, or end
{
    char was = *end;
#ifdef __LINCPC__
    *end = '<';
    p = (char *)desk_call((int)hop_code, (int)p, (int)g_stop, 0, 0, 0);
#else
    while (p < end && !g_stop[*p & 255])
        p++;
#endif
    *end = was;
    return p;
}

void part(Entry *e)
{
    char b[4], *p, *q;
    unsigned cp;
    int c, k, n;
#ifdef __LINCPC__
    g_stop = (char *)(((int)g_stops + 255) & 0xFF00);
#else
    g_stop = g_stops;
#endif
    for (k = 0; k < 256; k++)
        g_stop[k] = k < 32 || k == '<' || k == '&' || k == 127 || (k >= 0xC0 && k != 0xCE && k != 0xCF);
    begin(e);
    kind();
    while (g_zn || more()) {
        p = g_zp;
        q = run(p, p + g_zn);
        g_zn -= q - p;
        g_zp = q;
        if (!g_skip) {
            if (!g_pre && (!g_open || g_sp))    // (blanks at a line's beginning, or after one)
                while (p < q && *p == ' ')
                    p++;
            if (p < q) {
                n = q - p;
                if (!g_pre && q[-1] == ' ') {   // (one at its end: due, not written)
                    while (n && p[n - 1] == ' ')
                        n--;
                    letters();
                    put(p, n);
                    g_sp = 1;
                } else {
                    letters();
                    put(p, n);
                }
            }
        }
        if (!g_zn)
            continue;
        c = get();
        if (c == '<') {
            quick();
            continue;
        }
        if (c <= ' ') {
            if (g_skip)
                continue;
            if (g_pre && c == '\n') {
                if (!g_open)
                    letters();
                line();
            } else if (g_pre && c != '\r') {
                letters();
                put1(' ');
            } else if (g_open)
                g_sp = 1;
            continue;
        }
        cp = '?';
        if (c == '&')
            cp = entity();
        else if (c >= 0xC0) {
            k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            cp = c & (c >= 0xE0 ? 15 : 31);
            while (k-- && (n = get()) >= 0)
                cp = cp << 6 | (n & 63);
            if (c >= 0xF0)
                cp = '?';
        }
        if (g_skip)
            continue;
        k = plain(cp, b);
        if (!k)
            continue;
        if (b[0] == ' ' && !g_pre) {
            g_sp = g_open;
            continue;
        }
        letters();
        put(b, k);
    }
    line();
    oc(T_END);
    oc('\n');
    oflush();
}

int main(int argc, char **argv)
{
    Entry e;
    g_prog = "epub";
    g_notzip = "not a book (.epub)";
    for (int k = 0; k < 3; k++) {
        strcpy(g_tmp[k], "/tmp/.ep0");
        g_tmp[k][8] += k;
        num(getpid(), g_tmp[k] + 9);
    }
    if (argc < 4 || argv[1][0] != '-' || (argv[1][1] == 'p' && argc < 9)) {
        os("usage: epub -i FILE OUT | -p FILE AT CSIZE SIZE METHOD PIECE OUT\n");
        oflush();
        return 2;
    }
    g_file = argv[2];
    g_zfd = open(g_file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot read", g_file);
    g_info = open(argv[argc - 1], O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_info < 0)
        fail("cannot write", argv[argc - 1]);
    if (argv[1][1] == 'i')
        info();
    else {
        e.at = atol(argv[3]);
        e.csize = atol(argv[4]);
        e.size = atol(argv[5]);
        e.method = atoi(argv[6]);
        g_from = (long)atoi(argv[7]) * PIECE;
        g_ofd = g_info;
        part(&e);
    }
    close(g_info);
    for (int k = 0; k < 3; k++)
        unlink(g_tmp[k]);
    return 0;
}
