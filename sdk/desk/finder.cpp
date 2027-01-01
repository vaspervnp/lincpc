// finder.cpp - Find: files by a part of their name, or by a word that is in them (plan item 245)
//
//      deskfind [directory]        (Files starts it for the directory it shows: its menu Find)
//
//      on the PC:   tools/lcc.py sdk/desk/finder.cpp -o DESKFIND --pages 41
//
// Three lines to write in: the name, the word, the directory where it begins. TAB and the cursor keys go from one to the
// other, RETURN begins. What is found comes into the list while it looks; there RETURN or a second click opens the file,
// Folder shows its directory in Files. Capitals and small letters are the same, and Greek letters with an accent or
// without. * and ? in a name stand for any letters, for one.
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
#define OPEN_FROM -1
#include "opener.h"
#include "keys.h"
#include "hop.h"

int desk_call(int address, int a, int b, int c, int d, int e);

enum { COLS = 74, ROWS = 20, C0 = 42, R0 = 14, FORM = 3, LONGEST = 78, NAMES = 2600, POOL = 2500, HITS = 100, TEXT = 1024 };
enum { NAME, WORD, PLACE, LIST };       // where the keys go
int g_win, g_grid, g_bar, g_say, g_b;
int g_cols = C0, g_rows = R0;           // the grid's: the three lines and the list
char g_in[FORM][42];                    // what is written
int g_at;                               // NAME ...
char g_st[COLS];
char *g_pool;                           // the paths that were found, one behind the other; a / at the end of a directory
int g_hit[HITS], g_n, g_len, g_top, g_sel;
char *g_names;                          // the names of the directories it stands in (readdir keeps nothing open)
int g_ntop;
char g_path[LONGEST + 20];
int g_root;                             // so much of g_path was written in PLACE
char *g_text, *g_tab;                   // a piece of a file, 0 in front of it; hop's table
char g_what[42];                        // the word folded (fold), 0 behind it
int g_busy, g_stop, g_over, g_seen;
unsigned g_said;                        // jiffies() when the line below was written

void poll();

// ---- letters ------------------------------------------------------------------------------------------
// The Greek ones from U+0380 on: their place in the alphabet, whatever stands on them
#pragma behind fold f_greek
const char f_greek[129] = "\1\1\1\1\1\1\2\1\6\10\12\1\20\1\25\31\12\2\3\4\5\6\7\10\11\12\13\14\15\16\17\20\21\22\1\23\24\25\26\27\30\31\12\25\2\6\10\12\25"
                          "\2\3\4\5\6\7\10\11\12\13\14\15\16\17\20\21\22\23\23\24\25\26\27\30\31\12\25\20\25\31\1\3\11\1\1\1\26\21\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1"
                          "\1\1\1\1\1\1\1\1\1\13\22\23\1\11\1\1\1\1\23\1\1\1\1\1\1";

const char *fold(const char *s, int *c) // the letter at s without its size and its accent: what is behind it
{
    int a = *s++ & 255;
    if (a >= 'A' && a <= 'Z')
        a += 32;
    else if (a == 0xCE || a == 0xCF) {
        int g = f_greek[(a & 1) << 6 | (*s & 63)];
        if (g > 1 && (*s & 0xC0) == 0x80) {
            a = 126 + g;                // (128 and up: no byte of UTF-8 that begins a letter of more than one)
            s++;
        }
    }
    *c = a;
    return s;
}

void table()                            // the bytes at which g_what may begin: of a Greek letter the second
{
    char t[3];
    int c, k;
    memset(g_tab, 0, 256);
    for (k = 1; k < 128; k++) {
        t[0] = k;
        t[1] = 0;
        fold(t, &c);
        if (c == (g_what[0] & 255))
            g_tab[k] = 1;
    }
    for (k = 0; k < 128; k++) {
        t[0] = 0xCE + (k >> 6);
        t[1] = 0x80 | (k & 63);
        t[2] = 0;
        fold(t, &c);
        if (c == (g_what[0] & 255))
            g_tab[t[1] & 255] = c >= 0xC0 ? 0 : 1;
    }
    if ((g_what[0] & 255) >= 0xC0)      // (a letter that is not folded, by its first byte)
        g_tab[g_what[0] & 255] = 1;
}

