// editmd.cpp - a Markdown editor, after MARKDOWN of V-OS (plan item 67)
//
//      editmd [FILE.md]
//
//      on the PC:   tools/lcc.py sdk/examples/editmd.cpp -o EDITMD --pages 52
//
// The text is edited as it is, with the cursor keys, DEL (the character before
// the cursor) and CLR (the one under it). CTRL+P shows it as a page: the marks
// are gone, and what they meant is drawn: headings, bold, italic, code,
// links, lists, quotes and lines across the page. On the console the page is
// drawn in Mode 2 with the CPC's font made bold, slanted, underlined and twice
// as high; in a window or over telnet the terminal shows it, with inverse
// video for what stands out. The cursor keys scroll the page, RETURN or ESC
// come back.
//
//      ^O open   ^S save   ^W save as   ^N new   ^P preview   ^F find   ^Q quit
//      ^K marks where a selection starts, the cursor is its other end:
//      ^C copy   ^X cut   ^V paste.   ^A ^E start and end of the line,
//      ^U ^D a screen up and down, ^T ^Z the top and the end of the text
//      ESC: the menu, with all of these, "select all" and "about"
//
// What the page knows: # ## ### headings, **bold** __bold__, *italic* _italic_,
// `code` and ``` blocks, - * + and 1. lists, > quotes, [links](to), ![images](to),
// --- *** ___ lines, and \ before a mark to show the mark itself. A line of the
// file is a line of the page, wrapped at a space when it is too long.
// editmdcs (editmd.cs) is the same editor in C#.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>

enum { TEXTMAX = 6144, CLIPMAX = 512, MAXDL = 512, CELLS = 256, MAXW = 40, PATHLEN = 48 };
enum { K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_DEL, K_HOME, K_END, K_PGUP, K_PGDN, K_ESC, K_NONE };
enum { C_ALL = 512, C_ABOUT };          // commands of the menu that have no key
enum { RAW = 0, NDELAY = 16 };          // for ttymode

// ---- the text: one piece of memory, the lines ended by \n ----
char text[TEXTMAX];
unsigned len, cur, top, mark;           // its length, the cursor, the first line on the screen, the selection's start
int cy, topy, left, want = -1;          // the cursor's line, the top's line, the first column shown, the column up/down keep
char marked, changed, need;             // need: 0 the cursor's line is right, 1 draw it, 2 draw everything
char clip[CLIPMAX];
int cliplen;
char fname[PATHLEN], found[32];
char msg[81];
int cols = 80, rows = 24, H;            // the terminal; H lines of text between the top and the bottom line

unsigned line_start(unsigned o)
{
    while (o > 0 && text[o - 1] != '\n')
        o--;
    return o;
}

unsigned line_end(unsigned o)
{
    while (o < len && text[o] != '\n')
        o++;
    return o;
}

void move_to(unsigned n)                // the cursor goes there, and its line number with it
{
    while (cur < n)
        if (text[cur++] == '\n')
            cy++;
    while (cur > n)
        if (text[--cur] == '\n')
            cy--;
}

int insert(const char *s, int n)
{
    int i;
    if (len + n > TEXTMAX) {
        strcpy(msg, "The text is full: 6144 characters at most");
        return 0;
    }
    memmove(text + cur + n, text + cur, len - cur);
    memcpy(text + cur, s, n);
    len += n;
    if (marked && mark >= cur)
        mark += n;
    for (i = 0; i < n; i++)
        if (s[i] == '\n')
            cy++;
    cur += n;
    changed = 1;
    return 1;
}

void erase(int n)                       // the n characters at the cursor
{
    if (n > len - cur)
        n = len - cur;
    if (n <= 0)
        return;
    memmove(text + cur, text + cur + n, len - cur - n);
    len -= n;
    if (marked && mark > cur)
        mark = mark >= cur + n ? mark - n : cur;
    changed = 1;
}

// ---- the terminal ----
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
    if (on == 256)
        oflush();
    obuf[on++] = c;
}

void out(const char *s)
{
    while (*s)
        outc(*s++);
}

char *num(char *p, unsigned v);

char *num(char *p, unsigned v)          // v in digits at p, and a 0 behind them: where they end
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

void outnum(unsigned v)
{
    char d[7];
    num(d, v);
    out(d);
}

void at(int row, int col)               // counted from 0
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
void cursor(int yes) { out(yes ? "\033[?25h" : "\033[?25l"); }

