// news.cpp - News: what the feeds (RSS, Atom) tell, through the site of LinCPC (plan item 237)
//
//      desknews
//
//      on the PC:   tools/lcc.py sdk/desk/news.cpp -o DESKNEWS --pages 34
//
// The site fetches the feeds and gives them as lines of text (docs/NEWS.md), since they are at https addresses and
// larger than the memory here. Three views in one grid: the feeds, those of the site and one's own (~/.news, an address
// in each line; for those the site wants to know who asks, so Web's webpass gets a pass); what a feed has, the newest
// first; one of its things. What comes goes into a file in /tmp, and only where its rows begin is kept in memory.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "sitefile.h"
#include "keys.h"

enum { V_FEEDS, V_LIST, V_ITEM };
enum { COLS = 62, ROWS = 18, NROW = 320, NENT = 48, TIME = 5, OWN = 100, LINK = 160 };
int g_view;
unsigned g_row[NROW];                   // where a row begins in the file; its bytes; whose it is (or its style)
char g_rn[NROW], g_rw[NROW];
int g_nrow, g_top;
unsigned g_ent[NENT];                   // where the lines of the list begin
int g_nent, g_sel;
int g_fd = -1;                          // the file, open
int g_feed, g_was, g_wtop;              // the feed that shows; what was chosen in the list, and its top
char g_tmp[24], g_own[80];              // /tmp/dnPID.x; ~/.news
char g_name[64];                        // the feed's name
char g_link[LINK];                      // of the thing that shows
char g_line[COLS + 2];                  // an address being typed
int g_asks;
int g_win, g_grid, g_bar, g_head, g_say[2];

int part(const char *s, int most)       // so many bytes of s, no letter cut
{
    int n = 0;
    while (s[n] && n < most)
        n++;
    while (n && s[n] && (s[n] & 0xC0) == 0x80)
        n--;
    return n;
}

void say(const char *s)                 // at the bottom, in two labels (one holds 31 characters)
{
    char t[32];
    for (int k = 0; k < 2; k++) {
        int n = part(s, 31);
        memcpy(t, s, n);
        t[n] = 0;
        s += n;
        ctl_text(g_win, g_say[k], t);
    }
}

char *tmp(int c)
{
    g_tmp[strlen(g_tmp) - 1] = c;
    return g_tmp;
}

// ---- rows --------------------------------------------------------------------------------------------------------
// The text of the file from byte `at` to its line's end, broken between words into rows of `w` columns: each is `what`'s
unsigned g_from;                        // what u_buf holds of the file
int g_have;

int byte_at(unsigned at)
{
    if (at - g_from >= (unsigned)g_have) {
        lseek(g_fd, at);
        g_from = at;
        g_have = read(g_fd, u_buf, U_BUF);
        if (g_have <= 0) {
            g_have = 0;
            return -1;
        }
    }
    return u_buf[at - g_from] & 255;
}

unsigned rows_of(unsigned at, int w, int what)
{
    int c, k, cols, cut;
    unsigned p;
    do {
        p = at;
        cut = cols = k = 0;
        while ((c = byte_at(p)) >= 0 && c != '\n') {
            if ((c & 0xC0) != 0x80 && cols++ == w)
                break;
            if (c == ' ')
                cut = k + 1;
            p++;
            k++;
        }
        if (c >= 0 && c != '\n' && cut)
            k = cut;
        if (g_nrow < NROW) {
            g_row[g_nrow] = at;
            g_rn[g_nrow] = k;
            g_rw[g_nrow++] = what;
        }
        at += k;
    } while (c >= 0 && c != '\n');
    return at + 1;
}

int opened(int c)
{
    if (g_fd >= 0)
        close(g_fd);
    g_have = 0;
    g_nrow = g_nent = g_top = 0;
    return g_fd = open(tmp(c), O_RDONLY, 0);
}

unsigned past(unsigned at, int c)       // behind the next c of the line, or at its end
{
    int b;
    while ((b = byte_at(at)) >= 0 && b != '\n')
        if (at++, b == c)
            break;
    return at;
}

// ---- drawing -----------------------------------------------------------------------------------------------------
char g_t[2 * COLS + 4], g_st[COLS];

void put_row(int r, int blanks)         // g_t, UTF-8, as row r (a message holds 56 bytes)
{
    char *p = g_t, c;
    int col = 0, n, k;
    n = strlen(g_t);
    for (k = 0; k < n; k++)
        col += (g_t[k] & 0xC0) != 0x80;
    while (blanks && col++ < COLS)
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
}