#pragma behind look hop_code
int look(int n)                         // is g_what in the n bytes at g_text?
{
    char *p = g_text, *end = p + n, *w;
    const char *s;
    int c;
    *end = g_what[0] < 128 ? g_what[0] : 0;
    while (!g_tab[*end & 255])          // (what stops hop behind the text)
        ++*end;
    for (;; p++) {
        p = (char *)desk_call((int)hop_code, (int)p, (int)g_tab, 0, 0, 0);
        if (p >= end)
            return 0;
        s = p;
        if ((g_what[0] & 255) >= 128 && (g_what[0] & 255) < 0xC0)
            s--;                        // (the first byte of a Greek letter)
        for (w = g_what; *w && s < end; w++) {
            s = fold(s, &c);
            if (c != (*w & 255))
                break;
        }
        if (!*w)
            return 1;
    }
}

int within(const char *path)            // is the word in that file?
{
    int fd = open(path, O_RDONLY, 0), n, have = 0, keep = 2 * strlen(g_what) + 2, yes = 0;
    if (fd < 0)
        return 0;
    for (;;) {
        n = read(fd, g_text + have, TEXT);
        if (n <= 0 || g_stop)
            break;
        if (!have && n > 2 && g_text[0] == 'L' && g_text[1] == 'X' && g_text[2] == 2)   // (a program)
            break;
        have += n;
        if (look(have)) {
            yes = 1;
            break;
        }
        if (have > keep) {              // (a word may lie across two pieces)
            memmove(g_text, g_text + have - keep, keep);
            have = keep;
        }
        poll();
    }
    close(fd);
    return yes;
}

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int fits(const char *p, const char *s)  // the name s, the pattern p
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for (; *s; s++)
                if (fits(p, s))
                    return 1;
            return 0;
        }
        if (!*s || (*p != '?' && low(*p) != low(*s)))
            return 0;
    }
    return !*s;
}

int named(const char *s)                // does the name s fit what is written? Without * and ? a part of it will do
{
    const char *p = g_in[NAME];
    int k;
    if (!*p)
        return 1;
    if (strchr(p, '*') || strchr(p, '?'))
        return fits(p, s);
    for (; *s; s++) {
        for (k = 0; p[k] && low(p[k]) == low(s[k]); k++)
            ;
        if (!p[k])
            return 1;
    }
    return 0;
}

// ---- the window ----------------------------------------------------------------------------------------
int cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void put(int r, const char *t, int style)       // a row, UTF-8, blanks behind it
{
    char b[58];
    int col = 0, n, k, fill = g_cols - cells(t);
    while (*t || fill > 0) {
        for (n = k = 0; n < 54 && (*t || (fill > 0 && col + k < g_cols)) || (*t & 0xC0) == 0x80; n++) {
            b[n] = *t ? *t : ' ';
            if (!*t)
                fill--;
            else
                t++;
            k += (b[n] & 0xC0) != 0x80;
        }
        b[n] = 0;
        grid_put(g_win, g_grid, r, col, b);
        col += k;
    }
    memset(g_st, style, g_cols);
    if (r < FORM)
        memset(g_st, GA_STRONG, 6);
    grid_style(g_win, g_grid, r, 0, g_st, g_cols);
}

const char *g_cap[FORM] = {"Name  ", "Word  ", "In    "};

void form(int k)                        // one of the three lines
{
    char t[COLS + 10];
    const char *s = g_in[k];
    int room = g_cols - 8;
    while (cells(s) > room)             // (its end, when it is longer than the line)
        do
            s++;
        while ((*s & 0xC0) == 0x80);
    strcpy(t, g_cap[k]);
    strcat(t, s);
    put(k, t, GA_PLAIN);
    if (k == g_at)
        grid_cursor(g_win, g_grid, k, 6 + cells(s));
}

