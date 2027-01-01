// lpr.cpp - prints files (plan item 233): on the CPC's printer port, on a printer of the network, or into a PDF
//
//      lpr [-m] [-c] [-p] [-n COPIES] [-T TITLE] [FILE...]     what it reads otherwise
//          -m  the text is Markdown (a name that ends in .md says so)    -c  small letters, 132 on a line
//          -p  the title and the page's number under each page           -r  as it is: already in the printer's language
//          -o FILE  not to the printer but into a file: .pdf, or what the printer would get
//          -P WHERE  -t TYPE  another printer than /etc/lp.conf and ~/.lprc say (conf.h)
//          -w  without the queue: it goes on when all is printed
//      lpr -q                          what waits, and what is printed
//      lpr -k JOB                      not that one
//      lpr -g JOB                      a job that stopped: again
//
// A screen (.scr, Paint's) prints as a picture, a sheet's cells (.cel, Spreadsheet's) as a table. The text is UTF-8. drivers.h has the printers.
//
// The queue: a job is a file of /tmp in the printer's own language, and lpjob, which waits for its turn and sends it.
// lpr itself is done as soon as the text is laid out.
//
//      tools/lcc.py sdk/print/lpr.cpp -o LPR -I build/print --pages 44
#ifdef __LINCPC__
#define U_BUF 512
#include "../desk/util.h"
#endif
#include "out.h"
#include "conf.h"
#include "job.h"
#include "drivers.h"
#ifdef __LINCPC__
#pragma everypart o_ch o_text o_int o_put o_flush
#endif

int g_mark, g_foot, g_raw, g_copies = 1, g_rc;
const char *g_title, *g_out;
char g_name[24];                        // the title, if none is given: the file's name

unsigned l_ch[WIDE];                    // the line that is being made
char l_st[WIDE];
int l_n, l_big, l_ind, l_cols;          // how long; large letters; where its next rows begin; its room
int l_words;                            // it breaks between words
int g_open, g_row, g_pages;             // a page is begun; its next line; so many are

// ---- pages ------------------------------------------------------------------------------------------
void page_begin()
{
    if (p_type == T_PDF && f_np == NPAGE) {
        complain("a PDF has 100 pages here at most", "the rest is left out");
        g_rc = o_bad = 1;
        return;
    }
    g_pages++;
    g_open = 1;
    g_row = 0;
    d_page_begin();
}

void page_end()
{
    unsigned ch[80];
    char st[80], t[8];
    int i, k, n;
    if (!g_open)
        return;
    if (g_foot && !f_pic) {
        while (g_row < d_rows() - 1) {
            d_line(ch, st, 0, 0);
            d_row = ++g_row;
        }
        memset(st, 0, 80);
        for (i = 0; i < 80; i++)
            ch[i] = ' ';
        for (i = 0; g_title && g_title[i] && i < 60; i++)
            ch[i] = g_title[i] & 255;
        itoa(g_pages, t);
        n = strlen(t);
        for (k = 0; k < n; k++)
            ch[80 - n + k] = t[k];
        d_line(ch, st, 80, 0);
    }
    d_page_end();
    g_open = 0;
}

void line_out()                         // the line goes to the page
{
    if (g_open && g_row + 1 + l_big > d_rows() - 2 * g_foot)
        page_end();
    if (!g_open)
        page_begin();
    d_row = g_row;
    g_row += d_line(l_ch, l_st, l_n, l_big);
    l_n = 0;
}

void put(unsigned c, int st)
{
    int k, i, n;
    if (l_n >= l_cols) {                // full: what is behind the last space goes to the next
        k = l_n;
        if (l_words && c != ' ') {
            while (k > l_ind && l_ch[k - 1] != ' ')
                k--;
            if (k <= l_ind)
                k = l_n;
        }
        n = l_n - k;
        l_n = k;
        unsigned tail[WIDE];
        char ts[WIDE];
        memcpy(tail, l_ch + k, n * sizeof(unsigned));
        memcpy(ts, l_st + k, n);
        line_out();
        for (i = 0; i < l_ind; i++) {
            l_ch[i] = ' ';
            l_st[i] = 0;
        }
        memcpy(l_ch + l_ind, tail, n * sizeof(unsigned));
        memcpy(l_st + l_ind, ts, n);
        l_n = l_ind + n;
        if (l_words && c == ' ')
            return;
    }
    l_ch[l_n] = c;
    l_st[l_n++] = st;
}

