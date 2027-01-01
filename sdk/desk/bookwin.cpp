// bookwin.cpp - Books: a reader of .epub books, which opens each where it was closed (plan item 247)
//
//      deskbook [file.epub]
//
//      on the PC:   tools/lcc.py sdk/desk/bookwin.cpp -o DESKBOOK --pages 23
//
// epub (epub.cpp) makes text of a part of the book, a file in /tmp of 40000 bytes at most, and this lays it out in pages as
// it comes. Of the pages only where each begins is kept. Three views in one grid: the books that were opened, from ~/.books
// (the last one first: part, piece, place, percent, file, title); the contents; a page.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "filedlg.h"
#include "keys.h"

enum { V_SHELF, V_LIST, V_PAGE };
enum { T_TEXT = 16, T_BREAK, T_HEAD, T_SUB, T_QUOTE, T_ITEM, T_PRE, T_RULE, T_MORE, T_END };    // (epub.cpp)
enum { COLS = 74, ROWS = 23, C0 = 58, R0 = 20, NPAGE = 420, NPART = 256, LINE = 96, TB = 640, BOOKS = 20, LAST = 65535 };
int g_cols = C0, g_rows = R0, g_win, g_grid, g_bar, g_say;
int g_view;
// the book
char g_path[64], g_name[64];            // its file, its title and writer
char g_info[18], g_text[18], g_err[18], g_books[72];    // files: what is in it, the text, what epub says; ~/.books
int g_npart;
char g_toc[NPART], g_cent[NPART + 1];   // the parts that the contents have; how much of a hundred is before each part
int g_ntoc;
int g_part, g_piece;                    // the text is of this part, and its piece
int g_pid, g_what;                      // epub, while it runs: 1 what is in the book, 2 the text
unsigned g_size;                        // so much of the text is there
int g_more;                             // the text's end: 0 not there yet, T_MORE, T_END
// its pages
unsigned g_pg[NPAGE];                   // where they begin
char g_ps[NPAGE];                       // and in what: bit 0: inside a line, 1-2: the letters' style, 3-5: the line's kind,
int g_npg;                              // or that of the line before. So many are known
int g_page;
unsigned g_want;                        // the place that is to show once its page is known, LAST: the last page
int g_wanted;
// the lists
int g_top, g_sel, g_n;
char g_t[2 * COLS + 10], g_st[COLS + 2];
char g_tb[TB];                          // some of the text: from g_tat on, g_tn bytes
unsigned g_tat;
int g_tn, g_quit;

// ---- the grid ------------------------------------------------------------------------------------------
int cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void put_row(int r)                     // g_t as row r in the styles of g_st
{
    char *p = g_t, c;
    int col = cells(g_t), n = strlen(g_t), k;
    while (col++ < g_cols)
        g_t[n++] = ' ';
    g_t[n] = 0;
    for (col = 0; *p; ) {
        for (n = k = 0; p[n] && (n < 54 || (p[n] & 0xC0) == 0x80); n++)
            k += (p[n] & 0xC0) != 0x80;
        c = p[n];
        p[n] = 0;
        grid_put(g_win, g_grid, r, col, p);
        p[n] = c;
        p += n;
        col += k;
    }
    grid_style(g_win, g_grid, r, 0, g_st, g_cols);
    memset(g_st, GA_PLAIN, COLS);
    g_t[0] = 0;
}

void part_of(char *to, const char *s, int most) // s, so many cells of it
{
    int n = strlen(to), k = 0;
    while (*s && (k < most || (*s & 0xC0) == 0x80)) {
        k += (*s & 0xC0) != 0x80;
        to[n++] = *s++;
    }
    to[n] = 0;
}

void say(const char *s) { ctl_text(g_win, g_say, s); }

