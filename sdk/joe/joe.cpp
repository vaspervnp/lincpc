// joe.cpp - joe: Joe's Own Editor of Linux, made again for LinCPC (plan item 184)
//
//      joe [+line] [file]
//
//      on LinCPC:  tools/lcc.py sdk/joe/joe.cpp -o JOE -I sdk/code --pages 40
//      on Linux:   g++ -funsigned-char -I sdk/code -o joe sdk/joe/joe.cpp   (to try it, and for its test)
//
// The keys are joe's, which are WordStar's: CTRL+K and a letter for files, blocks and searching,
// single CTRL keys to move and delete. CTRL+K H shows them at the top of the screen. The top
// line says the file's name, whether it was changed, and where the cursor is; questions and
// messages are on the last line. What it has of joe: the cursor and delete keys, blocks (mark,
// copy, move, delete, write to a file, indent), find and replace with joe's options, find next,
// go to a line, the matching bracket, undo and redo, insert a file, edit another, save, save
// and exit, abort; overtype, autoindent, word wrap with a right margin, reformat a paragraph,
// center a line. What it has not: several files or windows at once, macros, the shell, regular
// expressions in a search, syntax colours (the CPC's terminal has two).
//
// The text is `code`'s (sdk/code/text.cpp: blocks of the file in memory three at a time, so a
// file may be larger than the program's memory: 64K, 255 characters a line), and so are the
// terminal's functions and the system's (screen.cpp, pf_*.cpp): the same source builds for
// Linux, where it is tested on a pseudo-terminal.
//
// Undo: every change is one of four small ones (characters into a line, characters out of it, a
// line cut in two, two lines joined), written to a file of /tmp as it is made with the number
// of the command it belongs to; undo takes the last command's changes back, the last first, and
// redo makes them again. The marks of a block move with the changes in front of them.
#include "code.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#else
#include "pf_linux.cpp"
#include <time.h>
#endif
#define TEXT_TABS                       // (a file's tabs stay tabs)
#include "text.cpp"
#include "screen.cpp"

enum { NHELP = 8, UCHUNK = 200, UMAX = 60000 };

char jname[PATHLEN];                    // the file ("": Unnamed)
unsigned jy, jtop;                      // the cursor's line, the first line on the screen
int jx, jleft, jwant;                   // its byte in the line, the first column shown, the column it keeps to
char jmod;                              // changed since it was read or saved
char ovr, wrap, autoi;                  // options: overtype, word wrap, autoindent
int margin = 76;                        // the right margin of word wrap, reformat and center
char helpon;
int T0, TH;                             // the first row of the text on the screen, its rows
unsigned bl, kl;                        // the block: from line bl, byte bc, up to line kl, byte kc
int bc, kc;
char bset, kset;                        // which of its marks are set
char jmsg[81];                          // what the last line says until the next key
char msgon;                             // 1: to be written, 2: on the screen
char fpat[40], frep[40];                // find: the text, and what replaces it
char fign, frepl, fback, fblk;          // its options: ignore case, replace, backwards, in the block
char fhave;                             // there was a search: CTRL+L repeats it
int d0, d1;                             // rows of the text's part of the screen to draw again (d0 > d1: none)
int dcol;                               // when only the cursor's row is: from this column on
char dstat;                             // the top line too: 1 the place, 2 all of it
unsigned srow, scol;                    // the place the top line shows
char quit;

// ---- small things ----
char *unum(unsigned v, char *p)         // v in digits at p: where they end (a 0 there)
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

void say(const char *s)                 // a message for the last line
{
    int n = strlen(s);
    if (n > 80)
        n = 80;
    memcpy(jmsg, s, n);
    jmsg[n] = 0;
    msgon = 1;
}

void say2(const char *a, const char *b)
{
    char t[81];
    int n = strlen(a), m = strlen(b);
    if (n > 80)
        n = 80;
    if (m > 80 - n)
        m = 80 - n;
    memcpy(t, a, n);
    memcpy(t + n, b, m);
    t[n + m] = 0;
    say(t);
}

void fail()                             // the text's last call did not work: why
{
    char t[48];
    if (text.err == E_TOOBIG || !text.err)
        say("A text has 64K at most, and 255 characters in a line");
    else {
        pf_error(text.err, t);
        say(t);
    }
    text.err = 0;
}

int cont(int c) { return (c & 0xC0) == 0x80; }  // a byte that goes on a character of UTF-8

int wordc(int c)                        // a character of a word
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
}

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// the column on the screen of byte x of a line: a TAB goes to the next column that 8 divides, a
// character of several bytes is one column
int colof(const char *p, int len, int x)
{
    int c = 0;
    for (int i = 0; i < x && i < len; i++) {
        if (p[i] == 9)
            c = (c | 7) + 1;
        else if (!cont(p[i]))
            c++;
    }
    return c;
}

int byteof(const char *p, int len, int col)     // the byte at column col, or the line's end
{
    int c = 0, i = 0;
    while (i < len) {
        int w = p[i] == 9 ? (c | 7) + 1 - c : 1;
        if (c + w > col)
            break;
        c += w;
        i++;
        while (i < len && cont(p[i]))
            i++;
    }
    return i;
}

int linelen(unsigned n)
{
    int len = 0;
    text.line(n, &len);
    return len;
}

// ---- the screen ----
void touch(unsigned l0, unsigned l1)    // lines l0 to l1 of the text are not what the screen shows
{
    int r0 = l0 < jtop ? 0 : (int)(l0 - jtop), r1 = l1 >= jtop + TH ? TH - 1 : (int)(l1 - jtop);
    if (l1 < jtop || r0 >= TH)
        return;
    if (d0 > d1) {
        d0 = r0;
        d1 = r1;
    } else {
        if (r0 < d0)
            d0 = r0;
        if (r1 > d1)
            d1 = r1;
    }
    dcol = 0;
}

void touch_all() { touch(jtop, jtop + TH); }

void touch_line(int col)                // the cursor's line, from column col on
{
    int none = d0 > d1;
    touch(jy, jy);
    if (none && d0 == d1)
        dcol = col;
}

int in_block(unsigned l, int x)         // is byte x of line l in the block?
{
    if (!bset || !kset)
        return 0;
    if (l < bl || (l == bl && x < bc))
        return 0;
    return l < kl || (l == kl && x < kc);
}

int block_ok()                          // both marks, the first before the second
{
    return bset && kset && (bl < kl || (bl == kl && bc < kc));
}

