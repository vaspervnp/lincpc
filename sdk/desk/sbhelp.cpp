// sbhelp.cpp - the help of SuperBASIC on the desktop: a book of pages, with links, an index
// and a search (plan item 165)
//
//      sbhelp [word]           the book at that word's page (or at what a search for it finds)
//
//      on the PC:   tools/lcc.py sdk/desk/sbhelp.cpp -o SBHELP --pages 35
//
// The book is a file, /usr/share/sb/help.hlp, which tools/mksbhelp.py makes of sdk/sb/help.src:
// its pages are lines already folded to the window's width, with a byte in front of a heading
// (3), of the way a word is written (4) and of a program's line (5), and links as 1, two
// characters that name the page, the text, 2. So this program only draws: one page is in
// memory at a time, read from the file by the place its table gives. The tables at the file's
// head are as they lie in memory (where each page starts, where its line that says what it is
// about is, the names and their pages): six reads, and the book is open.
//
// What it costs (plan item 166, make profile-desk SCEN=sbhelp): a row of 56 cells with styles
// is some 100 ms of the desktop's time, so a row goes to it only when its text or its styles
// are not what the grid shows already (g_shown, g_sst); the keys of one turn are taken together, the list drawn
// once; and the loops over a page's bytes are the library's (memchr, memcount, memcspn).
//
// A link is blue and underlined; a click follows it. With the keys: the cursor keys go from
// link to link (the marked one is pale on blue) and scroll, RETURN or right follows the marked
// one, left goes back, SPACE turns the page, ESC closes the window. What is typed is looked
// for: at each letter the names of pages that have it are listed, and the last line of that
// list looks through the text of every page (memfindi of the library, in assembler).
// DEL takes a letter away, ESC all of them.
//
// A program's lines have a button, Copy, at the right of the line above them (plan item 191): a
// click on it puts those lines in the desktop's clipboard (clip.h), from where the editor pastes
// them (CTRL+V), and the button says Copied. CTRL+C copies the first such lines in sight.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>
#define U_BUF 256
#include "util.h"
#include "clip.h"

enum { COLS = 56, ROWS = 20, TW = 54, NPAGE = 140, NNAME = 200, POOL = 1700, PG = 1920, NLINE = 128,
       NHIST = 12, QLEN = 16, SRCH = 250, FULL = 251 };
// The window's size is the user's (plan item 172): 16 rows as the book comes (R0), as many as fit
// the window after that (g_rows, up to ROWS); the book's lines are 54 columns, so the grid is 56
// at most and narrower in a narrower window (g_cols), where a page is folded again for the
// columns there are (refold, plan item 174: a desktop of 40 columns, half a screen).
enum { R0 = 16 };
int g_cols = COLS, g_rows = R0;
const char *BOOK = "/usr/share/sb/help.hlp";
int g_fd = -1;
unsigned g_off[NPAGE + 1];              // where each page starts in the file; after the last, its end
unsigned g_so[NPAGE];                   // where in a page the line that says what it is about starts
unsigned char g_sl[NPAGE];              // and how long it is
int g_np, g_nn;
char g_pool[POOL];                      // the names, a 0 after each
unsigned g_name[NNAME];                 // where each is in the pool
unsigned char g_npage[NNAME];           // and its page
char g_pg[PG + 4];                      // the page shown: its lines, a 0 after each
unsigned g_ls[NLINE];                   // where each line starts in it
unsigned char g_lf[NLINE];              // how many links stand before it
int g_nl, g_nlinks;
int g_cur, g_top, g_sel = -1;           // the page, its first line shown, the link marked (-1: none)
int g_hist[NHIST][3], g_nh;             // the pages before: page, first line, link
char g_q[QLEN + 2], g_qs[QLEN + 2];     // what is typed; what the list in the history was made for
int g_ql;
unsigned char g_hit[32];                // the pages whose text has g_qs, a bit each
int g_scanned;                          // 1: g_hit is of g_qs
int g_win, g_grid, g_bar, g_find, g_back, g_home, g_index;
int g_ipage;                            // the index's page
char g_shown[ROWS][COLS + 1];           // what the grid shows: each row's text
char g_sst[ROWS][COLS];                 // and its styles
int g_pend;                             // 1: what is typed has changed, its list is to be shown
int g_copied = -1;                      // the line whose Copy button says Copied, -1 none

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int rd_all(char *to, int n)             // n bytes of the book's head: 0, or -1
{
    return read(g_fd, to, n) == n ? 0 : -1;
}