// ---- the text, in rows and pages ---------------------------------------------------------------------------
char *text_at(unsigned at)              // the text from there on: 200 bytes of it, or up to its end, and a 0
{
    if (at < g_tat || at + 200 > g_tat + g_tn) {
        int fd = open(g_text, O_RDONLY, 0);
        g_tat = at;
        g_tn = 0;
        if (fd >= 0) {
            lseek(fd, at);
            g_tn = read(fd, g_tb, TB - 1);
            close(fd);
        }
        if (g_tn < 0)
            g_tn = 0;
        g_tb[g_tn] = 0;
    }
    return g_tb + (at - g_tat);
}

unsigned g_pos;                         // where the next row begins, and in what (as g_ps)
int g_in, g_style, g_kind;

// the next row into g_t and g_st: 1; 0: the text ends here; -1: it is not there yet. first: the page's first row
int row(int first)
{
    char *p = text_at(g_pos), *q;
    int left = g_tn - (int)(g_pos - g_tat), col = 0, n = 0, k, c, ind, kind, fit;
    int b_col = 0, b_n = 0, style = g_style, b_style = 0;
    char *b_at = 0;
    g_t[0] = 0;
    memset(g_st, GA_PLAIN, COLS);
    if (left < 200 && !memchr(p, '\n', left) && !g_more)
        return -1;
    if (left <= 0)
        return 0;
    kind = g_kind;
    if (!g_in) {
        kind = *p;
        if (kind == T_MORE || kind == T_END || kind < T_TEXT || kind > T_RULE)
            return 0;
        // a blank row before a heading, before a rule and where a list or a quotation begins or ends
        if (!first && g_kind != 8 && g_kind != kind && kind != T_BREAK && (kind != T_TEXT || g_kind != T_BREAK)) {
            g_kind = 8;                 // (it was given)
            return 1;
        }
        p++;
        style = 3;
    }
    ind = kind == T_TEXT ? (g_in ? 0 : 2) : kind == T_QUOTE ? 4 : kind == T_ITEM ? (g_in ? 4 : 2) : 0;
    if (kind == T_RULE) {
        memset(g_t, '-', g_cols);
        g_t[g_cols] = 0;
        g_pos += 2;
        g_kind = kind;
        g_in = 0;
        return 1;
    }
    while (col < ind) {
        g_t[n++] = ' ';
        col++;
    }
    fit = g_cols - (kind == T_QUOTE ? 4 : 0);
    for (q = p;; q++) {
        c = *q & 255;
        if (c == '\n' || !c)
            break;
        if (c < 4) {                    // (other letters from here on)
            style = c;
            continue;
        }
        if ((c & 0xC0) == 0x80) {
            g_t[n++] = c;
            continue;
        }
        if (col == fit) {               // full: back to the last blank
            if (c != ' ' && b_at && kind != T_PRE) {
                n = b_n;
                col = b_col;
                q = b_at;
                style = b_style;
            }
            break;
        }
        if (c == ' ') {
            b_at = q + 1;
            b_n = n;
            b_col = col;
            b_style = style;
        }
        g_st[col++] = kind == T_HEAD ? GA_HEAD : kind == T_SUB ? GA_STRONG : kind == T_PRE ? GA_CODE : style == 1 ? GA_STRONG : style == 2 ? GA_EM : GA_PLAIN;
        g_t[n++] = c;
    }
    g_t[n] = 0;
    for (k = col; k < COLS; k++)
        g_st[k] = GA_PLAIN;
    if (*q == ' ' && kind != T_PRE)     // (the blank where it was full)
        q++;
    g_in = *q != '\n' && *q;
    if (!g_in && *q)
        q++;
    g_pos = g_tat + (int)(q - g_tb);
    g_style = style;
    g_kind = kind;
    return 1;
}

void from(int k)                        // rows from page k on
{
    int s = g_ps[k];
    g_pos = g_pg[k];
    g_in = s & 1;
    g_style = s >> 1 & 3;
    g_kind = (s >> 3 & 7) + (g_in || (s & 64) ? 16 : 0);
    if (!g_in && !(s & 64))
        g_kind = 8;
}

