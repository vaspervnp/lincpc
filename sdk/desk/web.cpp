// web.cpp - Web: a browser in a window of the desktop, for FrogFind (plan item 99)
//
//      deskweb [address | file]        FrogFind's first page, or that page
//      deskweb -dump address ...       (no window) each page's lines, and whether it was cached
//
//      on the PC:   tools/lcc.py sdk/desk/web.cpp -o DESKWEB --pages 32
//
// browse's way (sdk/examples/browse.cpp): FrogFind (http://frogfind.com/) searches the web and
// its reader turns any page, https ones too, into plain HTML over HTTP, which the M4 Board can
// fetch. With an account at the site of LinCPC it is that site which does it, and turns PNG and
// JPEG pictures into the screen's bytes too (plan item 228: by_site, webpass.cpp), and which opens
// the pages that programs make (JavaScript) in a browser of its own, where what is chosen here is
// pressed and what is typed here filled in (plan item 241: programs). The page is read as it comes
// and shown as soon as its first rows are there; while it loads the cursor keys, the scroll bar and
// SPACE move about what has come, and a click on a link (or another key) stops it and does what it
// asks.
//
// Its lines, their places, its links' addresses go to files of /tmp/web as they come, not into
// memory (29 pages: what the desktop and Files leave). A page that came whole is kept there in
// one file, a slot of the cache: Back and a page seen before come from it at once; up to NSLOT
// pages, the one used longest ago given up for a new one, none kept while less than 300K is
// free. Reload (r) fetches the page again.
//
// The keys: UP and DOWN go from link to link, SPACE and - a window's height, RETURN or RIGHT
// follow the link chosen, LEFT or DEL go back, s searches FrogFind, g goes to an address (the
// field at the top takes it), r loads again, j opens the page with its programs, h FrogFind, q quits. A click on a link follows it;
// on a text field of a form the field at the top takes its text, RETURN sends the form.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>
#include <deskimg.h>
#ifdef __LINCPC__
#pragma everypart status copyn addn starts find ctl_text is attr ask desk_text
#endif

// The window's size is the user's (plan item 172): the page is laid out for the grid's columns
// (g_cols: 56 as Web comes, up to COLS, the whole desktop) and shown in its rows (g_rows, up to
// ROWS). A page laid out for another width is fetched again: the cache keeps the width with it.
enum { COLS = 75, ROWS = 20, C0 = 56, R0 = 17, UL = 200, MAXLINKS = 120, MAXFORMS = 2, NSLOT = 8 };
int g_cols = C0, g_rows = R0;
enum { LINK = 0, FIELD = 1, SUBMIT = 2, IMAGE = 3 };    // IMAGE: a picture of the page, its address
#define FROG "http:/" "/frogfind.com/"

