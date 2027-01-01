// calc.cpp - Spreadsheet: a sheet of cells on the desktop, opened and saved as .xlsx
// (plan item 96)
//
//      deskcalc [file.xlsx]
//
//      on the PC:   tools/lcc.py sdk/desk/calc.cpp -o DESKCALC -I build/desk --pages 41 --small
//
// The sheet has columns A to Z and rows 1 to 250, NC cells at most, their text together up to
// POOL bytes. A cell holds what was typed into it: a number (12.5, -3, 1E6), a formula (=B2*C2,
// =SUM(A1:A9)/2) or text ('12 is the text 12). Formulas know + - * / ^, parentheses, references
// (A1, $A$1) and SUM, AVERAGE, MIN, MAX, COUNT over ranges (A1:C3), ABS, INT, ROUND(x, n), SQRT;
// a formula of a workbook that uses more shows the value the workbook kept for it. Errors as Excel
// writes them: #DIV/0!, #VALUE!, #REF!, #NAME?, #NUM!, and #CYCLE! for a formula that needs itself.
// Numbers are floats (six to seven digits).
//
// The window: the cell's name and what it holds on the top line, the columns' letters, 16 rows of
// 7 columns. The keys: the cursor keys and TAB move; typing replaces what the cell holds, RETURN
// puts it in and goes down (an arrow: in, and there), ESC leaves it as it was; RETURN on a cell
// edits what it holds (the arrows left and right then move in it); DEL or CLR on a cell empties
// it; CTRL+C and CTRL+V copy a cell and put it elsewhere, its references moved as far (not those
// with $); CTRL+S saves. A click chooses a cell, or edits on the top line; the button held, or SHIFT
// and an arrow, choose more cells: for a chart (chart.h), or to empty them. Open and save go through
// xlsx (xlsx.cpp), which runs while this waits: it reads the first sheet of a workbook and writes
// one of a sheet; a name without an extension gets .xlsx.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#define DESK_SELECT                     // (EV_DRAG: more cells than one; a chart moved)
#define DESK_DRAW                       // (the charts' pictures)
#include <desk.h>
#include <deskdraw.h>
#include "filedlg.h"
#ifdef __LINCPC__
#pragma everypart status ctl_text ctl_label win_menu win_new desk_text desk_ctl
// (--small, or the program is two files; but not what runs for every cell and every letter)
#pragma speed show put_row fmt digits find cell shown ch_text ch_glyph ch_line ch_disc pix_rect pix_box prim value
#endif

// The window's size is the user's (plan item 172): 7 columns of the sheet and 16 rows as it comes
// (VC0, R0), as many as fit the window after that: g_vcol columns (g_cols of the grid), g_vrow rows
// under the two lines at the top (g_rows of the grid), up to VCOL and VROW, the whole desktop.
enum { NCOL = 26, NROW = 250, NC = 200, POOL = 2000, CW = 9, VCOL = 8, HW = 3,
       COLS = HW + CW * VCOL, ROWS = 20, VROW = ROWS - 2, LMAX = 120,
       VC0 = 7, C0 = HW + CW * VC0, R0 = 18 };
int g_vcol = VC0, g_cols = C0, g_rows = R0, g_vrow = R0 - 2;
enum { K_TEXT = 1, K_NUM, K_FORM };
enum { S_DONE = 4, S_BUSY = 8 };        // g_st: the kind, and a formula's state; its error << 4
enum { E_DIV = 1, E_VALUE, E_REF, E_NAME, E_NUM, E_CYCLE };

// ---------------------------------------------------------------- the cells
int g_key[NC];                          // row << 5 | col (from 0), in order
int g_off[NC];                          // where its text is in g_pool: what was typed, a 0, the
                                        // value a workbook kept for a formula, a 0
float g_val[NC];
char g_st[NC];
int g_nc, g_used;
char g_pool[POOL];
int g_changed, g_quit, g_lost;

int find(int key, int *at)              // the cell of key, or -1; *at where it is or would go
{
    int lo = 0, hi = g_nc;
    while (lo < hi) {
        int m = (lo + hi) >> 1;
        if (g_key[m] < key)
            lo = m + 1;
        else
            hi = m;
    }
    *at = lo;
    return lo < g_nc && g_key[lo] == key ? lo : -1;
}

int cell(int row, int col)
{
    int at;
    return find(row << 5 | col, &at);
}

const char *input(int i)
{
    return g_pool + g_off[i];
}

const char *kept(int i)
{
    return g_pool + g_off[i] + strlen(g_pool + g_off[i]) + 1;
}

int number(const char *s)               // the whole of s is a number
{
    const char *p = s;
    if (*p == '-' || *p == '+')
        p++;
    int d = 0;
    while (*p >= '0' && *p <= '9')
        p++, d++;
    if (*p == '.')
        for (p++; *p >= '0' && *p <= '9'; p++)
            d++;
    if (!d)
        return 0;
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '-' || *p == '+')
            p++;
        if (*p < '0' || *p > '9')
            return 0;
        while (*p >= '0' && *p <= '9')
            p++;
    }
    return !*p;
}

// what cell (row, col) holds: s (empty: nothing), and for a formula the value a workbook kept
// (k). 0, or -1 when there is no room.
int g_look;                             // a cell changed: is it one of a chart's? (ch_all)
int g_all = 1;                          // what the cells show may have changed: show() builds every
                                        // row (0: only the rows of the cell chosen, before and now)
int set(int row, int col, const char *s, const char *k)
{
    g_all = 1;
    int at, i = find(row << 5 | col, &at);
    int need = *s ? strlen(s) + strlen(k) + 2 : 0;
    int have = i >= 0 ? strlen(input(i)) + strlen(kept(i)) + 2 : 0;
    if (need && i < 0 && g_nc == NC)
        return -1;
    if (g_used + need - have > POOL)
        return -1;
    int off = i >= 0 ? g_off[i] : at < g_nc ? g_off[at] : g_used;
    memmove(g_pool + off + need, g_pool + off + have, g_used - off - have);
    g_used += need - have;
    for (int j = i >= 0 ? i + 1 : at; j < g_nc; j++)
        g_off[j] += need - have;
    if (!need) {
        if (i >= 0) {                   // emptied
            g_nc--;
            for (int j = i; j < g_nc; j++) {
                g_key[j] = g_key[j + 1];
                g_off[j] = g_off[j + 1];
                g_val[j] = g_val[j + 1];
                g_st[j] = g_st[j + 1];
            }
        }
        return 0;
    }
    if (i < 0) {                        // a new one
        for (int j = g_nc; j > at; j--) {
            g_key[j] = g_key[j - 1];
            g_off[j] = g_off[j - 1];
            g_val[j] = g_val[j - 1];
            g_st[j] = g_st[j - 1];
        }
        g_nc++;
        i = at;
        g_key[i] = row << 5 | col;
        g_off[i] = off;
    }
    strcpy(g_pool + off, s);
    strcpy(g_pool + off + strlen(s) + 1, k);
    g_val[i] = 0;
    if (*s == '=')
        g_st[i] = K_FORM;
    else if (number(s)) {
        g_st[i] = K_NUM;
        g_val[i] = atof(s);
    } else
        g_st[i] = K_TEXT;
    return 0;
}