int lay(int k, int shows)               // page k, whose beginning is known: the next one's too then. 1; 0: not all of it is there yet
{
    int r, got = 1;
    char keep = 0;
    from(k);
    for (r = 0; r < g_rows; r++) {
        if (got > 0)
            got = row(r == 0);
        if (got < 0)
            return 0;
        if (got == 0) {
            g_t[0] = 0;
            keep = 1;
        }
        if (shows)
            put_row(r);
    }
    if (!keep && g_pos < g_size) {
        char *p = text_at(g_pos);
        if (!*p && !g_more)
            return 1;
        if (!g_in && (*p == T_END || *p == T_MORE))
            return 1;
        if (k + 1 == g_npg && g_npg < NPAGE) {
            g_pg[k + 1] = g_pos;
            g_ps[k + 1] = g_in | g_style << 1 | (g_kind >= 16 ? (g_kind - 16) << 3 | 64 : 0);
            g_npg++;
        }
    }
    return 1;
}

int percent()
{
    int a = g_cent[g_part], b = g_cent[g_part + 1];
    unsigned at = g_pg[g_page] >> 6, all = (g_size >> 6) + 1;
    if (g_piece || g_more == T_MORE)    // (of a part in pieces: so much as if it were two thirds text)
        return a + (b - a) * (g_piece > 3 ? 3 : g_piece) / 4;
    return a + (int)((long)(b - a) * at / all);
}

void status()
{
    char t[40];
    t[0] = 0;
    u_num(t, percent());
    strcat(t, "%  part ");
    u_num(t, g_part + 1);
    strcat(t, " of ");
    u_num(t, g_npart);
    strcat(t, ", page ");
    u_num(t, g_page + 1);
    say(t);
    scroll_set(g_win, g_bar, percent(), 103, 3);
}

int g_shown;                            // the page is on the screen

void show_page()
{
    g_shown = lay(g_page, 1);
    if (g_shown)
        status();
    else
        say("Reading ...");
}

// ---- epub --------------------------------------------------------------------------------------------------------
void stop()                             // what it does is not wanted any more
{
    if (g_pid > 0) {
        kill(g_pid, SIGTERM);
        waitpid(g_pid, 0);
    }
    g_pid = g_what = 0;
}