// ---- what is read -----------------------------------------------------------------------------------
int i_fd, i_n, i_at;
char i_buf[256];

int in_byte()
{
    if (i_at == i_n) {
        i_n = read(i_fd, i_buf, sizeof i_buf);
        i_at = 0;
        if (i_n <= 0) {
            i_n = 0;
            return -1;
        }
    }
    return i_buf[i_at++] & 255;
}

enum { LONG = 1200 };
char *g_line;                           // a line of the text, UTF-8 as it is
int g_len, g_eof;

int in_line()                           // the next one (a longer one than LONG comes in pieces), or 0
{
    int c;
    g_len = 0;
    if (g_eof)
        return 0;
    while (g_len < LONG) {
        c = in_byte();
        if (c < 0) {
            g_eof = 1;
            return g_len > 0;
        }
        if (c == '\n')
            break;
        if (c != '\r' && c != 26)
            g_line[g_len++] = c;
    }
    return 1;
}

// the character at g_line[*at], and *at behind it
unsigned chr(int *at)
{
    int c = g_line[(*at)++] & 255, more;
    unsigned v;
    if (c < 0x80)
        return c;
    if (c >= 0xF0)
        more = 3;
    else if (c >= 0xE0)
        more = 2;
    else if (c >= 0xC0)
        more = 1;
    else
        return '?';
    v = more == 1 ? c & 31 : more == 2 ? c & 15 : 0;
    for (; more; more--) {
        if (*at >= g_len || (g_line[*at] & 0xC0) != 0x80)
            return '?';
        v = v << 6 | (g_line[(*at)++] & 63);
        if (c >= 0xF0)
            v = 0xFFFF;
    }
    return v;
}

int next(int at, const char *s);

void plain_text()
{
    int at;
    unsigned c;
    l_cols = d_cols(0);
    while (!o_bad && in_line()) {
        for (at = 0; at < g_len;) {
            c = chr(&at);
            if (c == '\t')
                do
                    put(' ', 0);
                while (l_n & 7 && l_n < l_cols);
            else if (c == FF) {
                if (l_n)
                    line_out();
                page_end();
            } else if (c >= ' ')
                put(c, 0);
        }
        if (g_len != 1 || g_line[0] != FF)
            line_out();
    }
}

// ---- Markdown, as deskmd shows it: a line of the file is a paragraph ---------------------------------
int same(int at, const char *s)         // does s stand there?
{
    int n = strlen(s);
    return at + n <= g_len && !memcmp(g_line + at, s, n);
}

int next(int at, const char *s)         // where s stands from there on, or -1
{
    for (; at < g_len; at++)
        if (same(at, s))
            return at;
    return -1;
}

void inl(int at, int to, int base)      // the text from at to to, its marks as styles
{
    int st = 0, c, e, k;
    while (at < to) {
        c = g_line[at];
        if (c == '\\' && at + 1 < to && strchr("\\`*_[]()#+-.!<>|", g_line[at + 1])) {
            put(g_line[at + 1], base | st);
            at += 2;
        } else if (c == '`' && (e = next(at + 1, "`")) > 0 && e < to) {
            for (at++; at < e;)
                put(chr(&at), base);
            at++;
        } else if (same(at, "**") || same(at, "__")) {
            st ^= S_BOLD;
            at += 2;
        } else if (c == '*' || (c == '_' && (st & S_ITALIC || at == 0 || g_line[at - 1] == ' '))) {
            if (!(st & S_ITALIC) && at + 1 < to && g_line[at + 1] == ' ')
                put(c, base | st);      // (a star between spaces is a star)
            else
                st ^= S_ITALIC;
            at++;
        } else if (c == '[' && (e = next(at, "](")) > 0 && (k = next(e, ")")) > 0 && k < to) {
            for (at++; at < e;)
                put(chr(&at), base | st | S_LINE);
            at = k + 1;
        } else if (c == '\t') {
            put(' ', base | st);
            at++;
        } else
            put(chr(&at), base | st);
    }
}