void ago(char *t, unsigned at)          // the minutes there as "  5m", "  3h", "  2d"
{
    int c, min = 0;
    memset(t, ' ', TIME);
    if (byte_at(at) == '-')
        return;
    while ((c = byte_at(at++)) >= '0' && c <= '9')
        min = min > 3000 ? min : min * 10 + c - '0';
    c = 'm';
    if (min >= 60) {
        c = 'h';
        min /= 60;
        if (min > 47) {
            c = 'd';
            min /= 24;
        }
    }
    t[3] = c;
    t[2] = '0' + min % 10;
    if (min > 9)
        t[1] = '0' + min / 10 % 10;
}

void draw()
{
    int r, k, n, w;
    for (r = 0; r < ROWS; r++) {
        k = g_top + r;
        g_t[0] = 0;
        n = 0;
        w = -1;
        if (k < g_nrow) {
            w = g_rw[k];
            if (g_view != V_ITEM) {
                memset(g_t, ' ', TIME);
                n = TIME;
                if (g_view == V_LIST && (!k || g_rw[k - 1] != w))
                    ago(g_t, past(g_ent[w], '\t'));
            }
            lseek(g_fd, g_row[k]);
            read(g_fd, g_t + n, g_rn[k]);
            g_t[n + g_rn[k]] = 0;
        }
        put_row(r, 1);
        if (w < 0)
            continue;
        if (g_view == V_ITEM) {
            memset(g_st, w, COLS);
            if (w)
                grid_style(g_win, g_grid, r, 0, g_st, COLS);
        } else {
            memset(g_st, w == g_sel ? GA_CODE : GA_PLAIN, COLS);
            if (w != g_sel)
                memset(g_st, GA_STRONG, TIME);
            grid_style(g_win, g_grid, r, 0, g_st, COLS);
        }
    }
    scroll_set(g_win, g_bar, g_top, g_nrow, ROWS);
}

void restyle(int k, int chosen)         // entry k of the list is the chosen one, or is not any more: its rows' styles alone
{
    for (int r = 0; r < ROWS && g_top + r < g_nrow; r++)
        if (g_rw[g_top + r] == k) {
            memset(g_st, chosen ? GA_CODE : GA_PLAIN, COLS);
            if (!chosen)
                memset(g_st, GA_STRONG, TIME);
            grid_restyle(g_win, g_grid, r, 0, g_st, COLS);
        }
}

void seen(int was)                      // the one that is chosen, in sight; was: the one before, -1 all is drawn
{
    int a = 0, b, top = g_top;
    while (a < g_nrow && g_rw[a] != g_sel)
        a++;
    for (b = a; b < g_nrow && g_rw[b] == g_sel; b++)
        ;
    if (a < g_top)
        g_top = a;
    if (b > g_top + ROWS)
        g_top = b - ROWS;
    if (was < 0 || top != g_top)
        draw();
    else {
        restyle(was, 0);
        restyle(g_sel, 1);
    }
}