// ---------------------------------------------------------------- formulas
const char *g_p;                        // where the formula is read
int g_err;
float eval_cell(int i);
float expr();

void sp()
{
    while (*g_p == ' ')
        g_p++;
}

int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

// a reference at g_p (A1, $B$12): 1 and its row and column, else 0 and g_p as it was
int ref(int *row, int *col)
{
    const char *p = g_p;
    if (*p == '$')
        p++;
    int c = 0, n = 0;
    while (upper(*p) >= 'A' && upper(*p) <= 'Z' && n < 3)
        c = c * 26 + upper(*p++) - 'A' + 1, n++;
    if (*p == '$')
        p++;
    if (!n || *p < '1' || *p > '9')
        return 0;
    int r = 0;
    while (*p >= '0' && *p <= '9' && r < 10000)
        r = r * 10 + *p++ - '0';
    if ((upper(*p) >= 'A' && upper(*p) <= 'Z') || *p == '(' || (*p >= '0' && *p <= '9'))
        return 0;
    g_p = p;
    *row = r - 1;
    *col = c - 1;
    return 1;
}

float value(int row, int col, int sum)  // a cell's number (text: #VALUE!, or 0 in a sum)
{
    if (row >= NROW || col >= NCOL) {
        g_err = g_err ? g_err : E_REF;
        return 0;
    }
    int i = cell(row, col);
    if (i < 0)
        return 0;
    int k = g_st[i] & 3;
    if (k == K_TEXT) {
        if (!sum && !g_err)
            g_err = E_VALUE;
        return 0;
    }
    float v = k == K_FORM ? eval_cell(i) : g_val[i];
    if (g_st[i] >> 4 && !g_err)
        g_err = g_st[i] >> 4;
    return v;
}

float g_sum, g_min, g_max;              // what a function of ranges has seen
int g_count;

void see(float v)
{
    if (!g_count || v < g_min)
        g_min = v;
    if (!g_count || v > g_max)
        g_max = v;
    g_sum += v;
    g_count++;
}

void args()                             // a function's arguments, ranges or not, into g_sum ...
{
    g_sum = g_min = g_max = 0;
    g_count = 0;
    for (;;) {
        sp();
        int r1, c1, r2, c2;
        const char *was = g_p;
        if (ref(&r1, &c1)) {
            sp();
            if (*g_p == ':') {
                g_p++;
                sp();
                if (!ref(&r2, &c2)) {
                    g_err = E_REF;
                    return;
                }
                if (r2 < r1) {
                    int t = r1;
                    r1 = r2;
                    r2 = t;
                }
                if (c2 < c1) {
                    int t = c1;
                    c1 = c2;
                    c2 = t;
                }
                if (r2 >= NROW || c2 >= NCOL) {
                    g_err = E_REF;
                    return;
                }
                int at;
                find(r1 << 5 | c1, &at);
                for (int i = at; i < g_nc && g_key[i] <= (r2 << 5 | c2); i++) {
                    int c = g_key[i] & 31;
                    if (c >= c1 && c <= c2 && (g_st[i] & 3) != K_TEXT)
                        see(value(g_key[i] >> 5, c, 1));
                }
            } else if (*g_p == ',' || *g_p == ')') {
                int i = cell(r1, c1);   // one cell: its text is not counted
                if (r1 >= NROW || c1 >= NCOL)
                    g_err = E_REF;
                else if (i >= 0 && (g_st[i] & 3) != K_TEXT)
                    see(value(r1, c1, 1));
            } else {
                g_p = was;
                see(expr());
            }
        } else if (*g_p != ')')
            see(expr());
        sp();
        if (*g_p == ',') {
            g_p++;
            continue;
        }
        if (*g_p == ')')
            g_p++;
        else if (!g_err)
            g_err = E_VALUE;
        return;
    }
}

int is(const char *name, const char *f)
{
    return !strcmp(name, f);
}

float roundto(float x, int n)
{
    float m = 1;
    for (int i = 0; i < n && i < 7; i++)
        m = m * 10;
    float v = (x < 0 ? -x : x) * m + 0.5;
    v = (float)(long)v / m;
    return x < 0 ? -v : v;
}

float prim()
{
    sp();
    int c = *g_p;
    if (c == '(') {
        g_p++;
        float v = expr();
        sp();
        if (*g_p == ')')
            g_p++;
        else if (!g_err)
            g_err = E_VALUE;
        return v;
    }
    if (c == '-') {
        g_p++;
        return -prim();
    }
    if (c == '+') {
        g_p++;
        return prim();
    }
    if ((c >= '0' && c <= '9') || c == '.') {
        char b[24];
        int n = 0;
        while (n < 23 && ((*g_p >= '0' && *g_p <= '9') || *g_p == '.'))
            b[n++] = *g_p++;
        if (upper(*g_p) == 'E' && n < 21) {
            b[n++] = *g_p++;
            if (*g_p == '-' || *g_p == '+')
                b[n++] = *g_p++;
            while (n < 23 && *g_p >= '0' && *g_p <= '9')
                b[n++] = *g_p++;
        }
        b[n] = 0;
        return atof(b);
    }
    int r, col;
    if (ref(&r, &col)) {
        sp();
        if (*g_p == ':' && !g_err)      // a range where a number is wanted
            g_err = E_VALUE;
        return value(r, col, 0);
    }
    char name[10];
    int n = 0;
    while ((upper(*g_p) >= 'A' && upper(*g_p) <= 'Z') || (*g_p >= '0' && *g_p <= '9') || *g_p == '.')
        if (n < 9)
            name[n++] = upper(*g_p++);
        else
            g_p++;
    name[n] = 0;
    sp();
    if (!n || *g_p != '(') {
        if (!g_err)
            g_err = n ? E_NAME : E_VALUE;
        return 0;
    }
    g_p++;
    if (is(name, "SUM") || is(name, "AVERAGE") || is(name, "MIN") || is(name, "MAX") || is(name, "COUNT")) {
        args();
        if (name[0] == 'S')
            return g_sum;
        if (name[0] == 'C')
            return g_count;
        if (name[1] == 'I')
            return g_min;
        if (name[1] == 'A')
            return g_max;
        if (!g_count) {
            if (!g_err)
                g_err = E_DIV;
            return 0;
        }
        return g_sum / g_count;
    }
    float x = expr(), y = 0;
    sp();
    if (*g_p == ',') {
        g_p++;
        y = expr();
        sp();
    }
    if (*g_p == ')')
        g_p++;
    else if (!g_err)
        g_err = E_VALUE;
    if (is(name, "ABS"))
        return x < 0 ? -x : x;
    if (is(name, "INT")) {
        float t = (float)(long)x;
        return t > x ? t - 1 : t;
    }
    if (is(name, "ROUND"))
        return roundto(x, (int)y);
    if (is(name, "SQRT")) {
        if (x < 0 && !g_err)
            g_err = E_NUM;
        return x < 0 ? 0 : sqrt(x);
    }
    if (!g_err)
        g_err = E_NAME;
    return 0;
}