// Row r of the text's part, from column `from` of the screen. What is written goes out in runs
// (outn), not a character at a time: the terminal's functions are in another part of the program,
// and a call there is 0.2 ms.
void draw_row(int r, int from)
{
    unsigned l = jtop + r;
    int len = 0, c = 0, inv = 0, last = jleft + cols - 1, run = -1, i;
    char *p = l < text.lines ? text.line(l, &len) : 0;
    int b0 = len + 1, b1 = len + 1;     // the bytes of this line that are in the block: b0 up to b1
    if (block_ok() && l >= bl && l <= kl) {
        b0 = l == bl ? bc : 0;
        b1 = l == kl ? kc : len + 1;
    }
    if (from < 0)
        from = 0;
    at(T0 + r, from);
    from += jleft;                      // (columns of the line from here on)
    for (i = 0; i < len; i++) {
        int ch = p[i];
        if (cont(ch))                   // (the rest of a character: with its first byte)
            continue;
        if (c >= last)
            break;
        int w = ch == 9 ? (c | 7) + 1 - c : 1, b = i >= b0 && i < b1;
        int a = c > from ? c : from, e = c + w < last ? c + w : last;
        if (run >= 0 && (b != inv || ch == 9)) {
            outn(p + run, i - run);
            run = -1;
        }
        if (e > a) {
            if (b != inv) {
                inverse(b);
                inv = b;
            }
            if (ch == 9)
                spaces(e - a);
            else if (run < 0)
                run = i;
        }
        c += w;
    }
    while (i < len && cont(p[i]))       // (the last character's other bytes)
        i++;
    if (run >= 0)
        outn(p + run, i - run);
    if (inv)
        inverse(0);
    if (c < last)
        eol();
}

void put_place(char *p)                 // "Row 12   Col 5": the cursor's place, as the top line has it
{
    int len = 0;
    char *l = text.line(jy, &len);
    strcpy(p, "Row ");
    p = unum(jy + 1, p + 4);
    *p++ = ' ';
    *p++ = ' ';
    *p++ = ' ';
    strcpy(p, "Col ");
    p = unum(colof(l, len, jx) + 1, p + 4);
    *p = 0;
}

void status()                           // the top line: flags, the name, the place, the time
{
    char t[120], pl[32];
    int n, wide = cols >= 72, room;
    strcpy(t, "    ");
    t[4] = ovr ? 'O' : 'I';
    t[5] = wrap ? 'W' : ' ';
    t[6] = autoi ? 'A' : ' ';
    strcpy(t + 7, "   ");
    strcat(t, jname[0] ? jname : "Unnamed");
    if (jmod)
        strcat(t, " (Modified)");
    put_place(pl);
    room = cols - 1 - (wide ? 44 : 19);
    n = strlen(t);
    if (n > room)
        t[room] = 0;
    at(0, 0);
    inverse(1);
    outpad(t, room);
    outpad(pl, 19);
    if (wide) {
        char h[8];
        int hh = -1, mm = 0;
#ifdef __LINCPC__
        struct lc_time now;
        if (gettime(&now) >= 0) {
            hh = now.hour;
            mm = now.minute;
        }
#else
        if (!getenv("JOE_NOCLOCK")) {   // (its test wants the same top line whenever it runs)
            time_t tt = time(0);
            struct tm *g = localtime(&tt);
            hh = g->tm_hour;
            mm = g->tm_min;
        }
#endif
        h[0] = 0;
        if (hh >= 0) {
            h[0] = '0' + hh / 10;
            h[1] = '0' + hh % 10;
            h[2] = ':';
            h[3] = '0' + mm / 10;
            h[4] = '0' + mm % 10;
            h[5] = 0;
        }
        outpad(h, 7);
        outpad("Ctrl-K H for help", 18);
    }
    inverse(0);
    srow = jy;
    scol = jx;
    dstat = 0;
}

void place()                            // the place alone, when the rest of the top line is right
{
    char pl[32];
    put_place(pl);
    at(0, cols - 1 - (cols >= 72 ? 44 : 19));
    inverse(1);
    outpad(pl, 19);
    inverse(0);
    srow = jy;
    scol = jx;
    dstat = 0;
}

const char *help80[NHELP] = {
    "  Help: joe's keys (^ is CTRL)                        turn it off with ^K H",
    " CURSOR           GO TO            BLOCK      DELETE    MISC         FILE",
    " ^B left ^F right ^U  screen up    ^KB begin  ^D char   ^KJ reformat ^KD save",
    " ^P up   ^N down  ^V  screen down  ^KK end    ^Y line   ^KA center   ^KX exit",
    " ^Z word left     ^A  line's start ^KM move   ^W word>  ^T  options  ^C  abort",
    " ^X word right    ^E  line's end   ^KC copy   ^O <word  ^R  redraw   ^KE edit",
    " SEARCH           ^KU top  ^KV end ^KW file   ^J >line  ^G  bracket  ^KR insert",
    " ^KF find ^L next ^KL line number  ^KY delete ^_ undo   ^^ redo      ^K, ^K. <>",
};
const char *help40[NHELP] = {
    " joe's keys (^ CTRL)   off: ^K H",
    " ^B ^F ^P ^N move  ^Z ^X word",
    " ^A ^E line  ^U ^V screen  ^KL line",
    " ^KU top ^KV end  ^D char ^Y line",
    " ^W word> ^O <word ^J >line ^_ undo",
    " ^KB ^KK block ^KC copy ^KM move",
    " ^KY del ^KW file ^KF find ^L next",
    " ^KD save ^KX exit ^C abort ^KE ^KR",
};

void draw_help()
{
    for (int i = 0; i < NHELP; i++) {
        at(1 + i, 0);
        inverse(i == 0);
        outpad(cols >= 78 ? help80[i] : help40[i], cols - 1);
        inverse(0);
    }
}

void layout()                           // the text's rows: under the top line, or under the help
{
    T0 = 1 + (helpon ? NHELP : 0);
    TH = rows - T0;
    if (TH < 2) {                       // (no room for it)
        helpon = 0;
        T0 = 1;
        TH = rows - 1;
    }
}

void full()                             // everything again
{
    clear();
    layout();
    if (helpon)
        draw_help();
    dstat = 2;
    d0 = 0;
    d1 = TH - 1;
    dcol = 0;
}