void rule()
{
    int i;
    for (i = 0; i < l_cols; i++)
        put('-', 0);
}

int is_rule()
{
    int i, n = 0, c = g_line[0];
    if (c != '-' && c != '*' && c != '_')
        return 0;
    for (i = 0; i < g_len; i++)
        if (g_line[i] == c)
            n++;
        else if (g_line[i] != ' ')
            return 0;
    return n >= 3;
}

void markdown()
{
    int code = 0, at, k, h, i;
    l_words = 1;
    while (!o_bad && in_line()) {
        l_big = l_ind = 0;
        l_cols = d_cols(0);
        if (same(0, "```")) {
            code = !code;
            continue;
        }
        if (code) {
            l_words = 0;
            for (i = 0; i < 4; i++)
                put(' ', 0);
            for (at = 0; at < g_len;)
                put(chr(&at), 0);
            line_out();
            l_words = 1;
            continue;
        }
        for (h = 0; h < g_len && g_line[h] == '#'; h++)
            ;
        if (h && h < 7 && h < g_len && g_line[h] == ' ') {
            for (k = g_len; k > h && (g_line[k - 1] == '#' || g_line[k - 1] == ' '); k--)
                ;
            l_big = h == 1;
            if (h == 1)
                l_cols = d_cols(1);
            inl(h + 1, k, h == 2 ? S_BOLD | S_LINE : S_BOLD);
            line_out();
            l_big = 0;
            continue;
        }
        if (is_rule()) {
            rule();
            line_out();
            continue;
        }
        for (at = 0; at < g_len && g_line[at] == ' '; at++)
            put(' ', 0);
        if (at < g_len && g_line[at] == '>') {
            put('|', 0);
            put(' ', 0);
            l_ind = l_n;
            at++;
            if (at < g_len && g_line[at] == ' ')
                at++;
            inl(at, g_len, S_ITALIC);
            line_out();
            continue;
        }
        if (at + 1 < g_len && strchr("-*+", g_line[at]) && g_line[at + 1] == ' ') {
            put(' ', 0);
            put(0x2022, 0);
            put(' ', 0);
            at += 2;
            l_ind = l_n;
        } else {
            for (k = at; k < g_len && g_line[k] >= '0' && g_line[k] <= '9'; k++)
                ;
            if (k > at && k + 1 < g_len && (g_line[k] == '.' || g_line[k] == ')') && g_line[k + 1] == ' ') {
                put(' ', 0);
                while (at < k + 2)
                    put(g_line[at++], 0);
                l_ind = l_n;
            }
        }
        inl(at, g_len, 0);
        line_out();
    }
    l_words = 0;
}

// ---- a sheet's cells: a line each, "B12 TAB what was typed [TAB its value]" (sdk/desk/xlsx.cpp) ----------
int t_row, t_col, t_from, t_len, t_num; // the cell of the line that was read, and what it shows in g_line; a number

int figure(int at, int to)              // is all of it a number?
{
    int n = 0;
    if (at < to && (g_line[at] == '-' || g_line[at] == '+'))
        at++;
    for (; at < to && strchr("0123456789.eE+-#", g_line[at]); at++)
        n++;                            // (#DIV/0! and the like go to the right too)
    return n && (at == to || g_line[at] == '/' || g_line[to - 1] == '!');
}

int in_cell()                           // the next one, 0 at the end
{
    int at, tab, two;
    while (in_line()) {
        t_col = g_line[0] - 'A';
        for (at = 1, t_row = 0; at < g_len && g_line[at] >= '0' && g_line[at] <= '9'; at++)
            t_row = t_row * 10 + g_line[at] - '0';
        if (g_len < 3 || t_col < 0 || t_col > 25 || at >= g_len || g_line[at] != '\t')
            continue;                   // (a chart's)
        tab = at + 1;
        two = next(tab, "\t");
        t_from = two < 0 ? tab : two + 1;
        t_len = 0;
        if (two < 0 && g_line[tab] == '\'')
            t_from++;
        t_num = figure(t_from, g_len);
        for (at = t_from; at < g_len; t_len++)
            chr(&at);
        return 1;
    }
    return 0;
}