float power()
{
    float v = prim();
    sp();
    while (*g_p == '^') {
        g_p++;
        float e = prim();
        int n = (int)e;
        if ((float)n != e || n > 99 || n < -99) {
            if (!g_err)
                g_err = E_NUM;
            return 0;
        }
        float r = 1;
        for (int i = n < 0 ? -n : n; i > 0; i--)
            r = r * v;
        if (n < 0) {
            if (r == 0) {
                if (!g_err)
                    g_err = E_DIV;
                return 0;
            }
            r = 1 / r;
        }
        v = r;
        sp();
    }
    return v;
}

float term()
{
    float v = power();
    for (;;) {
        sp();
        if (*g_p == '*') {
            g_p++;
            v = v * power();
        } else if (*g_p == '/') {
            g_p++;
            float d = power();
            if (d == 0) {
                if (!g_err)
                    g_err = E_DIV;
                v = 0;
            } else
                v = v / d;
        } else
            return v;
    }
}

float expr()
{
    float v = term();
    for (;;) {
        sp();
        if (*g_p == '+') {
            g_p++;
            v = v + term();
        } else if (*g_p == '-') {
            g_p++;
            v = v - term();
        } else
            return v;
    }
}

float eval_cell(int i)                  // a formula's value, worked out once a round
{
    if (g_st[i] & S_DONE)
        return g_val[i];
    if (g_st[i] & S_BUSY) {
        g_st[i] = (g_st[i] & 15) | E_CYCLE << 4;
        return 0;
    }
    const char *p = g_p;                // (this is in the middle of another formula, maybe)
    int e = g_err;
    g_st[i] = (g_st[i] & 3) | S_BUSY;
    g_p = input(i) + 1;
    g_err = 0;
    float v = expr();
    sp();
    if (*g_p && !g_err)
        g_err = E_VALUE;
    if (g_st[i] >> 4)                   // (a cycle came back here)
        g_err = g_st[i] >> 4;
    g_val[i] = g_err ? 0 : v;
    g_st[i] = (g_st[i] & 3) | S_DONE | g_err << 4;
    g_p = p;
    g_err = e;
    return g_val[i];
}

void recalc()
{
    g_all = g_look = 1;
    for (int i = 0; i < g_nc; i++)
        if ((g_st[i] & 3) == K_FORM)
            g_st[i] = K_FORM;
    for (int i = 0; i < g_nc; i++)
        if ((g_st[i] & 3) == K_FORM)
            eval_cell(i);
}

// ---------------------------------------------------------------- text of values
char *digits(long n, char *s)           // n >= 0 in decimal; the end
{
    char b[12];
    int k = 0;
    while (n > 32767) {
        b[k++] = '0' + (int)(n % 10);
        n = n / 10;
    }
    int m = (int)n;                     // (a row's number, at every row shown: divided as a long
    do {                                // it was 2.5 ms each)
        b[k++] = '0' + m % 10;
        m = m / 10;
    } while (m);
    while (k)
        *s++ = b[--k];
    *s = 0;
    return s;
}

// v as text of w characters at most (7 digits that count at most): 12, -3.5, 0.125, 1.5E+09
void fmt(float v, char *s, int w)
{
    char *p = s;
    if (v > -32767 && v < 32767) {      // (a whole number, as most are: 3 ms, not 14)
        int k = (int)v;
        if (v == k) {
            if (k < 0) {
                *p++ = '-';
                k = -k;
            }
            digits(k, p);
            return;
        }
    }
    if (v < 0) {
        *p++ = '-';
        v = -v;
        w--;
    }
    if (v != 0 && (v >= 9999999.5 || v < 0.0001)) {
        int e = 0;
        while (v >= 10) {
            v = v / 10;
            e++;
        }
        while (v < 1) {
            v = v * 10;
            e--;
        }
        int d = w - 6;                  // d.ddE+ee
        if (d > 5)
            d = 5;
        v = roundto(v, d < 0 ? 0 : d);
        if (v >= 10) {
            v = v / 10;
            e++;
        }
        fmt(v, p, d > 0 ? d + 2 : 1);
        p += strlen(p);
        *p++ = 'E';
        *p++ = e < 0 ? '-' : '+';
        if (e < 0)
            e = -e;
        *p++ = '0' + e / 10;
        *p++ = '0' + e % 10;
        *p = 0;
        return;
    }
    long ip = (long)v;
    int n = 1;
    for (long t = ip; t >= 10; t = t / 10)
        n++;
    int d = w - n - 1;                  // digits after the point
    if (d > 7 - n)
        d = 7 - n;
    if (d < 0)
        d = 0;
    float m = 1;
    for (int i = 0; i < d; i++)
        m = m * 10;
    long all = (long)(v * m + 0.5);     // the number in units of 10^-d
    long mm = (long)m;
    ip = all / mm;
    long fr = all % mm;
    p = digits(ip, p);
    if (fr) {
        *p++ = '.';
        for (long t = mm / 10; t; t = t / 10) {
            *p++ = '0' + (int)(fr / t);
            fr = fr % t;
        }
        while (p[-1] == '0')
            p--;
        *p = 0;
    }
}