// The cursor is kept on the screen. One line past the last row: the terminal moves everything up
// a line (a line feed on its last line does that: it can not insert or delete a line), the top
// line is written again and the new row. Further, or past the top: half a screen is jumped to.
void fix()
{
    int len = 0;
    char *p;
    if (jy >= text.lines)
        jy = text.lines - 1;
    p = text.line(jy, &len);
    if (jx > len)
        jx = len;
    while (jx > 0 && jx < len && cont(p[jx]))
        jx--;
    if (jy < jtop) {
        jtop = jy > (unsigned)(TH / 2) ? jy - TH / 2 : 0;
        touch_all();
    } else if (jy >= jtop + TH) {
        if (jy == jtop + TH && !helpon && d0 > d1 && !msgon) {
            at(rows - 1, 0);
            outc('\n');
            jtop++;
            dstat = 2;
            touch(jy, jy);
        } else {
            jtop = jy - TH / 2;
            touch_all();
        }
    }
    p = text.line(jy, &len);
    int c = colof(p, len, jx);
    if (c < jleft || c >= jleft + cols - 1) {
        jleft = c < cols - 1 ? 0 : c - (cols - 1) / 2;
        touch_all();
    }
}

void paint()
{
    int len = 0;
    char *p;
    if (dstat == 2)
        status();
    if (d0 <= d1) {
        cursor(0);
        for (int r = d0; r <= d1; r++)
            draw_row(r, d0 == d1 && r == (int)(jy - jtop) ? dcol - jleft : 0);
        cursor(1);
    }
    d0 = 1;
    d1 = 0;
    dcol = 0;
    if (msgon == 1) {
        at(rows - 1, 0);
        outpad(jmsg, cols - 1);
        msgon = 2;
    }
    if (dstat || srow != jy || scol != (unsigned)jx)
        place();
    p = text.line(jy, &len);
    at(T0 + (int)(jy - jtop), colof(p, len, jx) - jleft);
}

// ---- undo: the changes, in a file ----
int ufd = -1;
unsigned ulen, uend;                    // where the next change is written; the end of what redo can make again
unsigned ugrp;                          // the command's number
char uquiet;                            // (undo and redo themselves are not written down)
char urec[UCHUNK + 12];
char ubuf[256];                         // changes not in the file yet: the file's bytes from ulen - ubn on
int ubn;                                // (a key typed is then no call of the system: each is some 10 ms)

void uflush()
{
    if (ubn && ufd >= 0) {
        pf_seek(ufd, ulen - ubn);
        write(ufd, ubuf, ubn);
    }
    ubn = 0;
}

void mark_ins(unsigned l, int c, int n) // the marks behind what came into a line
{
    if (bset && bl == l && bc >= c)
        bc += n;
    if (kset && kl == l && kc >= c)
        kc += n;
}

void mark_del(unsigned l, int c, int n)
{
    if (bset && bl == l && bc > c)
        bc = bc > c + n ? bc - n : c;
    if (kset && kl == l && kc > c)
        kc = kc > c + n ? kc - n : c;
}

void mark_split(unsigned l, int c)
{
    if (bset && (bl > l || (bl == l && bc >= c))) {
        if (bl == l)
            bc -= c;
        bl++;
    }
    if (kset && (kl > l || (kl == l && kc >= c))) {
        if (kl == l)
            kc -= c;
        kl++;
    }
}

void mark_join(unsigned l, int c)       // line l + 1 came up behind line l, which had c bytes
{
    if (bset && bl > l) {
        if (bl == l + 1)
            bc += c;
        bl--;
    }
    if (kset && kl > l) {
        if (kl == l + 1)
            kc += c;
        kl--;
    }
}

void ulog(int type, unsigned l, int c, int n, const char *data)
{
    int len = 9 + n;
    if (uquiet || ufd < 0)
        return;
    if (ulen > UMAX) {                  // (the file is full: what was before is forgotten)
        ulen = 0;
        ubn = 0;
    }
    if (ubn + len > (int)sizeof ubuf)
        uflush();
    urec[0] = len;
    urec[1] = type;
    urec[2] = ugrp;
    urec[3] = ugrp >> 8;
    urec[4] = l;
    urec[5] = l >> 8;
    urec[6] = c;
    urec[7] = n;
    if (n)
        memcpy(urec + 8, data, n);
    urec[8 + n] = len;
    if (len > (int)sizeof ubuf) {       // (never: a change has 209 bytes at most)
        pf_seek(ufd, ulen);
        write(ufd, urec, len);
    } else {
        memcpy(ubuf + ubn, urec, len);
        ubn += len;
    }
    ulen += len;
    uend = ulen;
}

void modified()
{
    if (!jmod) {
        jmod = 1;
        dstat = 2;
    }
}

// the four changes: 0, or -1 (and nothing was changed)
int e_ins(unsigned l, int c, const char *s, int n)      // n bytes, no line end among them, into line l at c
{
    if (linelen(l) + n > LINEMAX) {     // (a line holds 255 characters)
        text.err = E_TOOBIG;
        fail();
        return -1;
    }
    while (n > 0) {
        int k = n > UCHUNK ? UCHUNK : n;
        if (text.insert(l, c, s, k) < 0) {
            fail();
            return -1;
        }
        ulog('I', l, c, k, s);
        mark_ins(l, c, k);
        modified();
        s += k;
        c += k;
        n -= k;
    }
    return 0;
}

int e_del(unsigned l, int c, int n)     // n bytes of line l from c
{
    while (n > 0) {
        int k = n > UCHUNK ? UCHUNK : n, len = 0;
        char *p = text.line(l, &len);
        if (c + k > len)
            return -1;
        ulog('D', l, c, k, p + c);
        if (text.erase(l, c, k) < 0) {
            fail();
            return -1;
        }
        mark_del(l, c, k);
        modified();
        n -= k;
    }
    return 0;
}

int e_split(unsigned l, int c)          // line l ends at c: the rest is a line of its own
{
    if (text.insert(l, c, "\n", 1) < 0) {
        fail();
        return -1;
    }
    ulog('S', l, c, 0, 0);
    mark_split(l, c);
    modified();
    return 0;
}

int e_join(unsigned l)                  // line l + 1 comes up behind line l
{
    int c = linelen(l);
    if (l + 1 >= text.lines)
        return -1;
    if (c + linelen(l + 1) > LINEMAX) {
        text.err = E_TOOBIG;
        fail();
        return -1;
    }
    if (text.join(l) < 0) {
        fail();
        return -1;
    }
    ulog('J', l, c, 0, 0);
    mark_join(l, c);
    modified();
    return 0;
}

int uread(unsigned at_, int len)        // a change of the file into urec
{
    pf_seek(ufd, at_);
    return read(ufd, urec, len) == len;
}

