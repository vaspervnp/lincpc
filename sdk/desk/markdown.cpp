// markdown.cpp - Markdown: an editor of Markdown (.md) files on the desktop, with the page
// shown as it reads (plan item 95; V-OS's MARKDOWN on LinCPC)
//
//      deskmd [file]
//
//      on the PC:   tools/lcc.py sdk/desk/markdown.cpp -o DESKMD --pages 29
//
// The editor is Notepad's (edit.h), up to TMAX (2600) bytes: what the
// desktop and Files leave of the 127 pages that processes share (a program that does not fit there
// trades pages with the desktop at every message: seconds a page). CTRL+P (or View, Page) shows the page:
// the marks are gone and the text has the styles of a styled grid (desk.h ctl_sgrid):
//   # heading           pale yellow on blue, across the page    **strong** __strong__  blue
//   ## heading          blue, underlined                        *em* _em_              orange
//   ### heading and on  blue                                    `code`, ``` blocks ``` on orange
//   - * + items, 1. 1)  a bullet, wrapped under their text      [text](url), <url>     underlined
//   > a quote           a bar, orange                           --- *** ___            a rule
//   \* a mark as it is
// Each line of the file starts a line on the page (as V-OS's); a long one wraps at a space. The
// cursor keys and the scroll bar move the page, RETURN or CTRL+P go back to the text, at the line
// the page was at.
#ifdef ED_DOCX
enum { TMAX = 2400, COLS = 75, ROWS = 20 };     // (Document: docedit.cpp)
#define ED_FULL "The document is full (2400 bytes)"
#define ED_LONG "Too long: Document holds 2400 bytes of text"
#define ED_TITLE "Document"
#define ED_EXT "docx"
#else
enum { TMAX = 2600, COLS = 75, ROWS = 20 };
#define ED_FULL "The file is full (2600 bytes)"
#define ED_LONG "Too long: Markdown holds 2600 bytes"
#define ED_TITLE "Markdown"
#define ED_EXT "md"
#endif
#define ED_GREEK                        // (Greek letters a byte each: edit.h, plan item 116)
// The window's size is the user's (plan item 172): 56 columns of 17 lines as it comes, as many as
// fit the window after that (ED_COLS x ED_ROWS: the whole desktop), and the page wraps at its width.
#define DESK_SIZE
#define ED_SIZE
#define ED_C0 56
#define ED_R0 17
#define ED_PRINT ".md"
#include "edit.h"
#ifdef __LINCPC__
#pragma everypart status ctl_text ctl_label win_menu win_new printf puts_a desk_text desk_ctl
#endif

enum { LMAX = 200, OMAX = 120, CODE = 0x4000 };
int g_pv;                               // 1: the page is shown
int g_lrow[LMAX];                       // each line of the text: its first row on the page, + CODE
                                        // inside a block of code (```)
int g_nl, g_nrows;                      // lines (that have rows: LMAX at most), rows of the page
int g_ptop;                             // the page's first row shown
char g_out[OMAX + 1], g_oa[OMAX];       // a line laid out: its characters and their styles,
int g_on, g_ind;                        // how many; where its rows after the first start
int g_fill;                             // the style of a row's empty end (a heading's, code's)
int g_psum[ROWS];                       // the styles the desktop shows, summed, with g_shown's text
int g_pesc;

void put(int c, int a)
{
    if (g_on < OMAX) {
        g_out[g_on] = c;
        g_oa[g_on++] = a;
    }
}

void puts_a(const char *s, int a)
{
    while (*s)
        put(*s++, a);
}