void line(int k)                        // what was found as number k: its name, then its directory
{
    char t[COLS + 2];
    int r = k - g_top + FORM, n, m, i, dir;
    if (r < FORM || r >= g_rows)
        return;
    memset(t, ' ', g_cols);
    t[g_cols] = 0;
    if (k < g_n) {
        char *p = g_pool + g_hit[k];
        n = strlen(p);
        dir = p[n - 1] == '/';
        for (i = n - 1 - dir; i > 0 && p[i - 1] != '/'; i--)
            ;
        t[0] = icon_char(dir ? ICON_FOLDER : ICON_FILE);
        memcpy(t + 3, p + i, n - i);
        m = i > 1 ? i - 1 : 1;          // (the directory without its /)
        n = g_cols - 20;
        if (m > n) {
            memcpy(t + 19, "..", 2);
            memcpy(t + 21, p + m - (n - 2), n - 2);
        } else
            memcpy(t + 19, p, m);
    }
    if (g_cols > 56) {
        grid_put(g_win, g_grid, r, 56, t + 56);
        t[56] = 0;
    }
    grid_put(g_win, g_grid, r, 0, t);
}

void marked()
{
    int r = g_sel - g_top + FORM;
    grid_mark(g_win, g_grid, g_at == LIST && g_n && r >= FORM && r < g_rows ? r : -1);
    if (g_at == LIST)
        grid_cursor(g_win, g_grid, -1, 0);
    scroll_set(g_win, g_bar, g_top, g_n, g_rows - FORM);
}

void all()
{
    int k;
    for (k = 0; k < FORM; k++)
        form(k);
    for (k = 0; k < g_rows - FORM; k++)
        line(g_top + k);
    marked();
}

void result()                           // the line below: how it stands
{
    char t[44];
    int n;
    t[0] = 0;
    if (g_busy) {
        n = strlen(g_path);
        strcpy(t, n > 24 ? "In .." : "In ");
        strcat(t, n > 24 ? g_path + n - 22 : g_path);
        t[31] = 0;
    } else {
        u_num(t, g_n);
        strcat(t, " found, ");
        u_num(t, g_seen);
        strcat(t, g_stop ? " seen: stopped" : g_over ? " seen: too many" : " looked at");
    }
    ctl_text(g_win, g_say, t);
}

void to(int top)                        // the list from there on
{
    if (top > g_n - (g_rows - FORM))
        top = g_n - (g_rows - FORM);
    if (top < 0)
        top = 0;
    if (top == g_top)
        return;
    g_top = top;
    for (int k = 0; k < g_rows - FORM; k++)
        line(g_top + k);
    marked();
}

void choose(int k)
{
    if (k < 0 || k >= g_n)
        return;
    g_at = LIST;
    g_sel = k;
    if (k < g_top)
        to(k);
    else if (k >= g_top + g_rows - FORM)
        to(k - (g_rows - FORM) + 1);
    marked();
}

void size(struct DeskEvent *e)
{
    g_cols = e->ctl - 4;
    g_rows = (e->key - 30) / 7;
    if (g_cols > COLS) g_cols = COLS;
    if (g_cols < 32) g_cols = 32;
    if (g_rows > ROWS + FORM) g_rows = ROWS + FORM;
    if (g_rows < FORM + 2) g_rows = FORM + 2;
    ctl_place(g_win, g_grid, 1, 2, g_cols, g_rows);
    ctl_place(g_win, g_bar, g_cols + 1, 2 + FORM * 7, 2, (g_rows - FORM) * 7);
    for (int k = 0; k < 3; k++)
        ctl_place(g_win, g_b + k, 1 + k * 10, 4 + g_rows * 7, 8, 0);
    ctl_place(g_win, g_say, 1, 17 + g_rows * 7, 0, 0);
    if (g_top > g_n - (g_rows - FORM))
        g_top = g_n > g_rows - FORM ? g_n - (g_rows - FORM) : 0;
    all();
}

// ---- looking -------------------------------------------------------------------------------------------
void hit(int dir)                       // g_path is one of those
{
    int n = strlen(g_path);
    if (g_n == HITS || g_len + n + 2 > POOL) {
        g_over = g_stop = 1;
        return;
    }
    g_hit[g_n] = g_len;
    strcpy(g_pool + g_len, g_path);
    if (dir)
        strcat(g_pool + g_len, "/");
    g_len += n + 1 + dir;
    line(g_n++);
    if (g_n > g_rows - FORM)
        scroll_set(g_win, g_bar, g_top, g_n, g_rows - FORM);
}