// the tables at the book's head, as tools/mksbhelp.py wrote them: "SBH2", pages, names, the
// index's page, a byte free, the length of the names (2); then where the pages start (pages + 1
// words), where each page's line about it is (a word) and its length (a byte), where the names
// are in their pool (a word) and their pages (a byte), the pool
int book_open()
{
    unsigned char h[10];
    g_fd = open(BOOK, O_RDONLY, 0);
    if (g_fd < 0)
        return -1;
    if (rd_all((char *)h, 10) < 0 || memcmp((char *)h, "SBH2", 4))
        return -1;
    g_np = h[4];
    g_nn = h[5];
    g_ipage = h[6];
    int plen = h[8] | h[9] << 8;
    if (g_np > NPAGE || g_nn > NNAME || plen > POOL)
        return -1;
    if (rd_all((char *)g_off, (g_np + 1) * 2) < 0 || rd_all((char *)g_so, g_np * 2) < 0
        || rd_all((char *)g_sl, g_np) < 0 || rd_all((char *)g_name, g_nn * 2) < 0
        || rd_all((char *)g_npage, g_nn) < 0 || rd_all(g_pool, plen) < 0)
        return -1;
    return 0;
}

// ---------------------------------------------------------------- a page in memory
// A page folded again for a window narrower than the book (plan item 174). tools/mksbhelp.py marks
// what can be folded another way: a 6 in front of a line that goes on from the one before it (a
// paragraph, the text beside a name: its spaces in front are dropped), a 7 or an 8 in front of a
// row of names in columns of 13 or 27. A heading, the way a word is written and a program's line
// stay as they are. In place, and the page gets no longer: a line more is a space less, and the
// names of a row are 4 or 2 (or 1), so that a row of the book ends where a row here does.
int refold(int len)
{
    int w = g_cols - 2;
    char *r = g_pg, *e = g_pg + len, *o = g_pg, row[100];
    while (r < e) {
        char *nl = memchr(r, '\n', e - r);
        int n = nl ? nl - r : e - r;
        if (*r == 7 || *r == 8) {       // rows of names: each name is a link, 1 p p text 2
            int cw = *r == 7 ? 13 : 27, per = w / cw, k = 0, vis = 0;
            if (per == 3) per = 2;
            if (per < 1) per = 1;
            while (r < e && (*r == 7 || *r == 8)) {
                nl = memchr(r, '\n', e - r);
                n = nl ? nl - r : e - r;
                int m = n - 1 > 99 ? 99 : n - 1;
                memcpy(row, r + 1, m);  // (the row aside: what is written must not pass what is read)
                row[m] = 0;
                r += n + 1;
                for (char *p = row; (p = strchr(p, 1)) != 0;) {
                    char *q = strchr(p, 2);
                    if (!q)
                        break;
                    if (k && k % per == 0)
                        *o++ = '\n';
                    else if (k) {
                        int pad = cw - vis > 1 ? cw - vis : 1;
                        memset(o, ' ', pad);
                        o += pad;
                    }
                    vis = q - p - 3;
                    memcpy(o, p, q + 1 - p);
                    o += q + 1 - p;
                    p = q + 1;
                    k++;
                }
            }
            *o++ = '\n';
            continue;
        }
        char *s = o;                    // a line, and the lines that go on from it: one line of them
        int hard = *r == 3 || *r == 4 || *r == 5;
        if (*r == 6) {                  // (one that goes on from nothing)
            r++;
            n--;
        }
        memmove(o, r, n);
        o += n;
        r += n + 1;
        while (r < e && *r == 6) {
            nl = memchr(r, '\n', e - r);
            n = nl ? nl - r : e - r;
            char *x = r + 1;
            int m = n - 1;
            while (m && *x == ' ') {
                x++;
                m--;
            }
            *o++ = ' ';
            memmove(o, x, m);
            o += m;
            r += n + 1;
        }
        if (!hard) {                    // folded at w columns, where a space is; a link is one word
            int col = 0, in = 0;
            char *sp = 0;
            for (char *p = s; p < o; p++) {
                if (*p == 1) {
                    in = 1;
                    p += 2;
                    continue;
                }
                if (*p == 2) {
                    in = 0;
                    continue;
                }
                if (*p == ' ' && !in && col)
                    sp = p;
                if (++col > w && sp) {  // (from that space again: it was outside a link)
                    *sp = '\n';
                    col = 0;
                    in = 0;
                    p = sp;
                    sp = 0;
                }
            }
        }
        *o++ = '\n';
    }
    return o - g_pg;
}