int alnum(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

int pre(const char *s, const char *p)  // s starts with p
{
    while (*p)
        if (*s++ != *p++)
            return 0;
    return 1;
}

int find(const char *s, int from, int n, int c)        // c in s[from..n), or -1
{
    for (int i = from; i < n; i++)
        if (s[i] == c)
            return i;
    return -1;
}

int find2(const char *s, int from, int n, int c)       // cc in s[from..n), or -1
{
    for (int i = from; i + 1 < n; i++)
        if (s[i] == c && s[i + 1] == c)
            return i;
    return -1;
}

void putn(const char *s, int n, int a)   // n characters in one style (plan item 131: a character at
{                                       // a time through put was a third of a page's time)
    if (n > OMAX - g_on)
        n = OMAX - g_on;
    if (n <= 0)
        return;
    memcpy(g_out + g_on, s, n);
    memset(g_oa + g_on, a, n);
    g_on += n;
}

// the text of a line, s[0..n), with its marks: base is the style of its plain text
void inl(const char *s, int n, int base)
{
    int strong = 0, em = 0;
    for (int i = 0; i < n;) {
        int c = s[i] & 255;
        int a = strong ? GA_STRONG : em ? GA_EM : base;
        // Characters that mean nothing here, at once: up to the next \ ` * _ [ ! < or tab, found
        // by the library in one call (plan items 131 and 137: a space or a capital went through
        // all the questions below, 0.5 ms each)
        int run = memcspn(s + i, n - i, "\\`*_[!<\t");
        if (run) {
            if (run == 1)
                put(c, a);
            else
                putn(s + i, run, a);
            i += run;
            continue;
        }
        if (c == '\\' && i + 1 < n && strchr("\\`*_[]()#+-.!<>|", s[i + 1])) {
            put(s[i + 1], a);
            i += 2;
            continue;
        }
        if (c == '`') {                         // `code`
            int e = find(s, i + 1, n, '`');
            if (e > i) {
                putn(s + i + 1, e - i - 1, GA_CODE);
                i = e + 1;
                continue;
            }
        }
        if ((c == '*' || c == '_') && i + 1 < n && s[i + 1] == c
            && (strong || find2(s, i + 2, n, c) > i + 2)) {    // **strong**
            strong = !strong;
            i += 2;
            continue;
        }
        if (c == '*' || c == '_') {             // *em*: _ only at the edges of words
            int edge = c == '*' || (em ? i + 1 >= n || !alnum(s[i + 1]) : i == 0 || !alnum(s[i - 1]));
            if (edge && (em || (i + 1 < n && s[i + 1] != ' ' && find(s, i + 1, n, c) > i + 1))) {
                em = !em;
                i++;
                continue;
            }
        }
        if (c == '[' || (c == '!' && i + 1 < n && s[i + 1] == '[')) {     // [text](url), ![alt](url)
            int t = i + (c == '!' ? 2 : 1), e = find(s, t, n, ']');
            if (e > 0 && e + 1 < n && s[e + 1] == '(') {
                int u = find(s, e + 2, n, ')');
                if (u > 0) {
                    if (c == '!')
                        put('[', GA_EM);
                    putn(s + t, e - t, c == '!' ? GA_EM : GA_STRONG | GA_LINE);
                    if (c == '!')
                        put(']', GA_EM);
                    i = u + 1;
                    continue;
                }
            }
        }
        if (c == '<' && i + 4 < n && (pre(s + i + 1, "http") || pre(s + i + 1, "mailto"))) {
            int e = find(s, i + 1, n, '>');     // <url>
            if (e > 0) {
                putn(s + i + 1, e - i - 1, GA_STRONG | GA_LINE);
                i = e + 1;
                continue;
            }
        }
        put(c == 9 ? ' ' : c, a);
        i++;
    }
}

int rule(const char *s, int n)          // --- *** ___ (spaces between allowed)
{
    int k = 0, c = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] == ' ')
            continue;
        if (s[i] != '-' && s[i] != '*' && s[i] != '_')
            return 0;
        if (c && s[i] != c)
            return 0;
        c = s[i];
        k++;
    }
    return k >= 3;
}