void undo()
{
    unsigned l = 0;
    int c = 0, grp = -1, any = 0;
    char b[1];
    uflush();
    uquiet = 1;
    while (ulen > 0 && ufd >= 0) {
        pf_seek(ufd, ulen - 1);
        if (read(ufd, b, 1) != 1 || !uread(ulen - (b[0] & 255), b[0] & 255))
            break;
        int g = (urec[2] & 255) | (urec[3] & 255) << 8, n = urec[7] & 255;
        if (grp >= 0 && g != grp)
            break;
        grp = g;
        l = (urec[4] & 255) | (urec[5] & 255) << 8;
        c = urec[6] & 255;
        if (urec[1] == 'I') {
            text.erase(l, c, n);
            mark_del(l, c, n);
        } else if (urec[1] == 'D') {
            text.insert(l, c, urec + 8, n);
            mark_ins(l, c, n);
            c += n;
        } else if (urec[1] == 'S') {
            text.join(l);
            mark_join(l, c);
        } else {
            text.insert(l, c, "\n", 1);
            mark_split(l, c);
        }
        ulen -= urec[0] & 255;
        any = 1;
    }
    uquiet = 0;
    if (!any) {
        say("Nothing to undo");
        return;
    }
    jy = l;
    jx = c;
    modified();
    touch_all();
}

void redo()
{
    unsigned l = 0;
    int c = 0, grp = -1, any = 0;
    char b[1];
    uflush();
    uquiet = 1;
    while (ulen < uend && ufd >= 0) {
        pf_seek(ufd, ulen);
        if (read(ufd, b, 1) != 1 || !uread(ulen, b[0] & 255))
            break;
        int g = (urec[2] & 255) | (urec[3] & 255) << 8, n = urec[7] & 255;
        if (grp >= 0 && g != grp)
            break;
        grp = g;
        l = (urec[4] & 255) | (urec[5] & 255) << 8;
        c = urec[6] & 255;
        if (urec[1] == 'I') {
            text.insert(l, c, urec + 8, n);
            mark_ins(l, c, n);
            c += n;
        } else if (urec[1] == 'D') {
            text.erase(l, c, n);
            mark_del(l, c, n);
        } else if (urec[1] == 'S') {
            text.insert(l, c, "\n", 1);
            mark_split(l, c);
            l++;
            c = 0;
        } else {
            text.join(l);
            mark_join(l, c);
        }
        ulen += urec[0] & 255;
        any = 1;
    }
    uquiet = 0;
    if (!any) {
        say("Nothing to redo");
        return;
    }
    jy = l;
    jx = c;
    modified();
    touch_all();
}

// ---- questions on the last line ----
// q is the question; buf the answer, and what stands there first. RETURN: 1; CTRL+C: 0.
int prompt(const char *q, char *buf, int max)
{
    int n = strlen(buf), k, qn = strlen(q);
    for (;;) {
        int room = cols - 2 - qn, from = n > room ? n - room : 0;
        while (from < n && cont(buf[from]))
            from++;
        at(rows - 1, 0);
        out(q);
        outn(buf + from, n - from);
        eol();
        k = key();
        if (k == 3 || k < 0) {
            touch(jtop + TH - 1, jtop + TH - 1);
            return 0;
        }
        if (k == 13 || k == 10)
            break;
        if (k == 127 || k == 8) {
            while (n > 0 && cont(buf[n - 1]))
                n--;
            if (n > 0)
                n--;
        } else if (k == 25 || k == 21)  // CTRL+Y, CTRL+U: all of it
            n = 0;
        else if (k >= 32 && k < 256 && n < max - 1)
            buf[n++] = k;
        buf[n] = 0;
    }
    buf[n] = 0;
    touch(jtop + TH - 1, jtop + TH - 1);
    return 1;
}

int ask_key(const char *q)              // a question that one key answers: the key (in small letters)
{
    int k;
    at(rows - 1, 0);
    out(q);
    eol();
    k = key();
    touch(jtop + TH - 1, jtop + TH - 1);
    return k < 0 ? 3 : low(k);
}

// ---- moving ----
void keep_col()                         // the column that up and down keep to is where the cursor is
{
    int len = 0;
    char *p = text.line(jy, &len);
    jwant = colof(p, len, jx);
}

void to_col()                           // on its new line the cursor is at that column, or the line's end
{
    int len = 0;
    char *p = text.line(jy, &len);
    jx = byteof(p, len, jwant);
}

void go_left()
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx > 0) {
        jx--;
        while (jx > 0 && cont(p[jx]))
            jx--;
    } else if (jy > 0) {
        jy--;
        jx = linelen(jy);
    }
}

void go_right()
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx < len) {
        jx++;
        while (jx < len && cont(p[jx]))
            jx++;
    } else if (jy + 1 < text.lines) {
        jy++;
        jx = 0;
    }
}

void word_right()                       // past what is no word, then to the word's end
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx >= len) {
        go_right();
        return;
    }
    while (jx < len && !wordc(p[jx]))
        jx++;
    while (jx < len && wordc(p[jx]))
        jx++;
}

void word_left()                        // back over what is no word, then to the word's start
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx == 0) {
        go_left();
        return;
    }
    while (jx > 0 && !wordc(p[jx - 1]))
        jx--;
    while (jx > 0 && wordc(p[jx - 1]))
        jx--;
}

void screen_move(int d)                 // a screen up (-1) or down (1): the text moves, the cursor's row stays
{
    unsigned step = TH > 2 ? TH - 1 : 1;
    if (d < 0) {
        jy = jy > step ? jy - step : 0;
        jtop = jtop > step ? jtop - step : 0;
    } else {
        jy += step;
        if (jy >= text.lines)
            jy = text.lines - 1;
        if (jtop + step < text.lines)
            jtop += step;
    }
    to_col();
    touch_all();
}

void bracket()                          // CTRL+G: to the bracket that matches the one under the cursor
{
    int len = 0, depth = 0, dir, x = jx;
    unsigned l = jy;
    char *p = text.line(jy, &len);
    int a = jx < len ? p[jx] : 0, b;
    const char *open = "([{<", *close = ")]}>", *q;
    if (a && (q = strchr(open, a)) != 0) {
        b = close[q - open];
        dir = 1;
    } else if (a && (q = strchr(close, a)) != 0) {
        b = open[q - close];
        dir = -1;
    } else {
        say("No bracket under the cursor");
        return;
    }
    for (;;) {
        if (p[x] == a && x < len)
            depth++;
        else if (p[x] == b && x < len && --depth == 0) {
            jy = l;
            jx = x;
            return;
        }
        x += dir;
        while (x < 0 || x >= len) {
            if (dir > 0 ? l + 1 >= text.lines : l == 0) {
                say("No matching bracket");
                return;
            }
            l += dir;
            p = text.line(l, &len);
            x = dir > 0 ? 0 : len - 1;
        }
    }
}