void lines(int len)                     // g_pg holds len bytes of lines: where each starts
{
    if (g_cols < COLS)
        len = refold(len);
    char *p = g_pg, *e = g_pg + len;
    int links = 0;
    g_nl = 0;
    while (p < e && g_nl < NLINE) {
        char *nl = memchr(p, '\n', e - p);
        int n = nl ? nl - p : e - p;
        g_ls[g_nl] = p - g_pg;
        g_lf[g_nl++] = links;
        links += memcount(p, n, 1);
        p[n] = 0;
        p += n + 1;
    }
    g_nlinks = links;
}

void load_page(int n)                   // (its length is in the table: one read)
{
    int len = g_off[n + 1] - g_off[n];
    lseek(g_fd, g_off[n]);
    len = read(g_fd, g_pg, len > PG ? PG : len);
    lines(len > 0 ? len : 0);
}

// what page n is about: that line of it (the table says where it is), max characters of it
// (to: 56 bytes)
void about(int n, char *to, int max)
{
    lseek(g_fd, g_off[n] + g_so[n]);
    int k = read(g_fd, to, g_sl[n] < 55 ? g_sl[n] : 55);
    to[k > 0 ? k : 0] = 0;
    if (k > max) {                      // longer than the room: its last whole word, and ...
        for (k = max - 3; k > 0 && to[k] != ' '; k--)
            ;
        strcpy(to + k, "...");
    }
}

// ---------------------------------------------------------------- the search
int has(const char *name, const char *q)        // q, in small letters, is in the name
{                                       // (the library's: the loop of C here was 150 ms a letter typed)
    return memfindi(name, strlen(name), q) >= 0;
}

// g_hit: the pages whose text has g_qs. The book is read through g_pg, the page's own room (the
// list that follows is written there): 30 reads of 1900 bytes, where 220 of 256 took 3 seconds
// more
void scan()
{
    unsigned at = g_off[0];             // where g_pg[0] is in the file
    int keep = 0, n, pg = 0, ql = strlen(g_qs);
    memset(g_hit, 0, 32);
    lseek(g_fd, at);
    while ((n = read(g_fd, g_pg + keep, PG - keep)) > 0) {
        n += keep;
        int from = 0, f;
        while ((f = memfindi(g_pg + from, n - from, g_qs)) >= 0) {
            f += from;
            from = f + 1;
            if ((f > 0 && g_pg[f - 1] == 1) || (f > 1 && g_pg[f - 2] == 1))
                continue;               // (in the two characters that name a link's page)
            unsigned where = at + f;
            while (pg + 1 < g_np && g_off[pg + 1] <= where)
                pg++;
            g_hit[pg >> 3] |= 1 << (pg & 7);
        }
        keep = n < ql - 1 ? n : ql - 1; // (a text over the end of what was read: its start again)
        memmove(g_pg, g_pg + n - keep, keep);
        at += n - keep;
    }
    g_scanned = 1;
}

char *put(char *p, const char *s)
{
    strcpy(p, s);
    return p + strlen(s);
}