const char *c_err[7] = { "", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?", "#NUM!", "#CYCLE!" };

// what cell i shows, into s (w characters at most); 1 when it is a number (to the right)
int shown(int i, char *s, int w)
{
    int k = g_st[i] & 3, e = g_st[i] >> 4;
    const char *t = input(i);
    if (k == K_FORM && e == E_NAME && *kept(i))         // the workbook's value for what is not known here
        t = kept(i);
    else if (k == K_FORM && e) {
        strcpy(s, c_err[e]);
        return 1;
    } else if (k != K_TEXT) {
        fmt(g_val[i], s, w);
        return 1;
    }
    if (*t == '\'')
        t++;
    int n = strlen(t);
    if (n > LMAX)
        n = LMAX;
    memcpy(s, t, n);
    s[n] = 0;
    return number(s);
}

// ---------------------------------------------------------------- the window
int g_win, g_grid, g_name, g_status, g_bar;
int g_row, g_col;                       // the cell chosen
int g_r2, g_c2;                         // with all up to this one
int g_ch = -1, g_mode = 1;              // the chart chosen (chart.h); the desktop's mode
void ch_range(char *s);
int ch_retype(const char *s);
void ch_get(char *line);
int ch_put(int k, char *line);
void ch_drop(int k);
void ch_shift(int dr, int dc);
void ch_pick(int k);
int g_top, g_left;                      // the first row and column shown
// what each row of the grid shows, its text and its styles, as they were sent: a row is sent again
// when it differs (memcmp). Sums of the rows were kept here before (memsum), and two texts can have
// one sum: 12 and 24 had, and a SUM that went from one to the other stayed as it was (plan item 152)
char g_shown[ROWS][2 * COLS];
char g_known[ROWS];                     // 0: not known, the row is sent
int g_btop = -1;
char u_buf[256];                        // (a file's bytes; a text on its way)
int g_srow, g_stop = -1, g_sleft;       // the cell's row, the first row and column at the last show()
int g_edit;                             // 0, 1 typing anew (the arrows put it in), 2 editing (they move)
char g_eb[LMAX + 1];
int g_ep;                               // the cursor in g_eb
int g_ecur = -1;                        // where the grid's cursor is
char g_clip[LMAX + 1];
int g_crow = -1, g_ccol;
char g_path[64];
int g_naming;
char g_tmp[3][20];                      // the cells for xlsx, its errors

void status(const char *s)
{
    ctl_text(g_win, g_status, s);
}

void cell_name(int row, int col, char *s)
{
    *s++ = 'A' + col;
    digits(row + 1, s);
}

// Greek (plan item 116): a sheet whose characters past ASCII are all Greek letters (UTF-8, U+0386 to
// 03CE) keeps each as one byte, 0x80 and the low bits of U+0380 + it, so that cells count their
// characters as before; UTF-8 again in the file and on the screen. Another byte past ASCII: the
// sheet as its bytes, as before (g_greek 0).
int g_greek = 1;

int greek_in(char *s)                   // s so, in place: its length
{
    int j = 0;
    for (int i = 0; s[i]; i++) {
        int c = s[i] & 255;
        if (c >= 0xC0 && g_greek && (s[i + 1] & 0xC0) == 0x80) {
            int cp = (c & 31) << 6 | (s[++i] & 63);
            c = 0x80 | (cp & 0x7F);
        }
        s[j++] = c;
    }
    s[j] = 0;
    return j;
}

int greek_out(const char *s, int n, char *to)   // n bytes of s as UTF-8 into to: its length
{
    int j = 0;
    for (int i = 0; i < n; i++) {
        int c = s[i] & 255;
        if (c >= 128 && g_greek) {
            int cp = 0x380 | (c & 0x7F);
            to[j++] = 0xC0 | (cp >> 6);
            to[j++] = 0x80 | (cp & 63);
        } else
            to[j++] = c;
    }
    return j;
}

void put_row(int r, char *t, char *a)   // a row of the grid, if it changed
{
    // (the library's memcmp: loops of C over the 18 rows took a second at every key, plan item 148)
    char *was = g_shown[r];
    int same = g_known[r] && !memcmp(t, was, g_cols);
    if (same && !memcmp(a, was + g_cols, g_cols))
        return;
    g_known[r] = 1;
    memcpy(was, t, g_cols);
    memcpy(was + g_cols, a, g_cols);
    if (same) {                         // the text as it was: its styles alone, one message of three
        grid_restyle(g_win, g_grid, r, 0, a, g_cols);
        return;
    }
    t[g_cols] = 0;
    char piece[56];                     // (a message takes 55 bytes: whole characters, UTF-8)
    if (memrun(t, g_cols, 0, 127) == g_cols)    // ASCII alone: the pieces as they are
        for (int col = 0; col < g_cols; col += 55) {
            int n = g_cols - col < 55 ? g_cols - col : 55;
            memcpy(piece, t + col, n);
            piece[n] = 0;
            grid_put(g_win, g_grid, r, col, piece);
        }
    else
        for (int col = 0; col < g_cols;) {
            int b = 0, c = 0;
            while (col + c < g_cols && b + ((t[col + c] & 0x80) && g_greek ? 2 : 1) <= 55)
                b += greek_out(t + col + c++, 1, piece + b);
            piece[b] = 0;
            grid_put(g_win, g_grid, r, col, piece);
            col += c;
        }
    if (memrun(a, g_cols, 0, 0) < g_cols)
        grid_style(g_win, g_grid, r, 0, a, g_cols);
}

void show()
{
    if (g_row < g_top)
        g_top = g_row;
    if (g_row >= g_top + g_vrow)
        g_top = g_row - g_vrow + 1;
    if (g_col < g_left)
        g_left = g_col;
    if (g_col >= g_left + g_vcol)
        g_left = g_col - g_vcol + 1;
    // The sheet a few rows further down: the desktop moves the grid's rows up, and the sums go with
    // them, so that only the two lines at the top, the rows that came in and the cell chosen's are
    // sent (all 18 rows were, and drawn: over a second a key)
    int up = g_top - g_stop, moved = 0;
    if (g_stop >= 0 && g_left == g_sleft && up > 0 && up < g_vrow) {
        moved = 1;
        grid_scroll(g_win, g_grid, up);
        for (int r = 0; r < g_rows; r++) {
            g_known[r] = r + up < g_rows ? g_known[r + up] : 0;
            if (g_known[r])
                memcpy(g_shown[r], g_shown[r + up], 2 * g_cols);
        }
    }
    char t[COLS + 1], a[COLS], v[LMAX + 1];
    // the top line: the cell's name and what it holds (or what is being typed)
    memset(t, ' ', g_cols);
    memset(a, 0, g_cols);
    if (g_ch >= 0)
        strcpy(v, "Ch");
    else
        cell_name(g_row, g_col, v);
    int n = strlen(v);
    memcpy(t, v, n);
    memset(a, GA_STRONG, n);
    int i = cell(g_row, g_col);
    const char *s = g_edit ? g_eb : i >= 0 ? input(i) : "";
    if (g_ch >= 0 && !g_edit) {         // (a chart: its cells)
        ch_range(u_buf);
        s = u_buf;
    }
    int len = strlen(s), from = 0, room = g_cols - HW - 2;
    if (g_edit && g_ep >= room)
        from = g_ep - room + 1;
    for (int k = 0; k < room && from + k < len; k++)
        t[HW + 1 + k] = s[from + k];
    put_row(0, t, a);
    int cur = g_edit ? HW + 1 + g_ep - from : -1;
    if (cur != g_ecur) {
        g_ecur = cur;
        grid_cursor(g_win, g_grid, cur < 0 ? -1 : 0, cur);
    }
    // the columns' letters
    memset(t, ' ', g_cols);
    memset(a, GA_HEAD, g_cols);
    for (int c = 0; c < g_vcol; c++) {
        t[HW + c * CW + 4] = 'A' + g_left + c;
        if (g_left + c == g_col)
            memset(a + HW + c * CW, GA_STRONG | GA_LINE, CW - 1);
    }
    put_row(1, t, a);
    // the rows: all of them when a cell changed or the sheet moved, else the two that the cell
    // chosen left and came to (building all 18 to find that 16 are as they were was 150 ms a key).
    // A sheet moved up by the desktop keeps the rows it moved: only those that came in are built
    // (plan item 212: all of them were, and compared, 220 ms a row it scrolled)
    int all = g_all || g_left != g_sleft || g_top != g_stop && !moved;
    for (int r = 0; r < g_vrow; r++) {
        int row = g_top + r;
        if (!all && row != g_row && row != g_srow && (g_top == g_stop || g_known[r + 2]))
            continue;
        memset(t, ' ', g_cols);
        memset(a, 0, g_cols);
        digits(row + 1, v);
        n = strlen(v);
        memcpy(t + HW - 1 - n, v, n);
        memset(a, row == g_row ? GA_STRONG | GA_LINE : GA_HEAD, HW - 1);
        a[HW - 1] = GA_HEAD;
        int at;
        find(row << 5 | g_left, &at);
        for (; at < g_nc && g_key[at] >> 5 == row && (g_key[at] & 31) < g_left + g_vcol; at++) {
            int c = (g_key[at] & 31) - g_left, x = HW + c * CW;
            int right = shown(at, v, CW - 1);
            n = strlen(v);
            int e = g_st[at] >> 4;
            if (right) {
                if (n > CW - 1) {       // too wide
                    memset(v, '#', CW - 1);
                    n = CW - 1;
                }
                memcpy(t + x + CW - 1 - n, v, n);
                if (e && !((g_st[at] & 3) == K_FORM && e == E_NAME && *kept(at)))
                    memset(a + x, GA_EM, CW - 1);
            } else {                    // text: on into the empty cells after it
                int room2 = CW - 1, k = c + 1;
                int next = at + 1 < g_nc && g_key[at + 1] >> 5 == row ? (g_key[at + 1] & 31) - g_left : g_vcol;
                while (k < g_vcol && k < next) {
                    room2 += CW;
                    k++;
                }
                if (k == g_vcol)
                    room2 = g_cols - x;
                if (n > room2)
                    n = room2;
                memcpy(t + x, v, n);
            }
        }
        if (row >= g_row && row <= g_r2 || row <= g_row && row >= g_r2)
            for (int c = g_col < g_c2 ? g_col : g_c2, e = g_col < g_c2 ? g_c2 : g_col; c <= e; c++)
                if (c >= g_left && c < g_left + g_vcol)
                    memset(a + HW + (c - g_left) * CW, GA_CODE, CW - 1);
        put_row(r + 2, t, a);
    }
    g_all = 0;
    g_srow = g_row;
    g_stop = g_top;
    g_sleft = g_left;
    if (g_top != g_btop) {
        g_btop = g_top;
        scroll_set(g_win, g_bar, g_top, NROW, g_vrow);
    }
}

void redraw()
{
    g_all = 1;
    for (int r = 0; r < g_rows; r++)
        g_known[r] = 0;
}

// ---------------------------------------------------------------- editing
void commit()                           // what was typed into the cell chosen
{
    if (!g_edit)
        return;
    g_edit = 0;
    if (g_ch >= 0) {
        if (ch_retype(g_eb) == 0) {
            g_look = 1;
            status("");
        }
        return;
    }
    int i = cell(g_row, g_col);
    if (i >= 0 && !strcmp(input(i), g_eb))
        return;
    if (set(g_row, g_col, g_eb, "") < 0) {
        status("No room: the sheet is full");
        return;
    }
    g_changed = 1;
    recalc();
    status("");
}

void corner(int r, int c)               // the cells chosen: from the one there is to this one
{
    if (r == g_r2 && c == g_c2)
        return;
    g_r2 = r;
    g_c2 = c;
    g_all = 1;
}

void clear()                            // the cells chosen, empty
{
    for (int i = g_nc - 1; i >= 0; i--) {
        int r = g_key[i] >> 5, c = g_key[i] & 31;
        if ((r >= g_row && r <= g_r2 || r <= g_row && r >= g_r2) && (c >= g_col && c <= g_c2 || c <= g_col && c >= g_c2)) {
            set(r, c, "", "");
            g_changed = 1;
        }
    }
    recalc();
}

void move(int dr, int dc)
{
    int more = g_r2 != g_row || g_c2 != g_col;
    g_row += dr;
    g_col += dc;
    if (g_row < 0)
        g_row = 0;
    if (g_row >= NROW)
        g_row = NROW - 1;
    if (g_col < 0)
        g_col = 0;
    if (g_col >= NCOL)
        g_col = NCOL - 1;
    g_r2 = g_row;
    g_c2 = g_col;
    if (more)
        g_all = 1;
}

void edit_begin(int fresh)                   // editing begins: anew (1), or what the cell holds (2)
{
    int i = cell(g_row, g_col);
    g_eb[0] = 0;
    if (!fresh && i >= 0)
        strcpy(g_eb, input(i));
    if (g_ch >= 0 && !fresh)
        ch_range(g_eb);
    g_ep = strlen(g_eb);
    g_edit = fresh ? 1 : 2;
}

// a formula's references moved dr rows and dc columns (not those with $): into out (LMAX)
void shift(const char *f, int dr, int dc, char *out)
{
    int n = 0, q = 0;
    while (*f && n < LMAX) {
        if (*f == '"')
            q = !q;
        int prev = n ? out[n - 1] : 0;
        if (!q && ((upper(*f) >= 'A' && upper(*f) <= 'Z') || *f == '$') &&
            !(upper(prev) >= 'A' && upper(prev) <= 'Z') && !(prev >= '0' && prev <= '9')) {
            const char *p = f;
            int ac = *p == '$';
            if (ac)
                p++;
            int c = 0, k = 0;
            while (upper(*p) >= 'A' && upper(*p) <= 'Z' && k < 3)
                c = c * 26 + upper(*p++) - 'A' + 1, k++;
            int ar = *p == '$';
            if (ar)
                p++;
            if (k && *p >= '1' && *p <= '9') {
                int r = 0;
                while (*p >= '0' && *p <= '9' && r < 10000)
                    r = r * 10 + *p++ - '0';
                if (!(upper(*p) >= 'A' && upper(*p) <= 'Z') && *p != '(') {
                    if (!ac)
                        c += dc;
                    if (!ar)
                        r += dr;
                    char b[16];
                    int m = 0;
                    if (c < 1 || r < 1 || c > NCOL || r > NROW) {
                        strcpy(b, "#REF!");
                        m = 5;
                    } else {
                        if (ac)
                            b[m++] = '$';
                        b[m++] = 'A' + c - 1;
                        if (ar)
                            b[m++] = '$';
                        m = digits(r, b + m) - b;
                    }
                    for (int j = 0; j < m && n < LMAX; j++)
                        out[n++] = b[j];
                    f = p;
                    continue;
                }
            }
        }
        out[n++] = *f++;
    }
    out[n] = 0;
}

void copy()
{
    int i = cell(g_row, g_col);
    strcpy(g_clip, i >= 0 ? input(i) : "");
    g_crow = g_row;
    g_ccol = g_col;
    status("Copied: CTRL+V puts it in the cell chosen");
}

void paste()
{
    if (g_crow < 0)
        return;
    if (g_clip[0] == '=')
        shift(g_clip, g_row - g_crow, g_col - g_ccol, g_eb);
    else
        strcpy(g_eb, g_clip);
    g_edit = 1;
    commit();
}

// ---------------------------------------------------------------- files, through xlsx
int g_fd, g_bn, g_bl;                   // a file read a byte at a time, through u_buf

int fbyte()
{
    if (g_bn == g_bl) {
        g_bl = read(g_fd, u_buf, 256);
        g_bn = 0;
        if (g_bl <= 0) {
            g_bl = 0;
            return -1;
        }
    }
    return u_buf[g_bn++] & 255;
}

int fline(char *l, int n)               // a line of g_fd into l (n - 1 characters kept): -1 at the end
{
    int k = 0, c;
    while ((c = fbyte()) >= 0 && c != '\n')
        if (k < n - 1 && c != '\r')
            l[k++] = c;
    l[k] = 0;
    return c < 0 && !k ? -1 : k;
}

void u_home(char *dir)                  // the home directory of who runs this (/etc/passwd)
{
    char l[100];
    strcpy(dir, "/");
    g_fd = open("/etc/passwd", O_RDONLY, 0);
    g_bn = g_bl = 0;
    if (g_fd < 0)
        return;
    while (fline(l, 100) >= 0) {
        char *f[7];
        int k = 0;
        f[0] = l;
        for (char *c = l; *c && k < 6; c++)
            if (*c == ':') {
                *c = 0;
                f[++k] = c + 1;
            }
        if (k == 6 && atoi(f[2]) == getuid()) {
            if (strlen(f[5]) < 48)
                strcpy(dir, f[5]);
            break;
        }
    }
    close(g_fd);
}

void set_path(const char *s)            // from the home directory unless it starts with /; .xlsx
{                                       // when it has no extension
    if (s[0] == '/' || !s[0]) {
        if (strlen(s) < 58)
            strcpy(g_path, s);
    } else {
        u_home(g_path);
        if (strlen(g_path) + strlen(s) < 56) {
            if (strcmp(g_path, "/"))
                strcat(g_path, "/");
            strcat(g_path, s);
        }
    }
    const char *b = g_path;
    for (const char *p = g_path; *p; p++)
        if (*p == '/')
            b = p + 1;
    if (*b && !strchr(b, '.'))
        strcat(g_path, ".xlsx");
}

int run_xlsx(const char *a, const char *b, const char *c)     // 0, or -1 with why in the status
{
    char args[140];
    strcpy(args, a);
    strcat(args, " \"");
    strcat(args, b);
    strcat(args, "\" \"");
    strcat(args, c);
    strcat(args, "\"");
    int efd = open(g_tmp[1], O_WRONLY | O_CREAT | O_TRUNC, 0600);
    char fds[4];
    fds[0] = 255;
    fds[1] = 255;
    fds[2] = efd < 0 ? 255 : efd;
    fds[3] = 0;
    desk_busy(1);
    int pid = spawnfd("/usr/bin/xlsx", args[0] == ' ' ? args + 1 : args, fds);
    if (efd >= 0)
        close(efd);
    int st = 1;
    if (pid > 0)
        while (wait(&st) != pid)
            ;
    desk_busy(0);
    if (pid > 0 && !st)
        return 0;
    int fd = open(g_tmp[1], O_RDONLY, 0);
    int n = fd >= 0 ? read(fd, u_buf, 64) : 0;
    if (fd >= 0)
        close(fd);
    u_buf[n > 0 ? n : 0] = 0;
    char *nl = strchr(u_buf, '\n');
    if (nl)
        *nl = 0;
    const char *m = u_buf;
    if (pid <= 0)
        m = "xlsx is not there (/usr/bin/xlsx)";
    else if (u_buf[0] == 'x' && u_buf[4] == ':')        // "xlsx: why"
        m = u_buf + 6;
    status(m);
    return -1;
}

void load(const char *path)
{
    g_greek = 1;                        // (until a sheet says otherwise)
    g_nc = g_used = 0;
    g_all = 1;
    for (int k = 0; k < 3; k++)
        ch_drop(k);
    g_row = g_col = g_top = g_left = g_r2 = g_c2 = 0;
    g_edit = 0;
    g_changed = 0;
    g_lost = 0;
    redraw();
    if (!path[0]) {
        status("");
        return;
    }
    struct stat st;
    if (stat(path, &st) < 0) {
        status("A new sheet");
        return;
    }
    status("Opening ...");
    if (run_xlsx("", path, g_tmp[0]) < 0)
        return;
    g_fd = open(g_tmp[0], O_RDONLY, 0);  // (first: is all past ASCII Greek?)
    g_bn = g_bl = 0;
    g_greek = 1;
    for (int c, lead = 0; g_fd >= 0 && (c = fbyte()) >= 0;) {
        if (lead) {                     // the second byte of a letter of U+0380-03BF / 03C0-03FF
            int cp = (lead & 31) << 6 | (c & 63);
            if ((c & 0xC0) != 0x80 || cp < 0x386 || cp > 0x3CE)
                g_greek = 0;
            lead = 0;
        } else if (c >= 128) {
            if (c == 0xCE || c == 0xCF)
                lead = c;
            else
                g_greek = 0;
        }
    }
    if (g_fd >= 0)
        close(g_fd);
    g_fd = open(g_tmp[0], O_RDONLY, 0);
    g_bn = g_bl = 0;
    int cells = 0, k;
    while (g_fd >= 0 && (k = fline(g_eb, LMAX + 1)) >= 0) {    // the lines: A1 TAB what TAB kept
        if (!k)
            continue;
        if (g_eb[0] == '@') {           // a chart
            ch_get(g_eb);
            continue;
        }
        char *in = strchr(g_eb, '\t');
        int col = upper(g_eb[0]) - 'A';
        int row = atoi(g_eb + 1) - 1;
        if (!in || col < 0 || col >= NCOL || g_eb[1] < '0' || g_eb[1] > '9' || row < 0 || row >= NROW) {
            g_lost++;
            continue;
        }
        *in++ = 0;
        char *kp = strchr(in, '\t');
        if (kp)
            *kp++ = 0;
        greek_in(in);
        if (kp)
            greek_in(kp);
        if (set(row, col, in, kp && *in == '=' ? kp : "") < 0)
            g_lost++;
        else
            cells++;
    }
    if (g_fd >= 0)
        close(g_fd);
    g_eb[0] = 0;
    unlink(g_tmp[0]);
    unlink(g_tmp[1]);
    recalc();
    char m[48];
    strcpy(m, "Opened: ");
    digits(cells, m + 8);
    strcat(m, " cells");
    if (g_lost) {
        strcat(m, ", ");
        digits(g_lost, m + strlen(m));
        strcat(m, " left out (A-Z, 1-250)");
    }
    status(m);
}

void named()                            // the file's name: in the title, its path under the menus
{
    ctl_text(g_win, g_name, g_path);
    u_title(g_win, "Spreadsheet", g_path);
}

int ask(int save)                       // the desktop's dialog (filedlg.h): 1 when g_path is the file
{
    char p[64];
    strcpy(p, g_path);
    int r = u_dialog(save, "xlsx", p);
    if (r < 0)
        status("No file dialog: /usr/bin/deskopen");
    if (r <= 0 || strlen(p) > 57)
        return 0;
    strcpy(g_path, p);
    named();
    return 1;
}

int cells_to(const char *path)          // the sheet as lines (xlsx.cpp): 0, or -1
{
    commit();
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        status("Not done: /tmp is full");
        return -1;
    }
    char v[24];
    for (int i = 0; i < g_nc; i++) {    // A1 TAB what [TAB its value]
        char *p = u_buf;
        cell_name(g_key[i] >> 5, g_key[i] & 31, p);
        p += strlen(p);
        *p++ = '\t';
        strcpy(p, input(i));
        p += strlen(p);
        if ((g_st[i] & 3) == K_FORM) {
            *p++ = '\t';
            int e = g_st[i] >> 4;
            if (e == E_NAME && *kept(i))
                strcpy(p, kept(i));
            else if (e)
                strcpy(p, c_err[e]);
            else {
                fmt(g_val[i], v, 12);
                strcpy(p, v);
            }
            p += strlen(p);
        }
        *p++ = '\n';
        char u[128];                    // UTF-8 again, twice as long at most: 64 bytes at a time (it
        for (char *q = u_buf; q < p; q += 64) {         // was written at u_buf + 512, past u_buf's 256
            int n = p - q < 64 ? p - q : 64;            // bytes and over what follows it: plan item 163)
            write(fd, u, greek_out(q, n, u));
        }
    }
    for (int k = 0; k < 3; k++)         // the charts
        write(fd, g_eb, ch_put(k, g_eb));
    g_eb[0] = 0;
    close(fd);
    return 0;
}