// ---- changing ----
void wrap_here()                        // the cursor's line is past the margin: cut at its last blank before it
{
    int len = 0, b = -1, ind = 0, i;
    char *p = text.line(jy, &len);
    char sp[40];
    if (colof(p, len, len) <= margin)
        return;
    while (ind < len && ind < 39 && (p[ind] == ' ' || p[ind] == 9))
        ind++;
    for (i = ind; i < len; i++)
        if (p[i] == ' ' && colof(p, len, i) <= margin)
            b = i;
    if (b <= ind)
        return;
    memcpy(sp, p, ind);
    if (e_del(jy, b, 1) < 0 || e_split(jy, b) < 0)
        return;
    if (autoi && ind)
        e_ins(jy + 1, 0, sp, ind);
    else
        ind = 0;
    if (jx > b) {
        jx = jx - b - 1 + ind;
        jy++;
        touch(jy - 1, jtop + TH);
    } else
        touch(jy, jtop + TH);
}

void type(int k)                        // a character typed (a character of UTF-8: all its bytes)
{
    char b[4];
    int n = 1, len = 0, more = k >= 0xF0 ? 3 : k >= 0xE0 ? 2 : k >= 0xC0 ? 1 : 0;
    char *p;
    b[0] = k;
    while (more-- > 0) {
        int c = key();
        if (c < 0x80 || c > 0xBF)
            break;
        b[n++] = c;
    }
    p = text.line(jy, &len);
    if (ovr && jx < len) {              // overtype: the character under the cursor goes
        int e = jx + 1;
        while (e < len && cont(p[e]))
            e++;
        if (e_del(jy, jx, e - jx) < 0)
            return;
    }
    p = text.line(jy, &len);
    int c0 = colof(p, len, jx);
    if (e_ins(jy, jx, b, n) < 0)
        return;
    jx += n;
    touch_line(c0);
    if (wrap && k != ' ' && k != 9)
        wrap_here();
}

void enter()
{
    int len = 0, ind = 0;
    char *p = text.line(jy, &len);
    char sp[40];
    while (autoi && ind < len && ind < jx && ind < 39 && (p[ind] == ' ' || p[ind] == 9))
        ind++;
    memcpy(sp, p, ind);
    if (e_split(jy, jx) < 0)
        return;
    jy++;
    jx = 0;
    if (ind && e_ins(jy, 0, sp, ind) == 0)
        jx = ind;
    touch(jy - 1, jtop + TH);
}

void del_char()                         // the character under the cursor; at a line's end the next line comes up
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx < len) {
        int e = jx + 1, c = colof(p, len, jx);
        while (e < len && cont(p[e]))
            e++;
        if (e_del(jy, jx, e - jx) == 0)
            touch_line(c);
    } else if (e_join(jy) == 0)
        touch(jy, jtop + TH);
}

void backspace()
{
    if (jx == 0 && jy == 0)
        return;
    go_left();
    del_char();
}

void del_line()                         // CTRL+Y
{
    int len = linelen(jy);
    if (len && e_del(jy, 0, len) < 0)
        return;
    if (jy + 1 < text.lines)
        e_join(jy);
    jx = 0;
    touch(jy, jtop + TH);
}

void del_word_right()                   // CTRL+W
{
    int len = 0, e = jx;
    char *p = text.line(jy, &len);
    if (jx >= len) {
        del_char();
        return;
    }
    if (wordc(p[e]))
        while (e < len && wordc(p[e]))
            e++;
    else if (p[e] == ' ' || p[e] == 9)
        while (e < len && (p[e] == ' ' || p[e] == 9))
            e++;
    else
        e++;
    int c = colof(p, len, jx);
    if (e_del(jy, jx, e - jx) == 0)
        touch_line(c);
}

void del_word_left()                    // CTRL+O
{
    int len = 0, s = jx;
    char *p = text.line(jy, &len);
    if (jx == 0) {
        backspace();
        return;
    }
    if (wordc(p[s - 1]))
        while (s > 0 && wordc(p[s - 1]))
            s--;
    else if (p[s - 1] == ' ' || p[s - 1] == 9)
        while (s > 0 && (p[s - 1] == ' ' || p[s - 1] == 9))
            s--;
    else
        s--;
    while (s > 0 && cont(p[s]))
        s--;
    int c = colof(p, len, s);
    if (e_del(jy, s, jx - s) == 0) {
        jx = s;
        touch_line(c);
    }
}

void del_eol()                          // CTRL+J
{
    int len = 0;
    char *p = text.line(jy, &len);
    if (jx >= len) {
        del_char();
        return;
    }
    int c = colof(p, len, jx);
    if (e_del(jy, jx, len - jx) == 0)
        touch_line(c);
}

// from line l1, byte c1, up to line l2, byte c2: gone (the pieces line by line, so that no line
// grows past what a line holds while it is done)
int del_range(unsigned l1, int c1, unsigned l2, int c2)
{
    if (l1 == l2)
        return c2 > c1 ? e_del(l1, c1, c2 - c1) : 0;
    int len = linelen(l1);
    if (len > c1 && e_del(l1, c1, len - c1) < 0)
        return -1;
    while (l2 > l1 + 1) {               // the lines between them: emptied, and joined to the first
        len = linelen(l1 + 1);
        if (len && e_del(l1 + 1, 0, len) < 0)
            return -1;
        if (e_join(l1) < 0)
            return -1;
        l2--;
    }
    if (c2 && e_del(l2, 0, c2) < 0)
        return -1;
    if (c1 + linelen(l2) <= LINEMAX)
        return e_join(l1);
    return 0;
}

// ---- files ----
int load(const char *path)              // the file is the text: 0, or -1 (and it says why)
{
    char t[48];
    if (text.load(path) < 0) {
        pf_error(text.err, t);
        text.err = 0;
        say2("Could not read the file: ", t);
        text.load("");                  // (an empty text)
        return -1;
    }
    jy = jtop = 0;
    jx = jleft = jwant = 0;
    jmod = 0;
    bset = kset = 0;
    ulen = uend = 0;
    ubn = 0;
    if (text.broke)
        say("Lines of more than 255 characters were broken");
    return 0;
}

int save_as(const char *path)
{
    char t[48];
    if (text.save(path) < 0) {
        pf_error(text.err, t);
        text.err = 0;
        say2("Could not save the file: ", t);
        return -1;
    }
    jmod = 0;
    dstat = 2;
    return 0;
}

