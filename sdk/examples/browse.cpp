// browse.cpp - a web browser for the terminal, made for FrogFind (http://frogfind.com/): it
// searches the web through FrogFind and reads pages through FrogFind's reader, which turns any page,
// https ones too, into simple HTML over plain HTTP (the M4 Board has no TLS).
//
//      browse                          FrogFind's first page
//      browse -s amstrad cpc           a search
//      browse http://host/page         a page (a file's name: the HTML of a file)
//      browse -dump ADDRESS            the page as text on standard output, its links after it
//
//      on the PC:   tools/lcc.py sdk/examples/browse.cpp -o BROWSE --pages 96
//
// The keys: UP and DOWN go from link to link (and scroll), SPACE / - a screen on / back, RETURN or
// RIGHT follows the link, LEFT or DEL goes back, s searches, g goes to an address, a number
// chooses link N, = shows the addresses, r loads the page again, h FrogFind, q quits.
//
// While a page loads, UP/DOWN/SPACE/- move about what has come; RETURN on a link, or another key,
// stops the loading (ESC only stops it). With more than 500K free, the page left for another is kept
// for one Back at once (plan items 82, 83).
//
// A page is read as it comes and only what is shown is kept: its lines in /tmp (the RAM file
// system, which is not saved), its links and their addresses in another file. A link is shown with
// its number, [12]Like this; the chosen one inverse. Forms that use GET work: a text field is
// [___], RETURN on it asks for the text and sends the form. https:// addresses, and links to them,
// go through FrogFind's reader; FrogFind's own links carry a key (k=) that the reader wants, which
// is kept from the pages that had it. No images, no scripts, no cookies.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_DEL, K_HOME, K_END, K_PGUP, K_PGDN, K_ESC, K_NONE };
enum { RAW = 0, NDELAY = 16 };

const char *FROG = "http://frogfind.com/";

// ---- small things ----
char *num(char *p, unsigned v)          // v in digits at p: where they end
{
    char d[11];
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
    int i = 0;
    while (from[i] && i < size - 1) {
        to[i] = from[i];
        i++;
    }
    to[i] = 0;
}

void addn(char *to, const char *from, int size)
{
    int n = strlen(to);
    copyn(to + n, from, size - n);
}

int starts(const char *s, const char *with)     // does s start with this (letters in any case)?
{
    int a, b;
    for (; *with; s++, with++) {
        a = *s;
        b = *with;
        if (a >= 'A' && a <= 'Z')
            a += 32;
        if (a != b)
            return 0;
    }
    return 1;
}

int find(const char *s, const char *part)       // where part is in s, or -1
{
    int i, j;
    for (i = 0; s[i]; i++) {
        for (j = 0; part[j] && s[i + j] == part[j]; j++)
            ;
        if (!part[j])
            return i;
    }
    return -1;
}

// ---- the screen ----
int W = 80, H = 24;                     // the text's columns, and rows (the last row is the status)
int dump;                               // -dump: the page to standard output
char obuf[256];
int on;

void oflush()
{
    if (on)
        write(1, obuf, on);
    on = 0;
}

void outc(int c)
{
    obuf[on++] = c;
    if (on == sizeof obuf)
        oflush();
}

void out(const char *s)
{
    while (*s)
        outc(*s++);
}

void outnum(unsigned v)
{
    char d[7];
    num(d, v);
    out(d);
}

void at(int row, int col)
{
    outc(27);
    outc('[');
    outnum(row + 1);
    outc(';');
    outnum(col + 1);
    outc('H');
}

void inverse(int yes) { out(yes ? "\033[7m" : "\033[0m"); }
void eol() { out("\033[0K"); }

// ---- the page's files ----
char tname[24], lname[24];              // /tmp/brwNNt, /tmp/brwNNl
int tfd = -1, lfd = -1;
char tbuf[512], lbuf[512];
int tn, ln;
unsigned tsize, lsize;                  // what is in the files

void wflush(int fd, char *buf, int *n)
{
    if (*n)
        write(fd, buf, *n);
    *n = 0;
}

void twrite(const char *p, int n)
{
    int k;
    tsize += n;
    while (n > 0) {
        k = (int)sizeof tbuf - tn;
        if (k > n)
            k = n;
        memcpy(tbuf + tn, p, k);
        tn += k;
        p += k;
        n -= k;
        if (tn == sizeof tbuf)
            wflush(tfd, tbuf, &tn);
    }
}

unsigned lwrite(const char *s)          // a string and its 0 into the links' file: where it starts
{
    unsigned at = lsize;
    int n = strlen(s) + 1, k;
    lsize += n;
    while (n > 0) {
        k = (int)sizeof lbuf - ln;
        if (k > n)
            k = n;
        memcpy(lbuf + ln, s, k);
        ln += k;
        s += k;
        n -= k;
        if (ln == sizeof lbuf)
            wflush(lfd, lbuf, &ln);
    }
    return at;
}

void lread(unsigned at, char *to, int size)     // a string of the links' file
{
    int n;
    lseek(lfd, at);
    n = read(lfd, to, size - 1);
    if (n < 0)
        n = 0;
    to[n] = 0;
}

// ---- the page as it is shown ----
enum { MAXLINES = 1400, MAXLINKS = 300, MAXFORMS = 4 };
enum { LINK = 0, FIELD = 1, SUBMIT = 2 };
unsigned lines[MAXLINES + 1];           // where each line starts in the text's file
int nlines;
unsigned lk_off[MAXLINKS];              // a link's address (or field) in the links' file
unsigned lk_line[MAXLINKS], lk_eline[MAXLINKS];
char lk_col[MAXLINKS], lk_ecol[MAXLINKS], lk_kind[MAXLINKS], lk_form[MAXLINKS];
int nlinks;
char f_action[MAXFORMS][160];           // a form: where it goes, and its hidden fields (a=1&b=2)
char f_hidden[MAXFORMS][160];
int nforms;
char title[64];
int cut;                                // the page was too long to keep whole

// ---- putting text into lines ----
char line[320];                         // the line being made (UTF-8: more bytes than columns)
int llen, lcol;
char word[200];                         // the word being made, not in the line yet
int wlen, wcol;
int space;                              // a space is due before the next word
int blank;                              // empty lines written in a row
int indent;
int pre;                                // in <pre>: spaces and line ends as they are
int pre_start;                          // <pre> has just begun
enum { MAXMARK = 6 };
int mk_link[MAXMARK], mk_col[MAXMARK], mk_end[MAXMARK];  // where in the word a link starts or ends
int nmark;
int nwords;                             // words put into lines so far
int lk_words, lk_wlen, lk_marks;        // how the word stood after the last link's number

void end_line()
{
    if (nlines >= MAXLINES || tsize > 60000) {
        cut = 1;
        llen = lcol = 0;
        return;
    }
    lines[nlines++] = tsize;
    twrite(line, llen);
    twrite("\n", 1);
    lines[nlines] = tsize;              // (the end of the last line: the page is drawn while it loads)
    blank = llen ? 0 : blank + 1;
    llen = lcol = 0;
}