// line `at` of the text laid out in g_out (code: inside ```): 0 when it is a fence, not shown
int lay(int at, int code)
{
    char *e = strchr(g_text + at, '\n');
    int n = e ? e - (g_text + at) : g_len - at;
    const char *s = g_text + at;
    g_on = g_ind = g_fill = 0;
    if (n >= 3 && pre(s, "```"))
        return 0;
    if (code) {                         // a block of code: as it is
        for (int i = 0; i < n; i++)
            put(s[i] == 9 ? ' ' : s[i], GA_CODE);
        g_fill = GA_CODE;
        return 1;
    }
    int sp = 0;
    while (sp < n && s[sp] == ' ')
        sp++;
    const char *t = s + sp;
    int m = n - sp;
    if (m > 0 && t[0] == '#') {         // # headings
        int h = 0;
        while (h < m && t[h] == '#')
            h++;
        if (h <= 6 && (h == m || t[h] == ' ')) {
            int b = h, e2 = m;
            while (b < m && t[b] == ' ')
                b++;
            while (e2 > b && (t[e2 - 1] == '#' || t[e2 - 1] == ' '))
                e2--;
            if (h == 1) {
                put(' ', GA_HEAD);
                inl(t + b, e2 - b, GA_HEAD);
                for (int i = 0; i < g_on; i++)
                    g_oa[i] = GA_HEAD;
                g_fill = GA_HEAD;
                g_ind = 1;
            } else {
                inl(t + b, e2 - b, GA_STRONG);
                for (int i = 0; i < g_on; i++)
                    g_oa[i] = h == 2 ? GA_STRONG | GA_LINE : GA_STRONG;
            }
            return 1;
        }
    }
    if (rule(t, m)) {
        for (int i = 0; i < ED_COLS; i++)
            put('-', GA_EM);
        return 1;
    }
    for (int i = 0; i < sp; i++)
        put(' ', 0);
    if (m > 0 && t[0] == '>') {         // > a quote
        int b = 1;
        if (b < m && t[b] == ' ')
            b++;
        puts_a("| ", GA_STRONG);
        g_ind = g_on;
        inl(t + b, m - b, GA_EM);
        return 1;
    }
    if (m > 1 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') {     // - items
        puts_a("o ", GA_STRONG);
        g_ind = g_on;
        inl(t + 2, m - 2, 0);
        return 1;
    }
    int d = 0;
    while (d < m && t[d] >= '0' && t[d] <= '9')
        d++;
    if (d > 0 && d < 4 && d + 1 < m && (t[d] == '.' || t[d] == ')') && t[d + 1] == ' ') {   // 1. items
        for (int i = 0; i <= d; i++)
            put(t[i], GA_STRONG);
        put(' ', 0);
        g_ind = g_on;
        inl(t + d + 2, m - d - 2, 0);
        return 1;
    }
    inl(t, m, 0);
    return 1;
}

// the row of g_out from `at`: where it ends (*end), where the next starts
int wrap(int at, int *end)
{
    int w = at == 0 ? ED_COLS : ED_COLS - g_ind;
    if (w < 8)
        w = ED_COLS;
    if (g_on - at <= w) {
        *end = g_on;
        return g_on;
    }
    for (int i = at + w; i > at; i--)
        if (g_out[i] == ' ') {
            *end = i;
            return i + 1;
        }
    *end = at + w;
    return at + w;
}

int rows_of()                           // the rows the laid-out line takes
{
    int n = 1, e;
    for (int at = wrap(0, &e); at < g_on; at = wrap(at, &e))
        n++;
    return n;
}

void layout()                           // where each line of the text goes on the page
{
    int at = 0, code = 0;
    g_nl = g_nrows = 0;
    while (g_nl < LMAX) {
        g_lrow[g_nl] = g_nrows | (code ? CODE : 0);
        int shown = lay(at, code);
        if (!shown)
            code = !code;
        else
            g_nrows += rows_of();
        g_nl++;
        char *e = strchr(g_text + at, '\n');
        if (!e)
            break;
        at = e - g_text + 1;
    }
}