// ---- the three views ---------------------------------------------------------------------------------------------
int own(int k, char *to)                // address k of ~/.news, or none; to 0: how many
{
    int fd = open(g_own, O_RDONLY, 0), n, i, at = 0, l = 0;
    while (fd >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        for (i = 0; i < n; i++)
            if (u_buf[i] > ' ') {
                if (to && l == k && at < COLS)
                    to[at++] = u_buf[i];
            } else if (u_buf[i] == '\n')
                l++;
    if (fd >= 0)
        close(fd);
    g_have = 0;
    if (to)
        to[at] = 0;
    return to ? at : l;
}

int entries(unsigned at)                // the lines of a list from there on, to "end"
{
    unsigned p;
    while (byte_at(at) >= 0 && g_nent < NENT) {
        p = past(at, '\t');
        if (byte_at(p - 1) != '\t')     // ("end")
            break;
        if (g_view == V_LIST)
            p = past(p, '\t');
        g_ent[g_nent] = at;
        at = rows_of(p, COLS - TIME, g_nent++);
    }
    return g_nent;
}

void head(const char *s)
{
    char t[32];
    int n = part(s, 31);
    memcpy(t, s, n);
    t[n] = 0;
    ctl_text(g_win, g_head, t);
}

void hint()
{
    say(g_view == V_FEEDS ? "RETURN: read   a: another feed   r: load again" : g_view == V_LIST ? "RETURN: read   ESC: the feeds   r: load again"
        : "SPACE: on   n: the next   w: in Web   ESC: back");
}

void feeds(int again)                   // the first view; again: from the site
{
    char l[COLS + 2];
    struct stat st;
    int k, n, ok = 1;
    desk_busy(1);
    if (again || stat(tmp('f'), &st) < 0) {
        say("Asking the site...");
        sf_path("/api/news");
        ok = sf_get(tmp('f')) == 200;
        if (ok && (n = own(0, 0)) > 0) {        // one's own behind them, over the "end"
            int fd = open(tmp('f'), O_RDWR, 0);
            if (fd >= 0 && stat(tmp('f'), &st) == 0) {
                lseek(fd, st.st_size - 4);
                for (k = 0; k < n; k++)
                    if (own(k, l)) {
                        write(fd, "+\t", 2);
                        strcat(l, "\n");
                        write(fd, l, strlen(l));
                    }
                write(fd, "end\n", 4);
                close(fd);
            }
        }
    }
    g_view = V_FEEDS;
    opened('f');
    entries(0);
    g_sel = g_feed < g_nent ? g_feed : 0;
    head("The feeds");
    seen(-1);
    if (ok)
        hint();
    desk_busy(0);
}

int feed_number(int k, char *to)        // feed k: its number at the site, or 0 and the address of one's own
{
    int n = 0, c;
    unsigned at = g_ent[k];
    if (byte_at(at) != '+') {
        while ((c = byte_at(at++)) >= '0' && c <= '9')
            n = n * 10 + c - '0';
        return n;
    }
    at += 2;
    while ((c = byte_at(at++)) > ' ' && n < COLS)
        to[n++] = c;
    to[n] = 0;
    return 0;
}

// The pass for a feed of one's own: into the address, 0 if there is none
int pass(int again)
{
    char b[128], *p;
    int fd, n;
    struct stat st;
    if (again)
        unlink("/tmp/web/pass");
    if (stat("/tmp/web/pass", &st) < 0) {
        if (stat("/usr/bin/webpass", &st) < 0) {
            say("One's own feeds need Web (cpk install deskweb)");
            return 0;
        }
        say("Asking the site for a pass");
        n = spawn("/usr/bin/webpass", "");
        if (n > 0)
            waitpid(n, 0);
    }
    fd = open("/tmp/web/pass", O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, b, 127);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    p = strchr(b, '\n');
    if (!p) {
        say("One's own feeds need an account: log in in Community");
        return 0;
    }
    p++;
    for (n = 0; p[n] > ' '; n++)
        ;
    p[n] = 0;
    strcat(sf_url, "?p=");
    strcat(sf_url, p);
    return 1;
}

char g_addr[COLS + 2];                  // one's own feed that shows, "" one of the site's

int ask(const char *key, int file)      // the feed that is chosen, or a thing of it: 200 it is in the file
{
    int r = 0, tries;
    char n[8];
    for (tries = 0; tries < 2; tries++) {
        if (g_addr[0]) {
            sf_path("/api/news/at");
            if (key) {
                strcat(sf_url, "/");
                strcat(sf_url, key);
            }
            if (!pass(tries))
                return 0;
            if (!key) {
                strcat(sf_url, "&u=");
                sf_put(memcmp(g_addr, "https://", 8) ? g_addr : g_addr + 8);
            }
        } else {
            sf_path("/api/news/");
            itoa(g_feed + 1, n);
            strcat(sf_url, n);
            if (key) {
                strcat(sf_url, "/");
                strcat(sf_url, key);
            }
        }
        if (!tries)
            say("Asking the site...");
        r = sf_get(tmp(file));
        if (r != 401 || !g_addr[0])     // (a pass that is too old: another)
            break;
    }
    g_have = 0;                         // (u_buf was used for it)
    if (r == 401)
        say("The site does not know you: log in in Community");
    return r;
}

void list(int again)                    // what the feed has
{
    int k, c;
    unsigned at;
    desk_busy(1);
    if (!again || ask(0, 'l') == 200) {
        g_view = V_LIST;
        opened('l');
        for (at = 0, k = 0; (c = byte_at(at)) >= 0 && c != '\n'; at++)
            if (k < 63)
                g_name[k++] = c;
        g_name[k] = 0;
        entries(at + 1);
        g_sel = again ? 0 : g_was;
        g_top = again ? 0 : g_wtop;
        head(g_name);
        seen(-1);
        hint();
        if (!g_nent)
            say("There is nothing in it   ESC: the feeds");
    }
    desk_busy(0);
}

void item(int k)                        // one of them
{
    char key[20];
    int n = 0, c;
    unsigned at, link;
    if (k < 0 || k >= g_nent || g_view == V_ITEM)
        return;
    at = g_ent[k];
    while ((c = byte_at(at++)) > ' ' && n < 19)
        key[n++] = c;
    key[n] = 0;
    g_was = k;
    g_wtop = g_top;
    desk_busy(1);
    if (ask(key, 'i') == 200) {
        g_view = V_ITEM;
        opened('i');
        at = rows_of(0, COLS, GA_HEAD);         // the title; behind it a line with the minutes and the address
        head(g_name);
        at = link = past(at, '\t');
        for (n = 0; (c = byte_at(at)) >= 0 && c != '\n'; at++)
            if (n < LINK - 1)
                g_link[n++] = c;
        g_link[n] = 0;
        at++;
        g_row[g_nrow] = 0;              // an empty row under the title
        g_rn[g_nrow] = 0;
        g_rw[g_nrow++] = 0;
        while (byte_at(at) >= 0)
            at = rows_of(at, COLS, GA_PLAIN);
        if (n)
            rows_of(link, COLS, GA_STRONG);
        draw();
        hint();
    }
    desk_busy(0);
}

void in_web()                           // its page, in Web
{
    char c[60];
    struct stat st;
    int fd;
    if (!g_link[0]) {
        say("It has no address");
        return;
    }
    if (stat("/usr/bin/deskweb", &st) < 0) {
        say("Web is not installed (cpk install deskweb)");
        return;
    }
    strcpy(c, "/usr/bin/deskweb @");
    fd = open(tmp('w'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    write(fd, g_link, strlen(g_link));
    close(fd);
    desk_run(strcat(c, g_tmp));
}

// ---- one's own feeds ---------------------------------------------------------------------------------------------
void asked()                            // the address so far, on the last row
{
    strcpy(g_t, "Address: ");
    int n = strlen(g_line);
    strcat(g_t, g_line + (n > COLS - 11 ? n - (COLS - 11) : 0));
    n = strlen(g_t);
    put_row(ROWS - 1, 1);
    grid_cursor(g_win, g_grid, ROWS - 1, n);
}

void add_ask()
{
    g_asks = 1;
    g_line[0] = 0;
    asked();
    say("Of a feed, or of a page that has one   ESC: none");
}

void add_done(int yes)
{
    g_asks = 0;
    grid_cursor(g_win, g_grid, -1, 0);
    if (yes && g_line[0]) {
        int fd = open(g_own, O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (fd < 0)
            say("Cannot write ~/.news");
        else {
            strcat(g_line, "\n");
            write(fd, g_line, strlen(g_line));
            close(fd);
            g_feed = 99;                // (the last, when it is there)
            unlink(tmp('f'));
        }
    }
    feeds(0);
    if (g_feed == 99) {
        g_sel = g_nent - 1;
        seen(-1);
    }
}

void take_away()                        // the chosen one, if it is one's own
{
    char l[COLS + 2], addr[COLS + 2];
    int n = own(0, 0), k, fd;
    if (g_view != V_FEEDS || g_sel >= g_nent || feed_number(g_sel, addr)) {
        say("Only a feed of your own (+) can be taken away");
        return;
    }
    fd = open(tmp('n'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    for (k = 0; k < n; k++)
        if (own(k, l) && strcmp(l, addr)) {
            strcat(l, "\n");
            write(fd, l, strlen(l));
        }
    close(fd);
    fd = open(tmp('n'), O_RDONLY, 0);
    k = open(g_own, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (fd >= 0 && k >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        write(k, u_buf, n);
    close(fd);
    close(k);
    unlink(tmp('n'));
    unlink(tmp('f'));
    g_feed = 0;
    feeds(0);
}

// ---- keys --------------------------------------------------------------------------------------------------------
void go()                               // RETURN
{
    if (g_view == V_FEEDS && g_sel < g_nent) {
        g_feed = g_sel;
        g_addr[0] = 0;
        feed_number(g_sel, g_addr);
        list(1);
    } else if (g_view == V_LIST)
        item(g_sel);
    else if (g_view == V_ITEM)
        list(0);
}

void back()
{
    if (g_view == V_ITEM)
        list(0);
    else if (g_view == V_LIST)
        feeds(0);
}

void next(int by)
{
    if (g_view != V_ITEM)
        return;
    list(0);
    if (g_sel + by >= 0 && g_sel + by < g_nent) {
        g_sel += by;
        seen(-1);
        item(g_sel);
    }
}

void again()
{
    if (g_view == V_FEEDS)
        feeds(1);
    else if (g_view == V_LIST)
        list(1);
}

void move(int by)                       // so many rows (the text), or lines of a list
{
    int top = g_top;
    if (g_view == V_ITEM) {
        g_top += by;
        if (g_top > g_nrow - ROWS)
            g_top = g_nrow - ROWS;
        if (g_top < 0)
            g_top = 0;
        if (g_top != top)
            draw();
        return;
    }
    by += g_sel;
    if (by >= g_nent)
        by = g_nent - 1;
    if (by < 0)
        by = 0;
    if (by != g_sel) {
        top = g_sel;
        g_sel = by;
        seen(top);
    }
}

int g_quit;

void key(int c)
{
    if (g_asks) {
        int n = strlen(g_line);
        if (c == 13 || c == 27)
            add_done(c == 13);
        else {
            if ((c == 127 || c == 8) && n)
                g_line[n - 1] = 0;
            else if (c > ' ' && c < 127 && n < COLS - 1) {
                g_line[n] = c;
                g_line[n + 1] = 0;
            }
            asked();
        }
        return;
    }
    if (c == 13 || (c == K_RIGHT && g_view != V_ITEM))
        go();
    else if (c == 27 || c == 127 || c == K_LEFT)
        back();
    else if (c == K_UP || c == K_DOWN)
        move(c == K_UP ? -1 : 1);
    else if (c == ' ')
        move(g_view == V_ITEM ? ROWS - 1 : 5);
    else if (c == '-')
        move(g_view == V_ITEM ? 1 - ROWS : -5);
    else if (c == 'n')
        next(1);
    else if (c == 'p')
        next(-1);
    else if (c == 'r')
        again();
    else if (c == 'a' && g_view == V_FEEDS)
        add_ask();
    else if (c == 'w' && g_view == V_ITEM)
        in_web();
    else if (c == 'q')
        g_quit = 1;
}

int main()
{
    struct DeskEvent e;
    if (desk_open() < 0) {
        printf("desknews: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_tmp, "/tmp/dn");
    itoa(getpid(), g_tmp + 7);
    strcat(g_tmp, ".x");
    u_home(g_own);
    if (strcmp(g_own, "/"))
        strcat(g_own, "/");
    strcat(g_own, ".news");
    sf_begin();
    g_win = win_new("News", 6, 10, COLS + 5, 14 + ROWS * 7 + 11);
    if (g_win < 0)
        return 1;
    win_menu(g_win, "News|The feeds|Load again (r)|A feed of yours (a)|Take it away|Quit (q)");
    win_menu(g_win, "Go|In Web (w)|The next (n)|The one before (p)|Back (ESC)");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    g_head = ctl_label(g_win, 1, 3, "");
    g_say[0] = ctl_label(g_win, 1, 16 + ROWS * 7, "");
    g_say[1] = ctl_label(g_win, 32, 16 + ROWS * 7, "");
    win_show(g_win);
    feeds(1);
    while (!g_quit) {
        int got = desk_event(&e, k_wait());
        if (got < 0 || (got && e.kind == EV_CLOSE))
            break;
        if (!got) {
            k_alone();
            continue;
        }
        if (e.kind == EV_MENU) {
            if (g_asks)
                add_done(0);
            if (e.ctl)
                switch (e.key) {
                case 0:
                    if (g_view == V_ITEM)
                        in_web();
                    break;
                case 1: next(1); break;
                case 2: next(-1); break;
                default: back();
                }
            else
                switch (e.key) {
                case 0: feeds(0); break;
                case 1: again(); break;
                case 2:
                    if (g_view != V_FEEDS)
                        feeds(0);
                    add_ask();
                    break;
                case 3: take_away(); break;
                default: g_quit = 1;
                }
        } else if (e.kind == EV_SCROLL) {
            int by = e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? 1 - ROWS : ROWS - 1;
            if (g_view != V_ITEM) {     // (the list moves, what is chosen stays)
                g_top += by;
                if (g_top > g_nrow - ROWS) g_top = g_nrow - ROWS;
                if (g_top < 0) g_top = 0;
                draw();
            } else
                move(by);
        } else if (e.kind == EV_GRID && !g_asks) {      // a click chooses, a second one reads
            int k = g_top + e.key;
            if (g_view != V_ITEM && k < g_nrow) {
                if (g_rw[k] == g_sel)
                    go();
                else {
                    int was = g_sel;
                    g_sel = g_rw[k];
                    seen(was);
                }
            }
        } else if (e.kind == EV_KEY)
            k_text(e.text);
    }
    if (g_fd >= 0)
        close(g_fd);
    for (const char *f = "fliwn"; *f; f++)
        unlink(tmp(*f));
    win_close(g_win);
    desk_close();
    return 0;
}