char t_wide[26];                        // each column's width, with two spaces behind it
int t_last;                             // the last column that has something

void table_size(const char *path)       // t_wide; small letters if it needs them
{
    int all = 0, i;
    i_fd = open(path, O_RDONLY, 0);
    i_n = i_at = g_eof = 0;
    memset(t_wide, 0, 26);
    t_last = -1;
    if (i_fd < 0)
        return;
    while (in_cell()) {
        if (t_len > 70)
            t_len = 70;
        if (t_len + 2 > t_wide[t_col])
            t_wide[t_col] = t_len + 2;
        if (t_col > t_last)
            t_last = t_col;
    }
    close(i_fd);
    for (i = 0; i <= t_last; i++) {
        if (!t_wide[i])
            t_wide[i] = 3;
        all += t_wide[i];
    }
    if (all > 82 && !o_all)             // (nothing is printed yet)
        d_small = 1;
}

void table()                            // columns that do not fit go on pages of their own behind the first
{
    int from, to, n, i, at, row;
    l_words = 0;
    for (from = 0; from <= t_last && !o_bad; from = to) {
        l_cols = d_cols(0);
        for (to = from, n = 0; to <= t_last && (to == from || n + t_wide[to] <= l_cols + 2); to++)
            n += t_wide[to];
        lseek(i_fd, 0);
        i_n = i_at = g_eof = 0;
        row = 1;
        while (in_cell()) {
            if (t_col < from || t_col >= to)
                continue;
            for (; row < t_row; row++)
                line_out();
            for (i = from, n = 0; i < t_col; i++)
                n += t_wide[i];
            if (t_num)
                n += t_wide[i] - 2 - t_len;
            while (l_n < n)
                put(' ', 0);
            for (at = t_from, i = 0; at < g_len && i < 70; i++)
                put(chr(&at), 0);
        }
        if (l_n)
            line_out();
        page_end();
    }
}

// ---- a screen of the CPC's ----------------------------------------------------------------------------
int s_fd = -1, s_off;                   // its file, and where its 16384 bytes begin
int s_mode;
char s_ink[16];
char *s_tab;                            // each byte's eight dots, on the four rows of the raster (256 each)

int grey(int ink)                       // 0 black to 16 white
{
    int l = (ink % 3) * 11 + (ink / 3 % 3) * 30 + ink / 9 * 59;
    return (l * 8 + 50) / 100;
}

int pen(int b, int i)                   // of the byte b its pixel i
{
    if (s_mode == 2)
        return b >> (7 - i) & 1;
    if (s_mode == 1)
        return (b >> (7 - i) & 1) | (b >> (3 - i) & 1) << 1;
    b <<= i;
    return (b >> 7 & 1) | (b >> 3 & 1) << 1 | (b >> 5 & 1) << 2 | (b >> 1 & 1) << 3;
}

const char ink0[16] = {1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16};      // the CPC's own

int s_read(const char *path)            // 0, or -1: it is none
{
    char head[128];
    int n, k, sum = 0;
    struct stat st;
    memcpy(s_ink, ink0, 16);
    if (stat(path, &st) || st.st_sizehi || st.st_size < 16336) {
        errno = 0;
        return -1;
    }
    if (s_fd >= 0)
        close(s_fd);
    s_fd = open(path, O_RDONLY, 0);
    if (s_fd < 0 || read(s_fd, head, 128) != 128)
        return -1;
    for (k = 0; k < 67; k++)
        sum += head[k] & 255;
    s_off = sum && (head[67] & 255) == (sum & 255) && (head[68] & 255) == sum >> 8 ? 128 : 0;      // (AMSDOS's header)
    s_mode = 1;
    lseek(s_fd, s_off + 2000);
    n = read(s_fd, head, 20);
    if (n == 20 && !memcmp(head + 17, "LCP", 3)) {
        s_mode = head[0] & 3;
        memcpy(s_ink, head + 1, 16);
    }
    return 0;
}