void visit()                            // all that is in the directory g_path
{
    struct stat st;
    char name[20], *p;
    int from = g_ntop, n = strlen(g_path), fd = opendir(g_path), at, end, k, dir;
    if (fd < 0)
        return;
    while (readdir(fd, name) > 0) {
        k = strlen(name) + 1;
        if (name[0] == '.' && (k == 2 || (k == 3 && name[1] == '.')))
            continue;
        if (g_ntop + k > NAMES) {
            g_over = 1;
            break;
        }
        memcpy(g_names + g_ntop, name, k);
        g_ntop += k;
    }
    close(fd);
    end = g_ntop;
    k = n && g_path[n - 1] == '/' ? n : n + 1;
    for (at = from; at < end && !g_stop; at += strlen(g_names + at) + 1) {
        p = g_names + at;
        if (k + (int)strlen(p) > LONGEST)
            continue;
        g_path[k - 1] = '/';
        strcpy(g_path + k, p);
        if (stat(g_path, &st) == 0) {
            dir = (st.st_mode & S_IFMT) == S_IFDIR;
            g_seen++;
            if (named(p) && (!g_what[0] || (!dir && within(g_path))))
                hit(dir);
            // (what is not files: /dev and /proc)
            if (dir && strcmp(g_path, "/dev") && strcmp(g_path, "/proc"))
                visit();
        }
        g_path[k + strlen(p)] = 0;
        poll();
        g_path[n] = 0;
    }
    g_ntop = from;
}

void begin()                            // RETURN in one of the lines, or Find
{
    char *w = g_what;
    const char *s = g_in[WORD];
    int c;
    struct stat st;
    if (g_busy)
        return;
    while (*s && w < g_what + 40) {
        s = fold(s, &c);
        *w++ = c;
    }
    *w = 0;
    if (!g_in[NAME][0] && !g_what[0]) {
        ctl_text(g_win, g_say, "Write a name or a word first");
        return;
    }
    if (g_in[PLACE][0] != '/' || stat(g_in[PLACE], &st) < 0 || (st.st_mode & S_IFMT) != S_IFDIR) {
        ctl_text(g_win, g_say, "No such directory");
        return;
    }
    if (g_what[0])
        table();
    strcpy(g_path, g_in[PLACE]);
    c = strlen(g_path);
    while (c > 1 && g_path[c - 1] == '/')
        g_path[--c] = 0;
    g_n = g_len = g_top = g_sel = g_stop = g_over = g_seen = g_ntop = 0;
    g_at = LIST;
    all();
    g_busy = 1;
    ctl_text(g_win, g_b, "Stop");
    g_said = (unsigned)jiffies() - 50;
    visit();
    g_busy = 0;
    ctl_text(g_win, g_b, "Find");
    if (!g_n && g_at == LIST)
        g_at = g_in[WORD][0] ? WORD : NAME;
    if (g_at != LIST)
        form(g_at);
    marked();
    result();
}

// ---- what the user does -----------------------------------------------------------------------------------
void open_it(int folder)                // what is chosen; its directory in Files
{
    char cmd[LONGEST + 24], *p;
    int n, k;
    if (g_at != LIST || g_sel >= g_n) {
        ctl_text(g_win, g_say, "Choose one of them first");
        return;
    }
    p = g_pool + g_hit[g_sel];
    n = strlen(p);
    if (p[n - 1] != '/' && !folder) {
        u_open(p);
        return;
    }
    if (p[n - 1] == '/' && !folder)
        n--;
    else
        for (n -= p[n - 1] == '/'; n > 1 && p[n - 1] != '/'; n--)
            ;
    if (folder && n > 1)
        n--;
    strcpy(cmd, "/usr/bin/deskfiles ");
    k = strlen(cmd);
    memcpy(cmd + k, p, n);
    cmd[k + n] = 0;
    if (k + n < 62)
        desk_run(cmd);
    else
        ctl_text(g_win, g_say, "Its path is too long for Files");
}

void place(int which)                   // the menu In
{
    if (which == 0)
        u_home(g_in[PLACE]);
    else
        strcpy(g_in[PLACE], which == 1 ? "/mnt" : "/");
    form(PLACE);
}