// ---- small things ----
char *num(char *p, unsigned v)          // v in digits at p: where they end
{
    char d[7];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

void copyn(char *to, const char *from, int size)        // at most size - 1 bytes, and a 0
{
    int n = strlen(from);               // (the library's: a loop of C was 0.3 ms a character,
    if (n > size - 1)                   // and a page's addresses pass here many times)
        n = size - 1;
    if (n < 0)
        n = 0;
    memcpy(to, from, n);
    to[n] = 0;
}

void addn(char *to, const char *from, int size)
{
    int n = strlen(to);
    copyn(to + n, from, size - n);
}

int starts(const char *s, const char *with)     // does s start with this (letters in any case)?
{
    for (; *with; s++, with++) {
        int a = *s;
        if (a >= 'A' && a <= 'Z')
            a += 32;
        if (a != *with)
            return 0;
    }
    return 1;
}

int find(const char *s, const char *part)       // where part is in s, or -1
{
    int n = strlen(part);               // (its first character by strchr, the rest by memcmp)
    if (!n)
        return 0;
    for (const char *p = s; (p = strchr(p, part[0])) != 0; p++)
        if (!memcmp(p, part, n))
            return p - s;
    return -1;
}

void SEEK(int fd, unsigned at)
{
#ifdef __LINCPC__
    lseek(fd, at);
#else
    lseek(fd, at, SEEK_SET);
#endif
}

// ---- the window ----
int g_win, g_grid, g_bar, g_field, g_status;
char g_msg[80];

void status(const char *s)
{
    ctl_text(g_win, g_status, s);
}

// ---- the page's files, written as it comes: the text (t), where each line starts (o: 2 bytes a
// line), the links' addresses and fields (l: strings and their 0s) ----
struct Wr {
    int fd;
    unsigned size, done;                // written, and of that in the file
    int n;
};
Wr g_t, g_o, g_l;
char g_tb[256], g_ob[32], g_lb[96];
// The files of /tmp/web are the process's number and a letter: t the page's text, o its lines'
// places, l its links, h the history, g a picture's GIF, p what gifpic made of it. One name, the
// letter put in when it is used (six names were 144 bytes of the 7K Web has: plan item 169).
char g_tn[24];
int g_tl;                               // where the letter goes

char *nm(int c)
{
    g_tn[g_tl] = c;
    return g_tn;
}

void wflush(Wr *w, const char *buf)
{
    if (w->n && w->fd >= 0) {
        SEEK(w->fd, w->done);
        write(w->fd, buf, w->n);
        w->done += w->n;
    }
    w->n = 0;
}

void wput(Wr *w, char *buf, int cap, const char *p, int n)
{
    w->size += n;
    while (n > 0) {
        int k = cap - w->n;
        if (k > n)
            k = n;
        memcpy(buf + w->n, p, k);
        w->n += k;
        p += k;
        n -= k;
        if (w->n == cap)
            wflush(w, buf);
    }
}

void twrite(const char *p, int n) { wput(&g_t, g_tb, sizeof g_tb, p, n); }

unsigned lwrite(const char *s)          // a string and its 0 into the links' file: where it starts
{
    unsigned at = g_l.size;
    wput(&g_l, g_lb, sizeof g_lb, s, strlen(s) + 1);
    return at;
}

// What is shown is read from three places: while a page loads its files (base 0), afterwards the
// slot of the cache that holds it (one file, the three one after the other)
int g_rt = -1, g_ro = -1, g_rl = -1;    // the file of the text, of the lines' places, of the links
unsigned g_bt, g_bo, g_bl;              // where each starts in it
int g_slotfd = -1;                      // the slot shown (-1: the page's own files)

void flush_all()
{
    wflush(&g_t, g_tb);
    wflush(&g_o, g_ob);
    wflush(&g_l, g_lb);
}

int rd(int fd, unsigned at, char *to, int n)
{
    if (fd < 0)
        return 0;
    SEEK(fd, at);
    n = read(fd, to, n);
    return n < 0 ? 0 : n;
}

void lread(unsigned at, char *to, int size)     // a string of the links' file
{
    int n = rd(g_rl, g_bl + at, to, size - 1);
    to[n] = 0;
}

// ---- the page ----
unsigned g_nlines, g_tsize;
int nlinks, nforms, cut;
unsigned lk_off[MAXLINKS], lk_line[MAXLINKS], lk_eline[MAXLINKS];
char lk_col[MAXLINKS], lk_ecol[MAXLINKS], lk_kind[MAXLINKS], lk_form[MAXLINKS];
unsigned f_action[MAXFORMS];            // a form's action in the links' file (0xFFFF: none)
char f_hidden[MAXFORMS][100];           // its hidden fields: a=1&b=2
char title[48];
char base[UL], url[UL];
char frogkey[24];                       // FrogFind's k=, for its reader

unsigned line_at(unsigned k)            // where line k starts in the text (the end: past the last)
{
    if (k >= g_nlines)
        return g_tsize;
    char b[2];
    if (rd(g_ro, g_bo + 2 * k, b, 2) < 2)
        return g_tsize;
    return (b[0] & 255) | (b[1] & 255) << 8;
}

// ---- putting text into lines ----
char line[COLS + 16];
int llen;
char word[80];
int wlen;
int space, blank, indent, pre, pre_start;
enum { MAXMARK = 4 };
int mk_link[MAXMARK], mk_col[MAXMARK], mk_end[MAXMARK];
int nmark;

void end_line()
{
    if (g_t.size > 60000) {
        cut = 1;
        llen = 0;
        return;
    }
    char b[2];
    b[0] = g_t.size;
    b[1] = g_t.size >> 8;
    wput(&g_o, g_ob, sizeof g_ob, b, 2);
    twrite(line, llen);
    twrite("\n", 1);
    g_nlines++;
    g_tsize = g_t.size;
    blank = llen ? 0 : blank + 1;
    llen = 0;
}

void put_indent()
{
    while (llen < indent && llen < g_cols / 2)
        line[llen++] = ' ';
}

void mark_now(int i)                    // a mark of the word reaches its place in the line
{
    int k = mk_link[i];
    if (k < 0)
        return;
    if (mk_end[i]) {
        lk_eline[k] = g_nlines;
        lk_ecol[k] = llen;
    } else {
        lk_line[k] = g_nlines;
        lk_col[k] = llen;
    }
    mk_link[i] = -1;
}

void put_word()                         // the word into the line, a new line first if it does not fit
{
    if (!wlen && !nmark)
        return;
    if (llen > indent && llen + (space ? 1 : 0) + wlen > g_cols)
        end_line();
    if (!llen)
        put_indent();
    if (space && llen > indent && wlen)
        line[llen++] = ' ';
    space = 0;
    if (!nmark && llen + wlen <= g_cols) {
        memcpy(line + llen, word, wlen);
        llen += wlen;
        wlen = 0;
        return;
    }
    for (int i = 0; i < wlen; i++) {
        for (int j = 0; j < nmark; j++)
            if (mk_col[j] == i)
                mark_now(j);
        if (llen >= g_cols) {
            end_line();
            put_indent();
        }
        line[llen++] = word[i];
    }
    for (int j = 0; j < nmark; j++)
        mark_now(j);
    nmark = 0;
    wlen = 0;
}

void mark(int link, int end)            // a link starts or ends here
{
    if (nmark == MAXMARK)
        put_word();
    mk_link[nmark] = link;
    mk_col[nmark] = wlen;
    mk_end[nmark] = end;
    nmark++;
}

void brk(int n)                         // a new line; 2: and an empty one
{
    put_word();
    if (llen > indent)
        end_line();
    else
        llen = 0;
    if (n > 1 && g_nlines && blank == 0)
        end_line();
    space = 0;
}

void wbyte(int c)
{
    if (wlen >= (int)sizeof word - 2)
        put_word();
    word[wlen++] = c;
}

void wtext(const char *s)
{
    while (*s)
        wbyte(*s++);
}

void white()
{
    put_word();
    if (llen > indent || wlen)
        space = 1;
}

// Latin-1's letters as the ASCII ones they are made from (the desktop's font has ASCII and Greek)
const char c_fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";

void text_cp(unsigned cp)               // a character of the text
{
    if (cp == 13)
        return;
    if (pre && cp == 10) {
        if (pre_start) {
            pre_start = 0;
            return;
        }
        put_word();
        end_line();
        return;
    }
    pre_start = 0;
    if (cp == 9 || cp == 10 || cp == 32 || cp == 0xA0) {
        if (pre) {
            wbyte(' ');
            return;
        }
        white();
        return;
    }
    if (cp < 32 || cp == 0xAD || cp == 0x200B || cp == 0xFEFF)
        return;
    if (cp == 0x2018 || cp == 0x2019 || cp == 0x201A || cp == 0x2032)
        cp = '\'';
    else if (cp == 0x201C || cp == 0x201D || cp == 0x201E || cp == 0xAB || cp == 0xBB)
        cp = '"';
    else if (cp >= 0x2010 && cp <= 0x2015)
        cp = '-';
    else if (cp == 0x2022 || cp == 0xB7)
        cp = '*';
    else if (cp == 0x2026) {
        wtext("...");
        return;
    } else if (cp >= 0xC0 && cp <= 0xFF)
        cp = c_fold[cp - 0xC0];
    else if (cp == 0xA9) {
        wtext("(c)");
        return;
    } else if (cp == 0x20AC) {
        wtext("EUR");
        return;
    } else if (cp >= 0x386 && cp <= 0x3CE) {    // Greek (plan item 116): a byte of its own in the
        wbyte(0x80 | (cp & 0x7F));              // text, a column as any other; put_row makes it
        return;                                 // UTF-8 for the desktop again
    }
    wbyte(cp < 0x80 ? cp : '?');
}

// ---- HTML ----
enum { S_TEXT, S_TAG, S_COMMENT, S_ENTITY };
int state;
char tag[200];
int tlen, tquote;
char ent[12];
int elen;
char skipping[10];
int in_title, in_link = -1, cur_form = -1, in_select;
int list_n[6], depth;
unsigned u8cp;
int u8left, u8big;
int plain;
int lk_start;                           // where the link's text starts: its line's length, words

const char *ent_name[] = {"amp", "lt", "gt", "quot", "apos", "nbsp", "copy", "reg", "deg", "middot",
                          "laquo", "raquo", "mdash", "ndash", "hellip", "lsquo", "rsquo", "ldquo",
                          "rdquo", "bull", "times", "pound", "euro", "eacute", "egrave", "aacute",
                          "agrave", "ouml", "uuml", "auml", "szlig", "ccedil", "ntilde", "iacute",
                          "oacute", "uacute", "shy", 0};
const unsigned ent_cp[] = {'&', '<', '>', '"', '\'', 0xA0, 0xA9, 0xAE, 0xB0, 0xB7, 0xAB, 0xBB, 0x2014,
                           0x2013, 0x2026, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0xD7, 0xA3,
                           0x20AC, 0xE9, 0xE8, 0xE1, 0xE0, 0xF6, 0xFC, 0xE4, 0xDF, 0xE7, 0xF1, 0xED,
                           0xF3, 0xFA, 0xAD, 0};

unsigned entity(const char *e)          // "amp", "#169", "#xA9": the code point, or 0
{
    unsigned v = 0;
    if (e[0] == '#') {
        if (e[1] == 'x' || e[1] == 'X') {
            for (int i = 2; e[i]; i++) {
                int c = e[i];
                v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            }
        } else
            v = atoi(e + 1);
        return v;
    }
    for (int i = 0; ent_name[i]; i++)
        if (!strcmp(ent_name[i], e))
            return ent_cp[i];
    return 0;
}

// an attribute of the tag in `tag`, its entities decoded: 1 if it is there
int attr(const char *name, char *to, int size)
{
    int i = 0, n = strlen(name);
    char e[12];
    while (tag[i] && tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n' && tag[i] != '\r')
        i++;
    while (tag[i]) {
        while (tag[i] == ' ' || tag[i] == '\t' || tag[i] == '\n' || tag[i] == '\r' || tag[i] == '/')
            i++;
        int j = i;
        while (tag[i] && tag[i] != '=' && tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n'
               && tag[i] != '\r' && tag[i] != '>')
            i++;
        int match = i - j == n && starts(tag + j, name), k = 0;
        if (tag[i] == '=') {
            i++;
            int q = tag[i] == '"' || tag[i] == '\'' ? tag[i++] : 0, fast = 0;
            if (q) {                    // A value in quotes that is not asked for, or has no & in
                const char *eq = strchr(tag + i, q);    // it: passed over or copied at once (a loop
                int len = eq ? eq - (tag + i) : strlen(tag + i);    // of C over every address of
                if (!match || !memchr(tag + i, '&', len)) {         // a page was most of its time:
                    if (match) {                                    // plan item 127)
                        k = len < size - 1 ? len : size - 1;
                        if (k < 0)
                            k = 0;
                        memcpy(to, tag + i, k);
                    }
                    i += len;
                    fast = 1;
                }
            }
            while (!fast && tag[i] && (q ? tag[i] != q : tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n')) {
                int c = tag[i++];
                if (c == '&') {
                    int m = 0;
                    while (m < 10 && tag[i + m] && tag[i + m] != ';' && tag[i + m] != q
                           && tag[i + m] != '&' && tag[i + m] != ' ')
                        m++;
                    if (tag[i + m] == ';') {
                        memcpy(e, tag + i, m);
                        e[m] = 0;
                        unsigned v = entity(e);
                        if (v && v < 0x80) {
                            c = v;
                            i += m + 1;
                        }
                    }
                }
                if (match && k < size - 1)
                    to[k++] = c;
            }
            if (q && tag[i])
                i++;
        }
        if (match) {
            to[k] = 0;
            return 1;
        }
    }
    return 0;
}

void keep_key(const char *href)         // FrogFind's k=, from a link of it (the first one found)
{
    if (frogkey[0])
        return;
    int i = find(href, "k=");
    if (i > 0 && (href[i - 1] == '&' || href[i - 1] == '?')
        && (find(href, "/read") >= 0 || find(href, "frogfind") >= 0)) {
        copyn(frogkey, href + i + 2, sizeof frogkey);
        for (i = 0; frogkey[i] && frogkey[i] != '&'; i++)
            ;
        frogkey[i] = 0;
    }
}

int new_link2(int kind, unsigned off)   // a link, a field, a button or a picture, whose record is
{                                       // at `off` of the links' file: its number
    if (nlinks == MAXLINKS)
        return -1;
    int k = nlinks++;
    lk_off[k] = off;
    lk_kind[k] = kind;
    lk_form[k] = cur_form;
    lk_line[k] = lk_eline[k] = g_nlines;
    lk_col[k] = lk_ecol[k] = 0;
    if (space || (llen > indent && !wlen))
        put_word();
    mark(k, 0);
    lk_start = g_nlines * 128 + llen + wlen;
    return k;
}

int new_link(int kind, const char *rec)
{
    return nlinks == MAXLINKS ? -1 : new_link2(kind, lwrite(rec));
}

void end_link()                         // </a>: a link with no text is taken back
{
    if (in_link < 0)
        return;
    if (in_link == nlinks - 1 && lk_start == (int)(g_nlines * 128 + llen + wlen)) {
        nmark--;
        nlinks--;
    } else
        mark(in_link, 1);
    in_link = -1;
}

// A picture (plan item 169): [its alt], or [image], in the text, as a link that shows it (follow,
// picture). One inside a link gives the link its alt as text, as before, and [img] after the
// link: g_ipend is where its address waits in the links' file until the link ends.
unsigned g_ipend;
int g_ihas;

void img_link(unsigned off, const char *text)
{
    in_link = new_link2(IMAGE, off);
    if (in_link < 0)
        return;
    wtext("[");
    wtext(text);
    wtext("]");
    end_link();
}

int g_top, g_sel = -1;                  // the first line shown, the chosen link
int g_was, g_swas = -1;                 // a page that is open at the site: which line of the window the link that is
                                        // followed stands in, and which link stands there in the page as it is then

int is(const char *name, const char *one) { return !strcmp(name, one); }

int heading(const char *n) { return n[0] == 'h' && n[1] >= '1' && n[1] <= '6' && !n[2]; }

void form_input(char *v)                // <input> in a form: hidden, a button, a text field
{
    char nm[16], rec[100];
    if (!attr("type", nm, sizeof nm))
        nm[0] = 0;
    if (!attr("value", v, 60))
        v[0] = 0;
    if (starts(nm, "hidden")) {
        char n[24];
        if (attr("name", n, sizeof n) && n[0]) {
            char *h = f_hidden[cur_form];
            if (strlen(h) + strlen(n) + strlen(v) + 3 < sizeof f_hidden[0]) {
                if (h[0])
                    strcat(h, "&");
                strcat(h, n);
                strcat(h, "=");
                strcat(h, v);
            }
            if (is(n, "k"))
                copyn(frogkey, v, sizeof frogkey);
        }
        return;
    }
    int button = starts(nm, "submit") || starts(nm, "button") || starts(nm, "image");
    if (!button && nm[0] && !starts(nm, "text") && !starts(nm, "search") && !starts(nm, "url")
        && !starts(nm, "email") && !starts(nm, "number"))
        return;
    if (!attr("name", rec, 24))
        rec[0] = 0;
    addn(rec, "\001", sizeof rec);
    addn(rec, v, sizeof rec);
    white();
    int k = new_link(button ? SUBMIT : FIELD, rec);
    if (button)
        wtext(v[0] ? v : "Submit");
    else {
        wbyte('[');
        int vn = strlen(v), i;
        for (i = 0; i < vn && i < 20; i++)
            wbyte(v[i]);
        for (; i < 14; i++)
            wbyte('_');
        wbyte(']');
    }
    if (k >= 0)
        mark(k, 1);
    white();
}

void do_tag()                           // the tag in `tag` is complete
{
    char name[12], v[UL];
    int i = 0, close = 0, k = 0;
    if (tag[0] == '/') {
        close = 1;
        i = 1;
    }
    while (tag[i] && tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n' && tag[i] != '\r'
           && tag[i] != '/' && k < 11) {
        int c = tag[i++];
        name[k++] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    name[k] = 0;
    if (!close)
        memmove(tag, tag + i - k, strlen(tag + i - k) + 1);    // the name first: attr() skips it
    if (skipping[0]) {
        if (close && is(name, skipping))
            skipping[0] = 0;
        return;
    }
    if (is(name, "script") || is(name, "style") || is(name, "noscript") || is(name, "svg")) {
        if (!close)
            copyn(skipping, name, sizeof skipping);
        return;
    }
    if (is(name, "title")) {
        in_title = !close;
        return;
    }
    if (is(name, "select") || is(name, "textarea")) {
        in_select = !close;
        return;
    }
    if (in_title)
        return;
    if (is(name, "br")) {
        put_word();
        if (llen <= indent)
            llen = 0;
        end_line();
        space = 0;
    } else if (is(name, "p") || heading(name) || is(name, "blockquote") || is(name, "table")
               || is(name, "dl")) {
        brk(2);
        if (is(name, "blockquote"))
            indent += close ? (indent >= 2 ? -2 : 0) : 2;
    } else if (is(name, "pre")) {
        brk(2);
        pre = !close;
        pre_start = pre;
    } else if (is(name, "ul") || is(name, "ol")) {
        if (!close && depth < 5) {
            depth++;
            list_n[depth] = is(name, "ol") ? 1 : 0;
            indent = depth * 2;
        } else if (close && depth > 0) {
            depth--;
            indent = depth * 2;
        }
        brk(depth ? 1 : 2);
    } else if (is(name, "li")) {
        if (!close) {
            brk(1);
            if (depth == 0)
                indent = 2;
            put_indent();
            llen = llen >= 2 ? llen - 2 : 0;    // the mark in the indent's last two columns
            if (list_n[depth]) {
                char d[8];
                char *e = num(d, list_n[depth]++);
                e[0] = '.';
                e[1] = 0;
                int n = strlen(d);
                llen = llen + 2 > n + 1 ? llen + 2 - n - 1 : 0;
                memcpy(line + llen, d, n);
                llen += n;
                line[llen++] = ' ';
            } else {
                line[llen++] = '*';
                line[llen++] = ' ';
            }
        }
    } else if (is(name, "div") || is(name, "tr") || is(name, "dt") || is(name, "center")
               || is(name, "section") || is(name, "article") || is(name, "header")
               || is(name, "footer") || is(name, "nav") || is(name, "main") || is(name, "figure")
               || is(name, "figcaption") || is(name, "caption") || is(name, "address")) {
        brk(1);
    } else if (is(name, "dd")) {
        brk(1);
        indent = close ? depth * 2 : depth * 2 + 4;
    } else if (is(name, "td") || is(name, "th")) {
        if (!close && (llen > indent || wlen)) {
            put_word();
            space = 1;
            wtext("|");
            put_word();
            space = 1;
        }
    } else if (is(name, "hr")) {
        brk(1);
        for (k = 0; k < g_cols; k++)
            line[llen++] = '-';
        end_line();
    } else if (is(name, "a")) {
        if (close) {
            end_link();
            if (g_ihas)
                img_link(g_ipend, "img");
            g_ihas = 0;
        } else if (attr("href", v, sizeof v)) {
            end_link();
            g_ihas = 0;
            keep_key(v);
            in_link = new_link(LINK, v);
        }
    } else if (is(name, "img")) {
        // (a dot or a spacer, under 16 pixels: no place in the text. No buffer more: the stack
        // is short here, and ent is free while a tag is read)
        int small = (attr("width", ent, 8) && atoi(ent) < 16) || (attr("height", ent, 8) && atoi(ent) < 16);
        int has = !small && nlinks < MAXLINKS && attr("src", v, sizeof v) && v[0];
        unsigned off = has ? lwrite(v) : 0;
        if (!attr("alt", v, 41))
            v[0] = 0;
        if (in_link >= 0) {
            if (v[0] || has) {
                white();
                wtext(v[0] ? v : "image");
            }
            if (has) {
                g_ipend = off;
                g_ihas = 1;
            }
        } else if (has)
            img_link(off, v[0] ? v : "image");
    } else if (is(name, "stay") || is(name, "here")) {      // (the site: where one goes on)
        g_swas = nlinks;
        g_top = (int)g_nlines - (name[0] == 's' ? g_was : 0);
        if (g_top < 0)
            g_top = 0;
    } else if (is(name, "form")) {
        brk(1);
        if (!close && nforms < MAXFORMS) {
            cur_form = nforms++;
            f_action[cur_form] = attr("action", v, sizeof v) ? lwrite(v) : 0xFFFF;
            f_hidden[cur_form][0] = 0;
        } else if (close)
            cur_form = -1;
    } else if (is(name, "input") && !close && cur_form >= 0)
        form_input(v);
}

void title_byte(int c)                  // the title's next byte (UTF-8 as it came: the status line shows Greek)
{
    int n = strlen(title);
    if (c < 32)
        c = ' ';
    if (n < (int)sizeof title - 4 && (c != ' ' || (n && title[n - 1] != ' '))) {
        title[n] = c;
        title[n + 1] = 0;
    }
}

void html_byte(int c)                   // a byte of the page
{
    c &= 255;
    if (plain) {
        text_cp(c);
        return;
    }
    if (state == S_TAG) {
        if (tquote) {
            if (c == tquote)
                tquote = 0;
        } else if ((c == '"' || c == '\'') && tlen && tag[tlen - 1] == '=') {
            tquote = c;
        } else if (c == '>') {
            tag[tlen] = 0;
            state = S_TEXT;
            if (tag[0] != '!' && tag[0] != '?')
                do_tag();
            return;
        }
        if (tlen < (int)sizeof tag - 1)
            tag[tlen++] = c;
        if (tlen == 3 && tag[0] == '!' && tag[1] == '-' && tag[2] == '-') {
            state = S_COMMENT;
            tag[0] = tag[1] = tag[2] = 0;
        }
        return;
    }
    if (state == S_COMMENT) {           // to "-->"
        tag[0] = tag[1];
        tag[1] = tag[2];
        tag[2] = c;
        if (c == '>' && tag[0] == '-' && tag[1] == '-')
            state = S_TEXT;
        return;
    }
    if (state == S_ENTITY) {
        if (c != ';' && elen < 10 && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                                      || (c >= '0' && c <= '9') || c == '#')) {
            ent[elen++] = c;
            return;
        }
        ent[elen] = 0;
        state = S_TEXT;
        unsigned v = entity(ent);
        if (in_title)
            title_byte(v && v < 128 ? v : ' ');
        else if (v && (c == ';' || ent[0] == '#'))
            text_cp(v);
        else {
            text_cp('&');
            for (int i = 0; ent[i]; i++)
                text_cp(ent[i]);
            if (c == ';')
                text_cp(';');
        }
        if (c == ';')
            return;
    }
    if (c == '<') {
        state = S_TAG;
        tlen = 0;
        tquote = 0;
        return;
    }
    if (skipping[0])
        return;
    if (c == '&') {
        state = S_ENTITY;
        elen = 0;
        return;
    }
    if (in_select)
        return;
    if (in_title) {
        title_byte(c);
        return;
    }
    if (u8left) {                       // UTF-8: put the character together
        if ((c & 0xC0) == 0x80) {
            u8cp = (u8cp << 6) | (c & 63);
            if (--u8left == 0)
                text_cp(u8big ? '?' : u8cp);
            return;
        }
        u8left = 0;
        text_cp('?');
    }
    u8big = 0;
    if (c >= 0xF0) {
        u8cp = 0;
        u8left = 3;
        u8big = 1;
    } else if (c >= 0xE0) {
        u8cp = c & 15;
        u8left = 2;
    } else if (c >= 0xC0) {
        u8cp = c & 31;
        u8left = 1;
    } else
        text_cp(c);
}

void feed(const char *p, int n)         // bytes of the page; the usual letters without a call
{
    // Runs of bytes that html_byte would only put away are found by the library and copied at
    // once (plan item 127: a loop of C took about a millisecond a letter): the letters of a
    // word, what stands between a tag's quotes, a tag's letters.
    while (n > 0) {
        if (state == S_TEXT && !u8left && !plain && !skipping[0] && !in_select && !in_title) {
            int lim = (int)sizeof word - 2 - wlen;
            if (lim > n)
                lim = n;
            int r = memrun(p, lim, 33, 126);
            if (r) {
                const char *q = memchr(p, '<', r);
                if (q)
                    r = q - p;
                q = memchr(p, '&', r);
                if (q)
                    r = q - p;
                memcpy(word + wlen, p, r);
                wlen += r;
                p += r;
                n -= r;
            }
            if (n <= 0)
                return;
        } else if (state == S_TAG && !plain && tlen >= 3) {
            int r, room = (int)sizeof tag - 1 - tlen;
            if (tquote) {               // to the quote that ends it (html_byte takes that one)
                const char *q = memchr(p, tquote, n);
                r = q ? q - p : n;
            } else
                r = memrun(p, n, 63, 255);      // (letters: not > nor a quote)
            if (r) {
                int k = r < room ? r : room > 0 ? room : 0;
                memcpy(tag + tlen, p, k);
                tlen += k;
                p += r;
                n -= r;
                if (n <= 0)
                    return;
            }
        }
        html_byte(*p++);
        n--;
    }
}

// ---- addresses ----
int split(const char *u, char *host, int *port, char *path)    // http://host[:port][/path]
{
    const char *p = u;
    int i = 0;
    if (starts(p, "http://"))
        p += 7;
    while (*p && *p != '/' && *p != ':' && *p != '?' && i < 63)
        host[i++] = *p++;
    host[i] = 0;
    *port = 80;
    if (*p == ':') {
        long v = atol(p + 1);
        *port = v > 0 && v < 65536 ? (int)v : 80;
        p++;
        while (*p >= '0' && *p <= '9')
            p++;
    }
    path[0] = 0;
    if (*p != '/')
        copyn(path, "/", 4);
    addn(path, p, UL);
    i = find(path, "#");
    if (i >= 0)
        path[i] = 0;
    return host[0] != 0;
}

void urlencode(char *to, const char *s, int size)       // for a query: a+b%2F
{
    int n = strlen(to);
    const char *hex = "0123456789ABCDEF";
    for (; *s && n < size - 4; s++) {
        int c = *s & 255;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
            || c == '-' || c == '_' || c == '.' || c == '~')
            to[n++] = c;
        else if (c == ' ')
            to[n++] = '+';
        else {
            to[n++] = '%';
            to[n++] = hex[c >> 4];
            to[n++] = hex[c & 15];
        }
    }
    to[n] = 0;
}

int local(const char *u) { return !starts(u, "http://") && !starts(u, "https://"); }

void resolve_url(const char *href, char *to)    // href against the page's address
{
    int i, j;
    while (*href == ' ')
        href++;
    if (starts(href, "http://") || starts(href, "https://") || starts(href, "mailto:")
        || starts(href, "javascript:") || starts(href, "ftp:")) {
        copyn(to, href, UL);
        return;
    }
    if (href[0] == '/' && href[1] == '/') {
        copyn(to, "http:", UL);
        addn(to, href, UL);
        return;
    }
    copyn(to, base, UL);
    if (local(base)) {                  // a file: its folder
        if (href[0] == '/') {
            copyn(to, href, UL);
            return;
        }
        for (i = strlen(to); i > 0 && to[i - 1] != '/'; i--)
            ;
        to[i] = 0;
        addn(to, href, UL);
        return;
    }
    j = 7;
    while (to[j] && to[j] != '/' && to[j] != '?')
        j++;
    if (href[0] == '/') {
        to[j] = 0;
        addn(to, href, UL);
        return;
    }
    i = find(to, "#");
    if (i >= 0)
        to[i] = 0;
    if (href[0] == '#')
        return;
    if (href[0] == '?') {
        i = find(to, "?");
        if (i >= 0)
            to[i] = 0;
        addn(to, href, UL);
        return;
    }
    i = find(to, "?");
    if (i >= 0)
        to[i] = 0;
    for (i = strlen(to); i > j && to[i - 1] != '/'; i--)
        ;
    if (i == j)
        to[i++] = '/';
    to[i] = 0;
    while (starts(href, "../")) {
        href += 3;
        for (i = strlen(to) - 1; i > j && to[i - 1] != '/'; i--)
            ;
        if (i > j)
            to[i] = 0;
    }
    while (starts(href, "./"))
        href += 2;
    addn(to, href, UL);
}

void through_frog(char *u)              // https:// through FrogFind's reader
{
    char t[UL];
    copyn(t, FROG, sizeof t);
    addn(t, frogkey[0] ? "read?a=" : "?q=", sizeof t);
    urlencode(t, u, sizeof t);
    if (frogkey[0]) {
        addn(t, "&k=", sizeof t);
        addn(t, frogkey, sizeof t);
    }
    copyn(u, t, UL);
}

// ---- the network ----
int sock = -1;
char rbuf[128];
int rn, rat;
long left;
int chunked;

int rbyte()                             // a byte of the answer, -1 at its end
{
    while (rat == rn) {
        rat = rn = 0;
        int n = read(sock, rbuf, sizeof rbuf);
        if (n <= 0)
            return -1;
        rn = n;
    }
    return rbuf[rat++] & 255;
}

int rline(char *l, int size)            // a line of the head: its length, -1 at the end
{
    int n = 0, c;
    for (;;) {
        c = rbyte();
        if (c < 0)
            return n ? n : -1;
        if (c == 10)
            break;
        if (c != 13 && n < size - 1)
            l[n++] = c;
    }
    l[n] = 0;
    return n;
}

char g_dtext[ROWS * (COLS + 1)];        // the text of the rows draw() shows; and room for request
int g_gif;                              // request: the answer is a picture, 1 a GIF, 2 another

// ---- by the site of LinCPC (plan item 228) ----
// For who has an account there (Community's login) http://SITE/api/web/s/HOST/PATH is the page
// https://HOST/PATH made simple, h/ one of http://. webpass asks the site for a pass and leaves it
// in /tmp/web/pass: the start of those addresses in a line, the pass in another. Nobody logged in:
// FrogFind's reader, as before.
char g_nopass;                          // there is none, and it was asked for (r asks again)

int run(const char *prog, const char *args)     // a program, to its end: 0 when it is not there
{
    int st, pid;
    desk_busy(1);
    pid = spawn(prog, args);
    if (pid > 0)
        while (wait(&st) != pid)
            ;
    desk_busy(0);
    return pid > 0;
}

char *pass_file()                       // its first line, the pass behind the 0; 0: no such file
{
    char *b = g_dtext + 5 * UL, *e;
    int fd = open("/tmp/web/pass", O_RDONLY, 0), n;
    if (fd < 0)
        return 0;
    n = read(fd, b, 120);
    close(fd);
    b[n > 0 ? n : 0] = 0;
    e = strchr(b, '\n');
    if (!e)
        return 0;
    *e = 0;
    return b;
}

char *pass()                            // the same, and one is asked for if there is none
{
    char *b = pass_file();
    if (b || g_nopass)
        return b;
    status("Asking the site for a pass");
    run("/usr/bin/webpass", "");
    b = pass_file();
    g_nopass = !b;
    return b;
}

int by_site(char *u)                    // u becomes the site's address for it: 1, or 0
{
    char *b = pass(), *t = g_dtext + 2 * UL;
    int s = starts(u, "https://"), i;
    if (!b)
        return 0;
    if (find(u, b) == 0)                // (it is one)
        return 1;
    i = find(u, "#");
    if (i >= 0)
        u[i] = 0;
    copyn(t, b, UL);
    addn(t, s ? "s/" : "h/", UL);
    if (strlen(t) + strlen(u) > UL + 5)
        return 0;
    addn(t, u + 7 + s, UL);
    copyn(u, t, UL);
    return 1;
}

int hexd(int c) { return c <= '9' ? c - '0' : (c | 32) - 87; }

void unfrog(char *u)                    // a page of FrogFind's reader (its results' links): the page
{                                       // itself, by the site
    int i = find(u, "read?a="), j = 0;
    if (i < 0 || !starts(u, FROG) || !pass())
        return;
    for (i += 7; u[i] && u[i] != '&'; i++)
        if (u[i] == '%' && u[i + 1] && u[i + 2]) {
            u[j++] = hexd(u[i + 1]) << 4 | hexd(u[i + 2]);
            i += 2;
        } else
            u[j++] = u[i];
    u[j] = 0;
    if (!local(u))
        by_site(u);
}

void unsite(char *u)                    // an address of the site's, to be seen: the one it stands for
{
    int i = find(u, "/api/web/");
    if (i < 0)
        return;
    for (i += 9; u[i] && u[i] != '/'; i++)
        ;
    copyn(u, u + i + (u[i] != 0), UL);
}

void through(char *u)                   // https://
{
    if (!by_site(u))
        through_frog(u);
}

// (Its path and its lines are in g_dtext, which only draw() uses otherwise: 400 bytes that were on
// the stack, of which Web has 1.6K, under a link followed, a form sent and a page loading: over
// 1.8K at the deepest, more than there was. Plan item 169.)
int request(const char *u, char *location, int *code)  // GET u: 0 and its head read, or -1
{
    char host[64], ni[52], addr[4];
    char *path = g_dtext, *l = g_dtext + UL;
    int port, n;
    if (!split(u, host, &port, path)) {
        copyn(g_msg, "That is no address", sizeof g_msg);
        return -1;
    }
    if (netinfo(ni) < 0 || (ni[0] & 3) != 3) {
        copyn(g_msg, "No network (an M4 Board is needed)", sizeof g_msg);
        return -1;
    }
    copyn(l, "Looking up ", UL);
    addn(l, host, 60);
    status(l);
    if (resolve(host, addr) < 0) {
        copyn(g_msg, "Host not found: ", sizeof g_msg);
        addn(g_msg, host, sizeof g_msg);
        return -1;
    }
    sock = socket(SOCK_STREAM);
    if (sock < 0) {
        copyn(g_msg, "No socket free", sizeof g_msg);
        return -1;
    }
    socktimeout(sock, 1000);
    copyn(l, "Connecting to ", UL);
    addn(l, host, 60);
    status(l);
    if (connect(sock, addr, port) < 0) {
        close(sock);
        sock = -1;
        copyn(g_msg, "Cannot connect to ", sizeof g_msg);
        addn(g_msg, host, sizeof g_msg);
        return -1;
    }
    socktimeout(sock, 1500);
    copyn(l, "GET ", UL);
    addn(l, path, UL + 10);
    addn(l, " HTTP/1.1\r\n", UL + 40);
    write(sock, l, strlen(l));
    char *b = starts(path, "/api/web/") ? pass_file() : 0;
    if (b && find(u, b) == 0) {         // (the pass goes to the site alone)
        copyn(l, "Pass: ", UL);
        addn(l, b + strlen(b) + 1, UL);
        l[strlen(l) - 1] = 0;           // (its line's end)
        addn(l, "\r\n", UL);
        write(sock, l, strlen(l));
    }
    copyn(l, "Host: ", UL);
    addn(l, host, UL);
    if (port != 80) {
        addn(l, ":", UL);
        num(l + strlen(l), port);
    }
    addn(l, "\r\nUser-Agent: LinCPC-deskweb/1.0\r\nAccept: text/html, text/plain, image/gif\r\n"
         "Connection: close\r\n\r\n", UL);
    write(sock, l, strlen(l));
    status("Waiting for the answer");
    rn = rat = 0;
    n = rline(l, UL);
    if (n < 12 || !starts(l, "http/")) {
        close(sock);
        sock = -1;
        copyn(g_msg, "No answer from ", sizeof g_msg);
        addn(g_msg, host, sizeof g_msg);
        return -1;
    }
    *code = atoi(l + 9);
    left = -1;
    chunked = 0;
    g_gif = 0;
    location[0] = 0;
    while ((n = rline(l, UL)) > 0) {
        if (starts(l, "content-length:"))
            left = atol(l + 15);
        else if (starts(l, "transfer-encoding:") && find(l, "hunked") >= 0)
            chunked = 1;
        else if (starts(l, "location:")) {
            char *p = l + 9;
            while (*p == ' ')
                p++;
            copyn(location, p, UL);
        } else if (starts(l, "content-type:")) {
            if (find(l, "text/plain") >= 0)
                plain = 1;
            else if (find(l, "image/") >= 0)        // no page: a picture, a GIF or another
                g_gif = find(l, "image/gif") >= 0 ? 1 : 2;
        }
    }
    return 0;
}

int body_byte()                         // the body's next byte, -1 at its end
{
    char l[16];
    if (chunked) {
        if (left <= 0) {
            if (left == 0)
                rline(l, sizeof l);
            if (rline(l, sizeof l) < 0)
                return -1;
            left = 0;
            for (int c = 0; l[c]; c++) {
                int d = l[c] | 32;
                if (d >= '0' && d <= '9')
                    left = left * 16 + d - '0';
                else if (d >= 'a' && d <= 'f')
                    left = left * 16 + d - 'a' + 10;
                else
                    break;
            }
            if (left == 0)
                return -1;
        }
        left--;
        return rbyte();
    }
    if (left == 0)
        return -1;
    if (left > 0)
        left--;
    return rbyte();
}

// ---- the cache: slots /tmp/web/c0 .. c7, and /tmp/web/index, a record of UL + 2 bytes for each
// slot: its address, and when it was used (a count: the smallest, the oldest) ----
char g_cn[16];                          // /tmp/web/cN

char *slot_name(int s)
{
    copyn(g_cn, "/tmp/web/c", sizeof g_cn);
    g_cn[10] = '0' + s;
    g_cn[11] = 0;
    return g_cn;
}

unsigned free_k()                       // free memory, as the status bar counts it
{
    char b[64];
    if (sysinfo(SI_MEM, 0, b) < 0)
        return 0;
    return ((b[4] & 255) | (b[5] & 255) << 8) >> 2;
}

// the slot that holds u (-1: none); with `oldest`, the slot to use for a new page
int slot_of(const char *u, int *oldest)
{
    char r[UL + 2];
    unsigned best = 0xFFFF;
    int at = -1;
    int fd = open("/tmp/web/index", O_RDONLY, 0);
    if (oldest)
        *oldest = 0;
    for (int s = 0; s < NSLOT; s++) {
        int n = fd >= 0 ? read(fd, r, UL + 2) : 0;     // (one after another: no seeking)
        if (n < UL + 2) {               // a slot never used
            if (oldest && best) {
                *oldest = s;
                best = 0;
            }
            continue;
        }
        unsigned used = (r[UL] & 255) | (r[UL + 1] & 255) << 8;
        r[UL - 1] = 0;
        if (u && !strcmp(r, u))
            at = s;
        if (oldest && used < best) {
            best = used;
            *oldest = s;
        }
    }
    if (fd >= 0)
        close(fd);
    return at;
}

unsigned g_used;                        // the count of uses

void slot_set(int s, const char *u)     // slot s holds u now (u 0: nothing)
{
    char r[UL + 2];
    memset(r, 0, sizeof r);
    if (u)
        copyn(r, u, UL);
    if (!g_used) {                      // (the largest count of the index, the first time)
        int fd = open("/tmp/web/index", O_RDONLY, 0);
        char b[UL + 2];
        for (int k = 0; k < NSLOT && fd >= 0; k++)
            if (read(fd, b, UL + 2) == UL + 2) {
                unsigned v = (b[UL] & 255) | (b[UL + 1] & 255) << 8;
                if (v > g_used)
                    g_used = v;
            }
        if (fd >= 0)
            close(fd);
    }
    g_used++;
    r[UL] = g_used;
    r[UL + 1] = g_used >> 8;
    int fd = open("/tmp/web/index", O_RDWR | O_CREAT, 0600);
    if (fd < 0)
        return;
    char z[UL + 2];
    memset(z, 0, sizeof z);
    for (int k = 0; k < s; k++)         // (slots before it never written: empty records)
        if (rd(fd, k * (UL + 2), z, 1) < 1) {
            SEEK(fd, k * (UL + 2));
            memset(z, 0, sizeof z);
            write(fd, z, UL + 2);
        }
    SEEK(fd, s * (UL + 2));
    write(fd, r, UL + 2);
    close(fd);
}

// A slot's file: a head, the links, the forms, the lines' places, the text, the links' strings
struct Head {
    char magic[2];
    unsigned nlines, tsize, lsize;
    int nlinks, nforms, cut;
};

void copy_file(int to, const char *from, unsigned n)
{
    char b[128];
    int fd = open(from, O_RDONLY, 0);
    while (fd >= 0 && n > 0) {
        int k = read(fd, b, n < 128 ? n : 128);
        if (k <= 0)
            break;
        write(to, b, k);
        n -= k;
    }
    if (fd >= 0)
        close(fd);
}

void w_arr(int fd, const void *p, int n) { write(fd, (const char *)p, n); }
void r_arr(int fd, void *p, int n) { read(fd, (char *)p, n); }

// ---- pictures in the page (plan item 182) ----
// A GIF of the page shows in the page itself, under the line of its link: rows of the grid are
// left empty for it there, and a picture of the desktop (deskimg.h) stands over them, moved and
// cut as the page scrolls (image_view). The desktop keeps two pictures at once, so two can be
// open: a third takes the place of the one opened first. The rows are lines of the page that its
// file does not have: g_nlines and the links' lines count them, so all that moves about the page
// goes on as it was, and draw, which reads the lines' text, takes them out again (pic_fline).
int g_dlines = -1, g_dtop = -1;         // what the scroll bar was told
enum { NPIC = 2 };
int p_on[NPIC];                         // open: 2 + the link it is of (1: of none: an address typed)
unsigned p_at[NPIC];                    // its first row: a line of the page
char p_ctl[NPIC];                       // its control (0: not made yet)
char p_rows[NPIC], p_h[NPIC];           // its rows, its lines
char p_y[NPIC], p_f[NPIC], p_n[NPIC];   // what the desktop was told last: where, from which line, how many
char p_old;                             // the one opened first of two
// One that the site made can be seen nearer (plan item 242): it makes the part that is wanted, and says behind the
// lines which that was: how near (each step twice as near), its middle, across and down, and how much is seen of the
// picture, across and down, all in 1024ths of its width. While a picture is held the cursor keys move about in it.
char p_w[NPIC], p_site[NPIC];           // its columns; the site made it: of which kind
struct Look { int z, x, y, w, h; };
Look p_look[NPIC];
int g_hold = -1, g_due = -1;            // the picture held; the one that is to come anew

void pic_shift(unsigned l, int d)       // the page's lines from l on are d lines further down
{
    for (int i = 0; i < nlinks; i++) {
        if (lk_line[i] >= l)
            lk_line[i] += d;
        if (lk_eline[i] >= l)
            lk_eline[i] += d;
    }
    for (int k = 0; k < NPIC; k++)
        if (p_on[k] && p_at[k] >= l)
            p_at[k] += d;
    g_nlines += d;
}

void pic_hide(int k)
{
    p_on[k] = 0;
    if (g_hold == k)
        g_hold = -1;
    if (p_n[k])                         // (not told twice)
        image_view(g_win, p_ctl[k], 1, 14, 0, 0);
    p_n[k] = 0;
    p_y[k] = 14;
    p_f[k] = 0;
}

void pic_close(int k)                   // picture k is put away: its rows leave the page
{
    if (!p_on[k])
        return;
    unsigned l = p_at[k];
    int rows = p_rows[k] & 255;
    pic_hide(k);
    pic_shift(l + rows, -rows);
    if ((unsigned)g_top >= l + rows)
        g_top -= rows;
    else if ((unsigned)g_top > l)
        g_top = l;
    if (g_top + g_rows > (int)g_nlines) // (the page's end is not left above the window's)
        g_top = (int)g_nlines > g_rows ? g_nlines - g_rows : 0;
    g_dlines = -1;                      // (the bar: the page is shorter)
}

void pics_close()                       // both, before the page is left (the history keeps the
{                                       // line it was at) or laid out again
    for (int k = 0; k < NPIC; k++)
        pic_close(k);
}

int pic_key(int c)                      // a key for a picture: 1, it was (what it wants comes with pic_due)
{
    int k = g_hold, i, plus = c == '+' || c == ';';
    if (k < 0) {
        if (!plus && c != '-')
            return 0;
        for (i = 0; i < NPIC; i++)      // the one whose link is chosen, or the one opened last
            if (p_on[i] && (p_on[i] == g_sel + 2 || (k < 0 && (i != p_old || !p_on[!i]))))
                k = i;
        if (c == '-' && (k < 0 || !p_look[k].z))
            return 0;                   // (a window's height back)
        if (k < 0 || p_on[k] < 2 || !p_site[k]) {
            copyn(g_msg, k < 0 ? "Open a picture first (RETURN)" : "Only pictures from the site", sizeof g_msg);
            return 1;
        }
        g_hold = k;
    }
    Look *p = &p_look[k];
    if (plus) {
        p->z++;
        p->w >>= 1;
        p->h >>= 1;
    } else if (c == '-') {
        if (!p->z)
            return 1;
        p->z--;
        p->w <<= 1;
        p->h <<= 1;
    } else if (c == 'A' + 128)
        p->y -= p->h - (p->h >> 2);
    else if (c == 'B' + 128)
        p->y += p->h - (p->h >> 2);
    else if (c == 'C' + 128)
        p->x += p->w >> 1;
    else if (c == 'D' + 128)
        p->x -= p->w >> 1;
    else {
        g_hold = -1;
        return c == 27;
    }
    if (p->x < 0)
        p->x = 0;
    if (p->y < 0)
        p->y = 0;
    g_due = k;
    return 1;
}

int pic_click(int row, int col)         // a click in a picture: nearer, with that place in the middle
{
    unsigned l = g_top + row;
    for (int k = 0; k < NPIC; k++)
        if (p_on[k] > 1 && p_site[k] && l >= p_at[k] && l < p_at[k] + p_rows[k] && col < p_w[k]) {
            Look *p = &p_look[k];
            p->x += (long)p->w * (2 * col + 1 - p_w[k]) / (2 * p_w[k]);
            p->y += (long)p->h * (2 * ((int)(l - p_at[k]) * 7 + 3) - p_h[k]) / (2 * p_h[k]);
            g_hold = k;
            return pic_key('+');
        }
    return 0;
}

void close_page()                       // what is shown is given up
{
    for (int k = 0; k < NPIC; k++)      // (its pictures with it: the links and lines are others next)
        if (p_on[k])
            pic_hide(k);
    if (g_slotfd >= 0)
        close(g_slotfd);
    g_slotfd = -1;
    for (int k = 0; k < 3; k++) {
        Wr *w = k == 0 ? &g_t : k == 1 ? &g_o : &g_l;
        if (w->fd >= 0)
            close(w->fd);
        w->fd = -1;
    }
    g_rt = g_ro = g_rl = -1;
}

int show_slot(int s)                    // the page of slot s is shown: 0, or -1
{
    close_page();
    int fd = open(slot_name(s), O_RDONLY, 0);
    if (fd < 0)
        return -1;
    Head h;
    r_arr(fd, &h, sizeof h);
    if (h.magic[0] != 'V' || h.magic[1] != g_cols || h.nlinks > MAXLINKS || h.nforms > MAXFORMS) {    // (laid
                                        // out for another width: not this page, it is fetched again)
        close(fd);
        return -1;
    }
    g_nlines = h.nlines;
    g_tsize = h.tsize;
    nlinks = h.nlinks;
    nforms = h.nforms;
    cut = h.cut;
    r_arr(fd, title, sizeof title);
    r_arr(fd, base, sizeof base);
    r_arr(fd, lk_off, nlinks * sizeof lk_off[0]);
    r_arr(fd, lk_line, nlinks * sizeof lk_line[0]);
    r_arr(fd, lk_eline, nlinks * sizeof lk_eline[0]);
    r_arr(fd, lk_col, nlinks);
    r_arr(fd, lk_ecol, nlinks);
    r_arr(fd, lk_kind, nlinks);
    r_arr(fd, lk_form, nlinks);
    r_arr(fd, f_action, sizeof f_action);
    r_arr(fd, f_hidden, sizeof f_hidden);
    g_bo = sizeof h + sizeof title + sizeof base + nlinks * (3 * sizeof lk_off[0] + 4) + sizeof f_action
           + sizeof f_hidden;
    g_bt = g_bo + 2 * g_nlines;
    g_bl = g_bt + h.tsize;
    g_slotfd = g_rt = g_ro = g_rl = fd;
    return 0;
}

int oldest_kept()                       // the slot in use that was used longest ago: -1 none
{
    char r[UL + 2];
    unsigned best = 0xFFFF;
    int at = -1;
    int fd = open("/tmp/web/index", O_RDONLY, 0);
    for (int s = 0; s < NSLOT && fd >= 0; s++)
        if (read(fd, r, UL + 2) == UL + 2 && r[0]) {
            unsigned used = (r[UL] & 255) | (r[UL + 1] & 255) << 8;
            if (used < best) {
                best = used;
                at = s;
            }
        }
    if (fd >= 0)
        close(fd);
    return at;
}

int keep(const char *u)                 // the page that came, into a slot of the cache: its slot
{
    int old;
    if (cut || free_k() < 300)
        return -1;
    int s = slot_of(u, &old);           // the slot it had, or the one used longest ago
    if (s < 0)
        s = old;
    flush_all();
    int fd = open(slot_name(s), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 && s == old && (s = oldest_kept()) >= 0)   // (no file left for a new slot: the
        fd = open(slot_name(s), O_WRONLY | O_TRUNC, 0);         // one used longest ago)
    if (fd < 0)
        return -1;
    Head h;
    h.magic[0] = 'V';
    h.magic[1] = g_cols;                // (the width it was laid out for)
    h.nlines = g_nlines;
    h.tsize = g_t.size;
    h.lsize = g_l.size;
    h.nlinks = nlinks;
    h.nforms = nforms;
    h.cut = cut;
    w_arr(fd, &h, sizeof h);
    w_arr(fd, title, sizeof title);
    w_arr(fd, base, sizeof base);
    w_arr(fd, lk_off, nlinks * sizeof lk_off[0]);
    w_arr(fd, lk_line, nlinks * sizeof lk_line[0]);
    w_arr(fd, lk_eline, nlinks * sizeof lk_eline[0]);
    w_arr(fd, lk_col, nlinks);
    w_arr(fd, lk_ecol, nlinks);
    w_arr(fd, lk_kind, nlinks);
    w_arr(fd, lk_form, nlinks);
    w_arr(fd, f_action, sizeof f_action);
    w_arr(fd, f_hidden, sizeof f_hidden);
    copy_file(fd, nm('o'), 2 * g_nlines);
    copy_file(fd, nm('t'), g_t.size);
    copy_file(fd, nm('l'), g_l.size);
    close(fd);
    slot_set(s, u);
    return s;
}

// ---- drawing ----
int g_tsum[ROWS], g_psum[ROWS];         // what each row shows, summed: its text, its styles
int g_tlines = -1, g_tlinks = -1;       // what tick() drew last

void redraw_all()
{
    for (int r = 0; r < ROWS; r++)
        g_tsum[r] = -1;
}

int sum_of(const char *t)               // (no multiplying: a Z80 has none)
{
    int sum = 0;
    for (int i = 0; t[i]; i++)
        sum = ((sum << 3) | ((sum >> 13) & 7)) ^ (t[i] + i);
    return sum & 0x7FFF;
}

// row r of the grid: t, a byte a column, Greek letters (0x80 + U+0380's low bits) made UTF-8, in
// messages of whole characters (55 bytes is what one holds; a 56th column of a space alone is not
// sent while the cell there is blank: g_last, or a letter of the page before stayed, plan item 150)
char g_last[ROWS];                      // the last column of each row has a letter

void put_row(int r, const char *t)
{
    char piece[56];
    int col = 0, last = t[g_cols - 1] != ' ';
    while (*t) {
        int b = memrun(t, 55, 1, 127), c = b;   // (plain text as it is: memrun, not a loop of C)
        memcpy(piece, t, b);
        while (t[c] && b + ((t[c] & 0x80) ? 2 : 1) <= 55) {
            int ch = t[c] & 255;
            if (ch & 0x80) {
                int cp = 0x380 | (ch & 0x7F);
                piece[b++] = 0xC0 | (cp >> 6);
                piece[b++] = 0x80 | (cp & 63);
            } else
                piece[b++] = ch;
            c++;
        }
        if (col >= g_cols - 1 && t[0] == ' ' && !t[1] && !g_last[r])
            break;
        piece[b] = 0;
        grid_put(g_win, g_grid, r, col, piece);
        t += c;
        col += c;
    }
    g_last[r] = last;
}

// (with draw, which calls them for every row: a call into another part of the program is 0.2 ms)
int pic_fline(unsigned v)               // line v of the page in the page's file; -1: a picture's row
{
    int f = v;
    for (int k = 0; k < NPIC; k++)
        if (p_on[k] && v >= p_at[k]) {
            if (v < p_at[k] + (p_rows[k] & 255))
                return -1;
            f -= p_rows[k] & 255;
        }
    return f;
}

void pic_place()                        // each one where its rows are in the window, cut where the
{                                       // window ends: the desktop is told when that changed
    for (int k = 0; k < NPIC; k++) {
        if (!p_on[k])
            continue;
        int r = (int)p_at[k] - g_top, first = 0;
        if (r < 0) {
            first = -r * 7;
            r = 0;
        }
        int lines = (p_h[k] & 255) - first, room = (g_rows - r) * 7;
        if (lines > room)
            lines = room;
        if (lines < 0)
            lines = 0;
        int y = lines ? 14 + r * 7 : 14;
        if (!lines)
            first = 0;
        if (y != (p_y[k] & 255) || first != (p_f[k] & 255) || lines != (p_n[k] & 255)) {
            p_y[k] = y;
            p_f[k] = first;
            p_n[k] = lines;
            image_view(g_win, p_ctl[k], 1, y, first, lines);
        }
    }
}

// The rows of the window come with two reads, the places of its lines and their text (three
// seeks and reads a row before: a hundred system calls a time), and what was a loop of C over
// a row's columns is the library's: memchr, memcpy, memset, memsum (plan item 127: each time
// took 0.7 s, and while the window fills it is done for every line that comes).
void draw()                             // the rows that changed
{
    char t[COLS + 1], a[COLS], ob[2 * ROWS + 2];
    unsigned at[ROWS + 1];
    if (g_slotfd < 0)
        flush_all();
    // the file's lines in the window: `have` of them from f0 on (a picture's rows are none of the
    // file's: pic_fline), of the fnl it has
    int have = 0, got = 0, f0 = g_top, fnl = g_nlines, pics = p_on[0] | p_on[1];
    if (!pics) {                        // (no picture: the lines of the window, as ever)
        have = g_nlines > (unsigned)g_top ? g_nlines - g_top : 0;
        if (have > g_rows)
            have = g_rows;
    } else {
        for (int k = 0; k < NPIC; k++)
            if (p_on[k])
                fnl -= p_rows[k] & 255;
        for (int r = 0; r < g_rows && (unsigned)(g_top + r) < g_nlines; r++) {
            int f = pic_fline(g_top + r);
            if (f >= 0 && !have++)
                f0 = f;
        }
    }
    if (have) {
        int no = f0 + have < fnl ? have + 1 : have;                         // (the last line ends
        int k = rd(g_ro, g_bo + 2 * f0, ob, 2 * no) >> 1;                   // where the text does)
        for (int i = 0; i <= have; i++)
            at[i] = i < k ? (ob[2 * i] & 255) | (ob[2 * i + 1] & 255) << 8 : g_tsize;
        unsigned n = at[have] > at[0] ? at[have] - at[0] : 0;
        if (n > sizeof g_dtext)
            n = sizeof g_dtext;
        got = rd(g_rt, g_bt + at[0], g_dtext, n);
    }
    int k0 = 0, hi = nlinks;            // the first link that reaches the window (they are in order)
    while (k0 < hi) {
        int m = (k0 + hi) >> 1;
        if (lk_eline[m] < (unsigned)g_top)
            k0 = m + 1;
        else
            hi = m;
    }
    for (int r = 0; r < g_rows; r++) {
        unsigned l = g_top + r;
        int any = 0;
        memset(t, ' ', g_cols);
        memset(a, 0, g_cols);
        t[g_cols] = 0;
        int f = !pics ? r : l < g_nlines ? pic_fline(l) - f0 : -1;      // (its line among those read)
        if (f >= 0 && f < have) {
            unsigned rel = at[f] - at[0];
            int n = at[f + 1] > at[f] ? at[f + 1] - at[f] : 0;
            if (rel < (unsigned)got) {
                if (n > got - (int)rel)
                    n = got - rel;
                if (n > g_cols)
                    n = g_cols;
                const char *p = g_dtext + rel, *nl = memchr(p, '\n', n);
                if (nl)
                    n = nl - p;
                memcpy(t, p, n);
            }
            for (int k = k0; k < nlinks; k++) {         // the links in this line
                if (lk_line[k] > l)
                    break;
                if (lk_eline[k] < l)
                    continue;
                int c0 = lk_line[k] == l ? lk_col[k] : 0, c1 = lk_eline[k] == l ? lk_ecol[k] : g_cols;
                if (c1 > g_cols)
                    c1 = g_cols;
                if (c0 < c1) {
                    memset(a + c0, k == g_sel ? GA_CODE : lk_kind[k] == LINK ? GA_STRONG | GA_LINE : GA_EM,
                           c1 - c0);
                    any = 1;
                }
            }
        }
        int sum = any ? (memsum(a, g_cols) & 0x3FFF) | 0x4000 : 0;
        int ts = memsum(t, g_cols) & 0x7FFF;
        if (ts != g_tsum[r] || sum != g_psum[r]) {
            g_tsum[r] = ts;
            g_psum[r] = sum;
            put_row(r, t);
            if (sum)
                grid_style(g_win, g_grid, r, 0, a, g_cols);
        }
    }
    if ((int)g_nlines != g_dlines || g_top != g_dtop) {
        g_dlines = g_nlines;
        g_dtop = g_top;
        scroll_set(g_win, g_bar, g_top, g_nlines, g_rows);
    }
    if (pics)
        pic_place();
}

void show_status()                      // the link chosen's address, or the page's title
{
    char s[UL];
    if (g_msg[0]) {
        status(g_msg);
        g_msg[0] = 0;
        return;
    }
    if (g_hold >= 0) {
        status("Arrows move, + - zoom, ESC ends");
        return;
    }
    if (g_sel >= 0 && (lk_kind[g_sel] == LINK || lk_kind[g_sel] == IMAGE)) {    // (a picture's address too)
        char h[UL];
        lread(lk_off[g_sel], h, sizeof h);
        resolve_url(h, s);
        unsite(s);
    } else if (g_sel >= 0)
        copyn(s, lk_kind[g_sel] == FIELD ? "A field: RETURN to fill it in"
              : "A button: RETURN sends the form", sizeof s);
    else
        copyn(s, title[0] ? title : url, sizeof s);
    int n = 0, k = 0;                   // (the status line holds 33 bytes: whole characters of
    while (s[k] && k < 34) {            // UTF-8, a Greek title cut short)
        n = k;
        k += (s[k] & 0xE0) == 0xC0 ? 2 : (s[k] & 0xF0) == 0xE0 ? 3 : 1;
    }
    s[k <= 33 ? k : n] = 0;
    status(s);
}

// ---- loading a page: while it comes, the window moves about what has come ----
int g_loading, g_stopped;
struct DeskEvent g_pend;                // an event that stopped the loading, done afterwards
int g_has_pend;

void start_page()
{
    close_page();
    for (int k = 0; k < 3; k++) {
        Wr *w = k == 0 ? &g_t : k == 1 ? &g_o : &g_l;
        w->fd = open(nm(k == 0 ? 't' : k == 1 ? 'o' : 'l'), O_RDWR | O_CREAT | O_TRUNC, 0600);
        w->size = w->done = 0;
        w->n = 0;
    }
    g_rt = g_t.fd;
    g_ro = g_o.fd;
    g_rl = g_l.fd;
    g_bt = g_bo = g_bl = 0;
    g_nlines = g_tsize = 0;
    nlinks = nforms = 0;
    g_ihas = 0;
    title[0] = 0;
    cut = 0;
    llen = wlen = space = indent = pre = nmark = 0;
    blank = 1;
    state = S_TEXT;
    skipping[0] = 0;
    in_title = in_select = 0;
    in_link = cur_form = -1;
    depth = 0;
    u8left = 0;
    g_top = 0;
    g_sel = -1;
    g_dlines = -1;
    g_tlines = -1;
    redraw_all();
}

void end_page()
{
    end_link();
    brk(1);
    flush_all();
}

int link_at(int row, int col)           // the link at a cell of the grid, -1 none
{
    unsigned l = g_top + row;
    for (int k = 0; k < nlinks; k++) {
        if (lk_line[k] > l)
            break;
        if (lk_eline[k] < l)
            continue;
        int c0 = lk_line[k] == l ? lk_col[k] : 0, c1 = lk_eline[k] == l ? lk_ecol[k] : g_cols;
        if (col >= c0 && col < c1)
            return k;
    }
    return -1;
}

int event_moves(struct DeskEvent *e);

void tick()                             // between pieces of the page: what came, and the events
{
    if ((int)g_nlines > g_top && g_dlines < g_top + g_rows) {   // the window not full yet: what came
        if ((int)g_nlines != g_tlines || nlinks != g_tlinks) {  // (only when a line or a link came:
            g_tlines = g_nlines;                                // every row read and summed again
            g_tlinks = nlinks;                                  // at every 64 bytes was most of
            draw();                                             // a page's time, plan item 121)
        }
    }
    else if ((int)g_nlines - g_dlines >= 8)     // (the bar: not at every line, each is a message
        scroll_set(g_win, g_bar, g_top, g_dlines = g_nlines, g_rows);     // and a piece drawn again)
    struct DeskEvent e;
    while (!g_stopped && desk_event(&e, 0) > 0)
        if (!event_moves(&e)) {         // not a move about the page: it stops the loading
            g_pend = e;
            g_has_pend = 1;
            g_stopped = 1;
        }
}

int pic_take();
void pic_show(const char *file, char *args);
void not_gif();
int pic_site(const char *u, char *args);

// u: 0 when a page came (an error page too), -1 when not (g_msg says why)
int load(const char *u0)
{
    char u[UL], *loc = tag, fb[64];     // (tag: free until the page's first byte. The stack has 1.5K, and what a
                                        // press or a field starts comes to here and goes deep: tests/webstack.py)
    int code = 0, n, c, tries;
    long got = 0;
    copyn(u, u0, sizeof u);
    plain = 0;
    g_loading = 1;
    g_stopped = 0;
    if (local(u)) {
        int fd = open(u, O_RDONLY, 0);
        if (fd < 0) {
            copyn(g_msg, "Cannot open ", sizeof g_msg);
            addn(g_msg, u, sizeof g_msg);
            g_loading = 0;
            return -1;
        }
        start_page();
        copyn(base, u, sizeof base);
        copyn(url, u, sizeof url);
        n = strlen(u);
        plain = n > 4 && (!strcmp(u + n - 4, ".txt") || !strcmp(u + n - 3, ".md"));
        while (!g_stopped && (n = read(fd, fb, sizeof fb)) > 0) {
            feed(fb, n);
            tick();
        }
        close(fd);
        end_page();
        g_loading = 0;
        return 0;
    }
    unfrog(u);
    for (tries = 0;; tries++) {
        if (starts(u, "https://"))
            through(u);
        if (!starts(u, "http://")) {
            copyn(g_msg, "Not possible here: ", sizeof g_msg);
            addn(g_msg, u, sizeof g_msg);
            g_loading = 0;
            return -1;
        }
        plain = 0;
        if (request(u, loc, &code) < 0) {
            g_loading = 0;
            return -1;
        }
        if (code >= 300 && code < 400 && loc[0] && tries < 6) {
            close(sock);
            sock = -1;
            copyn(base, u, sizeof base);
            resolve_url(loc, u);
            continue;
        }
        if (code == 401 && !tries && starts(g_dtext, "/api/web/")) {    // (the pass is too old: another)
            close(sock);
            sock = -1;
            unlink("/tmp/web/pass");
            if (pass())
                continue;
            copyn(g_msg, "Log in to Community first", sizeof g_msg);
            g_loading = 0;
            return -1;
        }
        break;
    }
    if (g_gif) {                        // no page: a picture, which the page that is there shows
        if (g_gif > 1) {                // (it stays as it is)
            close(sock);
            sock = -1;
            if (!pic_site(u, loc))
                not_gif();
        } else if (pic_take())
            pic_show(0, loc);
        g_loading = 0;
        return -1;
    }
    start_page();
    copyn(base, u, sizeof base);
    copyn(url, u0, sizeof url);
    keep_key(u);
    n = 0;
    while ((c = body_byte()) >= 0) {
        fb[n++] = c;
        if (n < (int)sizeof fb)
            continue;
        feed(fb, n);
        n = 0;
        tick();
        if (g_stopped)
            break;
        got += sizeof fb;
        if (!(got & 2047)) {
            char t[24];
            copyn(t, "Loading: ", sizeof t);
            num(t + strlen(t), got >> 10);
            addn(t, "K", sizeof t);
            status(t);
        }
    }
    if (!g_stopped)
        feed(fb, n);
    close(sock);
    sock = -1;
    end_page();
    g_loading = 0;
    if (g_stopped)
        copyn(g_msg, "Stopped: the rest of the page did not come", sizeof g_msg);
    else if (code >= 400) {
        copyn(g_msg, "The server says ", sizeof g_msg);
        num(g_msg + strlen(g_msg), code);
    } else if (cut)
        copyn(g_msg, "The page was too long: its end is not here", sizeof g_msg);
    return 0;
}

// ---- the history: a file of records, the address and where the page was ----
int g_nhist;

void push()
{
    pics_close();
    if (!url[0])
        return;
    char r[UL + 4];
    copyn(r, url, UL);
    r[UL] = g_top;
    r[UL + 1] = g_top >> 8;
    r[UL + 2] = g_sel;
    r[UL + 3] = g_sel >> 8;
    int fd = open(nm('h'), O_WRONLY | O_CREAT, 0600);
    if (fd < 0)
        return;
    SEEK(fd, g_nhist * (UL + 4));
    write(fd, r, UL + 4);
    close(fd);
    g_nhist++;
}

void first_link()                       // the first link in the window, if the chosen one is not
{
    if (g_sel >= 0 && (int)lk_line[g_sel] >= g_top && (int)lk_line[g_sel] < g_top + g_rows)
        return;
    g_sel = -1;
    for (int k = 0; k < nlinks; k++)
        if ((int)lk_line[k] >= g_top && (int)lk_line[k] < g_top + g_rows) {
            g_sel = k;
            return;
        }
}

// u shown: from the cache when it is there (and not `fresh`), else fetched
int open_page(const char *u, int fresh)
{
    int s = fresh ? -1 : slot_of(u, 0);
    if (s >= 0 && show_slot(s) == 0) {
        copyn(url, u, sizeof url);
        slot_set(s, u);
        g_top = 0;
        g_sel = -1;
        redraw_all();
        return 0;
    }
    if (load(u) < 0)
        return -1;
    if (!g_stopped) {                   // whole: into the cache, and shown from there
        int top = g_top, sel = g_sel;
        s = keep(url);
        if (s >= 0 && show_slot(s) == 0) {
            unlink(nm('t'));
            unlink(nm('o'));
            unlink(nm('l'));
            g_top = top;
            g_sel = sel;
        }
    }
    return 0;
}

int go(const char *u)                   // a new page, the one shown kept in the history
{                                       // (u is not url: push and load would change it)
    int l = find(url, "/api/web/l");
    char *what = l > 0 ? strchr(url + l, '.') : 0;
    if (!what || what[1] != 'o')        // (a list to choose from: it is the page before it that counts)
        g_was = g_sel >= 0 ? (int)lk_line[g_sel] - g_top : 0;
    push();
    g_swas = -1;
    if (open_page(u, 0) < 0) {
        g_nhist--;
        return -1;
    }
    if (g_swas >= 0 && g_swas < nlinks)
        g_sel = g_swas;
    first_link();
    return 0;
}

void back()
{
    if (!g_nhist) {
        copyn(g_msg, "This is the first page", sizeof g_msg);
        return;
    }
    char r[UL + 4];
    int fd = open(nm('h'), O_RDONLY, 0);
    g_nhist--;
    if (fd < 0 || rd(fd, g_nhist * (UL + 4), r, UL + 4) < UL + 4) {
        if (fd >= 0)
            close(fd);
        return;
    }
    close(fd);
    r[UL - 1] = 0;
    if (open_page(r, 0) == 0) {
        int top = (r[UL] & 255) | (r[UL + 1] & 255) << 8, sel = (r[UL + 2] & 255) | r[UL + 3] << 8;
        g_top = top < (int)g_nlines ? top : 0;
        g_sel = sel < nlinks ? sel : -1;
        first_link();
    }
}

void search(const char *words)
{
    char u[UL];
    copyn(u, FROG, sizeof u);
    addn(u, "?q=", sizeof u);
    urlencode(u, words, sizeof u);
    go(u);
}

void submit(int k, const char *value)   // a form sent: its fields, the button, the hidden fields
{
    char u[UL], rec[100], *p;
    int f = lk_form[k];
    if (f < 0 || f >= nforms) {
        copyn(g_msg, "That is not in a form", sizeof g_msg);
        return;
    }
    if (f_action[f] != 0xFFFF) {
        lread(f_action[f], rec, sizeof rec);
        resolve_url(rec, u);
    } else
        copyn(u, url, sizeof u);
    int i = find(u, "?"), live = find(u, "/api/web/l") > 0;     // (open at the site: the one field, it has the others)
    if (i >= 0)
        u[i] = 0;
    addn(u, "?", sizeof u);
    int first = 1;
    for (i = 0; i < nlinks; i++) {
        if (lk_form[i] != f || (live && i != k) || (lk_kind[i] == SUBMIT && i != k) || lk_kind[i] == LINK)
            continue;
        lread(lk_off[i], rec, sizeof rec);
        p = strchr(rec, 1);
        if (!p || p == rec)
            continue;
        *p++ = 0;
        if (!first)
            addn(u, "&", sizeof u);
        first = 0;
        urlencode(u, rec, sizeof u);
        addn(u, "=", sizeof u);
        urlencode(u, i == k && value ? value : p, sizeof u);
    }
    if (f_hidden[f][0]) {
        if (!first)
            addn(u, "&", sizeof u);
        addn(u, f_hidden[f], sizeof u);
    }
    go(u);
}

// ---- the field at the top: an address, a search, or a form's field ----
enum { F_NONE, F_ADDR, F_SEARCH, F_FORM };
int g_fmode, g_fk;

void ask(int mode, const char *what, const char *text)
{
    g_fmode = mode;
    ctl_text(g_win, g_field, text);
    win_keys(g_win, g_field);
    status(what);
}

// ---- a picture (plan item 169) ----
// An image of the page, or a link to a GIF (its address ends in .gif, or its server says image/gif:
// load). Fetched into a file, made a picture in the desktop's four pens by gifpic (a program of
// its own: LZW's tables are 16K, more than Web has), and shown in the page, under the line of its
// link (plan item 182: pic_place and the rest, above); RETURN on the link again puts it away. A
// picture of a page that is a file is the file. The M4 Board speaks no TLS: one at an https
// address is asked of FrogFind, as a page is. With the desktop in Mode 0 the picture is in
// colour, sixteen pens (pic_show).

int pic_take()                          // the answer's body into the file g: 1, or 0 and why (g_msg)
{
    char b[64];
    int n = 0, c = -1;
    unsigned got = 0;
    int fd = open(nm('g'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        while (got < 60000 && (c = body_byte()) >= 0) {
            b[n++] = c;
            if (n == sizeof b) {
                write(fd, b, n);
                got += n;
                n = 0;
            }
        }
        write(fd, b, n);
        close(fd);
    }
    close(sock);
    sock = -1;
    if (fd >= 0 && c < 0)
        return 1;
    copyn(g_msg, fd < 0 ? "No room for the picture" : "Picture too large (60K at most)", sizeof g_msg);
    unlink(nm('g'));
    return 0;
}

void not_gif()                          // (what is said here fits the status line: 32 characters)
{
    copyn(g_msg, "GIF only (log in to Community)", sizeof g_msg);
}

void pic_put(int whose);

// The picture at u by the site, which makes any kind the bytes of this screen (webpass fetches it): 0 when
// nobody has a pass. (Its address goes in a file: a program's arguments are short. Behind it, which part of
// the picture is wanted: of the one that is due, or all of a new one.)
int pic_site(const char *u, char *args)
{
    if (!pass())
        return 0;
    int fd = open(nm('g'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    write(fd, u, strlen(u));
    char *q = args;
    *q++ = '\n';
    q = num(q, g_due >= 0 ? p_look[g_due].z : 0);
    *q++ = ' ';
    q = num(q, g_due >= 0 ? p_look[g_due].x : 512);
    *q++ = ' ';
    q = num(q, g_due >= 0 ? p_look[g_due].y : 0);
    write(fd, args, q - args);
    close(fd);
    num(args, g_cols);
    addn(args, " ", UL);
    addn(args, nm('g'), UL);
    addn(args, " ", UL);
    addn(args, nm('p'), UL);
    unlink(nm('p'));
    pic_put(run("/usr/bin/webpass", args) ? 2 : 0);
    return 1;
}

// the GIF in `file` (0: the one fetched, the file g, which goes) in the page (args: UL bytes of room).
// gifpic knows the mode of the desktop on the screen (/tmp/.deskmode): in Mode 1 its picture is in
// the desktop's four pens, 'L' 'P', a byte a column; in Mode 0 in sixteen pens, 'L' '0', two bytes a
// column and the colours of pens 4 to 15 after the lines' count (plan item 175); in Mode 2 in the
// screen's two, 'L' '2', a byte a column (plan item 171).
void pic_show(const char *file, char *args)
{
    status("Drawing the picture ...");
    copyn(args, "-h 133 ", UL);
    addn(args, file ? file : nm('g'), UL);
    addn(args, " ", UL);
    addn(args, nm('p'), UL);
    unlink(nm('p'));
    pic_put(run("/usr/bin/gifpic", args));
}

void pic_put(int whose)                 // the picture in the file p, made by gifpic (1) or the site (2), into the page
{
    char *b = g_dtext;                  // (the rows' text buffer: free here, and Web's stack is short)
    unlink(nm('g'));
    int fd = open(nm('p'), O_RDONLY, 0);
    int sixteen = fd >= 0 && read(fd, b, 4) == 4 && b[0] == 'L' ? (b[1] == '0') + (b[1] == 'P') * 2 + (b[1] == '2') * 3 : 0;
    if (!sixteen || (sixteen == 1 && read(fd, b + 4, 12) != 12)) {      // (1: sixteen pens, 2: four, 3: two)
        if (whose == 2) {               // (the site says why)
            int n = rd(fd, 0, g_msg, 70);
            g_msg[n] = 0;
            n = find(g_msg, "\n");
            if (n >= 0)
                g_msg[n] = 0;
            if (!g_msg[0])
                copyn(g_msg, "No picture came", sizeof g_msg);
        } else if (whose)
            not_gif();
        else
            copyn(g_msg, "gifpic is missing: no pictures", sizeof g_msg);
        if (fd >= 0)
            close(fd);
        unlink(nm('p'));
        return;
    }
    int wb = b[2] & 255, h = b[3] & 255;
    if (wb > 80)
        wb = 80;
    int cols = sixteen == 1 ? wb >> 1 : wb;
    if (cols > g_cols)                  // (what is wider than the page is cut off)
        cols = g_cols;
    int nb = sixteen == 1 ? cols << 1 : cols, rows = (h + 6) / 7;
    // its place: the one that is free, or the one of the picture opened first, which goes; its
    // rows: under the last line of its link (of the first line shown, when it is of no link)
    int k = !p_on[0] ? 0 : !p_on[1] ? 1 : p_old, z = -1;
    if (g_due >= 0) {                   // (or it is there already, and another part of it wanted)
        k = g_due;
        z = p_look[k].z;
    } else
        p_old = !k;
    if (z < 0 || sixteen == 1 || p_site[k] != sixteen || p_h[k] != h || p_w[k] != cols) {      // (else: over its lines)
        pic_close(k);
        unsigned l = (g_sel >= 0 ? lk_eline[g_sel] : (unsigned)g_top) + 1;
        if (l > g_nlines)
            l = g_nlines;
        pic_shift(l, rows);
        p_at[k] = l;
        p_rows[k] = rows;
        p_h[k] = h;
        p_w[k] = cols;
        p_on[k] = g_sel + 2;
        p_site[k] = whose == 2 ? sixteen : 0;
        if (p_ctl[k])                   // (its control is made once: a window holds ten)
            image_again(g_win, p_ctl[k], sixteen == 1 ? 1 : sixteen == 3 ? 2 : 0, 1, 14, cols, h, b + 4);
        else
            p_ctl[k] = sixteen == 1 ? ctl_image16(g_win, 1, 14, cols, h, b + 4)
                       : sixteen == 3 ? ctl_image2(g_win, 1, 14, cols, h) : ctl_image(g_win, 1, 14, cols, h);
        p_y[k] = 14;                    // (as the desktop has it now: all its lines, at the top)
        p_f[k] = 0;
        p_n[k] = 255;
        if ((int)l + rows > g_top + g_rows) {   // the page moves up for it, its link still in the window
            g_top = l + rows - g_rows;
            if (g_top > (int)l - 1)
                g_top = l - 1;
            if (g_top < 0)
                g_top = 0;
        }
    }
    draw();                             // its rows empty and the picture over them: its lines as they come
    int ic = p_ctl[k];
    b += 16;
    for (int y = 0; y < h && read(fd, b, wb) == wb; y++) {
        image_put(g_win, ic, y, 0, b, nb > 56 ? 56 : nb);       // (a message holds 56 bytes of it)
        if (nb > 56)
            image_put(g_win, ic, y, 56, b + 56, nb - 56);
    }
    if (read(fd, b, 9) == 9) {          // which part of it that was
        p_look[k].z = b[0];
        p_look[k].x = b[1] | b[2] << 8;
        p_look[k].y = b[3] | b[4] << 8;
        p_look[k].w = b[5] | b[6] << 8;
        p_look[k].h = b[7] | b[8] << 8;
        if (z > p_look[k].z)
            copyn(g_msg, "It goes no nearer", sizeof g_msg);
    } else
        p_site[k] = 0;
    close(fd);
    unlink(nm('p'));
    if (z < 0)
        copyn(g_msg, p_site[k] ? "+ nearer, RETURN closes it" : "RETURN again closes the picture", sizeof g_msg);
}

int gif_name(const char *u);

void picture(char *u, char *loc)        // the picture at u (loc: room for an address, UL bytes)
{
    int code = 0, tries;
    if (local(u)) {
        pic_show(u, loc);
        return;
    }
    if ((!gif_name(u) || starts(u, "https://") || find(u, "/api/web/") > 0) && pass()) {
        status("Loading the picture ...");
        pic_site(u, loc);
        return;
    }
    status("Loading the picture ...");
    for (tries = 0;; tries++) {
        if (starts(u, "https://"))      // (FrogFind fetches it, and passes on what is no page)
            through_frog(u);
        if (request(u, loc, &code) < 0)
            return;
        if (code < 300 || code >= 400 || !loc[0] || tries == 3)
            break;
        close(sock);                    // it has moved: to where it says, read against where it was.
        sock = -1;                      // (The page's own address is put back: its links are read
        char *keep = g_dtext + 2 * UL;  // against it. g_dtext: request's, and free again.)
        copyn(keep, base, UL);
        copyn(base, u, UL);
        resolve_url(loc, u);
        copyn(base, keep, UL);
    }
    if (code >= 300) {
        close(sock);
        sock = -1;
        copyn(g_msg, "No picture there", sizeof g_msg);
        return;
    }
    if (pic_take())
        pic_show(0, loc);
}

int gif_name(const char *u)             // does the address end in .gif (before its ? or #)?
{
    int n = 0;
    while (u[n] && u[n] != '?' && u[n] != '#')
        n++;
    return n > 4 && starts(u + n - 4, ".gif");
}

void pic_due()                          // the picture whose part has changed: that part, from the site
{
    char u[UL], *h = tag;               // (as in follow)
    int k = g_due;
    if (k < 0)
        return;
    g_sel = p_on[k] - 2;
    lread(lk_off[g_sel], h, UL);
    resolve_url(h, u);
    status("Loading the picture ...");
    if (!pic_site(u, h))
        copyn(g_msg, "Log in to Community first", sizeof g_msg);
    g_due = -1;
    g_hold = k;
}

void follow()
{
    char *h = tag, u[UL];               // (the tag's 200 bytes are free while no page is read: the
                                        // stack has 1.5K, and a page read from here goes deep)
    if (g_sel < 0) {
        copyn(g_msg, "No link chosen", sizeof g_msg);
        return;
    }
    lread(lk_off[g_sel], h, UL);
    if (lk_kind[g_sel] == FIELD) {
        char *p = strchr(h, 1);
        g_fk = g_sel;
        ask(F_FORM, "Type the text, then RETURN: the form is sent", p ? p + 1 : "");
        return;
    }
    if (lk_kind[g_sel] == SUBMIT) {
        submit(g_sel, 0);
        return;
    }
    for (int k = 0; k < NPIC; k++)      // its picture is open: put away
        if (p_on[k] == g_sel + 2) {
            pic_close(k);
            copyn(g_msg, "The picture is put away", sizeof g_msg);
            return;
        }
    resolve_url(h, u);
    if (lk_kind[g_sel] == IMAGE || gif_name(u) || find(u, "/api/web/i") > 0) {
        picture(u, h);
        return;
    }
    if (starts(u, "mailto:") || starts(u, "javascript:") || starts(u, "ftp:")) {
        copyn(g_msg, "Not possible here: ", sizeof g_msg);
        addn(g_msg, u, sizeof g_msg);
        return;
    }
    go(u);
}

void down()                             // the next link, or the text further on
{
    if (g_sel + 1 < nlinks && g_sel >= 0 && (int)lk_line[g_sel + 1] < g_top + g_rows) {
        g_sel++;
        return;
    }
    if (g_sel < 0 && nlinks && (int)lk_line[0] >= g_top && (int)lk_line[0] < g_top + g_rows) {
        g_sel = 0;
        return;
    }
    if (g_top + g_rows < (int)g_nlines) {
        g_top += g_rows / 2;
        if (g_sel + 1 < nlinks && (int)lk_line[g_sel + 1] >= g_top && (int)lk_line[g_sel + 1] < g_top + g_rows)
            g_sel++;
        else if (g_sel >= 0 && (int)lk_line[g_sel] < g_top)
            first_link();
    }
}

void up()
{
    if (g_sel > 0 && (int)lk_line[g_sel - 1] >= g_top) {
        g_sel--;
        return;
    }
    if (g_top > 0) {
        g_top -= g_rows / 2;
        if (g_top < 0)
            g_top = 0;
        if (g_sel > 0 && (int)lk_line[g_sel - 1] >= g_top)
            g_sel--;
        else if (g_sel >= 0 && (int)lk_line[g_sel] >= g_top + g_rows)
            first_link();
    }
}

void page(int d)                        // a window's height on (1) or back (-1)
{
    if (d > 0 && g_top + g_rows < (int)g_nlines)
        g_top += g_rows - 1;
    else if (d < 0) {
        g_top -= g_rows - 1;
        if (g_top < 0)
            g_top = 0;
    }
    first_link();
}

// ---- events ----
int g_kesc;                             // in ESC [ x
int g_quit;

int key_move(int c)                     // a key that moves about the page: 1 (done)
{
    if (c == 'A' + 128)
        up();
    else if (c == 'B' + 128)
        down();
    else if (c == ' ')
        page(1);
    else if (c == '-')
        page(-1);
    else
        return 0;
    return 1;
}

int keys_of(const char *p, int *k, int n)       // the keys of a message, ESC [ x as x + 128
{
    int m = 0;
    for (; *p && m < n; p++) {
        int c = *p & 255;
        if (g_kesc == 1) {
            g_kesc = c == '[' ? 2 : 0;
            if (!g_kesc)
                k[m++] = 27;
            continue;
        }
        if (g_kesc == 2) {
            g_kesc = 0;
            if (c >= '0' && c <= '9')   // (ESC [ 3: CLR)
                c = 'Z';
            k[m++] = c + 128;
            continue;
        }
        if (c == 27) {
            g_kesc = 1;
            if (!p[1])                  // ESC alone
                g_kesc = 0, k[m++] = 27;
            continue;
        }
        k[m++] = c;
    }
    return m;
}

// while loading: an event that only moves about the page is done (1); another waits (0)
int event_moves(struct DeskEvent *e)
{
    if (e->kind == EV_SCROLL) {
        int d = e->key == SCROLL_UP ? -1 : e->key == SCROLL_DOWN ? 1
                : e->key == SCROLL_PAGEUP ? -(g_rows - 1) : g_rows - 1;
        g_top += d;
        if (g_top > (int)g_nlines - 1)
            g_top = g_nlines ? g_nlines - 1 : 0;
        if (g_top < 0)
            g_top = 0;
        first_link();
        draw();
        return 1;
    }
    if (e->kind == EV_KEY) {
        int k[16], n = keys_of(e->text, k, 16), i;
        for (i = 0; i < n; i++)         // (RETURN with no link chosen: nothing to follow, as a
            if (!key_move(k[i]) && !((k[i] == 13 || k[i] == 10) && g_sel < 0))  // held key repeats it)
                break;
        draw();
        show_status();
        if (i == n)
            return 1;
        if (k[i] == 27) {               // ESC: just stop
            e->kind = EV_NONE;
            return 0;
        }
        e->text[0] = k[i] >= 128 ? 27 : k[i];   // (the key that stops it, done afterwards)
        e->text[1] = k[i] >= 128 ? '[' : 0;
        e->text[2] = k[i] >= 128 ? k[i] - 128 : 0;
        e->text[3] = 0;
        return 0;
    }
    if (e->kind == EV_GRID && link_at(e->key, e->col) < 0)
        return 1;                       // (a click beside the links: nothing to stop for)
    return e->kind != EV_MENU && e->kind != EV_ENTER && e->kind != EV_CLOSE && e->kind != EV_GRID;
}

void programs()                         // the page shown, opened with its programs by the site: s/HOST/PATH
{                                       // is j/HOST/PATH then, h/ is k/ (plan item 241)
    char u[UL];
    int i, j;
    copyn(u, url, sizeof u);
    if (local(u) || !by_site(u)) {
        copyn(g_msg, local(u) ? "That is a file" : "Log in to Community first", sizeof g_msg);
        return;
    }
    i = find(u, "/api/web/") + 9;
    if ((u[i] | 32) != 's' && (u[i] | 32) != 'h') {
        copyn(g_msg, "It has them already", sizeof g_msg);
        return;
    }
    u[i] = (u[i] | 32) == 's' ? 'j' : 'k';
    for (j = i + 1; u[j] >= '0' && u[j] <= '9'; j++)    // (which part of it: the first)
        ;
    memmove(u + i + 1, u + j, strlen(u + j) + 1);
    go(u);
}

void reload()                           // the page again, where it was
{
    pics_close();
    g_nopass = 0;                       // (somebody may have logged in since)
    int top = g_top, sel = g_sel;
    char u[UL];
    copyn(u, url, sizeof u);
    if (open_page(u, 1) == 0) {
        g_top = top < (int)g_nlines ? top : 0;
        g_sel = sel < nlinks ? sel : -1;
    }
}

void address(const char *text)          // what was typed after g
{
    char u[UL];
    copyn(u, text, sizeof u);
    if (local(u) && strchr(u, '.') && u[0] != '/') {
        copyn(u, "http://", sizeof u);
        addn(u, text, sizeof u);
    }
    go(u);
}

void key(int c)                         // a key, not while a page loads
{
    if (pic_key(c) || key_move(c))
        return;
    if (c == 13 || c == 10 || c == 'C' + 128)
        follow();
    else if (c == 'D' + 128 || c == 127 || c == 8 || c == 'Z' + 128 || c == 'b')
        back();
    else if (c == 's' || c == '/')
        ask(F_SEARCH, "Search FrogFind: type the words, then RETURN", "");
    else if (c == 'g')
        ask(F_ADDR, "An address (or a file), then RETURN", "http://");
    else if (c == 'h')
        go(FROG);
    else if (c == 'r')
        reload();
    else if (c == 'j')
        programs();
    else if (c == 'q')
        g_quit = 1;
    else if (c == 'H' + 128) {
        g_top = 0;
        first_link();
    }
}

void enter(const char *text)            // RETURN in the field at the top
{
    int mode = g_fmode;
    g_fmode = F_NONE;
    win_keys(g_win, 0);
    if (mode == F_FORM)
        submit(g_fk, text);
    else if (mode == F_SEARCH && text[0])
        search(text);
    else if (text[0] && strcmp(text, "http://"))
        address(text);
}

// The window has another size (EV_SIZE: w columns, h lines under the title and the menus): the
// grid, the scroll bar, the address and the status for it. Another width: the page is laid out
// again, which is the page fetched again (its lines were made as it came, not kept as HTML),
// or taken from the cache if it was seen at this width.
void size(int w, int h)
{
    int cols = w - 5, rows = (h - 25) / 7;
    if (cols > COLS) cols = COLS;
    if (cols < 20) cols = 20;
    if (rows > ROWS) rows = ROWS;
    if (rows < 2) rows = 2;
    int wider = cols != g_cols;
    if (wider)                          // (the page is laid out again: without its pictures)
        pics_close();
    g_cols = cols;
    g_rows = rows;
    ctl_place(g_win, g_grid, 1, 14, cols, rows);
    ctl_place(g_win, g_bar, cols + 2, 14, 2, rows * 7);
    ctl_place(g_win, g_field, 5, 0, cols - 4, 0);
    ctl_place(g_win, g_status, 1, 14 + rows * 7 + 2, 0, 0);
    memset(g_last, 1, sizeof g_last);   // (the grid is empty: every row whole)
    memset(p_n, 255, sizeof p_n);       // (and a picture is told its place again)
    g_dlines = g_dtop = -1;
    redraw_all();
    if (wider) {
        int top = g_top, old = g_nlines;
        char u[UL];
        copyn(u, url, sizeof u);
        if (open_page(u, 0) == 0 && old)        // (about where it was: the lines are others now)
            g_top = (long)top * g_nlines / old;
        g_sel = -1;
        first_link();
    }
}

void event(struct DeskEvent *e)
{
    if (e->kind == EV_SIZE && e->win == g_win) {
        size(e->ctl, e->key);
        return;
    }
    if (e->kind == EV_KEY) {
        int k[16], n = keys_of(e->text, k, 16);
        for (int i = 0; i < n && !g_quit; i++)
            key(k[i]);
    } else if (e->kind == EV_ENTER)
        enter(e->text);
    else if (e->kind == EV_GRID) {      // a click on a link follows it
        int k = link_at(e->key, e->col);
        if (k >= 0) {
            g_sel = k;
            draw();
            follow();
        } else
            pic_click(e->key, e->col);
    } else if (e->kind == EV_SCROLL)
        event_moves(e);
    else if (e->kind == EV_MENU) {
        if (e->ctl == 0) {              // Web: Back, Reload, With its programs, FrogFind, Quit
            if (e->key == 0)
                back();
            else if (e->key == 1)
                key('r');
            else if (e->key == 2)
                key('j');
            else if (e->key == 3)
                go(FROG);
            else
                g_quit = 1;
        } else if (e->ctl == 1)         // Go: Address, Search
            key(e->key == 0 ? 'g' : 's');
        else                            // Picture: Nearer, Farther
            pic_key(e->key == 0 ? '+' : '-');
    } else if (e->kind == EV_CLOSE)
        g_quit = 1;
    pic_due();
}

void dump(const char *u)                // -dump: the page's lines on the output, and where it came from
{
    char b[COLS + 2];
    int cached = slot_of(u, 0) >= 0;
    if (open_page(u, 0) < 0) {
        printf("deskweb: %s\n", g_msg);
        return;
    }
    if (g_slotfd < 0)
        flush_all();
    printf("== %s: %u lines, %d links%s\n", u, g_nlines, nlinks,
           cached ? ", from the cache" : g_slotfd >= 0 ? ", kept" : "");
    for (unsigned l = 0; l < g_nlines; l++) {
        unsigned s = line_at(l), e = line_at(l + 1);
        int n = rd(g_rt, g_bt + s, b, e > s && e - s <= COLS + 1 ? e - s : COLS + 1);
        b[n] = 0;
        printf("%s", b);
    }
}

void names()                            // /tmp/web/PID
{
    char d[8];
    num(d, getpid());
    mkdir("/tmp/web", 0700);
    copyn(g_tn, "/tmp/web/", sizeof g_tn);
    addn(g_tn, d, sizeof g_tn);
    g_tl = strlen(g_tn);                // (and the letter, nm, with the 0 after it)
    g_tn[g_tl + 1] = 0;
    g_t.fd = g_o.fd = g_l.fd = -1;
}

int main(int argc, char **argv)
{
    names();
    if (argc > 2 && !strcmp(argv[1], "-dump")) {        // (no window: for tests)
        for (int a = 2; a < argc; a++)
            dump(argv[a]);
        close_page();
        unlink(nm('t'));
        unlink(nm('o'));
        unlink(nm('l'));
        return 0;
    }
    if (desk_join(4) < 0) {
        printf("deskweb: no desktop runs (startx)\n");
        return 1;
    }
    // The last priority (plan item 125): Web's turns are a jiffy, not six, and desk, which draws
    // the pointer, comes between them; while a page loads both want the machine, and with turns
    // of 120 ms the pointer moved in 6 to 31 frames of 150, after 2 seconds at worst. Alone,
    // Web has the whole machine all the same.
    setnice(0, 19);
    g_win = win_new("Web", 4, 6, C0 + 5, 14 + R0 * 7 + 11);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_menu(g_win, "Web|Back (LEFT)|Reload (r)|With its programs (j)|FrogFind (h)|Quit");
    win_menu(g_win, "Go|Address (g)|Search (s)");
    win_menu(g_win, "Picture|Nearer (+)|Farther (-)");
    g_grid = ctl_sgrid(g_win, 1, 14, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 14, R0 * 7);
    ctl_label(g_win, 1, 2, "Go:");
    g_field = ctl_field(g_win, 5, 0, C0 - 4, "");
    g_status = ctl_label(g_win, 1, 14 + R0 * 7 + 2, "");
    win_show(g_win);
    copyn(url, argc > 1 ? argv[1] : FROG, sizeof url);  // (load takes a copy of it first)
    if (url[0] == '@') {                // @FILE: the address is in it (News: a program's arguments are short)
        int fd = open(url + 1, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, url, sizeof url - 1);
        if (fd >= 0)
            close(fd);
        url[n > 0 ? n : 0] = 0;
    }
    if (open_page(url, 0) < 0) {
        start_page();
        end_page();
    }
    first_link();
    for (;;) {
        if (g_has_pend) {               // the event that stopped a page loading
            g_has_pend = 0;
            event(&g_pend);
        } else {
            draw();
            show_status();
            struct DeskEvent e;
            if (g_quit || desk_event(&e, -1) <= 0)
                break;
            event(&e);
        }
        if (g_quit)
            break;
    }
    close_page();
    unlink(nm('t'));
    unlink(nm('o'));
    unlink(nm('l'));
    unlink(nm('h'));
    win_close(g_win);
    desk_close();
    return 0;
}