void pv_show()                          // the rows of the page that changed
{
    if (g_ptop > g_nrows - ED_ROWS)
        g_ptop = g_nrows - ED_ROWS;
    if (g_ptop < 0)
        g_ptop = 0;
    int li = 0;
    while (li + 1 < g_nl && (g_lrow[li + 1] & ~CODE) <= g_ptop)
        li++;
    int r = 0, skip = g_ptop - (g_lrow[li] & ~CODE), lat = line_start(li);
    char t[COLS + 1], a[COLS];
    while (r < ED_ROWS) {
        int at = 0, e = 0, next = 0, more = 0;
        int here = lat;                 // (the line after it)
        if (li < g_nl) {
            char *nl = strchr(g_text + lat, '\n');
            lat = nl ? nl - g_text + 1 : g_len;
        }
        if (li < g_nl && !lay(here, g_lrow[li] & CODE)) {      // a fence: no row
            li++;
            continue;
        }
        if (li < g_nl) {
            more = 1;
            for (int k = 0; k <= skip; k++) {
                at = next;
                next = wrap(at, &e);
            }
        }
        for (;;) {
            memset(t, ' ', ED_COLS);
            memset(a, more ? g_fill : 0, ED_COLS);
            t[ED_COLS] = 0;
            if (more) {
                int c = at > 0 ? g_ind : 0;
                if (c && g_fill)
                    memset(a, g_fill, c);
                int k = e - at < ED_COLS - c ? e - at : ED_COLS - c;     // (memcpy, and the library's
                if (k > 0) {                    // sum below: the two loops of C here were a third
                    memcpy(t + c, g_out + at, k);       // of a page's time, plan item 131)
                    memcpy(a + c, g_oa + at, k);
                }
            }
            int sum = memrun(a, ED_COLS, 0, 0) < ED_COLS ? memsum(a, ED_COLS) | 0x4000 : 0;      // (0: none)
            if (strcmp(t, g_shown[r]) || sum != g_psum[r]) {
                strcpy(g_shown[r], t);
                g_psum[r] = sum;
                ed_putrow(r, 0, t);
                if (sum)                // (grid_put made the row plain)
                    grid_style(g_win, g_grid, r, 0, a, ED_COLS);
            }
            r++;
            if (!more || next >= g_on || r >= ED_ROWS)
                break;
            at = next;
            next = wrap(at, &e);
        }
        skip = 0;
        li++;
    }
    if (g_nrows != g_blines || g_ptop != g_btop) {
        g_blines = g_nrows;
        g_btop = g_ptop;
        scroll_set(g_win, g_bar, g_ptop, g_nrows, ED_ROWS);
    }
}

void pv_on(int on)                      // the page, or the text again
{
    g_pv = on;
    g_anc = -1;                         // (nothing is selected any more)
    ed_redraw();
    memset(g_psum, 0, sizeof(g_psum));
    int col, line = cur_line(&col);
    if (on) {
        desk_busy(1);
        layout();
        g_ptop = line < g_nl ? g_lrow[line] & ~CODE : g_nrows;
        grid_cursor(g_win, g_grid, -1, 0);
        status("The page: RETURN or CTRL+P to edit");
        pv_show();
        desk_busy(0);
        return;
    }
    int li = 0;                         // the text, at the line the page was at
    while (li + 1 < g_nl && (g_lrow[li + 1] & ~CODE) <= g_ptop)
        li++;
    if (li < line || li >= line + ED_ROWS) {
        g_cur = line_start(li);
        g_top = li;
    }
    status(g_changed ? "Changed: CTRL+S or File, Save" : "");
    show();
}

// The page in a window of another width: laid out for it, from the line of the text that was
// at its top
void pv_size()
{
    int li = 0;
    while (li + 1 < g_nl && (g_lrow[li + 1] & ~CODE) <= g_ptop)
        li++;
    memset(g_psum, 0, sizeof(g_psum));
    desk_busy(1);
    layout();
    g_ptop = li < g_nl ? g_lrow[li] & ~CODE : g_nrows;
    grid_cursor(g_win, g_grid, -1, 0);
    pv_show();
    desk_busy(0);
}