int save(int ask_name)                  // CTRL+K D: the name is asked for (the one it has stands there)
{
    char n[PATHLEN];
    strcpy(n, jname);
    if (ask_name || !n[0]) {
        if (!prompt("Name of file to save (^C to abort): ", n, PATHLEN) || !n[0])
            return 0;
    }
    if (save_as(n) < 0)
        return 0;
    strcpy(jname, n);
    say2("File saved: ", n);
    return 1;
}

int lose()                              // may the changes go? 1 yes
{
    if (!jmod)
        return 1;
    return ask_key("Lose changes to this file (y,n,^C)? ") == 'y';
}

// the bytes of a file into the text at the cursor, which stays where it is; the block is what
// came in when `mark` says so. Lines that would pass 255 characters are broken.
int insert_file(const char *path, int mark)
{
    char b[128];
    int fd = open(path, O_RDONLY, 0), n, ok = 1;
    unsigned l = jy;
    int c = jx;
    if (fd < 0) {
        say2("Could not read the file: ", path);
        return 0;
    }
    while (ok && (n = read(fd, b, sizeof b)) > 0) {
        int i = 0;
        while (i < n && ok) {
            int e = i;
            while (e < n && b[e] != '\n')
                e++;
            if (e > i) {
                int k = e - i;
                if (b[e - 1] == '\r')
                    k--;
                if (linelen(l) + k > 250) {
                    if (e_split(l, c) < 0)
                        ok = 0;
                    else {
                        l++;
                        c = 0;
                    }
                }
                if (ok && k && e_ins(l, c, b + i, k) < 0)
                    ok = 0;
                c += k;
            }
            if (ok && e < n) {          // a line's end
                if (e_split(l, c) < 0)
                    ok = 0;
                l++;
                c = 0;
            }
            i = e + 1;
        }
    }
    close(fd);
    if (mark) {
        bl = jy;
        bc = jx;
        kl = l;
        kc = c;
        bset = kset = 1;
    }
    touch(jy, jtop + TH);
    return ok;
}

int write_range(const char *path, unsigned l1, int c1, unsigned l2, int c2)     // that part of the text into a file
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644), ok = 1;
    if (fd < 0)
        return 0;
    for (unsigned l = l1; l <= l2 && ok; l++) {
        int len = 0, a = l == l1 ? c1 : 0;
        char *p = text.line(l, &len);
        int e = l == l2 ? c2 : len;
        if (e > a && write(fd, p + a, e - a) != e - a)
            ok = 0;
        if (l < l2 && write(fd, "\n", 1) != 1)
            ok = 0;
    }
    close(fd);
    return ok;
}

// ---- blocks ----
int need_block()
{
    if (block_ok())
        return 1;
    say("No block (^K B at its start, ^K K at its end)");
    return 0;
}

void block_copy(int move)               // CTRL+K C, CTRL+K M: the block to the cursor (and gone where it was)
{
    char *f = tmpname('k');
    if (!need_block())
        return;
    if (move && in_block(jy, jx)) {
        say("The cursor is in the block");
        return;
    }
    if (!write_range(f, bl, bc, kl, kc)) {
        say("No room in /tmp for the block");
        return;
    }
    if (move) {
        unsigned l1 = bl, l2 = kl;
        int c1 = bc, c2 = kc;
        if (jy == l2 && jx >= c2) {     // the cursor is behind it: it moves with the text there
            jx = jx - c2 + c1;
            jy = l1;
        } else if (jy > l2)
            jy -= l2 - l1;
        if (del_range(l1, c1, l2, c2) < 0) {
            unlink(f);
            return;
        }
    }
    insert_file(f, 1);
    unlink(f);
    touch_all();
}

void block_delete()                     // CTRL+K Y
{
    if (!need_block())
        return;
    unsigned l = bl;
    int c = bc;
    if (del_range(bl, bc, kl, kc) == 0) {
        jy = l;
        jx = c;
    }
    bset = kset = 0;
    touch_all();
}

void block_write()                      // CTRL+K W
{
    char n[PATHLEN];
    n[0] = 0;
    if (!need_block() || !prompt("Name of file to write (^C to abort): ", n, PATHLEN) || !n[0])
        return;
    if (write_range(n, bl, bc, kl, kc))
        say2("Block written to ", n);
    else
        say2("Could not write ", n);
}

void block_indent(int d)                // CTRL+K . and CTRL+K ,: its lines a column in or out
{
    if (!need_block())
        return;
    unsigned last = kc ? kl : kl - 1;
    int whole = bc == 0;                // (a block that starts with its line keeps the line's start)
    for (unsigned l = bl; l <= last; l++) {
        int len = 0;
        char *p = text.line(l, &len);
        if (d > 0 && len)
            e_ins(l, 0, " ", 1);
        else if (d < 0 && len && (p[0] == ' ' || p[0] == 9))
            e_del(l, 0, 1);
    }
    if (whole)
        bc = 0;
    touch_all();
}

// ---- find ----
int match(const char *p, int len, int i)        // is the text looked for at byte i of this line?
{
    int m = strlen(fpat);
    if (i + m > len)
        return 0;
    for (int k = 0; k < m; k++)
        if (fign ? low(p[i + k]) != low(fpat[k]) : p[i + k] != fpat[k])
            return 0;
    return 1;
}

int find_next(unsigned *fl, int *fc)    // from the cursor on (or back): where it is, 1; 0 when it is not there
{
    unsigned l = jy;
    int len = 0, i, m = strlen(fpat);
    char *p;
    if (!m)
        return 0;
    if (!fback) {
        i = jx;
        for (;;) {
            p = text.line(l, &len);
            for (; i + m <= len; i++)
                if (match(p, len, i) && (!fblk || (in_block(l, i) && in_block(l, i + m - 1)))) {
                    *fl = l;
                    *fc = i;
                    return 1;
                }
            if (++l >= text.lines || (fblk && l > kl))
                return 0;
            i = 0;
        }
    }
    i = jx - 1;                         // (back: one that starts before the cursor)
    for (;;) {
        p = text.line(l, &len);
        if (i > len - m)
            i = len - m;
        for (; i >= 0; i--)
            if (match(p, len, i) && (!fblk || (in_block(l, i) && in_block(l, i + m - 1)))) {
                *fl = l;
                *fc = i;
                return 1;
            }
        if (l == 0 || (fblk && l <= bl))
            return 0;
        l--;
        i = LINEMAX;
    }
}