// the list of what was found, as a page: full 0 the names that have g_qs, 1 the pages whose
// text has it
void results(int full)
{
    char *p = g_pg, sum[56];
    unsigned char seen[32];
    int i, shown = 0, more = 0, most = full ? 26 : 13;      // (the names: what a window shows at once;
                                                            // each line is a read of the file)
    memset(seen, 0, 32);
    *p++ = 3;
    p = put(p, full ? "In the text of every page: " : "Look for: ");
    p = put(p, g_qs);
    *p++ = '\n';
    *p++ = '\n';
    for (i = 0; i < g_nn; i++) {
        int pg = g_npage[i], bit = 1 << (pg & 7);
        const char *name = g_pool + g_name[i];
        if (full ? !(g_hit[pg >> 3] & bit) || (seen[pg >> 3] & bit) : !has(name, g_qs))
            continue;
        if (shown == most || p - g_pg > PG - 160) {
            more = 1;
            break;
        }
        seen[pg >> 3] |= bit;
        shown++;
        int n = strlen(name), pad = n < 13 ? 15 - n : 2;
        *p++ = 1;
        *p++ = 48 + (pg >> 6);
        *p++ = 48 + (pg & 63);
        p = put(p, name);
        *p++ = 2;
        memset(p, ' ', pad);
        p += pad;
        int room = g_cols - 2 - n - pad;        // (in a narrow window: what fits beside the name)
        if (room > 44)
            room = 44;
        sum[0] = 0;
        if (room >= 12)
            about(pg, sum, room);
        p = put(p, sum);
        *p++ = '\n';
    }
    if (!shown)
        p = put(p, full ? "No page has it.\n" : "No word and no page has that in its name.\n");
    if (more)
        p = put(p, full ? "... and more\n" : "... and more: type another letter\n");
    if (!full) {
        *p++ = '\n';
        *p++ = 1;
        *p++ = 48 + (FULL >> 6);
        *p++ = 48 + (FULL & 63);
        p = put(p, "Look in the text of every page");
        *p++ = 2;
        *p++ = '\n';
    }
    lines(p - g_pg);
}

// ---------------------------------------------------------------- the window
int g_fx = 34;                          // the column of that label: 27 in a narrow window

void find_label(const char *note)       // what is typed, a _ where the next letter goes; or a note
{                                       // (in a narrow window: the end of it that fits)
    char t[34];
    const char *q = note ? note : g_q;
    int room = g_cols + 4 - g_fx - 6 - !note, n = strlen(q);
    strcpy(t, "Find: ");
    strcat(t, n > room && room > 0 ? q + n - room : q);
    if (!note)
        strcat(t, "_");
    ctl_text(g_win, g_find, t);
}

void place_top()                        // the buttons and that label, for the window's width
{
    int narrow = g_cols < 50;
    g_fx = narrow ? 27 : 34;
    ctl_place(g_win, g_back, 1, 0, narrow ? 6 : 8, 1);
    ctl_place(g_win, g_home, narrow ? 8 : 10, 0, narrow ? 10 : 12, 1);
    ctl_place(g_win, g_index, narrow ? 19 : 23, 0, narrow ? 7 : 9, 1);
    ctl_place(g_win, g_find, g_fx, 2, 1, 1);
    find_label(0);
}

int link_line(int k)                    // the line link k is in
{
    int l = 0;
    while (l + 1 < g_nl && g_lf[l + 1] <= k)
        l++;
    return l;
}

int code(int l)                         // line l is a program's
{
    return l < g_nl && g_pg[g_ls[l]] == 5;
}

