/* tests/webpc/desk.h - the desktop, as far as Web (sdk/desk/web.cpp) uses it, for a test on the PC
   (tests/web.py): the grid is kept in memory and printed after each event; the events come from
   the file named by WEB_EVENTS, one a line: "K text" (keys; \e is ESC), "G row col" (a click in
   the grid), "E text" (RETURN in the field), "M menu item"; then the program is told to quit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifndef DESK_PC_H
#define DESK_PC_H
enum { EV_NONE, EV_CLICK, EV_CLOSE, EV_KEY, EV_QUIT, EV_ENTER, EV_SELECT, EV_MENU, EV_GRID, EV_SCROLL };
enum { SCROLL_UP = 1, SCROLL_DOWN, SCROLL_PAGEUP, SCROLL_PAGEDOWN };
enum { GA_PLAIN, GA_STRONG, GA_EM, GA_CODE, GA_HEAD, GA_LINE = 8 };
enum { SI_MEM = 1, SOCK_STREAM = 1 };
struct DeskEvent { int kind, win, ctl, key, col; char text[64]; };
static char pc_grid[17][57], pc_style[17][57], pc_status[200], pc_field[200];
static FILE *pc_ev;
static int pc_n;
static void pc_dump(const char *why)
{
    printf("== %s | status: %s\n", why, pc_status);
    for (int r = 0; r < 17; r++) {
        char s[57];
        for (int c = 0; c < 56; c++)
            s[c] = pc_style[r][c] == GA_CODE ? '#' : pc_style[r][c] ? '_' : '.';
        s[56] = 0;
        printf("%2d|%-56.56s|%s\n", r, pc_grid[r], s);
    }
}
static int desk_join(int n) { (void)n; pc_ev = fopen(getenv("WEB_EVENTS"), "r"); memset(pc_grid, ' ', sizeof pc_grid);
    for (int r = 0; r < 17; r++) pc_grid[r][56] = 0; return 0; }
static void desk_close() {}
static int win_new(const char *t, int x, int y, int w, int h) { (void)t; (void)x; (void)y; (void)w; (void)h; return 1; }
static void win_menu(int w, const char *m) { (void)w; (void)m; }
static int ctl_sgrid(int w, int x, int y, int c, int r) { (void)w; (void)x; (void)y; (void)c; (void)r; return 1; }
static int ctl_scroll(int w, int x, int y, int h) { (void)w; (void)x; (void)y; (void)h; return 2; }
static int ctl_label(int w, int x, int y, const char *t) { (void)w; (void)x; return y > 10 ? 3 : 4; (void)t; }
static int ctl_field(int w, int x, int y, int n, const char *t) { (void)w; (void)x; (void)y; (void)n; (void)t; return 5; }
static void win_show(int w) { (void)w; }
static void win_close(int w) { (void)w; }
static void win_keys(int w, int c) { (void)w; (void)c; }
static void ctl_text(int w, int c, const char *t) { (void)w; if (c == 3) snprintf(pc_status, sizeof pc_status, "%s", t);
    else if (c == 5) snprintf(pc_field, sizeof pc_field, "%s", t); }
static void grid_put(int w, int c, int r, int col, const char *t) { (void)w; (void)c;
    int n = strlen(t); if (n > 56 - col) n = 56 - col; memcpy(pc_grid[r] + col, t, n); memset(pc_style[r] + col, 0, n); }
static void grid_style(int w, int c, int r, int col, const char *a, int n) { (void)w; (void)c; memcpy(pc_style[r] + col, a, n); }
static void grid_cursor(int w, int c, int r, int col) { (void)w; (void)c; (void)r; (void)col; }
static void scroll_set(int w, int c, int top, int total, int shown) { (void)w; (void)c; (void)top; (void)total; (void)shown; }
static void desk_busy(int on) { (void)on; }
static int desk_event(struct DeskEvent *e, int ticks)
{
    char l[200];
    if (ticks == 0)                     /* while a page loads: no events */
        return 0;
    if (pc_n++)
        pc_dump("after the event");
    else
        pc_dump("first");
    memset(e, 0, sizeof *e);
    if (!pc_ev || !fgets(l, sizeof l, pc_ev))
        return -1;
    l[strcspn(l, "\n")] = 0;
    char *t = l + 2;
    if (l[0] == 'K') {
        e->kind = EV_KEY;
        int k = 0;
        for (; *t && k < 63; t++)
            if (t[0] == '\\' && t[1] == 'e') { e->text[k++] = 27; t++; }
            else if (t[0] == '\\' && t[1] == 'r') { e->text[k++] = 13; t++; }
            else e->text[k++] = *t;
    } else if (l[0] == 'G') {
        e->kind = EV_GRID;
        sscanf(t, "%d %d", &e->key, &e->col);
    } else if (l[0] == 'E') {
        e->kind = EV_ENTER;
        snprintf(e->text, sizeof e->text, "%s", t);
    } else if (l[0] == 'M') {
        e->kind = EV_MENU;
        sscanf(t, "%d %d", &e->ctl, &e->key);
    }
    printf("-- event: %s\n", l);
    return 1;
}
static int netinfo(char *b) { b[0] = 0; return 0; }
static int resolve(const char *n, char *a) { (void)n; (void)a; return -1; }
static int socket(int k) { (void)k; return -1; }
static int connect(int s, const char *a, int p) { (void)s; (void)a; (void)p; return -1; }
static void socktimeout(int s, int t) { (void)s; (void)t; }
static int sysinfo(int what, int k, char *b) { (void)what; (void)k; memset(b, 0, 64); b[5] = 0x10; return 0; }
#endif
