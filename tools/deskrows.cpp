// deskrows.cpp - what a row of a styled grid costs the desktop: tools/deskprof.py's scenario `rows`
// (plan item 168). A window with a styled grid of 56 x 24; every key fills all its rows again, with
// one of two pages of text in every style, so that each row changes: desk's time for a key, by 24,
// is a row's.
//
//      tools/lcc.py tools/deskrows.cpp -o build/desk/DESKROWS --pages 8      (deskprof does it)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <desk.h>

enum { COLS = 56, ROWS = 24 };
const char *g_text[4] = {
    "The quick brown fox jumps over the lazy dog, 0123456789.",
    "  a line with words in it and a link to another page",
    "PRINT \"sprites\"; x, y: GOTO 100 : REM code in a line",
    "Heading of a part",
};

int main()
{
    if (desk_open() < 0) {
        printf("deskrows: no desktop runs (startx)\n");
        return 1;
    }
    int w = win_new("Rows", 16, 30, COLS + 2, 12 + ROWS * 7 + 2);
    int g = ctl_sgrid(w, 1, 1, COLS, ROWS);
    win_show(w);
    struct DeskEvent e;
    char t[COLS + 1], st[COLS];
    int page = 0;
    while (desk_event(&e, -1) > 0) {
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind != EV_KEY)
            continue;
        page ^= 1;
        for (int r = 0; r < ROWS; r++) {
            int k = (r + page) & 3;
            int n = strlen(g_text[k]);
            memset(t, ' ', COLS);                   // (the whole row: nothing of the last page stays)
            memcpy(t, g_text[k], n);
            t[COLS] = 0;
            t[0] = page ? 'A' + r : 'a' + r;        // (a row never as it was)
            memset(st, GA_PLAIN, COLS);
            if (k == 0) {                           // words strong and em, as a page of Markdown has them
                memset(st + 4, GA_STRONG, 5);
                memset(st + 16, GA_EM, 3);
                memset(st + 35, GA_STRONG, 4);
            } else if (k == 1) {                    // a link: underlined
                memset(st + 2, GA_EM, 6);
                memset(st + 30, GA_STRONG | GA_LINE, 4);
                memset(st + 38, GA_STRONG | GA_LINE, 12);
            } else if (k == 2)                      // code
                memset(st, GA_CODE, n);
            else
                memset(st, GA_HEAD, COLS);
            grid_put(w, g, r, 0, t);
            grid_style(w, g, r, 0, st, COLS);
        }
    }
    win_close(w);
    desk_close();
    return 0;
}