void s_table()                          // which dots are black: a raster of four by four
{
    const char *bayer = "\0\010\002\012\014\004\016\006\003\013\001\011\017\007\015\005";
    int b, r, i, p, bits, w = s_mode == 0 ? 2 : s_mode == 1 ? 4 : 8, g[16];
    char *t;
    for (i = 0; i < 16; i++)
        g[i] = grey(s_ink[i]);
    s_tab = t = (char *)malloc(1024);
    for (r = 0; r < 4; r++)
        for (b = 0; b < 256; b++) {
            bits = 0;
            for (i = 0; i < 8; i++) {
                p = pen(b, i * w >> 3);
                bits <<= 1;
                if (g[p] <= bayer[r * 4 + (i & 3)])
                    bits |= 1;
            }
            *t++ = bits;
        }
}

void s_row(int y, char *to)              // the 80 bytes of a line of the screen
{
    lseek(s_fd, s_off + ((y & 7) << 11) + (y >> 3) * 80);
    if (read(s_fd, to, 80) != 80)
        memset(to, 0, 80);
}

void s_epson()                          // 640 dots of 1/120 inch by 288 of 1/72: as wide to high as the screen
{
    int y, r, k, i, b, c;
    char col[8], *src[7], *tab[7], *rows = (char *)malloc(560);
    e_cmd('J', 72);
    for (y = 0; y < 288 && !o_bad; y += 7) {
        for (r = 0; r < 7; r++) {
            k = y + r < 288 ? y + r : 287;
            src[r] = rows + 80 * r;
            s_row((int)((long)k * 200 / 288), src[r]);
            tab[r] = s_tab + ((k & 3) << 8);
        }
        for (i = 0; i < 80; i++) {
            if (i % 40 == 0) {          // (640 is a length with a bit 7: 320 twice)
                if (!i)
                    o_text("          ");
                e_cmd('L', 64);
                o_ch(1);
            }
            memset(col, 0, 8);
            for (r = 0; r < 7; r++) {
                b = tab[r][src[r][i] & 255];
                for (c = 0; c < 8; c++) {
                    col[c] = col[c] << 1 | (b >> 7 & 1);
                    b <<= 1;
                }
            }
            o_put(col, 8);
        }
        o_ch('\r');
        e_cmd('J', 21);
    }
}

void s_pcl()                            // 640 by 480 at 100 to the inch
{
    int y, i, k, last = -1;
    const char *t;
    char s[80], row[80];
    o_text("\033*p");
    o_int(p_letter ? 240 : 209);
    o_text("x500Y\033*t100R\033*r1A");
    for (y = 0; y < 480 && !o_bad; y++) {
        k = (int)((long)y * 5 / 12);
        if (k != last)
            s_row(k, s);
        last = k;
        t = s_tab + ((y & 3) << 8);
        for (i = 0; i < 80; i++)
            row[i] = t[s[i] & 255];
        o_text("\033*b80W");
        o_put(row, 80);
    }
    o_text("\033*rB");
}