void draw()
{
    char row[COLS + 2], st[COLS + 2];
    if (g_top > g_nl - g_rows)
        g_top = g_nl - g_rows;
    if (g_top < 0)
        g_top = 0;
    for (int r = 0; r < g_rows; r++) {
        int l = g_top + r, c = 1, base = 0, in = 0, link, any = 0;
        memset(row, ' ', g_cols);
        row[g_cols] = 0;
        memset(st, 0, g_cols);
        if (l < g_nl) {
            const char *p = g_pg + g_ls[l];
            link = g_lf[l];
            if (*p >= 6 && *p <= 8)     // (how the line may be folded: refold)
                p++;
            if (*p == 3 || *p == 4 || *p == 5) {
                base = *p == 3 ? GA_HEAD : *p == 4 ? GA_CODE : GA_EM;
                p++;
                any = 1;
            }
            if (base == GA_HEAD)        // (a heading: a bar across the page)
                memset(st, GA_HEAD, g_cols);
            else if (base == GA_CODE)
                st[0] = GA_CODE;
            int n = strlen(p);
            while (n > 0 && c < g_cols - 1) {
                if (*p == 1) {
                    in = 1;
                    any = 1;
                    p += 3;
                    n -= 3;
                } else if (*p == 2) {
                    in = 0;
                    link++;
                    p++;
                    n--;
                } else {                // the text up to the next mark, at once
                    int k = memcspn(p, n, "\001\002");
                    if (k > g_cols - 1 - c)
                        k = g_cols - 1 - c;
                    memcpy(row + c, p, k);
                    memset(st + c, in ? (link == g_sel ? GA_HEAD : GA_STRONG + GA_LINE) : base, k);
                    c += k;
                    p += k;
                    n -= k;
                }
            }
            if (base == GA_CODE)
                st[c] = GA_CODE;
            if (code(l + 1) && !code(l)) {      // the line above a program's lines (an empty one,
                memcpy(row + g_cols - 7, l == g_copied ? "Copied" : " Copy ", 6);   // or "For
                memset(st + g_cols - 7, GA_HEAD, 6);    // example:"): their Copy button at its
                any = 1;                                // right end (plan item 191)
            }
        }
        if (!strcmp(row, g_shown[r]) && !memcmp(st, g_sst[r], g_cols))
            continue;                   // (the grid shows it already)
        if (strcmp(row, g_shown[r])) {
            strcpy(g_shown[r], row);
            memcpy(g_sst[r], st, g_cols);
            grid_put(g_win, g_grid, r, 0, row);
            if (any)                    // (grid_put made the row plain)
                grid_style(g_win, g_grid, r, 0, st, g_cols);
        } else {                        // the text stays: its styles alone (a link marked)
            memcpy(g_sst[r], st, g_cols);
            grid_restyle(g_win, g_grid, r, 0, st, g_cols);
        }
    }
    scroll_set(g_win, g_bar, g_top, g_nl, g_rows);
}

void title()                            // the page's heading in the window's title
{
    char t[30];
    const char *h = g_pg + (g_nl ? g_ls[0] : 0);
    strcpy(t, "Help: ");
    if (*h == 3)
        h++;
    int n = strlen(h);
    memcpy(t + 6, h, n > 18 ? 18 : n);
    t[6 + (n > 18 ? 18 : n)] = 0;
    win_title(g_win, t);
}

// The program's lines from line l on go to the clipboard, a line each, and the button above them
// says so.
void copy_from(int l)
{
    int fd = clip_open(1);
    g_copied = fd < 0 ? -1 : l - 1;
    for (; fd >= 0 && code(l); l++) {
        const char *p = g_pg + g_ls[l] + 1;
        write(fd, p, strlen(p));
        write(fd, "\n", 1);
    }
    if (fd >= 0)
        close(fd);
    draw();
}

void show(int n, int top, int sel)      // page n (or a list of what was found), from line top
{
    g_cur = n;
    g_copied = -1;
    if (n == SRCH)
        results(0);
    else if (n == FULL) {
        if (!g_scanned) {
            find_label("looking ...");
            desk_busy(1);
            scan();
            desk_busy(0);
            find_label(0);
        }
        results(1);
    } else
        load_page(n);
    g_top = top;
    g_sel = sel < g_nlinks ? sel : -1;
    title();
    draw();
}

void purge()                            // the lists of what was found leave the pages before: there
{                                       // is one text looked for, so one such list to go back to
    int i, k = 0;
    for (i = 0; i < g_nh; i++)
        if (g_hist[i][0] < SRCH) {
            g_hist[k][0] = g_hist[i][0];
            g_hist[k][1] = g_hist[i][1];
            g_hist[k++][2] = g_hist[i][2];
        }
    g_nh = k;
}

