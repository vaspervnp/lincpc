// xlsx.cpp - xlsx: the cells of a spreadsheet (.xlsx, Office Open XML) as lines of text, and back
// (plan item 96; Spreadsheet, calc.cpp, opens and saves through it)
//
//      xlsx file.xlsx [cells]          the first sheet's cells, one a line, to cells or the output
//      xlsx -w cells file.xlsx         a workbook of one sheet from such lines
//
//      on the PC:   tools/lcc.py sdk/desk/xlsx.cpp -o XLSX --pages 40
//
// A line is the cell's name, a TAB, and what was typed into it: a number (12.5), a formula
// (=SUM(A1:A3)), or text; text that would read as one of those starts with ' ('=x, '12). A formula
// may have a third field, its value, which the workbook keeps beside it: read when the workbook has
// it, written when the line has it (a reader that does not compute shows that; Excel and LibreOffice
// compute again, calcPr fullCalcOnLoad).
//
// Read: the zip's directory, then xl/sharedStrings.xml and the first sheet, each inflated into a
// file of /tmp (a window of 4K here; a copy from further back reads the file) and read from there as
// XML: strings (<si>, their <t>, rich text or not), cells (<c r t>, <f>, <v>, <is>). What is left
// aside: styles, dates (they are numbers), more sheets, merged cells; a shared formula's other cells
// keep their values. Written: the parts a workbook needs and nothing more, stored (not compressed).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#ifdef __LINCPC__
#pragma everypart zs os fail attr text_out
#endif

void SEEK(int fd, unsigned p)
{
#ifdef __LINCPC__
    lseek(fd, p);
#else
    lseek(fd, p, SEEK_SET);
#endif
}

char *num(int n, char *s)               // n in decimal (n >= 0)
{
    char b[8];
    int k = 0;
    do
        b[k++] = '0' + n % 10;
    while (n /= 10);
    for (int i = 0; i < k; i++)
        s[i] = b[k - 1 - i];
    s[k] = 0;
    return s;
}