void pv_key(int c)
{
    if (g_pesc == 1) {
        g_pesc = c == '[' ? 2 : 0;
        return;
    }
    if (g_pesc == 2) {
        g_pesc = 0;
        if (c == 'A')
            g_ptop--;
        else if (c == 'B')
            g_ptop++;
        else if (c == 'D')
            g_ptop -= ED_ROWS - 1;
        else if (c == 'C')
            g_ptop += ED_ROWS - 1;
        return;
    }
    if (c == 27)
        g_pesc = 1;
    else if (c == 13 || c == 10 || c == 16)
        pv_on(0);
    else if (c == ' ')
        g_ptop += ED_ROWS - 1;
}

int main(int argc, char **argv)
{
    if (desk_join(4) < 0) {             // (a page is some 20 messages: room for 16 at once)
        printf("%s: no desktop runs (startx)\n", argv[0]);
        return 1;
    }
#ifdef ED_DOCX
    strcpy(g_md, "/tmp/doc");
    itoa(getpid(), g_md + 8);
    strcat(g_md, ".md");
#endif
    g_win = win_new(ED_TITLE, 6, 8, ED_C0 + 5, 14 + ED_R0 * 7 + 11);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_select(g_win);                  // (the mouse held over the text selects: edit.h)
    win_menu(g_win, "File|New|Open|Save|Save as|Print|Quit");
    win_menu(g_win, ED_MENU);
    win_menu(g_win, "View|Text|Page (CTRL+P)");
    g_grid = ctl_sgrid(g_win, 1, 14, ED_C0, ED_R0);
    g_bar = ctl_scroll(g_win, ED_C0 + 2, 14, ED_R0 * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ED_R0 * 7 + 2, "");
    if (argc > 1) {
        set_path(argv[1]);
        ed_named();
        load(g_path);
    }
#ifdef ED_DOCX
    if (g_len) {                        // a document opens as it reads
        win_show(g_win);
        pv_on(1);
    } else
#endif
    {
        show();
        win_show(g_win);                // (with its text: drawn once)
    }
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            ed_shift = e.ctl;           // (SHIFT with a cursor key selects)
            for (char *p = e.text; *p && !g_quit; p++) {
                int c = *p & 255;
                if (g_pv)
                    pv_key(c);
                else if (c == 16 && !g_esc)     // CTRL+P: the page
                    pv_on(1);
                else
                    ed_key(c);
            }
            if (g_pv)
                pv_show();
            else
                show();
        } else if (e.kind == EV_GRID) {         // a click: the cursor goes there (on the page: the text)
            if (g_pv)
                pv_on(0);
            else {
                ed_click(e.key, e.col);
                show();
            }
        } else if (e.kind == EV_DRAG) {         // the button held: selected from the click to there
            if (!g_pv) {
                ed_drag(e.key, e.col);
                show();
            }
        } else if (e.kind == EV_SCROLL) {
            if (g_pv) {
                g_ptop += e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1
                          : e.key == SCROLL_PAGEUP ? -(ED_ROWS - 1) : ED_ROWS - 1;
                pv_show();
            } else if (ed_scroll(e.key))
                show();
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 2) {                   // View: Text, Page
                if (e.key == 1 && !g_pv)
                    pv_on(1);
                else if (e.key == 0 && g_pv)
                    pv_on(0);
            } else if (e.ctl == 1) {            // Edit (in the text: the page goes back to it)
                if (g_pv)
                    pv_on(0);
                ed_edit(e.key);
                show();
            } else {
                if (g_pv && e.key < 2)          // New and Open: in the text
                    pv_on(0);
                ed_file(e.key);
                if (g_pv)
                    pv_show();
                else
                    show();
            }
        } else if (e.kind == EV_SIZE) {         // the user gave the window another size
            ed_place(e.ctl, e.key);
            if (g_pv)
                pv_size();
            else
                show();
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    return 0;
}