void put_indent()
{
    while (lcol < indent && lcol < W / 2) {
        line[llen++] = ' ';
        lcol++;
    }
}

void mark_now(int i)                    // a mark of the word reaches its place in the line
{
    int k = mk_link[i];
    if (k < 0)
        return;
    if (mk_end[i]) {
        lk_eline[k] = nlines;
        lk_ecol[k] = lcol;
    } else {
        lk_line[k] = nlines;
        lk_col[k] = lcol;
    }
    mk_link[i] = -1;
}

void put_word()                         // the word into the line, a new line first if it does not fit
{
    int i, j, c, col = 0;
    if (!wlen && !nmark)
        return;
    if (lcol > indent && lcol + (space ? 1 : 0) + wcol > W)
        end_line();
    if (!lcol)
        put_indent();
    if (space && lcol > indent && wlen) {
        line[llen++] = ' ';
        lcol++;
    }
    space = 0;
    if (!nmark && wlen == wcol && lcol + wlen <= W && llen + wlen < (int)sizeof line - 8) {
        memcpy(line + llen, word, wlen);        // the usual word: ASCII, no link starts in it
        llen += wlen;
        lcol += wlen;
        wlen = wcol = 0;
        nwords++;
        return;
    }
    for (i = 0; i < wlen; i++) {
        c = word[i] & 255;
        if (c < 0x80 || c >= 0xC0) {    // a character starts: it takes a column
            for (j = 0; j < nmark; j++)
                if (mk_col[j] == col)
                    mark_now(j);
            if (lcol >= W || llen > (int)sizeof line - 8) {
                end_line();
                put_indent();
            }
            col++;
            lcol++;
        }
        line[llen++] = c;
    }
    for (j = 0; j < nmark; j++)
        mark_now(j);
    nmark = 0;
    wlen = wcol = 0;
    nwords++;
}

void mark(int link, int end)            // a link starts or ends here
{
    if (nmark == MAXMARK)
        put_word();
    mk_link[nmark] = link;
    mk_col[nmark] = wcol;
    mk_end[nmark] = end;
    nmark++;
}

void brk(int lines_)                    // a new line; 2: and an empty one
{
    put_word();
    if (lcol > indent)
        end_line();
    else
        llen = lcol = 0;
    if (lines_ > 1 && nlines && blank == 0)
        end_line();
    space = 0;
}

void wbyte(int c)                       // a byte of text into the word
{
    if (wlen >= (int)sizeof word - 4)
        put_word();
    word[wlen++] = c;
    if ((c & 255) < 0x80 || (c & 255) >= 0xC0)
        wcol++;
}

void wtext(const char *s)
{
    while (*s)
        wbyte(*s++);
}

void white()                            // a blank in the text
{
    put_word();
    if (lcol > indent || wlen)
        space = 1;
}

// A character (a code point) of the text: what the CPC cannot show well becomes ASCII, the
// rest goes as UTF-8 (a language pack may have it).
void text_cp(unsigned cp)
{
    if (cp == 13)
        return;
    if (pre && cp == 10) {
        if (pre_start) {                // the line end right after <pre> is not text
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
            if (cp == 9)
                while (wcol % 8)
                    wbyte(' ');
            return;
        }
        white();
        return;
    }
    if (cp < 32 || cp == 0xAD || cp == 0x200B || cp == 0xFEFF)
        return;
    if (cp < 0x80) {
        wbyte(cp);
        return;
    }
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
    }
    if (cp < 0x80)
        wbyte(cp);
    else if (cp < 0x800) {
        wbyte(0xC0 | (cp >> 6));
        wbyte(0x80 | (cp & 63));
    } else {
        wbyte(0xE0 | (cp >> 12));
        wbyte(0x80 | ((cp >> 6) & 63));
        wbyte(0x80 | (cp & 63));
    }
}

// ---- HTML ----
enum { S_TEXT, S_TAG, S_COMMENT, S_ENTITY };
int state;
char tag[400];
int tlen, tquote;
char ent[12];
int elen;
char skipping[10];                      // the element whose content is skipped (script, style ...)
int in_title, in_link = -1, cur_form = -1, in_select;
int list_n[6], depth;
char base[256];                         // the page's address, for its relative links
char frogkey[24];                       // FrogFind's k=, for its reader
unsigned u8cp;                          // a UTF-8 character being put together
int u8left, u8big;
int plain;                              // the page is text/plain

const char *ent_name[] = {"amp", "lt", "gt", "quot", "apos", "nbsp", "copy", "reg", "deg", "middot", "laquo", "raquo", "mdash", "ndash", "hellip", "lsquo", "rsquo", "ldquo", "rdquo", "bull", "times", "pound", "euro", "eacute", "egrave", "aacute", "agrave", "ouml", "uuml", "auml", "szlig", "ccedil", "ntilde", "iacute", "oacute", "uacute", "shy", "zwj", "zwnj", 0};
unsigned ent_cp[] = {'&', '<', '>', '"', '\'', 0xA0, 0xA9, 0xAE, 0xB0, 0xB7, 0xAB, 0xBB, 0x2014, 0x2013, 0x2026, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0xD7, 0xA3, 0x20AC, 0xE9, 0xE8, 0xE1, 0xE0, 0xF6, 0xFC, 0xE4, 0xDF, 0xE7, 0xF1, 0xED, 0xF3, 0xFA, 0xAD, 0x200B, 0x200B, 0};

unsigned entity(const char *e)          // "amp", "#169", "#xA9": the code point, or 0
{
    unsigned v = 0;
    int i;
    if (e[0] == '#') {
        if (e[1] == 'x' || e[1] == 'X') {
            for (i = 2; e[i]; i++) {
                int c = e[i];
                v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            }
        } else
            v = atoi(e + 1);
        return v > 0xFFFF ? '?' : v;
    }
    for (i = 0; ent_name[i]; i++)
        if (!strcmp(ent_name[i], e))
            return ent_cp[i];
    return 0;
}