void push()                             // the page shown, for Back
{
    int i;
    if (g_cur >= SRCH)
        purge();
    if (g_nh == NHIST) {
        for (i = 1; i < NHIST; i++) {
            g_hist[i - 1][0] = g_hist[i][0];
            g_hist[i - 1][1] = g_hist[i][1];
            g_hist[i - 1][2] = g_hist[i][2];
        }
        g_nh--;
    }
    g_hist[g_nh][0] = g_cur;
    g_hist[g_nh][1] = g_top;
    g_hist[g_nh++][2] = g_sel;
}

void go(int n)                          // follow a link to page n
{
    if (n != SRCH && n != FULL && n >= g_np)
        return;
    push();
    g_pend = 0;
    g_ql = 0;                           // (what was typed is done with: the next letter starts anew)
    g_q[0] = 0;
    find_label(0);
    show(n, 0, n >= SRCH ? 0 : -1);
}

void back()
{
    g_pend = 0;
    g_ql = 0;
    g_q[0] = 0;
    find_label(0);
    if (!g_nh)
        return;
    g_nh--;
    show(g_hist[g_nh][0], g_hist[g_nh][1], g_hist[g_nh][2]);
}

int target(int line, int col)           // the page of the link at that column of a line, -1 none
{
    const char *p = g_pg + g_ls[line];
    int c = 1, in = -1;
    if (*p >= 3 && *p <= 8)
        p++;
    for (; *p; p++) {
        if (*p == 1) {
            in = ((p[1] - 48) << 6) + (p[2] - 48);
            p += 2;
        } else if (*p == 2)
            in = -1;
        else if (c++ == col)
            return in;
    }
    return -1;
}

int sel_target()                        // the page of the link marked
{
    if (g_sel < 0)
        return -1;
    const char *p = g_pg + g_ls[link_line(g_sel)];
    int k = g_lf[link_line(g_sel)];
    for (; *p; p++)
        if (*p == 1 && k++ == g_sel)
            return ((p[1] - 48) << 6) + (p[2] - 48);
    return -1;
}

void move(int by)                       // the mark to the next link (by 1) or the one before; where
{                                       // there is none that way, the page moves a line
    int k = g_sel + by;
    if (g_sel < 0)                      // (none marked yet: the first in sight, or the last)
        k = by > 0 ? g_lf[g_top] : (g_top + g_rows < g_nl ? g_lf[g_top + g_rows] : g_nlinks) - 1;
    if (k < 0 || k >= g_nlinks) {
        g_top += by;
        draw();
        return;
    }
    int l = link_line(k);
    if (l < g_top - 1 || l > g_top + g_rows) {    // far off: a line that way, the mark stays
        g_top += by;
        draw();
        return;
    }
    g_sel = k;
    if (l < g_top)
        g_top = l;
    if (l >= g_top + g_rows)
        g_top = l - g_rows + 1;
    draw();
}

void typed(int c)                       // a letter more to look for; 0: one less
{
    if (c) {
        if (g_ql >= QLEN)
            return;
        if (g_cur < SRCH && !g_pend) {  // the list takes the page's place: Back brings it again
            purge();
            push();
        }
        g_q[g_ql++] = lower(c);
        g_q[g_ql] = 0;
    } else {
        if (!g_ql) {                    // nothing typed: DEL is Back
            back();
            return;
        }
        g_q[--g_ql] = 0;
        if (!g_ql) {
            g_pend = 0;
            back();
            return;
        }
    }
    g_pend = 1;                         // (the list once, for all the letters of a turn: flush)
}