void epub(int what, const char *args)
{
    char cmd[150], fds[4];
    int fd;
    stop();
    strcpy(cmd, what == 1 ? "-i \"" : "-p \"");
    strcat(cmd, g_path);
    strcat(cmd, "\" ");
    strcat(cmd, args);
    strcat(cmd, what == 1 ? g_info : g_text);
    fd = open(g_err, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    fds[0] = 255;
    fds[1] = fds[2] = fd;
    fds[3] = 0;
    g_pid = spawnfd("/usr/bin/epub", cmd, fds);
    if (fd >= 0)
        close(fd);
    if (g_pid <= 0) {
        g_pid = 0;
        say("epub is not there, or no memory");
        return;
    }
    g_what = what;
    say("Reading ...");
}

int info_line(int k, char *to)          // line k of what is in the book, without the blanks at its end
{
    int fd = open(g_info, O_RDONLY, 0), n = 0;
    if (fd >= 0) {
        lseek(fd, k * LINE);
        n = read(fd, to, LINE);
        close(fd);
    }
    if (n < LINE)
        n = 1;
    for (n--; n && to[n - 1] == ' '; n--)
        ;
    to[n] = 0;
    return n;
}

void load(int part, int piece, unsigned want)   // that text, and the page with the place want
{
    char t[LINE + 2];
    g_part = part;
    g_piece = piece;
    g_want = want;
    g_wanted = 1;
    g_size = g_more = g_tn = g_tat = 0;
    g_pg[0] = 0;
    g_ps[0] = 0;
    g_npg = 1;
    g_page = g_shown = 0;
    g_view = V_PAGE;
    unlink(g_text);
    info_line(3 + part, t);
    memset(t + strlen(t), ' ', 33 > strlen(t) ? 33 - strlen(t) : 0);
    t[32] = ' ';
    t[33] = 0;
    u_num(t, piece);
    strcat(t, " ");
    epub(2, t);
}

void come()                             // more of the text is there: pages are laid up to the one that is wanted
{
    struct stat st;
    if (stat(g_text, &st) == 0 && st.st_size != g_size) {
        g_size = st.st_size;
        g_tn = 0;
    }
    if (g_size >= 2 && !g_pid && !g_more) {
        char *p = text_at(g_size - 2);
        g_more = *p == T_MORE ? T_MORE : T_END;
        g_tn = 0;
    }
    if (g_view != V_PAGE)
        return;
    while (g_wanted) {                  // (one page more, until the place is before the next one's beginning)
        int n = g_npg;
        if (!lay(g_npg - 1, 0))
            break;
        if (g_npg > n) {
            if (g_want != LAST && g_pg[g_npg - 1] > g_want) {
                g_page = g_npg - 2;
                g_wanted = 0;
            }
        } else if (!g_more)
            break;
        else if (g_want == LAST && g_more == T_MORE) {
            load(g_part, g_piece + 1, LAST);
            return;
        } else {
            g_page = g_npg - 1;
            g_wanted = 0;
        }
    }
    if (!g_wanted && !g_shown)
        show_page();
}

// ---- where one was: ~/.books -----------------------------------------------------------------------------------------
int book_line(int k, char *to, int size)        // line k of ~/.books
{
    int fd = open(g_books, O_RDONLY, 0), n, i, m = 0;
    to[0] = 0;
    while (fd >= 0 && k >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        for (i = 0; i < n && k >= 0; i++)
            if (u_buf[i] == '\n')
                k--;
            else if (!k && m < size - 1)
                to[m++] = u_buf[i];
    if (fd >= 0)
        close(fd);
    to[m] = 0;
    return m;
}

char *field(char *s, int k)             // the k-th part between its TABs (the last one: to the end)
{
    for (; k; s++)
        if (!*s)
            return s;
        else if (*s == '\t')
            k--;
    return s;
}

void keep()                             // this book first, the others behind it
{
    char l[160], t[80];
    int fd, k, n = 0;
    if (!g_path[0] || !g_npart || g_wanted || !g_npg)
        return;
    strcpy(t, g_books);
    strcat(t, "~");
    fd = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    l[0] = 0;
    u_num(l, g_part);
    strcat(l, " ");
    u_num(l, g_piece);
    strcat(l, " ");
    u_num(l, (g_pg[g_page] + 1) >> 1);  // (itoa has a sign)
    strcat(l, "\t");
    u_num(l, percent());
    strcat(l, "%\t");
    strcat(l, g_path);
    strcat(l, "\t");
    strcat(l, g_name);
    strcat(l, "\n");
    write(fd, l, strlen(l));
    for (k = 0; n < BOOKS - 1 && book_line(k, l, 158); k++) {
        char *p = field(l, 2), *q = field(l, 3);
        if (q > p && (int)strlen(g_path) == q - p - 1 && !memcmp(p, g_path, q - p - 1))
            continue;
        strcat(l, "\n");
        write(fd, l, strlen(l));
        n++;
    }
    close(fd);
    unlink(g_books);
    rename(t, g_books);
}

int was_at(int *piece, unsigned *at)    // the part where this book was closed
{
    char l[160];
    for (int k = 0; book_line(k, l, 158); k++) {
        char *p = field(l, 2), *q = field(l, 3), *s = l;
        if (q > p && (int)strlen(g_path) == q - p - 1 && !memcmp(p, g_path, q - p - 1)) {
            int part = atoi(s);
            while (*s && *s != ' ')
                s++;
            *piece = atoi(s);
            for (s += *s != 0; *s && *s != ' '; s++)
                ;
            *at = (unsigned)atoi(s) << 1;
            return part;
        }
    }
    *piece = *at = 0;
    return 0;
}

// ---- the lists -----------------------------------------------------------------------------------------------------------
void list_row(int k)
{
    char l[160];
    int r = k - g_top + 2;
    if (r < 2 || r >= g_rows)
        return;
    g_t[0] = 0;
    memset(g_st, GA_PLAIN, COLS);
    if (k < g_n && g_view == V_SHELF) {
        book_line(k, l, 158);
        char *p = field(l, 1), *q = field(l, 3);
        int n = 0;
        while (p[n] && p[n] != '\t')
            n++;
        p[n] = 0;
        strcpy(g_t, n < 3 ? "  " : n < 4 ? " " : "");
        strcat(g_t, p);
        strcat(g_t, "  ");
        part_of(g_t, q, g_cols - 6);
    } else if (k < g_n) {
        int i = g_toc[k] & 255;
        if (info_line(3 + i, l) > 32)
            part_of(g_t, l + 32, g_cols);
        else {
            strcpy(g_t, "Part ");
            u_num(g_t, i + 1);
        }
    }
    put_row(r);
}

void list_mark()
{
    int r = g_sel - g_top + 2;
    grid_mark(g_win, g_grid, g_n && r >= 2 && r < g_rows ? r : -1);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows - 2);
}

void list(int view, int sel)            // the books, or the contents
{
    char t[20];
    g_view = view;
    g_wanted = 0;
    g_n = g_ntoc;
    if (view == V_SHELF)
        for (g_n = 0; g_n < BOOKS && book_line(g_n, u_buf + U_BUF - 4, 4); g_n++)
            ;
    g_sel = sel < g_n ? sel : 0;
    g_top = g_sel > g_rows / 2 ? g_sel - g_rows / 2 : 0;
    if (view == V_LIST)
        part_of(g_t, g_name, g_cols);
    else
        strcpy(g_t, "The books that you have read in");
    memset(g_st, GA_STRONG, COLS);
    put_row(0);
    put_row(1);
    for (int k = 0; k < g_rows - 2; k++)
        list_row(g_top + k);
    list_mark();
    t[0] = 0;
    u_num(t, g_n);
    strcat(t, view == V_LIST ? " chapters" : g_n == 1 ? " book" : " books");
    say(!g_n && view == V_SHELF ? "Book, Open: an .epub file" : t);
}

void choose(int k)
{
    if (k < 0 || k >= g_n)
        return;
    g_sel = k;
    if (k < g_top || k >= g_top + g_rows - 2) {
        g_top = k < g_top ? k : k - (g_rows - 2) + 1;
        for (int i = 0; i < g_rows - 2; i++)
            list_row(g_top + i);
    }
    list_mark();
}

void contents()
{
    int k, sel = 0;
    if (!g_npart)
        return;
    for (k = 0; k < g_ntoc; k++)
        if ((g_toc[k] & 255) <= g_part)
            sel = k;
    list(V_LIST, sel);
}

// ---- a book -----------------------------------------------------------------------------------------------------------------
void open_book(const char *path)
{
    if (strlen(path) > 60)
        return;
    keep();
    stop();
    strcpy(g_path, path);
    g_npart = g_npg = 0;
    g_wanted = 0;
    u_mine(path);
    epub(1, "");
}

void opened()                           // what is in it is there
{
    char l[LINE + 2];
    long all = 0, sum = 0;
    int k, titles = 0, piece;
    unsigned at;
    char *p;
    if (!info_line(2, l) || (g_npart = atoi(l)) <= 0) {
        int fd = open(g_err, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, l, 80);
        if (fd >= 0)
            close(fd);
        l[n > 1 ? n - 1 : 0] = 0;
        g_npart = 0;
        g_path[0] = 0;
        list(V_SHELF, 0);
        p = !memcmp(l, "epub: ", 6) ? l + 6 : l;
        p[31] = 0;
        say(p);
        return;
    }
    if (g_npart > NPART)
        g_npart = NPART;
    for (k = 0; k < g_npart; k++) {
        titles += info_line(3 + k, l) > 32;
        l[30] = 0;
        all += atol(l + 20);
    }
    for (k = g_ntoc = 0; k < g_npart; k++) {
        if (info_line(3 + k, l) > 32 || !titles)
            g_toc[g_ntoc++] = k;
        l[30] = 0;
        g_cent[k] = all ? (int)(sum * 100 / all) : 0;
        sum += atol(l + 20);
    }
    g_cent[g_npart] = 100;
    info_line(0, l);
    l[40] = 0;
    strcpy(g_name, l);
    if (g_name[0])
        strcat(g_name, ", ");
    info_line(1, l);
    for (k = 20; (l[k] & 0xC0) == 0x80; k--)
        ;
    l[k] = 0;
    strcat(g_name, l);
    for (k = 0; g_name[k]; k++)
        if (g_name[k] == '\t')
            g_name[k] = ' ';
    strcpy(l, g_name);
    for (k = 0; l[k]; k++)              // (a title has letters of ASCII only)
        if (l[k] & 128)
            break;
    if (!l[k]) {
        l[24] = 0;
        win_title(g_win, l);
    } else {
        for (p = g_path + strlen(g_path); p > g_path && p[-1] != '/'; p--)
            ;
        win_title(g_win, p);
    }
    k = was_at(&piece, &at);
    if (k >= g_npart)
        k = piece = at = 0;
    load(k, piece, at);
}

void ask_open()
{
    char p[64];
    strcpy(p, g_path[0] ? g_path : "/mnt");
    if (!g_path[0])
        u_home(p);
    if (u_dialog(0, "epub", p) > 0)
        open_book(p);
}

void turn(int d)                        // a page on, or back
{
    if (!g_npart || g_wanted || !g_npg)
        return;
    if (d > 0 && g_page + 1 < g_npg) {
        g_page++;
        show_page();
    } else if (d > 0) {
        if (!g_more) {
            say("Reading ...");         // (it comes)
            return;
        }
        if (g_more == T_MORE)
            load(g_part, g_piece + 1, 0);
        else if (g_part + 1 < g_npart)
            load(g_part + 1, 0, 0);
        else
            say("The end");
    } else if (g_page) {
        g_page--;
        show_page();
    } else if (g_piece)
        load(g_part, g_piece - 1, LAST);
    else if (g_part)
        load(g_part - 1, 0, LAST);
}

void jump(int part)
{
    if (g_npart && part >= 0 && part < g_npart)
        load(part, 0, 0);
}

void take(int k)                        // RETURN on a line of a list
{
    char l[160];
    if (k >= g_n)
        return;
    if (g_view == V_LIST)
        jump(g_toc[k] & 255);
    else if (book_line(k, l, 158)) {
        char *p = field(l, 2), *q = field(l, 3);
        q[-1] = 0;
        open_book(p);
    }
}

void back()                             // the page that was there
{
    if (!g_npart)
        return;
    g_view = V_PAGE;
    grid_mark(g_win, g_grid, -1);
    if (g_npg && !g_wanted) {
        g_shown = 0;
        come();
    }
}

void size(struct DeskEvent *e)
{
    unsigned at = g_npg && !g_wanted ? g_pg[g_page] : g_want;
    g_cols = e->ctl - 4;
    g_rows = (e->key - 14) / 7;
    if (g_cols > COLS) g_cols = COLS;
    if (g_cols < 24) g_cols = 24;
    if (g_rows > ROWS) g_rows = ROWS;
    if (g_rows < 4) g_rows = 4;
    ctl_place(g_win, g_grid, 1, 2, g_cols, g_rows);
    ctl_place(g_win, g_bar, g_cols + 1, 2, 2, g_rows * 7);
    ctl_place(g_win, g_say, 1, 4 + g_rows * 7, 0, 0);
    if (g_npg) {                        // (other pages: the one with the same place)
        g_npg = 1;
        g_page = g_shown = 0;
        g_want = at;
        g_wanted = 1;
    }
    if (g_view == V_PAGE)
        come();
    else
        list(g_view, g_sel);
}

void key(int c)
{
    if (c >= 'A' && c <= 'Z')
        c += 32;
    if (c == 'q')
        g_quit = 1;
    else if (c == 'o')
        ask_open();
    else if (c == 'c')
        contents();
    else if (c == 's')
        list(V_SHELF, 0);
    else if (g_view != V_PAGE) {
        if (c == K_UP || c == K_DOWN)
            choose(g_sel + (c == K_DOWN ? 1 : -1));
        else if (c == 13)
            take(g_sel);
        else if (c == 27)
            back();
    } else if (c == ' ' || c == 13 || c == K_RIGHT || c == K_DOWN)
        turn(1);
    else if (c == K_LEFT || c == K_UP || c == 127 || c == 8 || c == 'b')
        turn(-1);
    else if (c == 'n')
        jump(g_part + 1);
    else if (c == 'p')
        jump(g_page ? g_part : g_part - 1);
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    int r, k;
    if (desk_open() < 0) {
        printf("deskbook: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_info, "/tmp/.bi");
    u_num(g_info, getpid());
    strcpy(g_text, "/tmp/.bt");
    u_num(g_text, getpid());
    strcpy(g_err, "/tmp/.be");
    u_num(g_err, getpid());
    u_home(g_books);
    if (strcmp(g_books, "/"))
        strcat(g_books, "/");
    strcat(g_books, ".books");
    g_win = win_new("Books", 8, 4, C0 + 4, 14 + R0 * 7);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "Book|Open|Books|Contents|Quit");
    win_menu(g_win, "Go|Next part|Part before|First page");
    g_grid = ctl_sgrid(g_win, 1, 2, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 1, 2, R0 * 7);
    g_say = ctl_label(g_win, 1, 4 + R0 * 7, "");
    if (argc > 1)
        open_book(argv[1]);
    else
        list(V_SHELF, 0);
    win_show(g_win);
    while (!g_quit) {
        r = desk_event(&e, g_pid ? 20 : k_wait());
        if (r < 0)
            break;
        if (g_pid) {
            k = g_what;
            if (waitpid(g_pid, WNOHANG) == g_pid) {
                g_pid = g_what = 0;
                if (k == 1)
                    opened();
            }
            if (g_what == 2 || k == 2)
                come();
        }
        if (!r) {
            k_alone();
            continue;
        }
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE)
            size(&e);
        else if (e.kind == EV_KEY)
            k_text(e.text);
        else if (e.kind == EV_MENU) {
            if (e.ctl)
                jump(e.key == 0 ? g_part + 1 : e.key == 1 ? g_part - 1 : 0);
            else if (e.key == 0)
                ask_open();
            else if (e.key == 1)
                list(V_SHELF, 0);
            else if (e.key == 2)
                contents();
            else
                break;
        } else if (e.kind == EV_SCROLL) {
            k = e.key == SCROLL_UP || e.key == SCROLL_PAGEUP ? -1 : 1;
            if (g_view == V_PAGE)
                turn(k);
            else
                choose(g_sel + k * (e.key == SCROLL_PAGEUP || e.key == SCROLL_PAGEDOWN ? g_rows - 3 : 1));
        } else if (e.kind == EV_GRID) {
            if (g_view == V_PAGE)
                turn(e.col * 3 < g_cols ? -1 : 1);
            else if (e.key >= 2) {
                k = e.key - 2 + g_top;
                if (k == g_sel)
                    take(k);
                else
                    choose(k);
            }
        }
    }
    keep();
    stop();
    unlink(g_info);
    unlink(g_text);
    unlink(g_err);
    win_close(g_win);
    desk_close();
    return 0;
}