// an attribute of the tag in `tag`, its entities decoded: 1 if it is there
int attr(const char *name, char *to, int size)
{
    int i = 0, n = strlen(name), j, q, k, c;
    char e[12];
    while (tag[i] && tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n' && tag[i] != '\r')
        i++;
    while (tag[i]) {
        while (tag[i] == ' ' || tag[i] == '\t' || tag[i] == '\n' || tag[i] == '\r' || tag[i] == '/')
            i++;
        j = i;
        while (tag[i] && tag[i] != '=' && tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n'
               && tag[i] != '\r' && tag[i] != '>')
            i++;
        int match = i - j == n && starts(tag + j, name);
        k = 0;
        if (tag[i] == '=') {
            i++;
            q = tag[i] == '"' || tag[i] == '\'' ? tag[i++] : 0;
            while (tag[i] && (q ? tag[i] != q : tag[i] != ' ' && tag[i] != '\t' && tag[i] != '\n')) {
                c = tag[i++];
                if (c == '&') {         // &amp; and the others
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

int new_link(int kind, const char *rec) // a link, a field or a button: its number
{
    char n[8];
    if (nlinks == MAXLINKS)
        return -1;
    int k = nlinks++;
    lk_off[k] = lwrite(rec);
    lk_kind[k] = kind;
    lk_form[k] = cur_form;
    lk_line[k] = lk_eline[k] = nlines;
    lk_col[k] = lk_ecol[k] = 0;
    if (space || (lcol > indent && !wlen)) {
        put_word();
    }
    mark(k, 0);
    n[0] = '[';
    char *p = num(n + 1, k + 1);
    p[0] = ']';
    p[1] = 0;
    wtext(n);
    lk_words = nwords;
    lk_wlen = wlen;
    lk_marks = nmark;
    return k;
}

void end_link()                         // </a>: a link with no text is taken back
{
    if (in_link < 0)
        return;
    if (nwords == lk_words && wlen == lk_wlen && nmark == lk_marks && in_link == nlinks - 1) {
        int n = 3, v = in_link + 1;
        while (v >= 10) {
            n++;
            v /= 10;
        }
        wlen -= n;
        wcol -= n;
        nmark--;
        nlinks--;
    } else
        mark(in_link, 1);
    in_link = -1;
}

int is(const char *name, const char *one) { return !strcmp(name, one); }

int heading(const char *n) { return n[0] == 'h' && n[1] >= '1' && n[1] <= '6' && !n[2]; }

void do_tag()                           // the tag in `tag` is complete
{
    char name[12], v[256], nm[24];
    int i = 0, close = 0, k;
    if (tag[0] == '/') {
        close = 1;
        i = 1;
    }
    k = 0;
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
        if (lcol > indent)
            end_line();
        else {
            llen = lcol = 0;
            end_line();
        }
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
            llen -= 2;                  // the mark goes in the indent's last two columns
            lcol -= 2;
            if (llen < 0)
                llen = lcol = 0;
            if (list_n[depth]) {        // "12. " before the indent, as far as there is room
                char d[8];
                char *e = num(d, list_n[depth]++);
                e[0] = '.';
                e[1] = ' ';
                e[2] = 0;
                int n = strlen(d);
                llen += 2;
                lcol += 2;
                llen = llen > n ? llen - n : 0;
                lcol = lcol > n ? lcol - n : 0;
                memcpy(line + llen, d, n);
                llen += n;
                lcol += n;
            } else {
                line[llen++] = '*';
                line[llen++] = ' ';
                lcol += 2;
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
        if (!close && (lcol > indent || wlen)) {
            put_word();
            space = 1;
            wtext("|");
            put_word();
            space = 1;
        }
    } else if (is(name, "hr")) {
        brk(1);
        for (k = 0; k < W - 1 && k < (int)sizeof line - 2; k++)
            line[llen++] = '-';
        lcol = k;
        end_line();
    } else if (is(name, "a")) {
        if (close)
            end_link();
        else if (attr("href", v, sizeof v)) {
            end_link();
            keep_key(v);
            in_link = new_link(LINK, v);
        }
    } else if (is(name, "img")) {
        if (attr("alt", v, 60) && v[0] && in_link >= 0) {
            if (nwords != lk_words || wlen != lk_wlen)
                white();
            wtext(v);
        }
    } else if (is(name, "form")) {
        brk(1);
        if (!close && nforms < MAXFORMS) {
            cur_form = nforms++;
            if (!attr("action", f_action[cur_form], sizeof f_action[0]))
                f_action[cur_form][0] = 0;
            f_hidden[cur_form][0] = 0;
        } else if (close)
            cur_form = -1;
    } else if (is(name, "input") && !close && cur_form >= 0) {
        if (!attr("type", nm, sizeof nm))
            nm[0] = 0;
        if (!attr("value", v, 120))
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
        } else if (starts(nm, "submit") || starts(nm, "button") || starts(nm, "image")) {
            char rec[160];
            if (!attr("name", rec, 24))
                rec[0] = 0;
            addn(rec, "\001", sizeof rec);
            addn(rec, v, sizeof rec);
            white();
            k = new_link(SUBMIT, rec);
            wtext(v[0] ? v : "Submit");
            if (k >= 0)
                mark(k, 1);
            white();
        } else if (!nm[0] || starts(nm, "text") || starts(nm, "search") || starts(nm, "url")
                   || starts(nm, "email") || starts(nm, "number")) {
            char rec[160];
            if (!attr("name", rec, 24))
                rec[0] = 0;
            addn(rec, "\001", sizeof rec);
            addn(rec, v, sizeof rec);
            white();
            k = new_link(FIELD, rec);
            int vn = strlen(v);
            for (i = 0; i < vn; i++)
                wbyte(v[i]);
            for (; i < 16; i++)
                wbyte('_');
            if (k >= 0)
                mark(k, 1);
            white();
        }
    }
}

void html_byte(int c)                   // a byte of the page
{
    c &= 255;
    if (state == S_TEXT) {              // the usual byte of text, quickly
        if (!u8left && !plain && !skipping[0] && !in_select && !in_title) {
            if (c > 32 && c < 127 && c != '<' && c != '&' && wlen < (int)sizeof word - 4) {
                word[wlen++] = c;
                wcol++;
                return;
            }
            if (!pre && (c == ' ' || c == 10 || c == 9 || c == 13)) {
                if (c != 13)
                    white();
                return;
            }
        }
    } else if (state == S_TAG) {        // and of a tag
        if (tlen < (int)sizeof tag - 1 && (tquote ? c != tquote
                                            : c != '>' && c != '"' && c != '\'' && tlen != 2)) {
            tag[tlen++] = c;
            return;
        }
    }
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
            state = S_COMMENT;          // to "-->", however long it is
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
        if (v && (c == ';' || ent[0] == '#'))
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
        // the byte that ended it is text again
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
        int n = strlen(title);
        if (c < 32)
            c = ' ';
        if (n < (int)sizeof title - 1 && (c != ' ' || (n && title[n - 1] != ' '))) {
            title[n] = c;
            title[n + 1] = 0;
        }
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
    if (c >= 0xF0) {                    // beyond 16 bits: a ?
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


char plainch[256];                      // 1: a byte that is text as it is (not < & or a blank, ASCII)

void feed(const char *p, int n)         // bytes of the page (in html_byte's part: no far call a byte)
{
    int c, fast, inq, q;
    if (!plainch['a'])
        for (c = 33; c < 127; c++)
            plainch[c] = c != '<' && c != '&';
    for (;;) {
        // what may go quickly, until html_byte has seen a byte
        fast = state == S_TEXT && !u8left && !plain && !skipping[0] && !in_select && !in_title;
        inq = state == S_TAG && tquote;
        q = tquote;
        while (n > 0) {
            c = *p & 255;
            if (fast) {
                if (!plainch[c] || wlen >= (int)sizeof word - 4)
                    break;
                word[wlen++] = c;       // the usual letter, without a call
                wcol++;
            } else if (inq) {
                if (c == q || tlen >= (int)sizeof tag - 1)
                    break;
                tag[tlen++] = c;        // the usual byte of an address in a tag
            } else
                break;
            p++;
            n--;
        }
        if (n <= 0)
            return;
        html_byte(*p++);
        n--;
    }
}

// ---- addresses ----
char url[256];                          // the page shown
char msg[100];                          // for the status line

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
    addn(path, p, 256);
    i = find(path, "#");                // the fragment is the browser's
    if (i >= 0)
        path[i] = 0;
    return host[0] != 0;
}

void urlencode(char *to, const char *s, int size)       // for a query: a+b%2F
{
    int n = strlen(to), c;
    const char *hex = "0123456789ABCDEF";
    for (; *s && n < size - 4; s++) {
        c = *s & 255;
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

// href against the page's address, into to
void resolve_url(const char *href, char *to)
{
    int i, j;
    while (*href == ' ')
        href++;
    if (starts(href, "http://") || starts(href, "https://") || starts(href, "mailto:")
        || starts(href, "javascript:") || starts(href, "ftp:")) {
        copyn(to, href, 256);
        return;
    }
    if (href[0] == '/' && href[1] == '/') {
        copyn(to, "http:", 256);
        addn(to, href, 256);
        return;
    }
    copyn(to, base, 256);
    if (local(base)) {                  // a file: its folder
        if (href[0] == '/') {
            copyn(to, href, 256);
            return;
        }
        for (i = strlen(to); i > 0 && to[i - 1] != '/'; i--)
            ;
        to[i] = 0;
        addn(to, href, 256);
        return;
    }
    j = 7;                              // after http://
    while (to[j] && to[j] != '/' && to[j] != '?')
        j++;
    if (href[0] == '/') {
        to[j] = 0;
        addn(to, href, 256);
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
        addn(to, href, 256);
        return;
    }
    i = find(to, "?");
    if (i >= 0)
        to[i] = 0;
    for (i = strlen(to); i > j && to[i - 1] != '/'; i--)
        ;
    if (i == j) {
        to[i++] = '/';
    }
    to[i] = 0;
    while (starts(href, "../")) {       // a folder up
        href += 3;
        for (i = strlen(to) - 1; i > j && to[i - 1] != '/'; i--)
            ;
        if (i > j)
            to[i] = 0;
    }
    while (starts(href, "./"))
        href += 2;
    addn(to, href, 256);
}

// https:// (and other pages the M4 cannot reach) through FrogFind's reader
void through_frog(char *u)
{
    char t[256];
    if (frogkey[0]) {
        copyn(t, FROG, sizeof t);
        addn(t, "read?a=", sizeof t);
        urlencode(t, u, sizeof t);
        addn(t, "&k=", sizeof t);
        addn(t, frogkey, sizeof t);
    } else {                            // no key yet: FrogFind finds the address
        copyn(t, FROG, sizeof t);
        addn(t, "?q=", sizeof t);
        urlencode(t, u, sizeof t);
    }
    copyn(u, t, 256);
}

// ---- the network ----
int sock = -1;
char rbuf[256];
int rn, rat;
long left;                              // the body's bytes still to come (-1: to the end)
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

void status(const char *s);
void draw();
void show_status();
int key_now();
void down();
void up();
void first_link();
int pending = -1;                       // a key read already, for the next key()
int moved;                              // keys moved about the page while it loaded
int top;                                // the first line shown
int sel = -1;                           // the chosen link
int shown;                              // the page's first screen is on the screen while it loads
int shown_ok;                           // 0: the whole screen must be drawn again

// the first screen, as soon as there is one (and then the rest of the page goes on loading)
void early()
{
    if (dump || shown || nlines < H)
        return;
    shown = 1;
    top = 0;
    sel = -1;
    draw();
    lseek(tfd, tsize);                  // (draw read the file: back to its end for what comes)
}

// GET the address: 0 and the head read, or -1 with msg set. location: a redirect's address.
int request(const char *u, char *location, int *code)
{
    char host[64], path[256], l[256], ni[52];
    char addr[4];
    int port, n;
    if (!split(u, host, &port, path)) {
        copyn(msg, "That is no address", sizeof msg);
        return -1;
    }
    if (netinfo(ni) < 0 || (ni[0] & 3) != 3) {
        copyn(msg, "No network (an M4 Board is needed)", sizeof msg);
        return -1;
    }
    copyn(l, "Looking up ", sizeof l);
    addn(l, host, sizeof l);
    status(l);
    if (resolve(host, addr) < 0) {
        copyn(msg, "Host not found: ", sizeof msg);
        addn(msg, host, sizeof msg);
        return -1;
    }
    sock = socket(SOCK_STREAM);
    if (sock < 0) {
        copyn(msg, "No socket free", sizeof msg);
        return -1;
    }
    socktimeout(sock, 1000);
    copyn(l, "Connecting to ", sizeof l);
    addn(l, host, sizeof l);
    status(l);
    if (connect(sock, addr, port) < 0) {
        close(sock);
        sock = -1;
        copyn(msg, "Cannot connect to ", sizeof msg);
        addn(msg, host, sizeof msg);
        return -1;
    }
    socktimeout(sock, 1500);
    copyn(l, "GET ", sizeof l);
    addn(l, path, sizeof l);
    addn(l, " HTTP/1.1\r\nHost: ", sizeof l);
    write(sock, l, strlen(l));
    copyn(l, host, sizeof l);
    if (port != 80) {
        addn(l, ":", sizeof l);
        num(l + strlen(l), port);
    }
    addn(l, "\r\nUser-Agent: LinCPC-browse/1.0\r\nAccept: text/html, text/plain\r\n"
         "Connection: close\r\n\r\n", sizeof l);
    write(sock, l, strlen(l));
    status("Waiting for the answer");
    rn = rat = 0;
    n = rline(l, sizeof l);
    if (n < 12 || !starts(l, "http/")) {
        close(sock);
        sock = -1;
        copyn(msg, "No answer from ", sizeof msg);
        addn(msg, host, sizeof msg);
        return -1;
    }
    *code = atoi(l + 9);
    left = -1;
    chunked = 0;
    location[0] = 0;
    while ((n = rline(l, sizeof l)) > 0) {
        if (starts(l, "content-length:"))
            left = atol(l + 15);
        else if (starts(l, "transfer-encoding:") && find(l, "hunked") >= 0)
            chunked = 1;
        else if (starts(l, "location:")) {
            char *p = l + 9;
            while (*p == ' ')
                p++;
            copyn(location, p, 256);
        } else if (starts(l, "content-type:") && find(l, "text/plain") >= 0)
            plain = 1;
    }
    return 0;
}

int body_byte()                         // the body's next byte, -1 at its end
{
    char l[16];
    int c;
    if (chunked) {
        if (left <= 0) {
            if (left == 0)
                rline(l, sizeof l);     // the CR LF after a chunk
            if (rline(l, sizeof l) < 0)
                return -1;
            left = 0;
            for (c = 0; l[c]; c++) {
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

// ---- the page left, kept for Back (plan item 82): its files renamed, its tables in a third ----
char tname0[26], lname0[26], sname0[26];
char c_url[256];
int cached;                             // the files of c_url are there
int cache_next;                         // the page being left now may be kept

unsigned free_k()                       // free memory, as free and the status bar count it
{
    char b[64];
    if (sysinfo(SI_MEM, 0, b) < 0)
        return 0;
    return ((b[4] & 255) | (b[5] & 255) << 8) >> 2;   // +4: free pages (1.2 read +8, the processes)
}

void wr(int fd, const void *p, int n) { write(fd, (const char *)p, n); }
void rd(int fd, void *p, int n) { read(fd, (char *)p, n); }

void cache_files(int fd, int saving)    // the page's tables, into the file or out of it
{
    if (saving) {
        wr(fd, &nlines, sizeof nlines);
        wr(fd, &nlinks, sizeof nlinks);
        wr(fd, &nforms, sizeof nforms);
    } else {
        rd(fd, &nlines, sizeof nlines);
        rd(fd, &nlinks, sizeof nlinks);
        rd(fd, &nforms, sizeof nforms);
    }
    if (saving) {
        wr(fd, lines, (nlines + 1) * sizeof lines[0]);
        wr(fd, lk_off, nlinks * sizeof lk_off[0]);
        wr(fd, lk_line, nlinks * sizeof lk_line[0]);
        wr(fd, lk_eline, nlinks * sizeof lk_eline[0]);
        wr(fd, lk_col, nlinks);
        wr(fd, lk_ecol, nlinks);
        wr(fd, lk_kind, nlinks);
        wr(fd, lk_form, nlinks);
        wr(fd, f_action, nforms * sizeof f_action[0]);
        wr(fd, f_hidden, nforms * sizeof f_hidden[0]);
        wr(fd, title, sizeof title);
        wr(fd, base, sizeof base);
        wr(fd, &cut, sizeof cut);
        wr(fd, &tsize, sizeof tsize);
        wr(fd, &lsize, sizeof lsize);
    } else {
        rd(fd, lines, (nlines + 1) * sizeof lines[0]);
        rd(fd, lk_off, nlinks * sizeof lk_off[0]);
        rd(fd, lk_line, nlinks * sizeof lk_line[0]);
        rd(fd, lk_eline, nlinks * sizeof lk_eline[0]);
        rd(fd, lk_col, nlinks);
        rd(fd, lk_ecol, nlinks);
        rd(fd, lk_kind, nlinks);
        rd(fd, lk_form, nlinks);
        rd(fd, f_action, nforms * sizeof f_action[0]);
        rd(fd, f_hidden, nforms * sizeof f_hidden[0]);
        rd(fd, title, sizeof title);
        rd(fd, base, sizeof base);
        rd(fd, &cut, sizeof cut);
        rd(fd, &tsize, sizeof tsize);
        rd(fd, &lsize, sizeof lsize);
    }
}

void cache_drop()
{
    if (!cached)
        return;
    unlink(tname0);
    unlink(lname0);
    unlink(sname0);
    cached = 0;
}

// the page shown, before a new one takes its files: kept when there is memory enough (more than 500K
// free, and the page with its tables at most 200K)
void cache_save()
{
    int fd;
    if (!cache_next || dump || !url[0] || tfd < 0)
        return;
    cache_next = 0;
    cache_drop();
    if (free_k() <= 500 || (long)tsize + lsize + 8000 > 200000L)
        return;
    wflush(tfd, tbuf, &tn);
    wflush(lfd, lbuf, &ln);
    close(tfd);
    close(lfd);
    tfd = lfd = -1;
    if (rename(tname, tname0) < 0 || rename(lname, lname0) < 0) {
        unlink(tname0);
        return;
    }
    fd = open(sname0, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        unlink(tname0);
        unlink(lname0);
        return;
    }
    cache_files(fd, 1);
    close(fd);
    copyn(c_url, url, sizeof c_url);
    cached = 1;
}

int cache_back(const char *u)           // Back to the page kept: 1 if it was there
{
    int fd;
    if (!cached || strcmp(u, c_url))
        return 0;
    fd = open(sname0, O_RDONLY, 0);
    if (fd < 0) {
        cache_drop();
        return 0;
    }
    if (tfd >= 0)
        close(tfd);
    if (lfd >= 0)
        close(lfd);
    unlink(tname);
    unlink(lname);
    rename(tname0, tname);
    rename(lname0, lname);
    cache_files(fd, 0);
    close(fd);
    unlink(sname0);
    cached = 0;
    tfd = open(tname, O_RDWR, 0);
    lfd = open(lname, O_RDWR, 0);
    tn = ln = 0;
    copyn(url, c_url, sizeof url);
    shown_ok = 0;
    moved = 0;
    msg[0] = 0;
    return 1;
}

// ---- a key while the page loads (plan item 83): the screen moves about what has come, and loading
// goes on; RETURN on a link (or any other key) stops it, and the key is done as it always is ----
int loading_key()                       // 1: stop loading
{
    int k;
    if (dump)
        return 0;
    if (!shown) {                       // nothing on the screen yet: ESC stops, another key waits
        if (pending >= 0)
            return 0;
        k = key_now();
        if (k == K_ESC || k == 27) {
            copyn(msg, "Stopped: the rest of the page did not come", sizeof msg);
            return 1;
        }
        if (k != -2)
            pending = k;
        return 0;
    }
    if (pending >= 0) {
        k = pending;
        pending = -1;
    } else
        k = key_now();
    if (k == -2)
        return 0;
    if (k == K_ESC || k == 27) {
        copyn(msg, "Stopped: the rest of the page did not come", sizeof msg);
        return 1;
    }
    if (k == K_DOWN || k == 9)
        down();
    else if (k == K_UP)
        up();
    else if (k == ' ' || k == K_PGDN) {
        if (top + H < nlines)
            top += H - 1;
        first_link();
    } else if (k == '-' || k == K_PGUP) {
        top -= H - 1;
        if (top < 0)
            top = 0;
        first_link();
    } else {
        pending = k;
        copyn(msg, "Stopped: the rest of the page did not come", sizeof msg);
        return 1;
    }
    moved = 1;
    draw();
    lseek(tfd, tsize);                  // (draw read the file: back to its end for what comes)
    show_status();
    return 0;
}

// ---- loading a page ----
int lfile = -1;                         // a local file being read
char scr[3072];                         // the screen's text; a file's pieces while it loads

void start_page()
{
    if (tfd >= 0)
        close(tfd);
    if (lfd >= 0)
        close(lfd);
    tfd = open(tname, O_RDWR | O_CREAT | O_TRUNC, 0600);
    lfd = open(lname, O_RDWR | O_CREAT | O_TRUNC, 0600);
    tn = ln = 0;
    tsize = lsize = 0;
    nlines = nlinks = nforms = 0;
    title[0] = 0;
    cut = 0;
    llen = lcol = wlen = wcol = space = indent = pre = nmark = 0;
    blank = 1;
    state = S_TEXT;
    skipping[0] = 0;
    in_title = in_select = 0;
    shown_ok = 0;
    in_link = cur_form = -1;
    depth = 0;
    u8left = 0;
}

void end_page()
{
    end_link();
    brk(1);
    lines[nlines] = tsize;
    wflush(tfd, tbuf, &tn);
    wflush(lfd, lbuf, &ln);
}

// the address u: 0 when a page came (it may be an error page), -1 when not (msg says why)
int load(const char *u0)
{
    char u[256], loc[256], t[48];
    int code = 0, n, c, tries;
    long got = 0;
    copyn(u, u0, sizeof u);
    plain = 0;
    if (local(u)) {
        lfile = open(u, O_RDONLY, 0);
        if (lfile < 0) {
            copyn(msg, "Cannot open ", sizeof msg);
            addn(msg, u, sizeof msg);
            return -1;
        }
        cache_save();
        start_page();
        copyn(base, u, sizeof base);
        copyn(url, u, sizeof url);
        n = strlen(u);
        plain = n > 4 && (!strcmp(u + n - 4, ".txt") || !strcmp(u + n - 3, ".md"));
        shown = 0;
        moved = 0;
        msg[0] = 0;
        while ((n = read(lfile, scr, 1024)) > 0) {
            feed(scr, n);
            early();
            if (loading_key())
                break;
        }
        close(lfile);
        end_page();
        return 0;
    }
    for (tries = 0;; tries++) {
        if (starts(u, "https://"))
            through_frog(u);
        if (!starts(u, "http://")) {
            copyn(msg, "Not possible here: ", sizeof msg);
            addn(msg, u, sizeof msg);
            return -1;
        }
        plain = 0;
        if (request(u, loc, &code) < 0)
            return -1;
        if (code >= 300 && code < 400 && loc[0] && tries < 6) {
            close(sock);
            sock = -1;
            copyn(base, u, sizeof base);
            resolve_url(loc, u);
            continue;
        }
        break;
    }
    cache_save();
    start_page();
    shown = 0;
    moved = 0;
    msg[0] = 0;
    copyn(base, u, sizeof base);
    copyn(url, u, sizeof url);
    keep_key(u);
    char fb[128];
    int stop = 0;
    n = 0;
    while ((c = body_byte()) >= 0) {
        fb[n++] = c;
        if (n < (int)sizeof fb)
            continue;
        feed(fb, n);
        early();
        n = 0;
        if (loading_key()) {
            stop = 1;
            break;
        }
        got += sizeof fb;
        if (!(got & 1023) && !dump) {
            copyn(t, "Loading: ", sizeof t);
            num(t + strlen(t), got >> 10);
            addn(t, "K", sizeof t);
            status(t);
        }
    }
    if (!stop)
        feed(fb, n);
    close(sock);
    sock = -1;
    end_page();
    if (stop)
        return 0;
    if (code >= 400) {
        copyn(msg, "The server says ", sizeof msg);
        num(msg + strlen(msg), code);
    } else if (cut)
        copyn(msg, "The page was too long: its end is not here", sizeof msg);
    return 0;
}

// ---- -dump: the page on standard output ----
void dump_page()
{
    char buf[256];
    unsigned at = 0;
    int n, i;
    lseek(tfd, 0);
    while ((n = read(tfd, buf, sizeof buf)) > 0)
        write(1, buf, n);
    if (nlinks) {
        out("\nLinks:\n");
        for (i = 0; i < nlinks; i++) {
            char h[256], r[256];
            lread(lk_off[i], h, sizeof h);
            outnum(i + 1);
            out(". ");
            if (lk_kind[i] == LINK) {
                resolve_url(h, r);
                out(r);
            } else {
                char *s = strchr(h, 1);
                if (s)
                    *s = 0;
                out(lk_kind[i] == FIELD ? "(a field) " : "(a button) ");
                out(h);
            }
            out("\n");
        }
    }
    oflush();
    (void)at;
}

// ---- the screen ----

void status(const char *s)
{
    if (dump)
        return;
    at(H, 0);
    inverse(1);
    int n = 0;
    for (; *s && n < W - 1; s++) {
        outc(*s);
        if ((*s & 0xC0) != 0x80)
            n++;
    }
    for (; n < W - 1; n++)
        outc(' ');
    inverse(0);
    oflush();
}

void draw_rows(int r0, int r1)          // rows r0 to r1 of the screen
{
    unsigned a, b;
    int r, l, n, i, col, inv, c, cs, ce;
    int last = top + H < nlines ? top + H : nlines;
    if (r0 < 0)
        r0 = 0;
    if (r1 > H - 1)
        r1 = H - 1;
    if (r0 > r1)
        return;
    l = top + r0 < nlines ? top + r0 : nlines;
    a = lines[l];
    b = lines[top + r1 + 1 < last ? top + r1 + 1 : last];
    if (b < a)
        b = a;
    if (b - a > sizeof scr)
        b = a + sizeof scr;
    wflush(tfd, tbuf, &tn);
    lseek(tfd, a);
    n = b > a ? read(tfd, scr, b - a) : 0;
    if (n < 0)
        n = 0;
    i = 0;
    for (r = r0; r <= r1; r++) {
        l = top + r;
        at(r, 0);
        inv = 0;
        col = 0;
        cs = ce = 0;                    // the chosen link's columns in this line
        if (sel >= 0 && l >= (int)lk_line[sel] && l <= (int)lk_eline[sel]) {
            cs = l == (int)lk_line[sel] ? lk_col[sel] : 0;
            ce = l == (int)lk_eline[sel] ? lk_ecol[sel] : 255;
        }
        if (l < last)
            while (i < n && scr[i] != '\n') {
                c = scr[i++] & 255;
                if (c < 0x80 || c >= 0xC0) {
                    if ((col >= cs && col < ce) != inv) {
                        inv = !inv;
                        inverse(inv);
                    }
                    col++;
                }
                outc(c);
            }
        if (inv)
            inverse(0);
        i++;
        eol();
    }
}

void draw() { draw_rows(0, H - 1); }

void draw_link(int k)                   // the rows of link k, if they are on the screen
{
    if (k >= 0 && k < nlinks)
        draw_rows((int)lk_line[k] - top, (int)lk_eline[k] - top);
}

void show_status()
{
    char s[256];                        // (resolve_url writes up to 256: a link of the news was longer than 200)
    if (msg[0]) {
        status(msg);
        msg[0] = 0;
        return;
    }
    if (sel >= 0 && lk_kind[sel] == LINK) {
        char h[256];
        lread(lk_off[sel], h, sizeof h);
        resolve_url(h, s);
        s[W - 1] = 0;
        status(s);
        return;
    }
    if (sel >= 0) {
        status(lk_kind[sel] == FIELD ? "A text field: RETURN to fill it in and send it"
               : "A button: RETURN sends the form");
        return;
    }
    copyn(s, title[0] ? title : url, 60);
    if (nlines > H) {
        addn(s, " (", sizeof s);
        num(s + strlen(s), (unsigned)((long)(top + H > nlines ? nlines : top + H) * 100 / nlines));
        addn(s, "%)", sizeof s);
    }
    addn(s, "  ? keys", sizeof s);
    status(s);
}

// ---- keys ----

int next_byte(char *c)                  // in an ESC sequence: the next byte, if it comes within 0.5 s
{
    int i;
    for (i = 0; i < 25; i++) {          // (over telnet the bytes come one by one, typed by telnetd:
        if (read(0, c, 1) > 0)          // sleeping lets it run)
            return 1;
        msleep(20);
    }
    return 0;
}

int key_rest(char c);

int key()
{
    char c;
    int k;
    oflush();
    if (pending >= 0) {
        k = pending;
        pending = -1;
        return k;
    }
    if (read(0, &c, 1) <= 0)
        return -1;
    return key_rest(c);
}

int key_now()                           // a key if one was pressed, -2 if not (while a page loads)
{
    char c;
    int n;
    oflush();
    ttymode(0, NDELAY);
    n = read(0, &c, 1);
    ttymode(0, RAW);
    return n > 0 ? key_rest(c) : -2;
}

int key_rest(char c)                    // the key that starts with byte c (ESC: the rest of it)
{
    int k = K_ESC, n = 0, got;
    if (c != 27)
        return c & 255;
    ttymode(0, NDELAY);
    got = next_byte(&c);
    if (got && c != '[' && c != 'O')
        pending = c & 255;
    else if (got && next_byte(&c)) {
        while (c >= '0' && c <= '9') {
            n = n * 10 + (c - '0');
            if (!next_byte(&c))
                c = '~';                // (the CPC's CLR key is ESC [ 3 and nothing more)
        }
        if (c == 'A')
            k = K_UP;
        else if (c == 'B')
            k = K_DOWN;
        else if (c == 'C')
            k = K_RIGHT;
        else if (c == 'D')
            k = K_LEFT;
        else if (c == 'H' || n == 1 || n == 7)
            k = K_HOME;
        else if (c == 'F' || n == 4 || n == 8)
            k = K_END;
        else if (n == 3)
            k = K_DEL;
        else if (n == 5)
            k = K_PGUP;
        else if (n == 6)
            k = K_PGDN;
        else
            k = K_NONE;
    }
    ttymode(0, RAW);
    return k;
}

// a line of text on the status row: 1 if RETURN, 0 if ESC
int ask(const char *q, char *to, int size)
{
    int n = strlen(to), k;
    for (;;) {
        at(H, 0);
        inverse(1);
        out(q);
        inverse(0);
        int room = W - 2 - strlen(q);
        out(n > room ? to + n - room : to);
        eol();
        k = key();
        if (k == 13 || k == 10)
            return 1;
        if (k == 27 || k == K_ESC || k < 0 || k == 3)
            return 0;
        if ((k == 127 || k == 8 || k == K_DEL || k == K_LEFT) && n > 0) {
            n--;
            while (n > 0 && (to[n] & 0xC0) == 0x80)
                n--;
            to[n] = 0;
        } else if (k >= 32 && k < 256 && k != 127 && n < size - 1) {
            to[n++] = k;
            to[n] = 0;
        }
    }
}

// ---- the history ----
enum { MAXHIST = 8 };
char h_url[MAXHIST][256];
int h_top[MAXHIST], h_sel[MAXHIST];
int nhist;

void push()
{
    int i;
    if (!url[0])
        return;
    if (nhist == MAXHIST) {
        for (i = 1; i < MAXHIST; i++) {
            memcpy(h_url[i - 1], h_url[i], 256);
            h_top[i - 1] = h_top[i];
            h_sel[i - 1] = h_sel[i];
        }
        nhist--;
    }
    copyn(h_url[nhist], url, 256);
    h_top[nhist] = top;
    h_sel[nhist] = sel;
    nhist++;
}

void first_link()                       // the first link on the screen, if the chosen one is not
{
    int k;
    if (sel >= 0 && (int)lk_line[sel] >= top && (int)lk_line[sel] < top + H)
        return;
    sel = -1;
    for (k = 0; k < nlinks; k++)
        if ((int)lk_line[k] >= top && (int)lk_line[k] < top + H) {
            sel = k;
            return;
        }
}

int go(const char *u)                   // a new page, the one shown kept in the history
{
    char t[256];
    copyn(t, u, sizeof t);
    push();
    cache_next = 1;                     // (the page left may be kept for Back)
    if (load(t) < 0) {
        cache_next = 0;
        nhist--;
        if (url[0] && tfd >= 0)
            ;                           // the old page is still in its files only if load failed early
        return -1;
    }
    if (!moved) {                       // (unless keys moved about it while it loaded)
        top = 0;
        sel = -1;
    }
    first_link();
    return 0;
}

void back()
{
    if (!nhist) {
        copyn(msg, "This is the first page", sizeof msg);
        return;
    }
    nhist--;
    if (cache_back(h_url[nhist]) || load(h_url[nhist]) == 0) {
        if (moved)
            return;
        top = h_top[nhist];
        if (top >= nlines)
            top = 0;
        sel = h_sel[nhist] < nlinks ? h_sel[nhist] : -1;
        first_link();
    }
}

void search(const char *words)
{
    char u[256];
    copyn(u, FROG, sizeof u);
    addn(u, "?q=", sizeof u);
    urlencode(u, words, sizeof u);
    go(u);
}

// a form sent: its fields (the one filled in with `value`), the button, the hidden fields
void submit(int k, const char *value)
{
    char u[256], rec[160], *p;
    int f = lk_form[k], i;
    if (f < 0) {
        copyn(msg, "That is not in a form", sizeof msg);
        return;
    }
    resolve_url(f_action[f][0] ? f_action[f] : url, u);
    i = find(u, "?");
    if (i >= 0)
        u[i] = 0;
    addn(u, "?", sizeof u);
    int first = 1;
    for (i = 0; i < nlinks; i++) {
        if (lk_form[i] != f || (lk_kind[i] == SUBMIT && i != k) || lk_kind[i] == LINK)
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

void follow()
{
    char h[256], u[256];
    if (sel < 0) {
        copyn(msg, "No link chosen", sizeof msg);
        return;
    }
    lread(lk_off[sel], h, sizeof h);
    if (lk_kind[sel] == FIELD) {
        char *p = strchr(h, 1);
        char v[128];
        copyn(v, p ? p + 1 : "", sizeof v);
        if (ask(p && p > h ? "Text: " : "Text: ", v, sizeof v))
            submit(sel, v);
        return;
    }
    if (lk_kind[sel] == SUBMIT) {
        submit(sel, 0);
        return;
    }
    resolve_url(h, u);
    if (starts(u, "mailto:") || starts(u, "javascript:") || starts(u, "ftp:")) {
        copyn(msg, "Not possible here: ", sizeof msg);
        addn(msg, u, sizeof msg);
        return;
    }
    go(u);
}

void down()                             // the next link, or the text further on
{
    if (sel + 1 < nlinks && sel >= 0 && (int)lk_line[sel + 1] < top + H) {
        sel++;
        return;
    }
    if (sel < 0 && nlinks && (int)lk_line[0] >= top && (int)lk_line[0] < top + H) {
        sel = 0;
        return;
    }
    if (top + H < nlines) {
        top += H / 2;
        if (sel + 1 < nlinks && (int)lk_line[sel + 1] >= top && (int)lk_line[sel + 1] < top + H)
            sel++;
        else if (sel >= 0 && (int)lk_line[sel] < top)
            first_link();
    }
}

void up()
{
    if (sel > 0 && (int)lk_line[sel - 1] >= top) {
        sel--;
        return;
    }
    if (top > 0) {
        top -= H / 2;
        if (top < 0)
            top = 0;
        if (sel > 0 && (int)lk_line[sel - 1] >= top)
            sel--;
        else if (sel >= 0 && (int)lk_line[sel] >= top + H)
            first_link();
    }
}

void help()
{
    copyn(msg, "UP/DOWN links  SPACE/- screens  RETURN go  LEFT back  s search  g address  q quit",
          sizeof msg);
}

void usage()
{
    out("usage: browse [address | file]     browse -s words ...     browse -dump address\n"
        "A web browser: FrogFind (http://frogfind.com/) searches, and its reader brings any page,\n"
        "https ones too. Keys: UP/DOWN links, SPACE/- screens, RETURN follows, LEFT back,\n"
        "s search, g an address, a number: that link, = addresses, r again, h FrogFind, q quit.\n");
    oflush();
}

int main(int argc, char **argv)
{
    char info[64], start[256], t[256];
    int tty, k, a = 1;
    stackguard();                       // a page that goes too deep ends the program, not the system
    char *p = num(tname, getpid());
    (void)p;
    copyn(t, tname, sizeof t);
    copyn(tname, "/tmp/brw", sizeof tname);
    addn(tname, t, sizeof tname);
    copyn(lname, tname, sizeof lname);
    copyn(sname0, tname, sizeof sname0);
    addn(tname, "t", sizeof tname);
    addn(lname, "l", sizeof lname);
    addn(sname0, "s0", sizeof sname0);
    copyn(tname0, tname, sizeof tname0);
    addn(tname0, "0", sizeof tname0);
    copyn(lname0, lname, sizeof lname0);
    addn(lname0, "0", sizeof lname0);
    copyn(start, FROG, sizeof start);
    if (a < argc && !strcmp(argv[a], "-dump")) {
        dump = 1;
        a++;
    }
    if (a < argc && (!strcmp(argv[a], "-h") || !strcmp(argv[a], "--help"))) {
        usage();
        return 0;
    }
    if (a < argc && !strcmp(argv[a], "-s")) {
        t[0] = 0;
        for (a++; a < argc; a++) {
            if (t[0])
                addn(t, " ", sizeof t);
            addn(t, argv[a], sizeof t);
        }
        copyn(start, FROG, sizeof start);
        addn(start, "?q=", sizeof start);
        urlencode(start, t, sizeof start);
    } else if (a < argc) {
        copyn(start, argv[a], sizeof start);
        if (local(start) && open(start, O_RDONLY, 0) < 0 && strchr(start, '.')) {
            copyn(t, "http://", sizeof t);     // example.com/page: an address
            addn(t, start, sizeof t);
            copyn(start, t, sizeof start);
        }
    }
    if (dump) {
        W = 79;
        k = load(start);
        if (k == 0)
            dump_page();
        else {
            write(2, "browse: ", 8);
            write(2, msg, strlen(msg));
            write(2, "\n", 1);
        }
        unlink(tname);
        unlink(lname);
        return k ? 1 : 0;
    }
    tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 4) {
        W = info[1] > 80 ? 80 : info[1];
        H = info[2] - 1;
    }
    ttymode(0, RAW);
    out("\033[0m\033[2J\033[?25l");
    if (load(start) < 0) {
        start_page();
        end_page();
    }
    first_link();
    int dtop = -1, dsel = -1, dlines = -1;      // what the screen shows
    for (;;) {
        if (top != dtop || nlines != dlines || !shown_ok)
            draw();
        else if (sel != dsel) {
            draw_link(dsel);
            draw_link(sel);
        }
        dtop = top;
        dsel = sel;
        dlines = nlines;
        shown_ok = 1;
        show_status();
        k = key();
        if (k < 0 || k == 'q' || k == 'Q' || k == 3)
            break;
        if (k == K_DOWN || k == 9)
            down();
        else if (k == K_UP)
            up();
        else if (k == ' ' || k == K_PGDN) {
            if (top + H < nlines)
                top += H - 1;
            first_link();
        } else if (k == '-' || k == K_PGUP) {
            top -= H - 1;
            if (top < 0)
                top = 0;
            first_link();
        } else if (k == K_HOME) {
            top = 0;
            sel = -1;
            first_link();
        } else if (k == K_END) {
            top = nlines > H ? nlines - H : 0;
            sel = -1;
            first_link();
        } else if (k == 13 || k == 10 || k == K_RIGHT)
            follow();
        else if (k == K_LEFT || k == 127 || k == 8 || k == K_DEL || k == 'b')
            back();
        else if (k == 's' || k == '/') {
            t[0] = 0;
            if (ask("Search FrogFind: ", t, 120) && t[0])
                search(t);
        } else if (k == 'g') {
            copyn(t, url, sizeof t);
            if (ask("Address: ", t, sizeof t) && t[0]) {
                if (local(t) && strchr(t, '.') && t[0] != '/') {
                    char u[256];
                    copyn(u, "http://", sizeof u);
                    addn(u, t, sizeof u);
                    copyn(t, u, sizeof t);
                }
                go(t);
            }
        } else if (k >= '1' && k <= '9') {
            t[0] = k;
            t[1] = 0;
            if (ask("Link number: ", t, 6)) {
                int n = atoi(t);
                if (n >= 1 && n <= nlinks) {
                    sel = n - 1;
                    if ((int)lk_line[sel] < top || (int)lk_line[sel] >= top + H)
                        top = lk_line[sel] > 2 ? lk_line[sel] - 2 : 0;
                    follow();
                } else
                    copyn(msg, "There is no link of that number", sizeof msg);
            }
        } else if (k == 'h' || k == 'H')
            go(FROG);
        else if (k == 'r' || k == 'R') {
            int t0 = top, s0 = sel;
            copyn(t, url, sizeof t);
            if (load(t) == 0) {
                top = t0 < nlines ? t0 : 0;
                sel = s0 < nlinks ? s0 : -1;
            }
        } else if (k == '=') {
            copyn(msg, url, sizeof msg);
        } else if (k == '?')
            help();
    }
    out("\033[0m\033[2J\033[H\033[?25h");
    oflush();
    ttymode(0, COOKED);
    if (tfd >= 0)
        close(tfd);
    if (lfd >= 0)
        close(lfd);
    unlink(tname);
    unlink(lname);
    cache_drop();
    return 0;
}