void find_go()                          // the search, from the cursor: found, replaced, or not there
{
    unsigned l;
    int c, m = strlen(fpat), r = strlen(frep), all = 0, count = 0, k;
    if (fblk && !need_block())
        return;
    for (;;) {
        if (!find_next(&l, &c)) {
            if (!count)
                say("Not found");
            break;
        }
        jy = l;
        jx = fback ? c : c + m;
        if (!frepl)
            return;
        if (!all) {
            fix();
            touch_all();
            paint();
            k = ask_key("Replace (Y)es (N)o (R)est (^C to abort)? ");
            if (k == 3)
                break;
            if (k == 'r')
                all = 1;
            else if (k != 'y')
                continue;
        }
        if (e_del(l, c, m) < 0 || (r && e_ins(l, c, frep, r) < 0))
            break;
        count++;
        jx = fback ? c : c + r;
        touch(l, l);
    }
    if (count) {
        char t[40], *p = unum(count, t);
        strcpy(p, count == 1 ? " replacement" : " replacements");
        say(t);
        touch_all();
    }
}

void find_ask()                         // CTRL+K F
{
    char o[16];
    char pat[40];
    strcpy(pat, fpat);
    if (!prompt("Find (^C to abort): ", pat, sizeof pat) || !pat[0])
        return;
    o[0] = 0;
    if (!prompt("(I)gnore (R)eplace (B)ackwards Bloc(K) (^C to abort): ", o, sizeof o))
        return;
    strcpy(fpat, pat);
    fign = frepl = fback = fblk = 0;
    for (int i = 0; o[i]; i++) {
        int c = low(o[i]);
        if (c == 'i')
            fign = 1;
        else if (c == 'r')
            frepl = 1;
        else if (c == 'b')
            fback = 1;
        else if (c == 'k')
            fblk = 1;
    }
    if (frepl && !prompt("Replace with (^C to abort): ", frep, sizeof frep))
        return;
    fhave = 1;
    if (fblk && block_ok() && !fback) { // (in the block: from its start)
        jy = bl;
        jx = bc;
    }
    find_go();
}

// ---- paragraphs ----
int blank_line(unsigned l)
{
    int len = 0;
    char *p = text.line(l, &len);
    for (int i = 0; i < len; i++)
        if (p[i] != ' ' && p[i] != 9)
            return 0;
    return 1;
}

void reformat()                         // CTRL+K J: the paragraph the cursor is in, filled up to the margin
{
    unsigned l = jy;
    if (blank_line(l))
        return;
    while (l > 0 && !blank_line(l - 1))
        l--;
    for (;;) {
        int len = 0, b = -1, ind = 0, i;
        char *p = text.line(l, &len);
        while (ind < len && (p[ind] == ' ' || p[ind] == 9))
            ind++;
        if (colof(p, len, len) > margin) {      // too long: cut at the last blank before the margin
            for (i = ind; i < len; i++)
                if (p[i] == ' ' && colof(p, len, i) <= margin)
                    b = i;
            if (b < 0)                          // (no blank before it: at the first one after)
                for (i = ind; i < len && b < 0; i++)
                    if (p[i] == ' ')
                        b = i;
            if (b >= 0) {
                int e = b;
                while (e < len && p[e] == ' ')
                    e++;
                if (e_del(l, b, e - b) < 0 || e_split(l, b) < 0)
                    break;
                l++;
                continue;
            }
        }
        if (l + 1 >= text.lines || blank_line(l + 1))
            break;
        int len2 = 0, s = 0;                    // room in it: the next line comes up, a blank between them
        char *q = text.line(l + 1, &len2);
        while (s < len2 && (q[s] == ' ' || q[s] == 9))
            s++;
        if (len + 1 + len2 - s > LINEMAX) {
            l++;
            continue;
        }
        if (s && e_del(l + 1, 0, s) < 0)
            break;
        p = text.line(l, &len);
        while (len > 0 && p[len - 1] == ' ')
            len--;
        if (len < linelen(l) && e_del(l, len, linelen(l) - len) < 0)
            break;
        if (e_ins(l, len, " ", 1) < 0 || e_join(l) < 0)
            break;
    }
    jy = l;
    jx = linelen(l);
    touch_all();
}

void center()                           // CTRL+K A: the cursor's line in the middle of the margin
{
    int len = 0, a = 0, e, w, ind;
    char *p = text.line(jy, &len);
    char sp[80];
    while (a < len && (p[a] == ' ' || p[a] == 9))
        a++;
    e = len;
    while (e > a && (p[e - 1] == ' ' || p[e - 1] == 9))
        e--;
    w = colof(p + a, e - a, e - a);
    if (!w)
        return;
    ind = w < margin ? (margin - w) / 2 : 0;
    if (ind > 79)
        ind = 79;
    memset(sp, ' ', ind);
    if ((len > e && e_del(jy, e, len - e) < 0) || (a && e_del(jy, 0, a) < 0) || (ind && e_ins(jy, 0, sp, ind) < 0))
        return;
    jx = linelen(jy);
    touch(jy, jy);
}

// ---- the rest ----
void options()                          // CTRL+T
{
    char q[100], *p;
    strcpy(q, "(T) overtype ");
    strcat(q, ovr ? "ON" : "off");
    strcat(q, "  (W) wrap ");
    strcat(q, wrap ? "ON" : "off");
    strcat(q, "  (A) autoindent ");
    strcat(q, autoi ? "ON" : "off");
    strcat(q, "  (R) margin ");
    p = unum(margin, q + strlen(q));
    strcpy(p, ": ");
    if (cols < 78)
        strcpy(q, "Options: T overtype W wrap A indent R margin: ");
    int k = ask_key(q);
    if (k == 't')
        ovr = !ovr;
    else if (k == 'w')
        wrap = !wrap;
    else if (k == 'a')
        autoi = !autoi;
    else if (k == 'r') {
        char n[8];
        unum(margin, n);
        if (prompt("Right margin (^C to abort): ", n, sizeof n) && atoi(n) >= 8 && atoi(n) <= 250)
            margin = atoi(n);
    }
    dstat = 2;
}

void info()                             // CTRL+K SPACE
{
    char t[80], *p;
    strcpy(t, "** Line ");
    p = unum(jy + 1, t + 8);
    strcpy(p, " of ");
    p = unum(text.lines, p + 4);
    strcpy(p, "  Col ");
    int len = 0;
    char *l = text.line(jy, &len);
    p = unum(colof(l, len, jx) + 1, p + 6);
    strcpy(p, "  ");
    p = unum(text.bytes, p + 2);
    strcpy(p, " bytes **");
    say(t);
}

