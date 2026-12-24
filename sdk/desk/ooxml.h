// ooxml.h - what xlsx and docx share (sdk/desk, plan items 96 and 97): a zip's directory and its
// parts inflated as they are read (RFC 1951), XML read as it comes, and a zip of stored parts
// written with their CRCs.
//
// After including this the program defines found(name, entry), which directory() calls for each
// part of the zip, and tchar(c), which takes each character of text while g_emit is set; it sets
// g_prog (its name, for errors), g_notzip (what fail says when there is no zip directory) and g_tmp
// (three files of /tmp: the first is inflate's ring). With OO_TARGET an attribute Target (of a
// relationship) is kept whole, in g_target.
#include "unzip.h"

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
#ifdef OO_TARGET
char g_target[128];                     // an attribute Target, whole
#endif
int g_emit;                             // 1: text goes to tchar(c), not to next's s
void tchar(int c);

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
        if (g_emit)
            tchar(c);
        else if (s && k < n - 1)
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
#ifdef OO_TARGET
            if (!strcmp(nm, "Target")) {
                while ((c = rbyte()) >= 0 && c != q) {
                    if (c == '&')
                        c = text_char(c);
                    if (v < 127)
                        g_target[v++] = c;
                }
                g_target[v] = 0;
                c = rbyte();
                continue;
            }
#endif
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

const char *attr(const char *name)      // (names are kept to 7 characters: abstractNumId is abstrac)
{
    for (int i = 0; i < g_na; i++) {
        int k = 0;
        while (k < 7 && name[k] && g_an[i][k] == name[k])
            k++;
        if (!g_an[i][k] && (k == 7 || !name[k]))
            return g_av[i];
    }
    return "";
}

// ---------------------------------------------------------------- writing a zip of stored parts
unsigned long c_crc[16];                // CRC-32 a nibble at a time
unsigned long g_crc;
unsigned g_size, g_pos;                 // the part's size; where the zip is
int g_wfd;
#ifndef OO_PARTS
enum { NPUT = 6 };                      // (OO_PARTS: more)
#else
enum { NPUT = OO_PARTS };
#endif
struct Put {
    unsigned at, size;
    unsigned long crc;
    const char *name;
};
Put g_put[NPUT];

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
    put2(h + 26, strlen(g_put[k].name));
}

void begin(int k, const char *name)     // part k, called name, from here on
{
    char h[30];
    oflush();
    g_put[k].at = g_pos;
    g_put[k].size = 0;
    g_put[k].crc = 0;
    g_put[k].name = name;
    header(h, k);
    write(g_wfd, h, 30);
    os(name);
    g_pos += 30 + strlen(name);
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

void zip_open(const char *file)         // the zip's parts go to file
{
    crc_init();
    g_wfd = open(file, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (g_wfd < 0)
        fail("cannot write", file);
    g_ofd = g_wfd;
    g_pos = 0;
}

void zip_close(int nent)                // the directory of parts 0 .. nent-1, and the end
{
    unsigned cd = g_pos, cdsize = 0;
    for (int k = 0; k < nent; k++) {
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
        put2(h + 28, strlen(g_put[k].name));
        put2(h + 42, g_put[k].at);
        write(g_wfd, h, 46);
        os(g_put[k].name);
        oflush();
        cdsize += 46 + strlen(g_put[k].name);
    }
    char e[22];
    memset(e, 0, 22);
    e[0] = 'P';
    e[1] = 'K';
    e[2] = 5;
    e[3] = 6;
    put2(e + 8, nent);
    put2(e + 10, nent);
    put2(e + 12, cdsize);
    put2(e + 16, cd);
    write(g_wfd, e, 22);
    close(g_wfd);
}

// (macros, not arrays: written with zs, everypart in xlsx and docx, a string stays in its bank;
// "http:/" "/" because the preprocessor would take // for a comment)
#define c_xml "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
#define c_rel "http:/" "/schemas.openxmlformats.org/officeDocument/2006/relationships"
#define c_pkg "http:/" "/schemas.openxmlformats.org/package/2006/"
#define c_ct "application/vnd.openxmlformats-"