void save()
{
    if (!g_path[0] && !ask(1))          // no name yet: the Save dialog
        return;
    if (cells_to(g_tmp[0]) < 0)
        return;
    status("Saving ...");
    int r = run_xlsx("-w", g_tmp[0], g_path);
    unlink(g_tmp[0]);
    unlink(g_tmp[1]);
    if (r < 0)
        return;
    g_changed = 0;
    status("Saved");
}

// Print (plan item 233): the cells, as save writes them, for lpr, which makes a table of them
char *u_num(char *s, int v)
{
    itoa(v, s + strlen(s));
    return s;
}
#include "toprint.h"

void print()
{
    char f[24];
    if (!cells_to(u_prn(f, ".cel")) && u_print(f, g_path) < 0)
        status("To print: cpk install print");
}

#include "chart.h"

void ch_shift(int dr, int dc)           // the chart chosen, that far
{
    ch_move(g_c[g_ch].x + dc, g_c[g_ch].y + dr);
}

void menu(int m, int k)
{
    if (m == 2) {
        commit();
        ch_menu(k + 1);
        return;
    }
    if (m == 0) {                       // File
        int asked = g_naming;
        g_naming = 0;
        if (k == 0) {
            g_path[0] = 0;
            named();
            load("");
        } else if (k == 1) {            // Open: the dialog (a second Open leaves a sheet not saved)
            if (g_changed && !asked) {
                status("Not saved: Open again to leave it so");
                g_naming = 1;
            } else if (ask(0))
                load(g_path);
        } else if (k == 2)
            save();
        else if (k == 3) {              // Save as
            if (ask(1))
                save();
        } else if (k == 4)
            print();
        else if (g_changed && !g_quit) {
            g_changed = 0;
            status("Not saved: Quit again to leave it so");
        } else
            g_quit = 1;
    } else {                            // Cell
        commit();
        ch_pick(-1);
        if (k == 0)
            copy();
        else if (k == 1)
            paste();
        else
            clear();
    }
}