void s_pdf()                            // the pixels themselves, in their colours
{
    int i, y, k, bits = s_mode == 0 ? 4 : s_mode == 1 ? 2 : 1, n = s_mode == 0 ? 2 : s_mode == 1 ? 4 : 8, v, b;
    char row[80], s[80];
    f_pic = f_new();
    f_obj(f_pic);
    o_text("<</Type/XObject/Subtype/Image/Width ");
    o_int(80 * n);
    o_text("/Height 200/BitsPerComponent ");
    o_int(bits);
    o_text("/ColorSpace[/Indexed/DeviceRGB 15<");
    for (i = 0; i < 16; i++) {
        k = s_ink[i];
        o_text(k / 3 % 3 == 0 ? "00" : k / 3 % 3 == 1 ? "80" : "FF");
        o_text(k / 9 == 0 ? "00" : k / 9 == 1 ? "80" : "FF");
        o_text(k % 3 == 0 ? "00" : k % 3 == 1 ? "80" : "FF");
    }
    o_text(">]/Length 16000>>stream\n");
    for (y = 0; y < 200 && !o_bad; y++) {
        s_row(y, s);
        for (i = 0; i < 80; i++) {
            if (n == 8) {
                row[i] = s[i];
                continue;
            }
            b = s[i] & 255;
            v = 0;
            for (k = 0; k < n; k++)
                v = v << bits | pen(b, k);
            row[i] = v;
        }
        o_put(row, 80);
    }
    o_text("\nendstream endobj\n");
    page_begin();
    o_text("q 480 0 0 360 ");
    f_ten(f_x());
    f_ten((p_letter ? 7920 : 8420) - 4500);
    o_text("cm /X Do Q\n");
}

int picture(const char *path)
{
    if (p_type == T_TEXT) {
        complain(path, "a printer for text alone prints no pictures");
        return -1;
    }
    if (s_read(path) < 0) {
        complain(path, "no screen of the CPC's");
        return -1;
    }
    page_end();
    if (p_type == T_PDF)
        s_pdf();
    else {
        s_table();
        page_begin();
        if (p_type == T_EPSON)
            s_epson();
        else
            s_pcl();
    }
    page_end();
    f_pic = 0;
    return 0;
}

// ---- a file, whatever it is ---------------------------------------------------------------------------
int ends(const char *s, const char *with)
{
    int n = strlen(s), k = strlen(with), i;
    if (n < k)
        return 0;
    for (i = 0; i < k; i++)
        if ((s[n - k + i] | 32) != with[i])
            return 0;
    return 1;
}

int copy(const char *path, int fd)      // as it is
{
    char b[256];
    int n;
    while ((n = read(fd, b, 256)) > 0 && !o_bad)
        o_put(b, n);
    if (n < 0) {
        complain(path, 0);
        return -1;
    }
    return 0;
}

int one(const char *path)               // a file ("-": what is read)
{
    int fd = 0, r = 0;
    if (strcmp(path, "-")) {
        if (!g_raw && ends(path, ".scr"))
            return picture(path);
        fd = open(path, O_RDONLY, 0);
        if (fd < 0) {
            complain(path, 0);
            return -1;
        }
    }
    if (g_raw)
        r = copy(path, fd);
    else {
        i_fd = fd;
        i_n = i_at = g_eof = 0;
        if (ends(path, ".cel")) {
            table_size(path);
            i_fd = fd;
            table();
        } else if (g_mark || ends(path, ".md"))
            markdown();
        else
            plain_text();
        page_end();                     // (each file begins on a page of its own)
    }
    if (fd)
        close(fd);
    return r;
}

int print(int fd, char **file, int n)   // all of them, to fd: 0, or -1: none could be printed
{
    int i, good = 0;
    o_fd = fd;
    o_n = o_bad = g_open = g_pages = l_n = 0;
    o_all = 0;
    if (!g_raw && ends(file[0], ".cel"))        // (how large the letters are has to be known before)
        table_size(file[0]);
    if (!g_raw)
        d_start();
    for (i = 0; i < n && !o_bad; i++)
        if (one(file[i]) < 0)
            g_rc = 1;
        else
            good++;
    if (good && !g_raw && !o_bad)
        d_finish();
    o_flush();
    return good ? 0 : -1;
}

// ---- the queue -----------------------------------------------------------------------------------------
void job_name(char *to, int n)
{
    strcpy(to, "/tmp/.lp");
    itoa(n, to + 8);
}

int job_start(const char *path, char *fds)      // lpjob, on its own
{
    int nul = open("/dev/null", O_RDWR, 0), pid;
    if (!fds[3])
        fds[0] = fds[1] = fds[2] = nul;
    fds[3] = 0;
    pid = spawnfd("/usr/bin/lpjob", path, fds);
    if (pid < 0)
        complain("/usr/bin/lpjob", 0);
    close(nul);
    return pid;
}