void edit_other()                       // CTRL+K E
{
    char n[PATHLEN];
    n[0] = 0;
    if (!lose() || !prompt("Name of file to edit (^C to abort): ", n, PATHLEN) || !n[0])
        return;
    load(n);
    strcpy(jname, n);
    full();
}

void goto_line()                        // CTRL+K L
{
    char n[8];
    n[0] = 0;
    if (!prompt("Go to line (^C to abort): ", n, sizeof n) || !n[0])
        return;
    unsigned l = atoi(n);
    jy = l ? l - 1 : 0;
    jx = 0;
}

void ctrl_k()                           // CTRL+K and the key after it
{
    char n[PATHLEN];
    int k = key();
    if (k < 0)
        return;
    if (k < 32)
        k += 64;
    else if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == 'H') {
        helpon = !helpon;
        full();
    } else if (k == 'B') {
        bl = jy;
        bc = jx;
        bset = 1;
        touch_all();
    } else if (k == 'K') {
        kl = jy;
        kc = jx;
        kset = 1;
        touch_all();
    } else if (k == 'C')
        block_copy(0);
    else if (k == 'M')
        block_copy(1);
    else if (k == 'Y')
        block_delete();
    else if (k == 'W')
        block_write();
    else if (k == '.' || k == '>')
        block_indent(1);
    else if (k == ',' || k == '<')
        block_indent(-1);
    else if (k == 'D' || k == 'S')
        save(1);
    else if (k == 'X') {
        if ((!jmod && jname[0]) || save(0))
            quit = 1;
    } else if (k == 'Q') {
        if (lose())
            quit = 1;
    } else if (k == 'E')
        edit_other();
    else if (k == 'R') {
        n[0] = 0;
        if (prompt("Name of file to insert (^C to abort): ", n, PATHLEN) && n[0])
            insert_file(n, 0);
    } else if (k == 'F')
        find_ask();
    else if (k == 'L')
        goto_line();
    else if (k == 'U') {
        jy = 0;
        jx = 0;
    } else if (k == 'V') {
        jy = text.lines - 1;
        jx = linelen(jy);
    } else if (k == 'J')
        reformat();
    else if (k == 'A')
        center();
    else if (k == ' ')
        info();
    else if (k == '-' || k == '_')      // (for a keyboard that has no CTRL+_)
        undo();
    else if (k == '=' || k == '+' || k == '^')
        redo();
}

char typing;                            // the last command typed a character: the next one is undone with it

void command(int k)
{
    int was = typing;
    typing = 0;
    if (!(k >= 32 && k < 256 && k != 127 && was))
        ugrp++;                         // (characters typed one after the other are one command for undo)
    if (k == K_LEFT || k == 2) {
        go_left();
        keep_col();
    } else if (k == K_RIGHT || k == 6) {
        go_right();
        keep_col();
    } else if (k == K_UP || k == 16) {
        if (jy > 0) {
            jy--;
            to_col();
        }
    } else if (k == K_DOWN || k == 14) {
        if (jy + 1 < text.lines) {
            jy++;
            to_col();
        }
    } else if (k == K_HOME || k == 1) {
        jx = 0;
        keep_col();
    } else if (k == K_END || k == 5) {
        jx = linelen(jy);
        keep_col();
    } else if (k == K_PGUP || k == 21)
        screen_move(-1);
    else if (k == K_PGDN || k == 22)
        screen_move(1);
    else if (k == 26) {
        word_left();
        keep_col();
    } else if (k == 24) {
        word_right();
        keep_col();
    } else if (k == 7) {
        bracket();
        keep_col();
    } else if (k == 11) {
        ctrl_k();
        keep_col();
    } else if (k == 13) {
        enter();
        keep_col();
    } else if (k == 127 || k == 8) {
        backspace();
        keep_col();
    } else if (k == K_DEL || k == 4) {
        del_char();
    } else if (k == 25) {
        del_line();
        keep_col();
    } else if (k == 23)
        del_word_right();
    else if (k == 15) {
        del_word_left();
        keep_col();
    } else if (k == 10)
        del_eol();
    else if (k == 31) {
        undo();
        keep_col();
    } else if (k == 30) {
        redo();
        keep_col();
    } else if (k == 12) {
        if (fhave)
            find_go();
        else
            find_ask();
        keep_col();
    } else if (k == 20)
        options();
    else if (k == 18)
        full();
    else if (k == 3) {
        if (lose())
            quit = 1;
    } else if (k == 9 || (k >= 32 && k < 256)) {
        type(k);
        typing = 1;
        keep_col();
    }
}

const char *src_ext[10] = {".c", ".cpp", ".h", ".cs", ".sb", ".asm", ".sh", ".py", ".inc", ".bas"};

int source_name(const char *n)          // a program's source: no word wrap, autoindent
{
    const char **ext = src_ext;
    int len = strlen(n);
    for (int i = 0; i < 10; i++) {
        int e = strlen(ext[i]);
        if (len > e && !strcmp(n + len - e, ext[i]))
            return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int a = 1;
    unsigned first = 0;
    pf_size(&cols, &rows);
    if (cols < 30 || rows < 6) {
        puts("joe: the terminal is too small");
        return 1;
    }
    if (a < argc && argv[a][0] == '+')
        first = atoi(argv[a++] + 1);
    if (a < argc && argv[a][0] == '-') {
        puts("usage: joe [+line] [file]\n       Joe's Own Editor, as LinCPC has it: CTRL+K H in it shows its keys");
        return !strcmp(argv[a], "-h") || !strcmp(argv[a], "--help") ? 0 : 2;
    }
    text.init();
    ufd = open(tmpname('u'), O_RDWR | O_CREAT | O_TRUNC, 0600);
    pf_tty(1);
    layout();
    wrap = 1;
    if (a < argc && strlen(argv[a]) < PATHLEN) {
        strcpy(jname, argv[a]);
        if (load(jname) == 0 && pf_filesize(jname) < 0)
            say("New file");
        if (source_name(jname)) {
            wrap = 0;
            autoi = 1;
        }
    } else
        text.load("");
    if (first) {
        jy = first - 1;
        if (jy >= text.lines)
            jy = text.lines - 1;
    }
    full();
    while (!quit) {
        fix();
        paint();
        int k = key();
        if (k < 0)
            break;
        if (msgon) {                    // (the message goes with the next key: its row is the text's again)
            msgon = 0;
            touch(jtop + TH - 1, jtop + TH - 1);
        }
        command(k);
    }
    text.done();
    if (ufd >= 0)
        close(ufd);
    unlink(tmpname('u'));
    at(rows - 1, 0);
    eol();
    cursor(1);
    oflush();
    pf_tty(0);
    return 0;
}