void outpad(const char *s, int width)
{
    for (; width > 0; width--)
        outc(*s ? *s++ : ' ');
}

// The next key. A cursor key comes as ESC [ and a letter, and from a PC's keyboard (telnet) more
// keys come as ESC [ number ~. What follows an ESC is there at once on a console; in a Terminal
// window of the desktop, over telnet and over ssh it is typed into the terminal a byte at a time
// by another program, a moment later: looked for at once it was not there, the ESC counted alone
// and "[A" went into the text (plan item 194). So it is waited for, half a second at most, asleep
// between the looks so that the other program runs.
int pending = -1;

int next_byte(char *c)                  // (on a console, terminals 0 to 5, it is there or does not come)
{
    int tries = ioctl(0, TIOCGTTY, 0) < 6 ? 1 : 25;
    for (int i = 0; i < tries; i++) {
        if (read(0, c, 1) > 0)
            return 1;
        if (tries > 1)
            msleep(20);
    }
    return 0;
}

int key()
{
    char c;
    int k = K_ESC, n = 0, got;
    oflush();
    if (pending >= 0) {
        k = pending;
        pending = -1;
        return k;
    }
    if (read(0, &c, 1) <= 0)
        return -1;
    if (c != 27)
        return c & 255;
    ttymode(0, NDELAY);
    got = next_byte(&c);                // (the rest of a cursor key may come a moment later)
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

// ---- the editing screen ----
void draw_line(int row, unsigned off, unsigned sa, unsigned sb)    // a line of the text, from column `left`
{
    unsigned e = line_end(off), p = off + left;
    int n = cols, inv = 0, c;
    at(row, 0);
    for (; p < e && n > 0; p++, n--) {
        if (marked && (p >= sa && p < sb) != inv) {
            inv = !inv;
            inverse(inv);
        }
        c = text[p] & 255;
        outc(c < 32 || c == 127 ? (c == 9 ? ' ' : '?') : c);
    }
    if (inv)
        inverse(0);
    if (n > 0)
        eol();
}

void draw_top()
{
    char s[32], *p;
    at(0, 0);
    inverse(1);
    out(" editmd  ");
    outpad(fname[0] ? fname : "(no name)", cols - 32);
    out(changed ? " * " : "   ");
    strcpy(s, "line ");
    p = num(s + 5, cy + 1);
    strcpy(p, "  col ");
    num(p + 6, cur - line_start(cur) + 1);
    outpad(s, 20);
    inverse(0);
}

void draw_bottom()
{
    at(rows - 1, 0);
    if (msg[0]) {
        inverse(1);
        outpad(msg, cols - 1);
        inverse(0);
    } else
        outpad("^O open  ^S save  ^P preview  ^K mark  ESC menu  ^Q quit", cols - 1);
}

void refresh()
{
    unsigned t, ls = line_start(cur), sa = mark, sb = cur;
    int r, col = cur - ls;
    if (cy < topy) {                    // the cursor went above the screen
        top = ls;
        topy = cy;
        need = 2;
    } else if (cy >= topy + H) {        // or below it: its line becomes the last one
        t = ls;
        topy = cy;
        while (topy > cy - H + 1 && t > 0) {
            t = line_start(t - 1);
            topy--;
        }
        top = t;
        need = 2;
    }
    if (col < left || col >= left + cols) {
        left = col - cols / 2;
        if (left < 0)
            left = 0;
        need = 2;
    }
    if (sa > sb) {
        sa = cur;
        sb = mark;
    }
    cursor(0);
    if (need == 2) {
        t = top;
        for (r = 1; r <= H; r++)
            if (t <= len) {
                draw_line(r, t, sa, sb);
                t = line_end(t) + 1;    // (past len after the last line)
            } else {
                at(r, 0);
                eol();
            }
    } else if (need == 1)
        draw_line(cy - topy + 1, ls, sa, sb);
    need = 0;
    draw_top();
    draw_bottom();
    at(cy - topy + 1, col - left);
    cursor(1);
}

// A question on the bottom line; buf holds the answer, and what stands there first. 1, or 0 for ESC.
int ask(const char *q, char *buf, int max)
{
    int n = strlen(buf), k;
    for (;;) {
        at(rows - 1, 0);
        inverse(1);
        out(q);
        inverse(0);
        out(buf);
        eol();
        k = key();
        if (k == 13 || k == 10) {
            msg[0] = 0;
            return 1;
        }
        if (k == 27 || k == K_ESC || k < 0) {
            msg[0] = 0;
            return 0;
        }
        if ((k == 127 || k == 8) && n > 0)
            buf[--n] = 0;
        else if (k >= 32 && k < 127 && n < max - 1) {
            buf[n++] = k;
            buf[n] = 0;
        }
    }
}

int yes(const char *q)                  // 1 yes, 0 no, -1 ESC
{
    int k;
    at(rows - 1, 0);
    inverse(1);
    outpad(q, cols - 1);
    inverse(0);
    for (;;) {
        k = key();
        if (k == 'y' || k == 'Y')
            return 1;
        if (k == 'n' || k == 'N')
            return 0;
        if (k == 27 || k == K_ESC || k < 0)
            return -1;
    }
}

// ---- files ----
void reset()
{
    cur = top = mark = 0;
    cy = topy = left = 0;
    marked = changed = 0;
    need = 2;
}

void load(const char *path)
{
    int fd = open(path, O_RDONLY, 0), n, i, j;
    char extra;
    reset();
    len = 0;
    strcpy(fname, path);
    if (fd < 0) {
        strcpy(msg, "A new file");
        return;
    }
    while (len < TEXTMAX && (n = read(fd, text + len, TEXTMAX - len)) > 0)
        len += n;
    if (len == TEXTMAX && read(fd, &extra, 1) > 0) {
        len = 0;
        fname[0] = 0;
        strcpy(msg, "That file is too long: 6144 characters at most");
    }
    close(fd);
    for (i = j = 0; i < len; i++)       // a PC's line ends: \r\n
        if (text[i] != '\r')
            text[j++] = text[i];
    len = j;
}

int save_as();

int save()
{
    int fd;
    if (!fname[0])
        return save_as();
    fd = open(fname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || write(fd, text, len) != len) {
        if (fd >= 0)
            close(fd);
        strcpy(msg, "It could not be saved");
        return 0;
    }
    close(fd);
    changed = 0;
    strcpy(msg, "Saved");
    return 1;
}

int save_as()
{
    char name[PATHLEN];
    strcpy(name, fname);
    if (!ask("Save as: ", name, PATHLEN) || !name[0])
        return 0;
    strcpy(fname, name);
    return save();
}

int may_leave()                         // the text may go: it was saved, or the user does not want it
{
    int r;
    if (!changed)
        return 1;
    r = yes("The text has changed. Save it? (y/n, ESC: stay)");
    msg[0] = 0;
    if (r == 1)
        return save();
    return r == 0;
}

// ---- the page: what the marks mean ----
enum { S_BOLD = 1, S_ITAL = 2, S_UNDER = 4, S_CODE = 8 };
enum { L_TEXT, L_H1, L_H2, L_H3, L_RULE, L_FENCE, L_CODE };
enum { C_BULLET = 1, C_BAR = 2 };       // two pictures of the page's own

char cch[CELLS], cst[CELLS];            // a line of the file as the page shows it: characters and their styles
int ncell, indent, kind;
int wb[MAXW], we[MAXW], nw;             // where its rows begin and end
unsigned dlo[MAXDL];                    // each row of the page: the line of the file,
char dli[MAXDL];                        //   and which row of it (bit 6: in a code block, bit 7: the lower half of a big one)
int ndl, W;
unsigned lastoff = 0xFFFF;

void cell(int c, int st)
{
    c = c & 255;
    if ((c < 32 && c != C_BULLET && c != C_BAR) || c > 127)
        c = '?';                        // (the page has the font's 128 characters)
    if (ncell < CELLS) {
        cch[ncell] = c;
        cst[ncell] = st;
        ncell++;
    }
}

int alnum(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int is_rule(unsigned p, unsigned e, int c)      // three or more of - * _, and nothing else but blanks
{
    int n = 0;
    for (; p < e; p++)
        if (text[p] == c)
            n++;
        else if (text[p] != ' ')
            return 0;
    return n >= 3;
}

// The line of the file at `off` made into cells and cut into rows of W: their number.
int layout(unsigned off, int incode)
{
    unsigned e = line_end(off), p = off, q, close = 0, after = 0;
    int st = 0, base = 0, c, n = 0, i, j, k, avail;
    ncell = 0;
    indent = 0;
    kind = L_TEXT;
    lastoff = off;
    if (e - p >= 3 && text[p] == '`' && text[p + 1] == '`' && text[p + 2] == '`') {
        kind = L_FENCE;
        return 0;
    }
    if (incode) {
        kind = L_CODE;
        for (; p < e; p++)
            cell(text[p] == 9 ? ' ' : text[p], S_CODE);
    } else {
        while (p < e && text[p] == ' ') {
            p++;
            n++;
        }
        c = p < e ? text[p] : 0;
        if (c == '#') {
            for (q = p; q < e && text[q] == '#'; q++)
                ;
            if (q == e || text[q] == ' ') {
                i = q - p;
                kind = i == 1 ? L_H1 : i == 2 ? L_H2 : L_H3;
                p = q;
                while (p < e && text[p] == ' ')
                    p++;
                base = kind == L_H2 ? S_BOLD | S_UNDER : S_BOLD;
            }
        } else if ((c == '-' || c == '*' || c == '_') && is_rule(p, e, c)) {
            kind = L_RULE;
            return 1;
        } else if (c == '>') {
            p++;
            if (p < e && text[p] == ' ')
                p++;
            cell(C_BAR, 0);
            cell(' ', 0);
            base = S_ITAL;
        } else if ((c == '-' || c == '*' || c == '+') && p + 1 < e && text[p + 1] == ' ') {
            for (i = 0; i < n && i < 16; i++)
                cell(' ', 0);
            cell(' ', 0);
            cell(C_BULLET, 0);
            cell(' ', 0);
            p += 2;
        } else if (c >= '0' && c <= '9') {
            for (q = p; q < e && text[q] >= '0' && text[q] <= '9'; q++)
                ;
            if (q < e && text[q] == '.' && (q + 1 == e || text[q + 1] == ' ')) {
                for (i = 0; i < n && i < 16; i++)
                    cell(' ', 0);
                cell(' ', 0);
                for (; p <= q; p++)
                    cell(text[p], 0);
                cell(' ', 0);
                p = q + 2;
            }
        }
        indent = ncell;
        st = base;
        while (p < e) {
            c = text[p];
            if (st & S_CODE) {          // in `code` only ` counts
                if (c == '`')
                    st = st & ~S_CODE;
                else
                    cell(c, st);
                p++;
                continue;
            }
            if (close && p == close) {  // the end of a link's text: what it leads to is not shown
                st = (st & ~S_UNDER) | (base & S_UNDER);
                p = after;
                close = 0;
                continue;
            }
            if (c == '\\' && p + 1 < e) {
                cell(text[p + 1], st);
                p += 2;
            } else if (c == '`') {
                st = st | S_CODE;
                p++;
            } else if ((c == '*' || c == '_') && p + 1 < e && text[p + 1] == c) {
                st = st ^ S_BOLD;
                p += 2;
            } else if (c == '*' || (c == '_' && !(p > off && alnum(text[p - 1]) && p + 1 < e && alnum(text[p + 1])))) {
                st = st ^ S_ITAL;
                p++;
            } else if (c == '!' && p + 1 < e && text[p + 1] == '[') {
                p++;
            } else if (c == '[' && !close) {
                for (q = p + 1; q < e && text[q] != ']'; q++)
                    ;
                if (q + 1 < e && text[q + 1] == '(') {
                    for (i = q + 2; i < e && text[i] != ')'; i++)
                        ;
                    if (i < e) {
                        close = q;
                        after = i + 1;
                        st = st | S_UNDER;
                        p++;
                        continue;
                    }
                }
                cell(c, st);
                p++;
            } else {
                cell(c == 9 ? ' ' : c, st);
                p++;
            }
        }
    }
    // the rows: each as long as W allows, cut at a blank; the rows after the first begin at `indent`
    if (indent > W / 2)
        indent = 0;
    nw = 0;
    i = 0;
    while (nw < MAXW) {
        avail = W - (nw ? indent : 0);
        wb[nw] = i;
        if (ncell - i <= avail) {
            we[nw++] = ncell;
            break;
        }
        j = i + avail;
        k = j;
        if (kind != L_CODE)
            while (k > i && cch[k] != ' ')
                k--;
        if (k > i && kind != L_CODE) {
            we[nw++] = k;
            i = k + 1;                  // (the blank where it was cut is not shown)
        } else {
            we[nw++] = j;
            i = j;
        }
    }
    return nw;
}

// Every row of the page, from the start; the result is the first row of the cursor's line.
int index_rows()
{
    unsigned off = 0, e, cl = line_start(cur);
    int incode = 0, n, w, h, halves, first = 0;
    ndl = 0;
    for (;;) {
        if (off == cl)
            first = ndl;
        n = layout(off, incode);
        halves = kind == L_H1 ? 2 : 1;
        for (w = 0; w < n; w++)
            for (h = 0; h < halves && ndl < MAXDL; h++) {
                dlo[ndl] = off;
                dli[ndl] = w | (incode << 6) | (h << 7);
                ndl++;
            }
        if (kind == L_FENCE)
            incode = !incode;
        e = line_end(off);
        if (e >= len || ndl >= MAXDL)
            break;
        off = e + 1;
    }
    return first;
}

char rch[80], rst[80];                  // one row of the page, as wide as W
int rkind, rhalf, rlen;                 // and how far it has more than blanks

void make_row(int i)                    // row i of the page into rch and rst
{
    int w = dli[i] & 63, n = 0, j, ind, pad = 0;
    if (dlo[i] != lastoff || ((dli[i] >> 6) & 1) != (kind == L_CODE))
        layout(dlo[i], (dli[i] >> 6) & 1);
    rkind = kind;
    rhalf = (dli[i] >> 7) & 1;
    if (w > 0) {
        ind = indent;
        for (; n < ind; n++) {
            rch[n] = ' ';
            rst[n] = 0;
        }
        if (cch[0] == C_BAR)            // a quote keeps its bar
            rch[0] = C_BAR;
    }
    for (j = wb[w]; j < we[w] && n < W; j++, n++) {
        rch[n] = cch[j];
        rst[n] = cst[j];
    }
    if (kind == L_CODE)
        pad = S_CODE;                   // a block of code is a band across the page
    rlen = pad ? W : n;
    for (; n < W; n++) {
        rch[n] = ' ';
        rst[n] = pad;
    }
}

// ---- the page on the console: Mode 2, the font drawn in styles ----
// A row is drawn into gl, 80 bytes by 8 lines, and put on the screen whole. gl starts blank
// (memset), and only the cells that are not blank get their 8 bytes: from `glyphs`, the CPC's font,
// whose glyphs are made over in a style when a cell of that style has the character (bold, slanted,
// underlined, inverse, a half of a big one); owner says which style each glyph has now. (A loop
// over every byte of every cell took a tenth of a second a row, and so did the library's
// gfx_glyphs, which is made for Mode 0's and Mode 1's pixels.)
char gl[640], glyphs[1024], owner[128];
char bullet[8] = {0, 0, 0x3C, 0x7E, 0x7E, 0x3C, 0, 0};
char bar[8] = {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18};
char pens[17] = {GFX_BRIGHT_WHITE, GFX_BLACK, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE,
                 GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_BLUE, GFX_PASTEL_BLUE};
char font_made;

void make_glyph(int c, int v)           // glyph c in style v (S_ bits, +16 the upper half of a big one, +32 the lower)
{
    int r, b, src, st = v & 15, big = v & 48, half = v & 32;
    const char *g = c == C_BULLET ? bullet : c == C_BAR ? bar : (const char *)(0x3C00 + (c << 3));
    char *o = glyphs + (c << 3);
    owner[c] = v;
    if (!v) {
        memcpy(o, g, 8);
        return;
    }
    for (r = 0; r < 8; r++) {
        src = big ? (half ? 4 : 0) + (r >> 1) : r;
        b = g[src] & 255;
        if (st & S_BOLD)
            b = b | (b >> 1);
        if ((st & S_ITAL) && src < 4)
            b = b >> 1;
        if ((st & S_UNDER) && r == 7 && (!big || half))
            b = 255;
        if (st & S_CODE)
            b = b ^ 255;
        o[r] = b;
    }
}

void gfx_row(int y)                     // rch and rst on text row y (0-24) of the screen
{
    int i, c, v, big = rkind == L_H1 ? (rhalf ? 32 : 16) : 0;
    const char *g;
    char *o;
    if (!font_made) {
        memset(owner, 255, 128);        // (no glyph is made yet)
        font_made = 1;
    }
    memset(gl, 0, 640);
    if (rkind == L_RULE)
        memset(gl + 240, 255, 80);
    else
        for (i = 0; i < rlen; i++) {
            c = rch[i] & 127;
            v = rst[i] | big;
            if (c == ' ' && !v)
                continue;
            if ((owner[c] & 255) != v)
                make_glyph(c, v);
            g = glyphs + (c << 3);
            o = gl + i;
            o[0] = g[0];
            o[80] = g[1];
            o[160] = g[2];
            o[240] = g[3];
            o[320] = g[4];
            o[400] = g[5];
            o[480] = g[6];
            o[560] = g[7];
        }
    gfx_blit(gfx_at(0, y * 8), gl, 80, 8);
}

void text_row(const char *s)            // a row that is not of the page (its bottom line), inverse
{
    int n = 0;
    rkind = L_TEXT;
    rlen = 80;
    for (; *s && n < 80; n++) {
        rch[n] = *s++;
        rst[n] = S_CODE;
    }
    for (; n < 80; n++) {
        rch[n] = ' ';
        rst[n] = S_CODE;
    }
}

void page_line(char *s, int ptop, int ph)       // what the bottom line of the page says
{
    char *p = s;
    strcpy(p, " PREVIEW  rows ");
    p += strlen(p);
    p = num(p, ptop + 1);
    *p++ = '-';
    p = num(p, ptop + ph < ndl ? ptop + ph : ndl);
    strcpy(p, " of ");
    p = num(p + 4, ndl);
    strcpy(p, ndl >= MAXDL ? " (the rest: too long)" : "   up/down, left/right: a page   RETURN: back");
}

void preview_gfx(int ptop)
{
    char keys[10], press[10], s[100];
    int ph = 24, i, act, held = 0, last = -1, all = 1, step = 0;
    gfx_inks(pens);
    for (;;) {
        if (ptop > ndl - ph)
            ptop = ndl - ph;
        if (ptop < 0)
            ptop = 0;
        if (all || step) {
            if (step == 1) {            // one row up: the screen moves, one new row is drawn
                for (i = 0; i < ph - 1; i++)
                    gfx_copy(gfx_at(0, i * 8), gfx_at(0, i * 8 + 8), 80, 8);
                make_row(ptop + ph - 1);
                gfx_row(ph - 1);
            } else if (step == -1) {
                for (i = ph - 2; i >= 0; i--)
                    gfx_copy(gfx_at(0, i * 8 + 8), gfx_at(0, i * 8), 80, 8);
                make_row(ptop);
                gfx_row(0);
            } else
                for (i = 0; i < ph; i++) {
                    if (ptop + i < ndl)
                        make_row(ptop + i);
                    else {
                        rkind = L_TEXT;
                        rlen = 0;
                        memset(rch, ' ', 80);
                        memset(rst, 0, 80);
                    }
                    gfx_row(i);
                }
            page_line(s, ptop, ph);
            text_row(s);
            gfx_row(24);
            all = step = 0;
        }
        if (gfx_wait()) {
            gfx_inks(pens);
            all = 1;
            continue;
        }
        gfx_keys(keys);                 // what is down, and what went down since the last look
        gfx_press(press);
        for (i = 0; i < 10; i++)
            keys[i] = keys[i] | press[i];
        act = -1;
        for (i = 0; i < 80; i++)
            if (gfx_key(keys, i) && i != KEY_SHIFT && i != KEY_CTRL) {
                act = i;
                break;
            }
        if (act < 0 || act != last || gfx_key(press, act))
            held = 0;                       // (a new press, not the same key still down)
        last = act;
        if (act < 0)
            continue;
        held++;
        if (held != 1 && (held < 15 || (held & 1)))
            continue;                   // a key held down repeats after a while
        if (act == KEY_ESC || act == KEY_RETURN || act == KEY_ENTER || act == KEY_P || act == KEY_Q
            || act == KEY_FIRE1 || act == KEY_FIRE2)
            return;
        if ((act == KEY_DOWN || act == KEY_JOY_DOWN) && ptop + ph < ndl) {
            ptop++;
            step = 1;
        } else if ((act == KEY_UP || act == KEY_JOY_UP) && ptop > 0) {
            ptop--;
            step = -1;
        } else if (act == KEY_RIGHT || act == KEY_JOY_RIGHT || act == KEY_SPACE || act == KEY_D) {
            ptop += ph - 1;
            all = 1;
        } else if (act == KEY_LEFT || act == KEY_JOY_LEFT || act == KEY_U) {
            ptop -= ph - 1;
            all = 1;
        }
    }
}

// ---- the page on a terminal: inverse video for what stands out ----
void term_row(int y)
{
    int x, c, st, inv = 0, want, n = W;
    at(y, 0);
    if (rkind == L_RULE) {
        for (x = 0; x < W - 1; x++)
            outc('-');
        eol();
        return;
    }
    while (n > 0 && rch[n - 1] == ' ' && !rst[n - 1])
        n--;
    for (x = 0; x < n; x++) {
        c = rch[x] & 255;
        st = rst[x];
        if (rkind == L_H1 && rhalf) {   // the lower half of a big heading: a line under it
            outc('=');
            continue;
        }
        want = (st & (S_BOLD | S_CODE)) != 0 || rkind == L_H1;
        if (want != inv) {
            inv = want;
            inverse(inv);
        }
        outc(c == C_BULLET ? 'o' : c == C_BAR ? '|' : c < 32 || c == 127 ? '?' : c);
    }
    if (inv)
        inverse(0);
    if (n < W)
        eol();
}

void preview_term(int ptop)
{
    char s[100];
    int ph = rows - 1, i, k;
    for (;;) {
        if (ptop > ndl - ph)
            ptop = ndl - ph;
        if (ptop < 0)
            ptop = 0;
        cursor(0);
        for (i = 0; i < ph; i++)
            if (ptop + i < ndl) {
                make_row(ptop + i);
                term_row(i);
            } else {
                at(i, 0);
                eol();
            }
        page_line(s, ptop, ph);
        at(rows - 1, 0);
        inverse(1);
        outpad(s, cols - 1);
        inverse(0);
        k = key();
        if (k < 0 || k == 27 || k == K_ESC || k == 13 || k == 10 || k == 16 || k == 'q' || k == 'Q')
            return;
        if (k == K_DOWN)
            ptop++;
        else if (k == K_UP)
            ptop--;
        else if (k == K_RIGHT || k == K_PGDN || k == ' ' || k == 4)
            ptop += ph - 1;
        else if (k == K_LEFT || k == K_PGUP || k == 21)
            ptop -= ph - 1;
    }
}

void preview()
{
    int g = gfx_open(2) == 0, first;
    W = g ? 80 : cols;
    lastoff = 0xFFFF;
    first = index_rows();
    if (g) {
        preview_gfx(first);
        gfx_close();
    } else
        preview_term(first);
    need = 2;
}

// ---- the menu: ESC ----
char item_key[13] = {14, 15, 19, 23, 16, 6, 11, 3, 24, 22, 0, 0, 17};

int menu()
{
    const char *items = " N  New          ^N  O  Open...      ^O  S  Save         ^S  A  Save as...   ^W "
                        " P  Preview      ^P  F  Find...      ^F  K  Mark         ^K  C  Copy         ^C "
                        " X  Cut          ^X  V  Paste        ^V  L  Select all       I  About           "
                        " Q  Quit         ^Q ";
    int sel = 0, i, k, c, j;
    for (;;) {
        cursor(0);
        for (i = 0; i < 13; i++) {
            at(i + 1, 2);
            inverse(i != sel);
            for (j = 0; j < 20; j++)
                outc(items[i * 20 + j]);
        }
        inverse(0);
        k = key();
        if (k == K_UP)
            sel = sel ? sel - 1 : 12;
        else if (k == K_DOWN)
            sel = sel == 12 ? 0 : sel + 1;
        else if (k == 27 || k == K_ESC || k < 0) {
            need = 2;
            return 0;
        } else {
            if (k == 13 || k == 10)
                i = sel;
            else
                for (c = k >= 'a' && k <= 'z' ? k - 32 : k, i = 0; i < 13 && items[i * 20 + 1] != c; i++)
                    ;
            if (i < 13) {
                need = 2;
                return item_key[i] ? item_key[i] : i == 10 ? C_ALL : C_ABOUT;
            }
        }
    }
}

// ---- the commands ----
void find()
{
    unsigned p, n;
    if (!ask("Find: ", found, 32) || !found[0])
        return;
    n = strlen(found);
    for (p = cur + 1; p + n <= len; p++)
        if (!memcmp(text + p, found, n)) {
            move_to(p);
            return;
        }
    for (p = 0; p < cur && p + n <= len; p++)       // from the top again
        if (!memcmp(text + p, found, n)) {
            move_to(p);
            strcpy(msg, "From the top");
            return;
        }
    strcpy(msg, "Not found");
}

void copy(int cut)
{
    unsigned sa = mark, sb = cur, n;
    if (!marked) {
        strcpy(msg, "Nothing is selected: ^K marks where it starts");
        return;
    }
    if (sa > sb) {
        sa = cur;
        sb = mark;
    }
    n = sb - sa;
    if (n > CLIPMAX) {
        strcpy(msg, "That is too much: 512 characters at most");
        return;
    }
    memcpy(clip, text + sa, n);
    cliplen = n;
    if (cut) {
        move_to(sa);
        erase(n);
    }
    marked = 0;
    need = 2;
}

void command(int k)
{
    unsigned ls = line_start(cur), e;
    int col, i;
    char name[PATHLEN], sp[8];
    if (k != K_UP && k != K_DOWN && k != K_PGUP && k != K_PGDN && k != 21 && k != 4)
        want = -1;
    if (marked)
        need = 2;                       // the selection changes with the cursor
    if (k >= 32 && k < 256 && k != 127) {
        sp[0] = k;
        if (insert(sp, 1) && need < 1)
            need = 1;
    } else if (k == 13 || k == 10) {    // a new line, as far in as this one
        for (i = 0; i < 6 && ls + i < len && text[ls + i] == ' '; i++)
            sp[i + 1] = ' ';
        sp[0] = '\n';
        insert(sp, i + 1);
        need = 2;
    } else if (k == 9) {
        col = (cur - ls) & 3;
        memset(sp, ' ', 4);
        if (insert(sp, 4 - col) && need < 1)
            need = 1;
    } else if (k == 127 || k == 8) {
        if (cur > 0) {
            if (text[cur - 1] == '\n')
                need = 2;
            else if (need < 1)
                need = 1;
            move_to(cur - 1);
            erase(1);
        }
    } else if (k == K_DEL) {
        if (cur < len) {
            need = text[cur] == '\n' ? 2 : need < 1 ? 1 : need;
            erase(1);
        }
    } else if (k == K_LEFT) {
        if (cur > 0)
            move_to(cur - 1);
    } else if (k == K_RIGHT) {
        if (cur < len)
            move_to(cur + 1);
    } else if (k == K_UP || k == K_DOWN || k == K_PGUP || k == K_PGDN || k == 21 || k == 4) {
        if (want < 0)
            want = cur - ls;
        i = k == K_UP || k == K_DOWN ? 1 : H - 1;
        for (; i > 0; i--)
            if (k == K_UP || k == K_PGUP || k == 21) {
                if (ls == 0)
                    break;
                ls = line_start(ls - 1);
            } else {
                e = line_end(ls);
                if (e >= len)
                    break;
                ls = e + 1;
            }
        e = line_end(ls);
        move_to(ls + want < e ? ls + want : e);
    } else if (k == 1 || k == K_HOME)
        move_to(ls);
    else if (k == 5 || k == K_END)
        move_to(line_end(cur));
    else if (k == 20)
        move_to(0);
    else if (k == 26)
        move_to(len);
    else if (k == 11) {                 // CTRL+K: the selection starts here, or there is none
        marked = !marked;
        mark = cur;
        need = 2;
    } else if (k == 3)
        copy(0);
    else if (k == 24)
        copy(1);
    else if (k == 22) {
        if (insert(clip, cliplen))
            need = 2;
    } else if (k == C_ALL) {
        marked = 1;
        mark = 0;
        move_to(len);
        need = 2;
    } else if (k == C_ABOUT)
        strcpy(msg, "editmd 1.0: Markdown for LinCPC, after MARKDOWN of V-OS. In C++");
    else if (k == 19)
        save();
    else if (k == 23)
        save_as();
    else if (k == 14) {
        if (may_leave()) {
            len = 0;
            fname[0] = 0;
            reset();
        }
    } else if (k == 15) {
        if (may_leave()) {
            strcpy(name, fname);
            if (ask("Open: ", name, PATHLEN) && name[0])
                load(name);
        }
    } else if (k == 16)
        preview();
    else if (k == 6)
        find();
}

int main(int argc, char **argv)
{
    char info[64];
    int tty = ioctl(1, TIOCGTTY, 0), k;
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0) {
        cols = info[1] > 80 ? 80 : info[1];
        rows = info[2];
    }
    H = rows - 2;
    if (argc > 1)
        load(argv[1]);
    reset();
    ttymode(0, RAW);
    out("\033[0m\033[2J");
    for (;;) {
        refresh();
        k = key();
        if (msg[0]) {
            msg[0] = 0;
        }
        if (k == 27 || k == K_ESC)
            k = menu();
        if (k < 0 || k == 17) {
            if (k < 0 || may_leave())
                break;
            continue;
        }
        command(k);
    }
    out("\033[0m\033[2J\033[H");
    cursor(1);
    oflush();
    ttymode(0, COOKED);
    return 0;
}