void field(int k)
{
    int was = g_at;
    g_at = k;
    if (was == LIST)
        marked();
    form(k);
}

void key(int c)
{
    char *s;
    int n;
    if (g_at == LIST) {
        if (c == 13 && !g_busy)
            open_it(0);
        else if (c == K_DOWN)
            choose(g_sel + 1);
        else if (c == K_UP && g_sel)
            choose(g_sel - 1);
        else if (c == K_UP || c == 9 || c == 27)
            field(g_in[WORD][0] ? WORD : NAME);
        return;
    }
    s = g_in[g_at];
    n = strlen(s);
    if (c == 13)
        begin();
    else if (c == 9 || c == K_DOWN) {
        if (c == K_DOWN && g_at == PLACE && g_n)
            choose(g_sel);
        else
            field((g_at + 1) % FORM);
    } else if (c == K_UP)
        field(g_at ? g_at - 1 : 0);
    else if (c == 127 || c == 8) {
        while (n > 1 && (s[n - 1] & 0xC0) == 0x80)
            n--;
        if (n)
            s[n - 1] = 0;
        form(g_at);
    } else if (c == 27) {
        s[0] = 0;
        form(g_at);
    } else if (c >= ' ' && c < 256 && n < 40 - (c >= 0xC0)) {
        s[n] = c;
        s[n + 1] = 0;
        if ((c & 0xC0) != 0xC0)         // (the rest of the letter comes)
            form(g_at);
    }
}

int event(int wait)                     // one of them: 0 none came, -1 the end
{
    struct DeskEvent e;
    int r = desk_event(&e, wait);
    if (r < 0)
        return -1;
    if (!r) {
        k_alone();
        return 0;
    }
    if (e.kind == EV_CLOSE)
        return -1;
    if (e.kind == EV_SIZE)
        size(&e);
    else if (e.kind == EV_KEY)
        k_text(e.text);
    else if (e.kind == EV_MENU)
        place(e.key);
    else if (e.kind == EV_SCROLL)
        to(g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : (e.key == SCROLL_PAGEUP ? -1 : 1) * (g_rows - FORM - 1)));
    else if (e.kind == EV_CLICK) {
        if (e.ctl == g_b && g_busy)
            g_stop = 1;
        else if (e.ctl == g_b)
            begin();
        else
            open_it(e.ctl == g_b + 2);
    } else if (e.kind == EV_GRID) {
        int k = e.key - FORM + g_top;
        if (e.key < FORM)
            field(e.key);
        else if (k < g_n && k == g_sel && g_at == LIST)
            open_it(0);
        else
            choose(k);
    }
    return 1;
}

int g_gone;

void poll()                             // while it looks: what the user does, and where it is
{
    if (g_gone)
        return;
    if (event(0) < 0)
        g_gone = g_stop = 1;
    if (!g_stop && (unsigned)jiffies() - g_said >= 50) {
        g_said = (unsigned)jiffies();
        result();
    }
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskfind: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Find", 12, 12, C0 + 4, 30 + R0 * 7);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "In|My files|The SD card|Everywhere");
    g_grid = ctl_sgrid(g_win, 1, 2, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 1, 2 + FORM * 7, (R0 - FORM) * 7);
    g_b = ctl_button(g_win, 1, 4 + R0 * 7, 8, "Find");
    ctl_button(g_win, 11, 4 + R0 * 7, 8, "Open");
    ctl_button(g_win, 21, 4 + R0 * 7, 8, "Folder");
    g_say = ctl_label(g_win, 1, 17 + R0 * 7, "A part of the name, or a word");
    g_pool = (char *)malloc(POOL);
    g_names = (char *)malloc(NAMES);
    g_text = (char *)malloc(TEXT + 100);
    g_tab = (char *)malloc(512);
    g_tab = (char *)(((int)g_tab + 255) & 0xFF00);
    *g_text++ = 0;
    if (argc > 1 && strlen(argv[1]) < 41)
        strcpy(g_in[PLACE], argv[1]);
    else
        u_home(g_in[PLACE]);
    all();
    win_show(g_win);
    while (!g_gone && event(k_wait()) >= 0)
        ;
    win_close(g_win);
    desk_close();
    return 0;
}