int g_esc, g_lead;
int g_shift;                            // SHIFT was down

void empty()                            // DEL or CLR on what is chosen
{
    if (g_ch < 0)
        clear();
    else
        ch_menu(CH_PIE + 1);
}

void key(int c, int last)               // a key; last: nothing came after it in this message
{
    if (g_esc == 1) {
        g_esc = c == '[' ? 2 : 0;
        if (g_esc)
            return;
    } else if (g_esc == 2) {
        g_esc = 0;
        if (c == '3') {                 // CLR
            if (g_edit) {
                if (g_eb[g_ep])
                    memmove(g_eb + g_ep, g_eb + g_ep + 1, strlen(g_eb + g_ep));
            } else
                empty();
            return;
        }
        int dr = c == 'A' ? -1 : c == 'B' ? 1 : 0, dc = c == 'D' ? -1 : c == 'C' ? 1 : 0;
        if (g_edit == 2 && dc) {        // in what is edited
            g_ep += dc;
            if (g_ep < 0)
                g_ep = 0;
            if (g_ep > (int)strlen(g_eb))
                g_ep = strlen(g_eb);
            return;
        }
        commit();
        if (g_ch >= 0)
            ch_shift(dr, dc);
        else if (g_shift) {
            dr += g_r2;
            dc += g_c2;
            if (dr >= g_top && dr < g_top + g_vrow && dc >= g_left && dc < g_left + g_vcol)
                corner(dr, dc);
        } else
            move(dr, dc);
        return;
    }
    if (c >= 128) {                     // UTF-8 (the language module's keyboard, CTRL+SPACE): a
        if (c >= 0xC0) {                // Greek letter goes in as its byte (plan item 121)
            g_lead = c;
            return;
        }
        int cp = (g_lead & 31) << 6 | (c & 63), ok = g_lead && g_lead < 0xE0 && g_greek;
        g_lead = 0;
        if (!ok || cp < 0x386 || cp > 0x3CE)
            return;
        c = 0x80 | (cp & 0x7F);
    } else
        g_lead = 0;
    if (c == 27) {
        if (!last)
            g_esc = 1;
        else if (g_edit)                // ESC alone: as it was
            g_edit = 0;
        else {
            ch_pick(-1);
            move(0, 0);
        }
    } else if (c == 13 || c == 10) {
        if (g_edit) {
            commit();
            if (g_ch < 0)
                move(1, 0);
        } else
            edit_begin(0);
    } else if (c == 9) {
        commit();
        ch_pick(-1);
        move(0, 1);
    } else if (c == 127 || c == 8) {
        if (g_edit) {
            if (g_ep > 0) {
                memmove(g_eb + g_ep - 1, g_eb + g_ep, strlen(g_eb + g_ep) + 1);
                g_ep--;
            }
        } else
            empty();
    } else if (c == 19)                 // CTRL+S
        save();
    else if (c == 3) {                  // CTRL+C
        commit();
        ch_pick(-1);
        copy();
    } else if (c == 22) {               // CTRL+V
        commit();
        ch_pick(-1);
        paste();
    } else if (c >= 32 && c != 127) {
        if (!g_edit)
            edit_begin(1);
        int n = strlen(g_eb);
        if (n < LMAX) {
            memmove(g_eb + g_ep + 1, g_eb + g_ep, n - g_ep + 1);
            g_eb[g_ep++] = c;
        }
    }
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskcalc: no desktop runs (startx)\n");
        return 1;
    }
    for (int i = 0; i < 2; i++) {
        strcpy(g_tmp[i], "/tmp/calc");
        digits(getpid(), g_tmp[i] + 9);
        strcat(g_tmp[i], i ? ".e" : ".c");
    }
    g_win = win_new("Spreadsheet", 4, 8, C0 + 5, 14 + R0 * 7 + 11);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_select(g_win);
    g_mode = pix_mode();
    win_menu(g_win, "File|New|Open|Save|Save as|Print|Quit");
    win_menu(g_win, "Cell|Copy (CTRL+C)|Paste (CTRL+V)|Clear (DEL)");
    win_menu(g_win, "Chart|Columns|Bars|Lines|Pie|Take away (DEL)");
    g_grid = ctl_sgrid(g_win, 1, 14, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 2, 14 + 14, (R0 - 2) * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + R0 * 7 + 2, "");
    win_show(g_win);
    win_keys(g_win, 0);
    redraw();
    if (argc > 1) {
        set_path(argv[1]);
        named();
        show();
        load(g_path);
    }
    show();
    ch_all();
    struct DeskEvent e;
    // what the button that is held does: 0 chooses cells, 1 moves a chart (from gx, gy in it), 2 gives it another
    // size (sized: when the pointer rests); lazy: the pointer may be further already, the screen waits
    int grab = 0, gx = 0, gy = 0, sized = 0, lazy = 0;
    while (!g_quit) {
        int got = desk_event(&e, lazy ? 0 : sized ? 12 : -1);
        if (got < 0)
            break;
        if (!got && !lazy && sized) {
            sized = 0;
            if (g_ch >= 0)
                g_c[g_ch].have = 0;
        }
        lazy = 0;
        if (e.kind == EV_DRAG && got) {
            int x = e.col - HW + g_left * CW, y = e.key - 2 + g_top;
            if (g_ch < 0) {             // the cells up to there
                int c = e.col < HW ? 0 : (e.col - HW) / CW, r = e.key < 2 ? 0 : e.key - 2;
                if (!grab)
                    corner(g_top + (r < g_vrow ? r : g_vrow - 1), g_left + (c < g_vcol ? c : g_vcol - 1));
            } else if (grab == 1)
                ch_move(x - gx, y - gy);
            else if (grab == 2) {
                Chart *c = &g_c[g_ch];
                ch_size(c, x - c->x + 1, y - c->y + 1);
                g_changed = sized = 1;
            }
            lazy = 1;
            continue;
        }
        if (e.kind == EV_MODE && e.ctl == 2)
            ch_mode(e.key);
        else if (e.kind == EV_KEY) {
            g_shift = e.ctl == 2;
            for (char *p = e.text; *p; p++)
                key(*p & 255, !p[1]);
        } else if (e.kind == EV_GRID) {
            int x = e.col - HW + g_left * CW, y = e.key - 2 + g_top, k = e.key >= 2 && e.col >= HW ? ch_hit(x, y) : -1;
            grab = e.key < 2 ? 3 : 0;
            if (k >= 0) {               // a chart: chosen, and held
                Chart *c = &g_c[k];
                commit();
                ch_pick(k);
                gx = x - c->x;
                gy = y - c->y;
                grab = gx >= c->w - 2 && gy == c->h - 1 ? 2 : 1;
            } else if (e.key == 0) {    // the top line: edit there
                if (!g_edit)
                    edit_begin(0);
                g_edit = 2;
                int p = e.col - HW - 1;
                g_ep = p < 0 ? 0 : p > (int)strlen(g_eb) ? strlen(g_eb) : p;
            } else if (e.key >= 2) {
                commit();
                ch_pick(-1);
                int c = e.col < HW ? 0 : (e.col - HW) / CW;
                g_row = g_top + e.key - 2;
                g_col = g_left + (c < g_vcol ? c : g_vcol - 1);
                move(0, 0);
            } else if (e.col >= HW) {   // a column's letter
                commit();
                ch_pick(-1);
                g_col = g_left + (e.col - HW) / CW;
                move(0, 0);
            }
        } else if (e.kind == EV_SCROLL) {
            int t = g_top;
            if (e.key == SCROLL_UP)
                t--;
            else if (e.key == SCROLL_DOWN)
                t++;
            else if (e.key == SCROLL_PAGEUP)
                t -= g_vrow;
            else
                t += g_vrow;
            if (t > NROW - g_vrow)
                t = NROW - g_vrow;
            if (t < 0)
                t = 0;
            g_row += t - g_top;         // the cell chosen goes with the view
            g_top = t;
            move(0, 0);
        } else if (e.kind == EV_MENU)
            menu(e.ctl, e.key);
        else if (e.kind == EV_SIZE) {   // the user gave the window another size: whole columns of
            g_vcol = (e.ctl - 5 - HW) / CW;             // the sheet, and the rows that fit
            g_rows = (e.key - 25) / 7;
            if (g_vcol > VCOL) g_vcol = VCOL;
            if (g_vcol < 1) g_vcol = 1;
            if (g_rows > ROWS) g_rows = ROWS;
            if (g_rows < 4) g_rows = 4;
            g_cols = HW + CW * g_vcol;
            g_vrow = g_rows - 2;
            ctl_place(g_win, g_grid, 1, 14, g_cols, g_rows);
            ctl_place(g_win, g_bar, g_cols + 2, 14 + 14, 2, g_vrow * 7);
            ctl_place(g_win, g_status, 1, 14 + g_rows * 7 + 2, 0, 0);
            g_stop = -1;                // (no rows of the grid to move: all of it again)
            redraw();
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
        show();
        ch_all();
    }
    win_close(g_win);
    desk_close();
    return 0;
}