int hex(const char *s)
{
    int v = 0;
    for (; *s; s++)
        v = v * 16 + (*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

// ---------------------------------------------------------------- output, errors
char g_ob[256];
int g_on, g_ofd = 1;

void oflush()
{
    if (g_on)
        write(g_ofd, g_ob, g_on);
    g_on = 0;
}

void oc(int c)
{
    if (g_on == 256)
        oflush();
    g_ob[g_on++] = c;
}

void os(const char *s)
{
    while (*s)
        oc(*s++);
}

char g_tmp[3][24];                      // the files of /tmp: what was inflated (a ring), the strings,
                                        // where each starts

void fail(const char *a, const char *b)
{
    oflush();
    write(2, "xlsx: ", 6);
    write(2, a, strlen(a));
    if (b) {
        write(2, ": ", 2);
        write(2, b, strlen(b));
    }
    write(2, "\n", 1);
    for (int i = 0; i < 3; i++)
        unlink(g_tmp[i]);
    exit(1);
}

unsigned get2(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

void put2(char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

// ---------------------------------------------------------------- inflate (RFC 1951)
int g_zfd;                              // the zip
char g_ib[128];
int g_ip, g_in;
unsigned g_left;                        // bytes of the entry not yet read
unsigned g_bb;                          // bits not yet used, from bit 0
int g_bc;

int zbyte()
{
    if (g_ip == g_in) {
        if (!g_left)
            fail("a part of the file ends early", 0);
        int n = g_left < 128 ? g_left : 128;
        g_in = read(g_zfd, g_ib, n);
        if (g_in <= 0)
            fail("cannot read the file", 0);
        g_left -= g_in;
        g_ip = 0;
    }
    return g_ib[g_ip++] & 255;
}

int bits(int n)                         // n bits (up to 8), first bit lowest
{
    while (g_bc < n) {
        g_bb |= zbyte() << g_bc;
        g_bc += 8;
    }
    int v = g_bb & ((1 << n) - 1);
    g_bb >>= n;
    g_bc -= n;
    return v;
}

int bitsw(int n)                        // up to 16
{
    if (n <= 8)
        return bits(n);
    int lo = bits(8);
    return lo | bits(n - 8) << 8;
}

// What is inflated goes to the reader of XML as it comes (ibyte). A copy from not too far back
// is taken from g_win; from further (deflate goes 32K back) from a file of 32K that keeps what
// came, in a ring.
enum { WIN = 4096, RING = 32768 };
char g_win[WIN];                        // the last WIN bytes put out
unsigned g_out;                         // bytes put out (counting on past 64K)
unsigned g_done;                        // of them, written to the ring's file
int g_big;                              // more than 64K came
int g_xfd = -1;                         // the ring's file (once it is needed)
char g_far[258];                        // a copy from the file
int g_clen, g_cfar;                     // a copy under way: bytes left; from g_far (its next)
unsigned g_cdist;

void wflush()
{
    if (g_xfd < 0)
        g_xfd = open(g_tmp[0], O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_xfd < 0)
        fail("cannot write", g_tmp[0]);
    while (g_done != g_out) {
        unsigned at = g_done & (WIN - 1);
        unsigned n = g_out - g_done;
        if (n > WIN - at)
            n = WIN - at;
        unsigned r = g_done & (RING - 1);
        if (n > RING - r)
            n = RING - r;
        SEEK(g_xfd, r);
        write(g_xfd, g_win + at, n);
        g_done += n;
    }
}

int outb(int c)
{
    g_win[g_out++ & (WIN - 1)] = c;
    if ((g_out & 1023) == 0) {          // (a part shorter than the window needs no file)
        if (g_out >= WIN - 1024 || g_big)
            wflush();
        if (!g_out)
            g_big = 1;
    }
    return c & 255;
}

void copy(unsigned dist, int len)
{
    if (!g_big && dist > g_out)
        fail("the file is damaged (a distance)", 0);
    g_clen = len;
    g_cdist = dist;
    g_cfar = -1;
    if (dist > WIN - 1024) {            // from the file
        wflush();
        unsigned r = (g_out - dist) & (RING - 1);
        int n = len;
        if (n > (int)(RING - r))
            n = RING - r;
        SEEK(g_xfd, r);
        read(g_xfd, g_far, n);
        if (n < len) {
            SEEK(g_xfd, 0);
            read(g_xfd, g_far + n, len - n);
        }
        g_cfar = 0;
    }
}

struct Huff {
    short count[16];
    unsigned fast[256];                 // the next 8 bits: the symbol + 1 | its length << 12, 0 longer
    short sym[288];                     // (the distances' table has 32 of them: a Dist)
};
struct Dist {
    short count[16];
    unsigned fast[256];
    short sym[32];
};
Huff g_lh;
Dist g_dhd;
#define g_dh ((Huff *)&g_dhd)

void build(Huff *h, const char *len, int n)
{
    short offs[16];
    for (int i = 0; i < 16; i++)
        h->count[i] = 0;
    for (int i = 0; i < n; i++)
        h->count[len[i] & 15]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++)
        offs[i + 1] = offs[i] + h->count[i];
    for (int i = 0; i < n; i++)
        if (len[i])
            h->sym[offs[len[i] & 15]++] = i;
    for (int i = 0; i < 256; i++)
        h->fast[i] = 0;        // the codes of up to 8 bits, looked up at once
    int code = 0, index = 0;
    for (int l = 1; l <= 8; l++) {
        int cnt = h->count[l];
        for (int i = 0; i < cnt; i++) {
            int c = code + i, r = 0;    // (the code's bits come first bit first)
            for (int b = 0; b < l; b++)
                r |= ((c >> b) & 1) << (l - 1 - b);
            unsigned e = (h->sym[index + i] + 1) | l << 12;
            for (int k = r; k < 256; k += 1 << l)
                h->fast[k] = e;
        }
        index += cnt;
        code = (code + cnt) << 1;
    }
}

int decode(Huff *h)
{
    while (g_bc <= 8 && (g_ip < g_in || g_left)) {
        g_bb |= zbyte() << g_bc;
        g_bc += 8;
    }
    if (g_bc >= 8) {
        unsigned e = h->fast[g_bb & 255];
        if (e) {
            int l = e >> 12;
            g_bb >>= l;
            g_bc -= l;
            return (e & 0x1FF) - 1;
        }
    }
    int code = 0, first = 0, index = 0;
    short *cnt = h->count + 1;
    for (int len = 1; len < 16; len++) {
        if (!g_bc) {
            g_bb = zbyte();
            g_bc = 8;
        }
        code |= g_bb & 1;
        g_bb >>= 1;
        g_bc--;
        int count = *cnt++;
        if (code - count < first)
            return h->sym[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    fail("the file is damaged (a code)", 0);
    return 0;
}

const short c_lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                            35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const char c_lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                          3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
const unsigned c_dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                               257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                               8193, 12289, 16385, 24577 };
const char c_dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                          7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
const char c_order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

char g_len[320];

void fixed()
{
    int i = 0;
    for (; i < 144; i++)
        g_len[i] = 8;
    for (; i < 256; i++)
        g_len[i] = 9;
    for (; i < 280; i++)
        g_len[i] = 7;
    for (; i < 288; i++)
        g_len[i] = 8;
    build(&g_lh, g_len, 288);
    for (i = 0; i < 30; i++)
        g_len[i] = 5;
    build(g_dh, g_len, 30);
}

void dynamic()
{
    int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
    if (nlen > 286 || ndist > 30)
        fail("the file is damaged (a table)", 0);
    for (int i = 0; i < 19; i++)
        g_len[(int)c_order[i]] = i < ncode ? bits(3) : 0;
    build(&g_lh, g_len, 19);
    int i = 0;
    while (i < nlen + ndist) {
        int s = decode(&g_lh);
        if (s < 16)
            g_len[i++] = s;
        else {
            int v = 0, n;
            if (s == 16) {
                if (!i)
                    fail("the file is damaged (a repeat)", 0);
                v = g_len[i - 1];
                n = 3 + bits(2);
            } else if (s == 17)
                n = 3 + bits(3);
            else
                n = 11 + bits(7);
            if (i + n > nlen + ndist)
                fail("the file is damaged (a repeat)", 0);
            while (n--)
                g_len[i++] = v;
        }
    }
    build(&g_lh, g_len, nlen);
    build(g_dh, g_len + nlen, ndist);
}

int g_block = -1;                       // the block: -1 none yet, 0 stored, 1 codes; g_stored: its bytes left
int g_last;
unsigned g_stored;

int ibyte()                             // the next byte inflated, -1 at the end
{
    for (;;) {
        if (g_clen) {
            g_clen--;
            if (g_cfar >= 0)
                return outb(g_far[g_cfar++]);
            return outb(g_win[(g_out - g_cdist) & (WIN - 1)]);
        }
        if (g_block == 1) {
            int s = decode(&g_lh);
            if (s < 256)
                return outb(s);
            if (s > 256) {
                s -= 257;
                if (s >= 29)
                    fail("the file is damaged (a length)", 0);
                int len = c_lbase[s] + bits(c_lext[s]);
                int d = decode(g_dh);
                if (d >= 30)
                    fail("the file is damaged (a distance)", 0);
                copy(c_dbase[d] + bitsw(c_dext[d]), len);
                continue;
            }
            g_block = -1;
        } else if (g_block == 0) {
            if (g_stored) {
                g_stored--;
                return outb(g_bc ? bits(8) : zbyte());
            }
            g_block = -1;
        }
        if (g_last)                     // the next block
            return -1;
        g_last = bits(1);
        int type = bits(2);
        if (type == 0) {                // to a whole byte (bytes read ahead stay)
            g_bb >>= g_bc & 7;
            g_bc -= g_bc & 7;
            g_stored = bits(8);
            g_stored |= bits(8) << 8;
            bits(8);
            bits(8);
            g_block = 0;
        } else if (type == 1) {
            fixed();
            g_block = 1;
        } else if (type == 2) {
            dynamic();
            g_block = 1;
        } else
            fail("the file is damaged (a block)", 0);
    }
}

// ---------------------------------------------------------------- the zip's directory
struct Entry {
    unsigned at, csize, size;
    int method;
};
Entry g_ss, g_sheet;
const char *g_file;

int fstat_(struct stat *st)
{
    return stat(g_file, st);
}                    // xl/sharedStrings.xml and the sheet (method -1: none)
char g_sheetname[64];

int pre(const char *s, const char *p)
{
    while (*p)
        if (*s++ != *p++)
            return 0;
    return 1;
}

void directory()
{
    char b[300];
    struct stat st;
    if (fstat_(&st))
        fail("cannot read the file", 0);
    unsigned size = st.st_size;
    unsigned from = size > 280 ? size - 280 : 0;
    SEEK(g_zfd, from);
    int n = read(g_zfd, b, 280);
    int i = n - 22;
    while (i >= 0 && !(b[i] == 'P' && b[i + 1] == 'K' && b[i + 2] == 5 && b[i + 3] == 6))
        i--;
    if (i < 0)
        fail("not a workbook (no zip directory)", 0);
    int count = get2(b + i + 10);
    if (get2(b + i + 18) || get2(b + i + 14))
        fail("too large", 0);
    unsigned at = get2(b + i + 16);
    g_ss.method = g_sheet.method = -1;
    while (count--) {
        SEEK(g_zfd, at);
        if (read(g_zfd, b, 46) != 46 || b[0] != 'P' || b[1] != 'K' || b[2] != 1 || b[3] != 2)
            fail("the zip directory is damaged", 0);
        Entry e;
        e.method = get2(b + 10);
        e.csize = get2(b + 20);
        e.size = get2(b + 24);
        if (get2(b + 22))
            fail("too large", 0);
        e.at = get2(b + 42);
        int nl = get2(b + 28);
        at += 46 + nl + get2(b + 30) + get2(b + 32);
        char name[64];
        int k = nl < 63 ? nl : 63;
        read(g_zfd, name, k);
        name[k] = 0;
        if (!strcmp(name, "xl/sharedStrings.xml"))
            g_ss = e;
        else if (pre(name, "xl/worksheets/sheet") && !strchr(name + 14, '/')) {
            // the first sheet: sheet1.xml, or the lowest number
            if (g_sheet.method == -1 || atoi(name + 19) < atoi(g_sheetname + 19)) {
                g_sheet = e;
                strcpy(g_sheetname, name);
            }
        }
    }
    if (g_sheet.method == -1)
        fail("no sheet in the workbook", 0);
}

int g_stream;                           // 1: the XML comes from the entry (ibyte), 0: from g_rfd

void open_entry(Entry *e)               // the entry is read from now on, inflated
{
    char h[30];
    SEEK(g_zfd, e->at);
    if (read(g_zfd, h, 30) != 30 || h[0] != 'P' || h[1] != 'K' || h[2] != 3 || h[3] != 4)
        fail("the zip is damaged", 0);
    SEEK(g_zfd, e->at + 30 + get2(h + 26) + get2(h + 28));
    g_left = e->csize;
    g_ip = g_in = 0;
    g_bb = 0;
    g_bc = 0;
    g_out = g_done = 0;
    g_big = 0;
    g_clen = 0;
    g_last = 0;
    g_block = -1;
    if (e->method == 0) {
        g_block = 0;
        g_last = 1;
        g_stored = e->csize;
    } else if (e->method != 8)
        fail("a part is compressed in a way not known here", 0);
    g_stream = 1;
}

// ---------------------------------------------------------------- XML
int g_rfd;
char g_rb[256];
int g_rp, g_rn;

int rbyte()                             // -1 at the end
{
    if (g_stream)
        return ibyte();
    if (g_rp == g_rn) {
        g_rn = read(g_rfd, g_rb, 256);
        g_rp = 0;
        if (g_rn <= 0) {
            g_rn = 0;
            return -1;
        }
    }
    return g_rb[g_rp++] & 255;
}

char g_tag[24];                         // the tag just read: its name (without a prefix), "/name" for an end
int g_empty;                            // <tag/>
char g_an[4][8], g_av[4][16];           // its first attributes (r, t, ...)
int g_na;

int text_char(int c)                    // an entity read after its &: the character
{
    char e[8];
    int n = 0;
    while ((c = rbyte()) >= 0 && c != ';' && n < 7)
        e[n++] = c;
    e[n] = 0;
    if (!strcmp(e, "amp"))
        return '&';
    if (!strcmp(e, "lt"))
        return '<';
    if (!strcmp(e, "gt"))
        return '>';
    if (!strcmp(e, "quot"))
        return '"';
    if (!strcmp(e, "apos"))
        return '\'';
    if (e[0] == '#') {
        int v = e[1] == 'x' ? hex(e + 2) : atoi(e + 1);
        return v > 0 && v < 256 ? v : '?';
    }
    return '?';
}

// the text up to the next tag (at most n - 1 characters kept in s, entities read), then the tag:
// 0 at the end of the file
int next(char *s, int n)
{
    int k = 0, c;
    while ((c = rbyte()) >= 0 && c != '<') {
        if (c == '&')
            c = text_char(c);
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
        if (s && k < n - 1)
            s[k++] = c;
    }
    if (s)
        s[k] = 0;
    if (c < 0)
        return 0;
    k = 0;
    g_na = 0;
    g_empty = 0;
    c = rbyte();
    if (c == '?' || c == '!') {         // <?xml ...?>, <!-- -->: passed over
        while ((c = rbyte()) >= 0 && c != '>')
            ;
        g_tag[0] = '?';
        g_tag[1] = 0;
        return 1;
    }
    while (c >= 0 && c != '>' && c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '/') {
        if (c == ':')
            k = 0;                      // x:c is c
        else if (k < 23)
            g_tag[k++] = c;
        c = rbyte();
    }
    if (c == '/' && !k) {               // </c>
        g_tag[k++] = '/';
        while ((c = rbyte()) >= 0 && c != '>')
            if (c == ':')
                k = 1;
            else if (k < 23)
                g_tag[k++] = c;
    }
    g_tag[k] = 0;
    while (c >= 0 && c != '>') {        // the attributes
        if (c == '/')
            g_empty = 1;
        else if (c > ' ') {
            char nm[8];
            int a = 0;
            while (c >= 0 && c != '=' && c > ' ' && c != '>') {
                if (c == ':')
                    a = 0;
                else if (a < 7)
                    nm[a++] = c;
                c = rbyte();
            }
            nm[a] = 0;
            while (c >= 0 && c != '"' && c != '\'' && c != '>')
                c = rbyte();
            if (c == '>')
                break;
            int q = c, v = 0;
            char *val = g_na < 4 ? g_av[g_na] : 0;
            while ((c = rbyte()) >= 0 && c != q)
                if (val && v < 15)
                    val[v++] = c;
            if (val) {
                val[v] = 0;
                strcpy(g_an[g_na++], nm);
            }
        }
        c = rbyte();
    }
    return 1;
}

const char *attr(const char *name)
{
    for (int i = 0; i < g_na; i++)
        if (!strcmp(g_an[i], name))
            return g_av[i];
    return "";
}

// ---------------------------------------------------------------- reading a workbook
enum { TMAX = 128 };
int g_ns;
char g_t[TMAX], g_f[TMAX], g_v[TMAX];

void strings()                          // sharedStrings.xml: each <si>'s text, one after the other
{
    open_entry(&g_ss);
    int sfd = open(g_tmp[1], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int ofd = open(g_tmp[2], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (sfd < 0 || ofd < 0)
        fail("cannot write", g_tmp[1]);
    char w[2];
    g_ofd = sfd;
    unsigned at = 0;
    int in_t = 0, in_ph = 0;
    while (next(g_t, TMAX)) {
        if (in_t && !in_ph) {           // the text of a <t>
            for (char *p = g_t; *p; p++, at++)
                oc(*p);
        }
        if (!strcmp(g_tag, "si")) {
            put2(w, at);
            write(ofd, w, 2);
            g_ns++;
        } else if (!strcmp(g_tag, "t"))
            in_t = !g_empty;
        else if (!strcmp(g_tag, "/t"))
            in_t = 0;
        else if (!strcmp(g_tag, "rPh"))
            in_ph = 1;
        else if (!strcmp(g_tag, "/rPh"))
            in_ph = 0;
    }
    put2(w, at);
    write(ofd, w, 2);
    close(ofd);
    oflush();
    close(sfd);
    g_ofd = 1;
}

void shared(int i, char *s)             // shared string i into s (TMAX)
{
    s[0] = 0;
    if (i < 0 || i >= g_ns)
        return;
    char w[4];
    int fd = open(g_tmp[2], O_RDONLY, 0);
    if (fd < 0)
        return;
    SEEK(fd, 2 * i);
    read(fd, w, 4);
    close(fd);
    unsigned n = get2(w + 2) - get2(w);
    if (n > TMAX - 1)
        n = TMAX - 1;
    fd = open(g_tmp[1], O_RDONLY, 0);
    if (fd < 0)
        return;
    SEEK(fd, get2(w));
    n = read(fd, s, n);
    s[n > 0 ? n : 0] = 0;
    close(fd);
}

int number(const char *s)               // the whole of s is a number
{
    const char *p = s;
    if (*p == '-' || *p == '+')
        p++;
    int d = 0;
    while (*p >= '0' && *p <= '9')
        p++, d++;
    if (*p == '.')
        for (p++; *p >= '0' && *p <= '9'; p++)
            d++;
    if (!d)
        return 0;
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '-' || *p == '+')
            p++;
        if (*p < '0' || *p > '9')
            return 0;
        while (*p >= '0' && *p <= '9')
            p++;
    }
    return !*p;
}

void text_out(const char *s)            // text as a cell's input: ' before what would read otherwise
{
    if (*s == '=' || *s == '\'' || number(s) || !strcmp(s, "TRUE") || !strcmp(s, "FALSE"))
        oc('\'');
    os(s);
}

void sheet()
{
    open_entry(&g_sheet);
    char ref[16], type[16];
    int row = 0, col = 0;
    int where = 0;                      // 1 <f>, 2 <v>, 3 <t> of <is>
    g_f[0] = g_v[0] = g_t[0] = 0;
    char *buf = g_t;
    while (next(buf, TMAX)) {
        if (where == 1)
            strcpy(g_f, g_t);
        else if (where == 2)
            strcpy(g_v, g_t);
        else if (where == 3 && strlen(g_v) + strlen(g_t) < TMAX)
            strcat(g_v, g_t);
        where = 0;
        if (!strcmp(g_tag, "row")) {
            const char *r = attr("r");
            row = *r ? atoi(r) : row + 1;
            col = 0;
        } else if (!strcmp(g_tag, "c")) {
            strcpy(ref, attr("r"));
            strcpy(type, attr("t"));
            if (!ref[0]) {              // no name: the one after the last
                ref[0] = 'A' + col;
                ref[1] = 0;
                if (col > 25) {
                    ref[0] = 'A' + col / 26 - 1;
                    ref[1] = 'A' + col % 26;
                    ref[2] = 0;
                }
                num(row, ref + strlen(ref));
            }
            {
                int c = 0;
                for (char *p = ref; *p >= 'A' && *p <= 'Z'; p++)
                    c = c * 26 + *p - 'A' + 1;
                col = c;
            }
            g_f[0] = g_v[0] = 0;
            if (g_empty)
                continue;
        } else if (!strcmp(g_tag, "f"))
            where = g_empty ? 0 : 1;
        else if (!strcmp(g_tag, "v"))
            where = g_empty ? 0 : 2;
        else if (!strcmp(g_tag, "t"))
            where = g_empty ? 0 : 3;
        else if (!strcmp(g_tag, "/c")) {
            const char *in = g_v;       // what goes out: a formula, a value, text (' before)
            int text = 0;
            if (g_f[0])
                in = 0;
            else if (!strcmp(type, "s")) {
                shared(atoi(g_v), g_t);
                in = g_t;
                text = 1;
            } else if (!strcmp(type, "b"))
                in = atoi(g_v) ? "TRUE" : "FALSE";
            else if (!strcmp(type, "inlineStr") || !strcmp(type, "str") || !strcmp(type, "e"))
                text = 1;
            if (!in || *in) {
                os(ref);
                oc('\t');
                if (!in) {
                    oc('=');
                    os(g_f);
                    if (g_v[0]) {       // its value, as the workbook keeps it
                        oc('\t');
                        os(!strcmp(type, "b") ? (atoi(g_v) ? "TRUE" : "FALSE") : g_v);
                    }
                } else if (text)
                    text_out(in);
                else
                    os(in);
                oc('\n');
            }
            g_f[0] = g_v[0] = 0;
        }
    }
}

int readbook(const char *file, const char *to)
{
    g_file = file;
    g_zfd = open(file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot open", file);
    directory();
    if (to) {
        g_ofd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (g_ofd < 0)
            fail("cannot write", to);
    }
    if (g_ss.method != -1) {
        int o = g_ofd;
        strings();
        g_ofd = o;
    }
    sheet();
    close(g_zfd);
    if (g_xfd >= 0)
        close(g_xfd);
    g_stream = 0;
    oflush();
    if (to)
        close(g_ofd);
    for (int i = 0; i < 3; i++)
        unlink(g_tmp[i]);
    return 0;
}

// ---------------------------------------------------------------- writing a workbook
unsigned long c_crc[16];                // CRC-32 a nibble at a time
unsigned long g_crc;
unsigned g_size, g_pos;                 // the entry's size; where the zip is
int g_wfd;
enum { NENT = 5 };
struct Put {
    unsigned at, size;
    unsigned long crc;
};
Put g_put[NENT];
const char *c_names[NENT] = { "[Content_Types].xml", "_rels/.rels", "xl/workbook.xml",
                              "xl/_rels/workbook.xml.rels", "xl/worksheets/sheet1.xml" };

void crc_init()
{
    for (int i = 0; i < 16; i++) {
        unsigned long c = i;
        for (int k = 0; k < 4; k++)
            c = c & 1 ? (c >> 1) ^ 0xEDB88320UL : c >> 1;
        c_crc[i] = c;
    }
}

void zc(int c)                          // a byte of the entry
{
    unsigned long x = g_crc ^ (c & 255);
    x = c_crc[x & 15] ^ (x >> 4);
    g_crc = c_crc[x & 15] ^ (x >> 4);
    g_size++;
    oc(c);
}

void zs(const char *s)
{
    while (*s)
        zc(*s++);
}

void zesc(const char *s)                // text, its & < > " written as XML wants them
{
    for (; *s; s++)
        if (*s == '&')
            zs("&amp;");
        else if (*s == '<')
            zs("&lt;");
        else if (*s == '>')
            zs("&gt;");
        else if (*s == '"')
            zs("&quot;");
        else
            zc(*s);
}

void header(char *h, int k)             // a local header's 30 bytes (its sizes and CRC from g_put)
{
    memset(h, 0, 30);
    h[0] = 'P';
    h[1] = 'K';
    h[2] = 3;
    h[3] = 4;
    h[4] = 20;
    put2(h + 10, 0);                    // 00:00
    put2(h + 12, (46 << 9) | (1 << 5) | 1);     // 2026-01-01
    put2(h + 14, (unsigned)g_put[k].crc);
    put2(h + 16, (unsigned)(g_put[k].crc >> 16));
    put2(h + 18, g_put[k].size);
    put2(h + 22, g_put[k].size);
    put2(h + 26, strlen(c_names[k]));
}

void begin(int k)
{
    char h[30];
    oflush();
    g_put[k].at = g_pos;
    g_put[k].size = 0;
    g_put[k].crc = 0;
    header(h, k);
    write(g_wfd, h, 30);
    os(c_names[k]);
    g_pos += 30 + strlen(c_names[k]);
    g_crc = 0xFFFFFFFFUL;
    g_size = 0;
}

void end(int k)
{
    char h[30];
    oflush();
    g_put[k].crc = g_crc ^ 0xFFFFFFFFUL;
    g_put[k].size = g_size;
    header(h, k);
    SEEK(g_wfd, g_put[k].at);
    write(g_wfd, h, 30);
    g_pos += g_size;
    SEEK(g_wfd, g_pos);
}

const char c_xml[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
const char c_main[] = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
const char c_rel[] = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
const char c_pkg[] = "http://schemas.openxmlformats.org/package/2006/";
const char c_ct[] = "application/vnd.openxmlformats-";

#define g_line g_win                     // (writing: the window is free)

int line(int fd)                        // a line of the cells into g_line: 0 at the end
{
    int n = 0, c;
    while ((c = rbyte()) >= 0 && c != '\n')
        if (c != '\r' && n < 299)
            g_line[n++] = c;
    g_line[n] = 0;
    return c >= 0 || n;
}

void cells(const char *from)            // sheet1.xml from the lines of from
{
    g_rfd = open(from, O_RDONLY, 0);
    if (g_rfd < 0)
        fail("cannot open", from);
    g_rp = g_rn = 0;
    zs(c_xml);
    zs("<worksheet xmlns=\"");
    zs(c_main);
    zs("\"><sheetData>");
    int row = 0;
    char nb[8];
    while (line(g_rfd)) {
        char *in = strchr(g_line, '\t');
        if (!in || in == g_line)
            continue;
        *in++ = 0;
        char *val = strchr(in, '\t');
        if (val)
            *val++ = 0;
        char *p = g_line;
        while (*p >= 'A' && *p <= 'Z')
            p++;
        int r = atoi(p);
        if (p == g_line || r <= 0)
            continue;
        if (r != row) {
            if (row)
                zs("</row>");
            row = r;
            zs("<row r=\"");
            zs(num(r, nb));
            zs("\">");
        }
        zs("<c r=\"");
        zs(g_line);
        if (*in == '=') {               // a formula, with its value if it came
            if (val && *val && !number(val))
                zs(*val == '#' ? "\" t=\"e" : "\" t=\"str");
            zs("\"><f>");
            zesc(in + 1);
            zs("</f>");
            if (val && *val) {
                zs("<v>");
                zesc(val);
                zs("</v>");
            }
        } else if (number(in)) {
            zs("\"><v>");
            zs(in);
            zs("</v>");
        } else if (!strcmp(in, "TRUE") || !strcmp(in, "FALSE")) {
            zs("\" t=\"b\"><v>");
            zs(*in == 'T' ? "1" : "0");
            zs("</v>");
        } else {
            if (*in == '\'')
                in++;
            zs("\" t=\"inlineStr\"><is><t xml:space=\"preserve\">");
            zesc(in);
            zs("</t></is>");
        }
        zs("</c>");
    }
    if (row)
        zs("</row>");
    zs("</sheetData></worksheet>");
    close(g_rfd);
}

int writebook(const char *from, const char *file)
{
    crc_init();
    g_wfd = open(file, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (g_wfd < 0)
        fail("cannot write", file);
    g_ofd = g_wfd;
    g_pos = 0;
    begin(0);
    zs(c_xml);
    zs("<Types xmlns=\"");
    zs(c_pkg);
    zs("content-types\"><Default Extension=\"rels\" ContentType=\"");
    zs(c_ct);
    zs("package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
       "<Override PartName=\"/xl/workbook.xml\" ContentType=\"");
    zs(c_ct);
    zs("officedocument.spreadsheetml.sheet.main+xml\"/>"
       "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"");
    zs(c_ct);
    zs("officedocument.spreadsheetml.worksheet+xml\"/></Types>");
    end(0);
    begin(1);
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\"><Relationship Id=\"rId1\" Type=\"");
    zs(c_rel);
    zs("/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    end(1);
    begin(2);
    zs(c_xml);
    zs("<workbook xmlns=\"");
    zs(c_main);
    zs("\" xmlns:r=\"");
    zs(c_rel);
    zs("\"><sheets><sheet name=\"Sheet1\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
       "<calcPr fullCalcOnLoad=\"1\"/></workbook>");
    end(2);
    begin(3);
    zs(c_xml);
    zs("<Relationships xmlns=\"");
    zs(c_pkg);
    zs("relationships\"><Relationship Id=\"rId1\" Type=\"");
    zs(c_rel);
    zs("/worksheet\" Target=\"worksheets/sheet1.xml\"/></Relationships>");
    end(3);
    begin(4);
    cells(from);
    end(4);
    unsigned cd = g_pos, cdsize = 0;    // the directory
    for (int k = 0; k < NENT; k++) {
        char h[46];
        header(h + 16, k);              // the same fields, 16 bytes on
        memset(h, 0, 16);
        h[0] = 'P';
        h[1] = 'K';
        h[2] = 1;
        h[3] = 2;
        h[4] = 20;
        h[6] = 20;
        char l[20];
        memcpy(l, h + 16 + 6, 20);      // flags ... name length
        memcpy(h + 8, l, 20);
        memset(h + 28, 0, 18);
        put2(h + 28, strlen(c_names[k]));
        put2(h + 42, g_put[k].at);
        write(g_wfd, h, 46);
        os(c_names[k]);
        oflush();
        cdsize += 46 + strlen(c_names[k]);
    }
    char e[22];
    memset(e, 0, 22);
    e[0] = 'P';
    e[1] = 'K';
    e[2] = 5;
    e[3] = 6;
    put2(e + 8, NENT);
    put2(e + 10, NENT);
    put2(e + 12, cdsize);
    put2(e + 16, cd);
    write(g_wfd, e, 22);
    close(g_wfd);
    return 0;
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 3; i++) {
        strcpy(g_tmp[i], "/tmp/xlsx");
        num(getpid(), g_tmp[i] + 9);
        strcat(g_tmp[i], i == 0 ? ".x" : i == 1 ? ".s" : ".o");
    }
    if (argc == 4 && !strcmp(argv[1], "-w"))
        return writebook(argv[2], argv[3]);
    if (argc == 2 || argc == 3)
        return readbook(argv[1], argc == 3 ? argv[2] : 0);
    fail("xlsx file.xlsx [cells]  or  xlsx -w cells file.xlsx", 0);
    return 1;
}