void flush()                            // the list of what is typed now, if it changed
{
    if (!g_pend)
        return;
    g_pend = 0;
    strcpy(g_qs, g_q);
    g_scanned = 0;
    find_label(0);
    show(SRCH, 0, 0);
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("sbhelp: no desktop runs (startx)\n");
        return 1;
    }
    if (book_open() < 0) {
        printf("sbhelp: the book is not there (%s)\n", BOOK);
        return 1;
    }
    g_win = win_new("Help", 16, 40, COLS + 5, 14 + R0 * 7 + 2);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    g_back = ctl_button(g_win, 1, 0, 8, "Back");
    g_home = ctl_button(g_win, 10, 0, 12, "Contents");
    g_index = ctl_button(g_win, 23, 0, 9, "Index");
    g_find = ctl_label(g_win, 34, 2, "");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, R0);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, R0 * 7);
    find_label(0);
    int first = 0, i;
    for (i = 0; i < ROWS; i++)          // (the grid is empty: rows of spaces need not be sent)
        memset(g_shown[i], ' ', COLS);
    if (argc > 1 && strlen(argv[1]) <= QLEN) {  // a word: its page, or what a search for it finds
        first = -1;
        for (i = 0; i < g_nn && first < 0; i++) {
            const char *a = g_pool + g_name[i], *b = argv[1];
            while (*a && lower(*a) == lower(*b)) {
                a++;
                b++;
            }
            if (!*a && !*b)
                first = g_npage[i];
        }
        if (first < 0) {
            for (i = 0; argv[1][i]; i++)
                g_qs[i] = lower(argv[1][i]);
            g_qs[i] = 0;
            first = SRCH;
        }
    }
    show(first, 0, first == SRCH ? 0 : -1);
    win_show(g_win);
    struct DeskEvent e;
    int quit = 0;
    while (!quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            quit = 1;
        else if (e.kind == EV_SIZE) {   // the user gave the window another size: the rows that fit
            int was = g_cols;
            g_cols = e.ctl - 5;
            g_rows = (e.key - 16) / 7;
            if (g_cols > COLS) g_cols = COLS;
            if (g_cols < 20) g_cols = 20;
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 2) g_rows = 2;
            ctl_place(g_win, g_grid, 1, 14, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, 14, 2, g_rows * 7);
            for (i = 0; i < ROWS; i++) {        // (the grid is empty: rows of spaces are not sent)
                memset(g_shown[i], ' ', g_cols);
                g_shown[i][g_cols] = 0;
            }
            memset(g_sst, 0, sizeof g_sst);
            if (g_cols != was) {        // other columns: the page folded for them, from its top
                place_top();
                show(g_cur, 0, -1);
            } else
                draw();
        } else if (e.kind == EV_CLICK) {
            if (e.ctl == g_back)
                back();
            else if (e.ctl == g_home)
                go(0);
            else if (e.ctl == g_index)
                go(g_ipage);
        } else if (e.kind == EV_SCROLL) {
            g_top += e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? -(g_rows - 1) : g_rows - 1;
            draw();
        } else if (e.kind == EV_GRID) {
            int l = g_top + e.key;
            int t = l < g_nl ? target(l, e.col) : -1;
            if (code(l + 1) && !code(l) && e.col >= g_cols - 7 && e.col < g_cols - 1)
                copy_from(l + 1);       // the Copy button of the lines under it
            else if (t >= 0)
                go(t);
        } else if (e.kind == EV_KEY) {
            for (char *p = e.text; *p && !quit; p++) {
                int c = *p & 255;
                if (c <= 32 && c != 27 && c != 8)       // (RETURN, TAB: on the list of what is typed)
                    flush();
                if (c == 27 && p[1] == '[' && p[2]) {   // a cursor key
                    flush();
                    c = p[2];
                    p += 2;
                    if (c == 'A')
                        move(-1);
                    else if (c == 'B')
                        move(1);
                    else if (c == 'D')
                        back();
                    else if (c == 'C' && sel_target() >= 0)
                        go(sel_target());
                } else if (c == 27) {                   // ESC: what was typed goes; nothing typed: out
                    if (g_ql)
                        back();
                    else
                        quit = 1;
                } else if (c == 13) {
                    if (sel_target() >= 0)
                        go(sel_target());
                } else if (c == 9)
                    move(1);
                else if (c == 3) {      // CTRL+C: the first program's lines in sight, all of them
                    for (i = g_top; i < g_top + g_rows && !code(i); i++)
                        ;
                    while (i > 0 && code(i - 1))
                        i--;
                    if (code(i))
                        copy_from(i);
                }
                else if (c == 127 || c == 8)
                    typed(0);
                else if (c == ' ' && !g_ql) {
                    g_top += g_rows - 1;
                    draw();
                } else if (c > 32 && c < 127)
                    typed(c);
            }
            flush();
        }
    }
    win_close(g_win);
    desk_close();
    return 0;
}