void job_head(char *h)
{
    memset(h, 0, J_HEAD);
    memcpy(h, "LPJ", 3);
    h[J_COPIES] = g_copies;
    strcpy(h + J_TO, p_to);
    if (strlen(h + J_TO) >= J_TITLE - J_TO)
        h[J_TITLE - 1] = 0;
    memcpy(h + J_TITLE, g_title, strlen(g_title) < J_TITLEN ? strlen(g_title) : J_TITLEN);
}

int alive(int pid)
{
    char p[20];
    struct stat st;
    strcpy(p, "/proc/");
    itoa(pid, p + 6);
    return pid > 0 && !stat(p, &st);
}

void queue_line(const char *s, int w)
{
    int n = strlen(s);
    o_text(s);
    while (n++ < w)
        o_ch(' ');
}

int queue(int k, int again)             // k 0: shows all; else job k: taken away, or printed again
{
    char name[16], path[24], lock[16], h[J_HEAD], t[8], fds[4];
    int d, fd, n = 0, pid, i;
    struct stat st;
    d = opendir("/tmp");
    if (d < 0) {
        complain("/tmp", 0);
        return 1;
    }
    while (readdir(d, name) > 0) {
        if (memcmp(name, ".lp", 3) || name[3] < '0' || name[3] > '9' || (k && atoi(name + 3) != k))
            continue;
        strcpy(path, "/tmp/");
        strcat(path, name);
        if (stat(path, &st))
            continue;
        fd = open(path, O_RDONLY, 0);
        if (fd < 0 && !k)
            continue;                   // (another user's)
        if (fd < 0 || read(fd, h, J_HEAD) != J_HEAD) {
            complain(path, 0);
            if (fd >= 0)
                close(fd);
            close(d);
            return 1;
        }
        close(fd);
        n++;
        pid = (h[J_PID] & 255) | (h[J_PID + 1] & 255) << 8;
        if (k && again) {
            if (alive(pid)) {
                complain(name + 3, "is waiting or printing already");
                n = -1;
            } else {
                fds[3] = 0;
                n = job_start(path, fds) < 0 ? -1 : 1;
            }
            break;
        }
        if (k) {
            if (alive(pid)) {
                kill(pid, SIGTERM);
                h[J_TITLE - 1] = 0;
                j_lock(lock, h + J_TO);
                fd = open(lock, O_RDONLY, 0);           // (it was its turn: the next one's now)
                if (fd >= 0) {
                    i = read(fd, t, 7);
                    close(fd);
                    t[i > 0 ? i : 0] = 0;
                    if (atoi(t) == pid)
                        unlink(lock);
                }
            }
            if (unlink(path) < 0) {
                complain(path, 0);
                n = -1;
            }
            break;
        }
        if (n == 1)
            o_text("job    state          size  for                  what\n");
        queue_line(name + 3, 7);
        queue_line(!alive(pid) ? "stopped" : h[J_STATE] == JS_PRINT ? "printing"
                   : h[J_STATE] == JS_BUSY ? "not ready" : h[J_STATE] == JS_NET ? "no answer" : "waits", 10);
        itoa((int)((st.st_size >> 10) + (st.st_sizehi << 6) + 1), t);
        fd = 7 - strlen(t);
        while (fd-- > 0)
            o_ch(' ');
        o_text(t);
        o_text("K  ");
        h[J_TITLE - 1] = h[J_HEAD - 1] = 0;
        queue_line(h + J_TO, 21);
        o_text(h + J_TITLE);
        o_ch('\n');
    }
    close(d);
    if (!n && k) {
        itoa(k, t);
        complain(t, "there is no such job of yours");
    }
    if (!n && !k)
        o_text("nothing waits to be printed\n");
    o_flush();
    return k ? n <= 0 : 0;
}

void usage()
{
    const char *u = "lpr [-mcprw] [-n COPIES] [-T TITLE] [-o FILE] [-P WHERE] [-t TYPE] [FILE...]\n"
                    "lpr -q | -k JOB | -g JOB\n";
    write(2, u, strlen(u));
    exit(2);
}

int main(int argc, char **argv)
{
    char *file[10], path[24], h[J_HEAD], fds[4], *a, *v;
    int i, n = 0, fd, direct = 0, pipes[2], pid, k;
    conf_all();
    for (i = 1; i < argc; i++) {
        a = argv[i];
        if (a[0] != '-' || !a[1]) {
            if (n == 10)
                usage();
            file[n++] = a;
            continue;
        }
        for (a++; *a; a++) {
            k = *a;
            if (k == 'm') g_mark = 1;
            else if (k == 'c') d_small = 1;
            else if (k == 'p') g_foot = 1;
            else if (k == 'r') g_raw = 1;
            else if (k == 'w') direct = 1;
            else if (k == 'q') return queue(0, 0);
            else {
                v = a[1] ? a + 1 : ++i < argc ? argv[i] : 0;
                if (!v)
                    usage();
                if (k == 'n') {
                    g_copies = atoi(v);
                    if (g_copies < 1 || g_copies > 99)
                        usage();
                } else if (k == 'T') g_title = v;
                else if (k == 'o') g_out = v;
                else if (k == 'P' && strlen(v) < 32) strcpy(p_to, v);
                else if (k == 't') {
                    p_type = type_of(v);
                    if (p_type < 0) {
                        complain(v, "epson, pcl, pdf or text");
                        return 2;
                    }
                } else if (k == 'k' || k == 'g')
                    return queue(atoi(v), k == 'g');
                else
                    usage();
                break;
            }
        }
    }
    if (!n)
        file[n++] = "-";
    if (!g_title) {                     // the first file's name
        for (a = v = file[0]; *a; a++)
            if (*a == '/' && a[1])
                v = a + 1;
        strcpy(g_name, "text");
        if (strcmp(v, "-") && strlen(v) < sizeof g_name)
            strcpy(g_name, v);
        g_title = g_name;
    }
    g_line = (char *)malloc(LONG + 1);
    if (g_out) {                        // into a file
        if (ends(g_out, ".pdf"))
            p_type = T_PDF;
        fd = open(g_out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            complain(g_out, 0);
            return 1;
        }
        k = print(fd, file, n);
        if (close(fd) < 0 && !o_bad)
            o_bad = errno;
        if (k < 0 || o_bad > 1) {
            errno = o_bad;
            if (o_bad > 1)
                complain(g_out, 0);
            unlink(g_out);
            return 1;
        }
        return g_rc;
    }
    if (!direct) {
        job_name(path, getpid());
        fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            job_head(h);
            write(fd, h, J_HEAD);
            k = print(fd, file, n);
            if (close(fd) < 0 && !o_bad)
                o_bad = errno;
            if (k < 0) {
                unlink(path);
                return 1;
            }
            if (o_bad <= 1) {
                fds[3] = 0;
                if (job_start(path, fds) < 0) {
                    unlink(path);
                    return 1;
                }
                return g_rc;
            }
            unlink(path);               // no room for it in /tmp: straight to the printer then, if it can be read again
        }
        for (i = 0; i < n; i++)
            if (!strcmp(file[i], "-")) {
                complain("too long for the queue", "lpr -w prints while it reads");
                return 1;
            }
        write(2, "lpr: no room for the queue: printing at once\n", 45);
        if (f_off) {
            free(f_off);
            f_off = 0;
        }
    }
    if (g_copies > 1)
        write(2, "lpr: one copy\n", 14);
    if (pipe(pipes) < 0) {
        complain("pipe", 0);
        return 1;
    }
    strcpy(path, "- ");
    strcat(path, p_to);
    fds[0] = pipes[0];
    fds[1] = 1;
    fds[2] = 2;
    fds[3] = 1;
    pid = job_start(path, fds);
    close(pipes[0]);
    if (pid < 0)
        return 1;
    k = print(pipes[1], file, n);
    close(pipes[1]);
    waitpid(pid, 0);
    return k < 0 || o_bad ? 1 : g_rc;
}
