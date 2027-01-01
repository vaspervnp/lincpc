// forms.cpp - Forms: the tables of HellenDB as forms to fill in, and reports of them (plan item 260)
//
//      deskforms [BASE [TABLE]]
//      deskforms -d DIR, or -h HOST -u USER -pPASSWORD         hellendb's own words: other data, a server elsewhere
//
//      on the PC:   tools/lcc.py sdk/desk/forms.cpp -o DESKFORMS --pages 41
//
// hellendb runs beside it (asksql.h). Five things show in the same cells: the bases and their tables; a row of a table as a
// form, a line for each column; the rows one below the other; the design of the form, where a column gets a name for people, is
// left out, goes up or down, or takes its value from another table (customer 7 is "Maria Papa": customers.id.name); and the
// design of the report: a title, which rows, sorted and grouped by what, columns, widths, sums. Both designs are kept in
// ~/.forms/BASE/TABLE. A report is a page of Markdown: shown by Markdown or Notepad, printed by desklp, or saved.
// To change or delete a row its table has to have a PRIMARY KEY, or a column that is UNIQUE and NOT NULL.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "keys.h"
#define FD_NOFILE
#include "filedlg.h"
#include "opener.h"
#include "toprint.h"
#include "../hellendb/asksql.h"

#ifdef __LINCPC__
#pragma everypart say w w_line ctl_text ctl_label ctl_button win_new win_title win_menu desk_text desk_ctl head_of
#endif

enum { COLS = 62, ROWS = 20, BODY = 19, NC = 16, LAB = 20, VAL = COLS - LAB - 4, NDB = 12, NTB = 40, NLOOK = 20 };
enum { PICK, FORM, TABLE, DESIGN, REPORT, NEWTAB };     // what shows
struct Col {
    char name[16], label[LAB + 2], from[46];            // from: "customers.id.name"
    char text, key, kept, auto_, show;                  // text: its largest length, 0 a number; kept: NOT NULL
    char rshow, rw, sum;                                // in the report
};
struct Col g_c[NC];
int g_nc, g_key;                        // the column that tells a row from the others, -1: none
char g_db[NDB][14], g_tb[NTB][14];
int g_ndb, g_ntb, g_base = -1, g_table = -1;            // the one that is open
int g_win, g_grid, g_bar, g_b[8];
int g_view, g_cur, g_top, g_prop, g_left;               // the line with the cursor; the first that shows; a design's column
long g_pos, g_count;                    // the row that shows (from 0), so many there are
int g_fresh;                            // it is a new one
char g_rec[400];                        // its values, each with its 0
int g_at[NC];
char g_null[NC], g_dirty[NC];
char g_ed[260];                         // the line that is being written
int g_on;                               // it is
char g_find[300];                       // " WHERE ...": what was looked for
char g_q[700], g_ln[400];               // a statement; a line of an answer (a row has 300 bytes at most)
char g_t[2 * COLS + 6], g_st[COLS], g_note[80];
char g_title[42], g_where[60], g_sort[16], g_group[16];         // the report
struct Look { char col, val[12], name[22]; };
struct Look g_look[NLOOK];
int g_nlook;

char *new_(int k) { return (char *)g_look + 36 * k; }   // a new table: its name, its columns (no names are looked up meanwhile)

// ---- the cells ---------------------------------------------------------------------------------------------------
int cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

int bytes_of(const char *s, int n)      // so many bytes have its first n letters
{
    int k = 0;
    while (n-- && s[k])
        do
            k++;
        while ((s[k] & 0xC0) == 0x80);
    return k;
}

void put(int r, int col, const char *s, int n, int style)       // s in n cells of row r
{
    int k = bytes_of(s, n), have;
    memcpy(g_t, s, k);
    g_t[k] = 0;
    for (have = cells(g_t); have < n; have++)
        g_t[k++] = ' ';
    g_t[k] = 0;
    for (have = 0; g_t[have];) {
        k = bytes_of(g_t + have, 28);
        int c = g_t[have + k];
        g_t[have + k] = 0;
        grid_put(g_win, g_grid, r, col, g_t + have);
        g_t[have + k] = c;
        col += cells(g_t + have) > 28 ? 28 : cells(g_t + have);
        have += k;
    }
    if (style) {
        memset(g_st, style, n);
        grid_style(g_win, g_grid, r, col - n < 0 ? 0 : col - n, g_st, n);
    }
}

char g_msg[82];

void said()                             // the last row: what there is to say, and which row of the table it is
{
    char t[24];
    put(BODY, 0, g_msg, COLS - 18, GA_HEAD);
    t[0] = 0;
    if ((g_view == FORM || g_view == TABLE) && g_table >= 0) {
        if (g_fresh)
            strcpy(t, "a new one");
        else if (!g_count)
            strcpy(t, "no rows");
        else {
            u_num(t, (int)g_pos + 1);
            strcat(t, " of ");
            u_num(t, (int)g_count);
        }
    }
    put(BODY, COLS - 18, t, 18, GA_HEAD);
}

void say(const char *s)
{
    strcpy(g_msg, s);
    said();
}

void wrong() { say(db_err[0] ? db_err : "It could not be done"); }

void busy(int on) { desk_busy(on); }

// ---- the row -----------------------------------------------------------------------------------------------------
char *val(int c) { return g_rec + g_at[c]; }

void set_val(int c, const char *s)
{
    int old = strlen(val(c)), n = strlen(s), end = g_at[g_nc - 1] + strlen(val(g_nc - 1)) + 1, k;
    if (end + n - old > (int)sizeof g_rec)
        return;
    memmove(val(c) + n, val(c) + old, end - g_at[c] - old);
    memcpy(val(c), s, n);
    for (k = c + 1; k < g_nc; k++)
        g_at[k] += n - old;
}

void empty()                            // a new row
{
    for (int c = 0; c < g_nc; c++) {
        g_at[c] = c;
        g_rec[c] = 0;
        g_null[c] = 1;
        g_dirty[c] = 0;
    }
}

void split(char *l)                     // the values of a line into the row
{
    int c, n = strlen(l);
    memcpy(g_rec, l, n + 1);
    for (c = 0; c < NC; c++)
        g_at[c] = n;
    g_at[0] = 0;
    char *p = g_rec;
    for (c = 1; c <= g_nc; c++) {
        char *q = strchr(p, '\t');
        if (q)
            *q = 0;
        g_null[c - 1] = !strcmp(p, "NULL");
        if (!q)
            break;
        p = q + 1;
        if (c < NC)
            g_at[c] = p - g_rec;
    }
    for (c = 0; c < g_nc; c++) {
        g_dirty[c] = 0;
        if (g_null[c])
            set_val(c, "");
    }
}

char *table_of(char *to)                // " FROM table WHERE ..."
{
    strcpy(to, " FROM ");
    strcat(to, g_tb[g_table]);
    return strcat(to, g_find);
}

char *limit(char *q, long from, int n)
{
    strcat(q, " LIMIT ");
    u_num(q, (int)from);
    strcat(q, ",");
    return u_num(q, n);
}

void counted()
{
    strcpy(g_q, "SELECT COUNT(*)");
    table_of(g_q + strlen(g_q));
    g_count = db_one(g_q, g_ln, 20) ? atol(g_ln) : 0;
}

// ---- values of another table -------------------------------------------------------------------------------------
int parts(int c, char *t, char *k, char *n)     // "customers.id.name" in its parts: 1 it is good
{
    char *to[3];
    int i = 0, at = 0;
    to[0] = t; to[1] = k; to[2] = n;
    for (const char *s = g_c[c].from; *s; s++)
        if (*s == '.') {
            to[i++][at] = 0;
            at = 0;
            if (i > 2)
                return 0;
        } else if (at < 15)
            to[i][at++] = *s;
    to[i][at] = 0;
    return i == 2 && at;
}

char *look(int c, const char *v)        // what value v of column c is called, "" nothing
{
    char t[16], k[16], n[16];
    int i;
    if (!g_c[c].from[0] || !v[0] || strlen(v) > 11 || !parts(c, t, k, n))
        return "";
    for (i = 0; i < NLOOK && g_look[i].name[0]; i++)
        if (g_look[i].col == c && !strcmp(g_look[i].val, v))
            return g_look[i].name[0] == 1 ? "" : g_look[i].name;
    strcpy(g_q, "SELECT ");
    strcat(g_q, n);
    strcat(g_q, " FROM ");
    strcat(g_q, t);
    strcat(g_q, " WHERE ");
    strcat(g_q, k);
    strcat(g_q, " = ");
    db_quote(g_q + strlen(g_q), v);
    i = g_nlook++ % NLOOK;
    g_look[i].col = c;
    strcpy(g_look[i].val, v);
    if (db_one(g_q, g_ln, sizeof g_ln) && g_ln[0]) {
        g_ln[bytes_of(g_ln, 20) > 21 ? bytes_of(g_ln, 10) : bytes_of(g_ln, 20)] = 0;
        strcpy(g_look[i].name, g_ln);
    } else
        strcpy(g_look[i].name, "\001");
    return g_look[i].name[0] == 1 ? "" : g_look[i].name;
}

int find_look(int c, char *s)           // what was typed is a name there: its value into s. 1 it was found, or there is nothing to find
{
    char t[16], k[16], n[16], v[40];
    int i;
    for (i = 0; s[i] && (s[i] >= '0' && s[i] <= '9'); i++)
        ;
    if (!s[i] || !parts(c, t, k, n))
        return 1;
    i = bytes_of(s, 15);
    memcpy(v, s, i);
    strcpy(v + i, "%");
    strcpy(g_q, "SELECT ");
    strcat(g_q, k);
    strcat(g_q, " FROM ");
    strcat(g_q, t);
    strcat(g_q, " WHERE ");
    strcat(g_q, n);
    strcat(g_q, " LIKE ");
    db_quote(g_q + strlen(g_q), v);
    strcat(g_q, " LIMIT 1");
    if (!db_one(g_q, s, 30))
        return 0;
    return 1;
}

// ---- what is kept of a table's designs: ~/.forms/BASE/TABLE -------------------------------------------------------
char *design(char *to, int make)
{
    u_home(to);
    strcat(to, strcmp(to, "/") ? "/.forms" : ".forms");
    if (make)
        mkdir(to, 0700);
    strcat(to, "/");
    strcat(to, g_db[g_base]);
    if (make)
        mkdir(to, 0700);
    strcat(to, "/");
    return strcat(to, g_tb[g_table]);
}

int g_out;

void w(const char *s) { write(g_out, s, strlen(s)); }

void w_num(int n)
{
    char t[8];
    t[0] = 0;
    w(u_num(t, n));
}

void w_line(const char *k, const char *v)
{
    w(k);
    w("\t");
    w(v);
    w("\n");
}

void keep()
{
    char p[100];
    g_out = open(design(p, 1), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (g_out < 0) {
        say("The design could not be kept");
        return;
    }
    w_line("title", g_title);
    w_line("where", g_where);
    w_line("sort", g_sort);
    w_line("group", g_group);
    for (int c = 0; c < g_nc; c++) {
        w("col\t");
        w(g_c[c].name);
        w(g_c[c].show ? "\t+" : "\t-");
        w(g_c[c].rshow ? "+" : "-");
        w(g_c[c].sum ? "+\t" : "-\t");
        w_num(g_c[c].rw);
        w("\t");
        w(g_c[c].label);
        w("\t");
        w(g_c[c].from);
        w("\n");
    }
    close(g_out);
}

void kept()                             // the design, if there is one: the columns get the order that it has
{
    char p[100], l[140], *f[6];
    struct Col t;
    int fd = open(design(p, 0), O_RDONLY, 0), n, i, k = 0, j, c, done = 0;
    while (fd >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        for (i = 0; i < n; i++) {
            if (u_buf[i] != '\n') {
                if (k < 139)
                    l[k++] = u_buf[i];
                continue;
            }
            l[k] = 0;
            k = 0;
            for (j = 0; j < 6; j++)
                f[j] = l + strlen(l);
            f[0] = l;
            for (j = 1; j < 6 && (f[j] = strchr(f[j - 1], '\t')) != 0; j++)
                *f[j]++ = 0;
            for (; j < 6; j++)
                f[j] = "";
            if (!strcmp(f[0], "title") && strlen(f[1]) < 42)
                strcpy(g_title, f[1]);
            else if (!strcmp(f[0], "where") && strlen(f[1]) < 60)
                strcpy(g_where, f[1]);
            else if (!strcmp(f[0], "sort") && strlen(f[1]) < 16)
                strcpy(g_sort, f[1]);
            else if (!strcmp(f[0], "group") && strlen(f[1]) < 16)
                strcpy(g_group, f[1]);
            else if (!strcmp(f[0], "col"))
                for (c = done; c < g_nc; c++)
                    if (!strcmp(g_c[c].name, f[1])) {
                        memcpy((char *)&t, (char *)&g_c[c], sizeof t);
                        for (; c > done; c--)
                            memcpy((char *)&g_c[c], (char *)&g_c[c - 1], sizeof t);
                        t.show = f[2][0] == '+';
                        t.rshow = f[2][0] && f[2][1] == '+';
                        t.sum = f[2][0] && f[2][1] && f[2][2] == '+';
                        t.rw = atoi(f[3]);
                        if (strlen(f[4]) <= LAB)
                            strcpy(t.label, f[4]);
                        if (strlen(f[5]) < 46)
                            strcpy(t.from, f[5]);
                        memcpy((char *)&g_c[done++], (char *)&t, sizeof t);
                        break;
                    }
        }
    if (fd >= 0)
        close(fd);
}

// ---- bases and tables --------------------------------------------------------------------------------------------
int names(const char *q, char *to, int most)            // the first column of an answer, 14 bytes each: how many
{
    int n = 0;
    db_ask(q);
    db_line(g_ln, sizeof g_ln);
    while (db_line(g_ln, sizeof g_ln))
        if (n < most && strlen(g_ln) < 14 && strcmp(g_ln, "information_sch") && strcmp(g_ln, "mysql"))
            strcpy(to + 14 * n++, g_ln);
    return n;
}

void bases() { g_ndb = names("SHOW DATABASES", g_db[0], NDB); }

void tables() { g_ntb = g_base < 0 ? 0 : names("SHOW TABLES", g_tb[0], NTB); }

int use(int k)
{
    strcpy(g_q, "USE ");
    strcat(g_q, g_db[k]);
    g_base = -1;
    g_table = -1;
    if (!db_do(g_q))
        return 0;
    g_base = k;
    tables();
    return 1;
}

char *field(char *l, int k)             // value k of a line, which is cut there
{
    for (; k && l; k--) {
        l = strchr(l, '\t');
        if (l)
            l++;
    }
    return l ? l : "";
}

int columns()                           // those of the open table: 0 db_err says why not
{
    int c = 0;
    strcpy(g_q, "SHOW COLUMNS FROM ");
    strcat(g_q, g_tb[g_table]);
    db_ask(g_q);
    db_line(g_ln, sizeof g_ln);
    memset((char *)g_c, 0, sizeof g_c);
    g_key = -1;
    while (db_line(g_ln, sizeof g_ln)) {            // Field Type Null Key Default Extra
        char *f = g_ln, *t = field(f, 1), *n = field(f, 2), *k = field(f, 3), *x = field(f, 5);
        struct Col *q = &g_c[c];
        if (c == NC)
            continue;
        q->text = *t == 'i' ? 0 : atoi(strchr(t, '(') ? strchr(t, '(') + 1 : "1");
        q->kept = *n == 'N';
        q->auto_ = *x == 'a';
        if (*k == 'P' || (*k == 'U' && q->kept && g_key < 0))
            q->key = *k;
        strchr(f, '\t')[0] = 0;
        memcpy(q->name, f, strlen(f) < 15 ? strlen(f) : 15);
        strcpy(q->label, q->name);
        q->label[0] = q->label[0] >= 'a' && q->label[0] <= 'z' ? q->label[0] - 32 : q->label[0];
        q->show = 1;
        q->rshow = 1;
        q->rw = q->text ? q->text > 20 ? 20 : q->text : 8;
        c++;
    }
    g_nc = c;
    return !db_err[0] && c;
}

int open_table(int k)
{
    int c;
    g_table = k;
    g_find[0] = g_where[0] = g_sort[0] = g_group[0] = 0;
    g_nlook = 0;
    memset((char *)g_look, 0, sizeof g_look);
    strcpy(g_title, g_tb[k]);
    if (!columns()) {
        g_table = -1;
        return 0;
    }
    kept();
    for (c = 0; c < g_nc; c++)
        if (g_c[c].key == 'P' || (g_c[c].key && g_key < 0))
            g_key = c;
    strcpy(g_note, "Forms - ");
    strcat(g_note, g_db[g_base]);
    strcat(g_note, ".");
    strcat(g_note, g_tb[k]);
    win_title(g_win, g_note);
    g_pos = 0;
    counted();
    return 1;
}

// The answer of "SELECT *" has the columns in the table's order, the form in the design's: so their names are asked for
char *all_of(char *q)                   // "SELECT a,b,c"
{
    strcpy(q, "SELECT ");
    for (int c = 0; c < g_nc; c++) {
        if (c)
            strcat(q, ",");
        strcat(q, g_c[c].name);
    }
    return q;
}

// ---- drawing -----------------------------------------------------------------------------------------------------
int g_line[NC], g_nl;                   // the columns that the form has, in its order

void lines()
{
    g_nl = 0;
    for (int c = 0; c < g_nc; c++)
        if (g_c[c].show)
            g_line[g_nl++] = c;
}

void draw_line(int k)                   // line k of the form
{
    int c, r = k - g_top, now = k == g_cur;
    char *v, *n;
    if (r < 0 || r >= BODY)
        return;
    if (k >= g_nl) {
        put(r, 0, "", COLS, 0);
        return;
    }
    c = g_line[k];
    put(r, 0, g_c[c].label, LAB, now ? GA_CODE : GA_STRONG);
    put(r, LAB, now ? g_on ? " >" : " :" : "", 2, 0);
    if (now && g_on) {
        v = g_ed;
        if (cells(v) >= VAL)            // (its end, where it is written)
            v += bytes_of(v, cells(v) - VAL + 1);
        put(r, LAB + 2, v, VAL + 2, GA_EM);
        grid_cursor(g_win, g_grid, r, LAB + 2 + cells(v));
        return;
    }
    v = val(c);
    if (g_null[c] && !g_dirty[c])
        put(r, LAB + 2, g_c[c].auto_ && g_fresh ? "(by itself)" : "-", VAL + 2, 0);
    else if (*(n = look(c, v)) != 0) {
        strcpy(g_note, v);
        strcat(g_note, "  ");
        strcat(g_note, n);
        put(r, LAB + 2, g_note, VAL + 2, 0);
    } else
        put(r, LAB + 2, v, VAL + 2, 0);
    if (now)
        grid_cursor(g_win, g_grid, r, LAB + 2);
}

int width(int c)
{
    int n = g_c[c].text ? g_c[c].text : 8, k = cells(g_c[c].label);
    if (n > 20)
        n = 20;
    return n < k ? k : n;
}

void draw_table()                       // the rows, the first of them g_top
{
    int r, c, x, n, k;
    char *v;
    grid_cursor(g_win, g_grid, -1, 0);
    put(0, 0, "", COLS, GA_STRONG);
    for (x = 0, c = g_left; c < g_nc && x < COLS; c++)
        if (g_c[c].show) {
            n = width(c) > COLS - x ? COLS - x : width(c);
            put(0, x, g_c[c].label, n, GA_STRONG);
            x += n + 1;
        }
    table_of(all_of(g_q) + strlen(g_q));
    db_ask(limit(g_q, g_top, BODY - 1));
    db_line(g_ln, sizeof g_ln);
    for (r = 1; r < BODY; r++) {
        if (!db_line(g_ln, sizeof g_ln)) {
            put(r, 0, "", COLS, 0);
            continue;
        }
        k = g_top + r - 1 == (int)g_pos ? GA_CODE : 0;
        put(r, 0, "", COLS, k);
        for (x = 0, c = g_left; c < g_nc && x < COLS; c++)
            if (g_c[c].show) {
                v = field(g_ln, c);
                char *e = strchr(v, '\t');
                if (e)
                    *e = 0;
                n = width(c) > COLS - x ? COLS - x : width(c);
                if (strcmp(v, "NULL"))
                    put(r, x, v, n, k);
                if (e)
                    *e = '\t';
                x += n + 1;
            }
    }
    db_end();
    if (db_err[0])
        wrong();
}

int picked(int k, int *base, int *table)        // line k of the list: 1 there is one
{
    int i;
    *table = -1;
    for (i = 0; i < g_ndb; i++) {
        if (!k--) {
            *base = i;
            return 1;
        }
        if (i == g_base) {
            if (k < g_ntb) {
                *base = i;
                *table = k;
                return 1;
            }
            k -= g_ntb;
        }
    }
    return 0;
}

void draw_pick(int k)
{
    int b, t, r = k - g_top;
    if (r < 0 || r >= BODY)
        return;
    if (!picked(k, &b, &t)) {
        put(r, 0, k ? "" : "No bases yet: the menu Base", COLS, 0);
        return;
    }
    strcpy(g_note, t < 0 ? "" : "    ");
    strcat(g_note, t < 0 ? g_db[b] : g_tb[t]);
    put(r, 0, g_note, COLS, k == g_cur ? GA_CODE : t < 0 ? GA_STRONG : 0);
}

void head_of(const char *s) { strcpy(g_note, s); }

char *r_text(int k) { return k == 0 ? g_title : k == 1 ? g_where : k == 2 ? g_sort : g_group; }

// the designs: a column each, its properties beside each other
int prop_at(int p) { return p == 0 ? 15 : p == 1 ? 36 : p == 2 ? 42 : 48; }
int prop_w(int p) { return p == 0 ? LAB : p == 1 ? 5 : g_view == DESIGN ? COLS - 42 : 5; }

char *prop(int c, int p)                // as it shows
{
    struct Col *q = &g_c[c];
    if (p == 0)
        return q->label;
    if (p == 1)
        return (g_view == DESIGN ? q->show : q->rshow) ? "yes" : "no";
    if (g_view == DESIGN)
        return q->from;
    if (p == 3)
        return q->text ? "-" : q->sum ? "yes" : "no";
    g_note[0] = 0;
    return u_num(g_note, q->rw);
}

int first() { return g_view == REPORT ? 5 : g_view == NEWTAB ? 0 : 1; }         // the line of the first column

void draw_design(int k)
{
    int r = k, c = k - first(), p;
    if (g_view == REPORT && k < 4) {
        if (k == 0) head_of("Title");
        else if (k == 1) head_of("Only rows where");
        else if (k == 2) head_of("Sorted by");
        else head_of("Grouped by");
        put(r, 0, g_note, 16, GA_STRONG);
        put(r, 16, k == g_cur && g_on ? g_ed : r_text(k), COLS - 16, k == g_cur ? g_on ? GA_EM : GA_CODE : 0);
        if (k == g_cur && g_on)
            grid_cursor(g_win, g_grid, r, 16 + cells(g_ed));
        return;
    }
    if (c == -1) {
        if (g_view == REPORT)
            head_of("Column         Heading              Shown Width Sum");
        else
            head_of("Column         Its name here        Shown Value from");
        put(r, 0, g_note, COLS, GA_HEAD);
        return;
    }
    if (c < 0 || c >= g_nc) {
        put(r, 0, "", COLS, 0);
        return;
    }
    put(r, 0, g_c[c].name, 15, 0);
    for (p = 0; p < (g_view == REPORT ? 4 : 3); p++) {
        int now = k == g_cur && p == g_prop, on = now && g_on;
        char *v = on ? g_ed : prop(c, p);
        put(r, prop_at(p), v, prop_w(p), on ? GA_EM : now ? GA_CODE : 0);
        if (p < 2 || g_view == REPORT)
            put(r, prop_at(p) + prop_w(p), "", 1, 0);
        if (on)
            grid_cursor(g_win, g_grid, r, prop_at(p) + cells(v));
    }
}

void draw_new(int k)
{
    if (k == 0) {
        put(0, 0, "The table's name", 18, GA_STRONG);
        put(0, 18, g_cur == 0 && g_on ? g_ed : new_(0), COLS - 18, g_cur == 0 ? GA_CODE : 0);
    } else if (k <= NC - 1)
        put(k, 0, g_cur == k && g_on ? g_ed : new_(k), COLS, g_cur == k ? GA_CODE : 0);
    else if (k == NC + 1 || k == NC + 2) {
        if (k == NC + 1)
            head_of("A line each: title text 40, or price number, or");
        else
            head_of("customer of customers. The column id comes by itself.");
        put(k, 0, g_note, COLS, GA_EM);
    } else
        put(k, 0, "", COLS, 0);
    if (k == g_cur)
        grid_cursor(g_win, g_grid, k, (k ? 0 : 18) + cells(g_on ? g_ed : new_(k)));
}

void draw(int k)
{
    if (g_view == PICK)
        draw_pick(k);
    else if (g_view == FORM)
        draw_line(k);
    else if (g_view == NEWTAB)
        draw_new(k);
    else if (g_view != TABLE)
        draw_design(k);
}

int total()
{
    return g_view == PICK ? g_ndb + (g_base < 0 ? 0 : g_ntb) : g_view == FORM ? g_nl : g_view == TABLE ? (int)g_count : g_view == NEWTAB ? NC : first() + g_nc;
}

void bar() { scroll_set(g_win, g_bar, g_top, total(), g_view == TABLE ? BODY - 1 : BODY); }

void all()
{
    busy(1);
    if (g_view != FORM || !g_nl)
        grid_cursor(g_win, g_grid, -1, 0);
    if (g_view == TABLE)
        draw_table();
    else
        for (int r = 0; r < BODY; r++)
            draw(g_top + r);
    bar();
    busy(0);
}

// ---- writing a line ----------------------------------------------------------------------------------------------
void begin()                            // the line with the cursor is going to be written
{
    if (g_on)
        return;
    g_ed[0] = 0;
    if (g_view == FORM) {
        if (!g_nl)
            return;
        strcpy(g_ed, val(g_line[g_cur]));
    } else if (g_view == REPORT && g_cur < 4)
        strcpy(g_ed, r_text(g_cur));
    else if (g_view == NEWTAB)
        strcpy(g_ed, new_(g_cur));
    else
        strcpy(g_ed, prop(g_cur - first(), g_prop));
    g_on = 1;
}

int number(const char *s)
{
    if (*s == '-')
        s++;
    if (!*s)
        return 0;
    for (; *s; s++)
        if (*s < '0' || *s > '9')
            return 0;
    return 1;
}

int is_col(const char *s)
{
    for (int c = 0; c < g_nc; c++)
        if (!strcmp(g_c[c].name, s))
            return 1;
    return !*s;
}

int done()                              // what was written is taken: 0 it cannot be
{
    int c, n;
    if (!g_on)
        return 1;
    if (g_view == FORM) {
        c = g_line[g_cur];
        if (!strcmp(g_ed, val(c)) && !(g_null[c] && g_ed[0])) {
            g_on = 0;
            return 1;
        }
        if (g_ed[0] && g_c[c].from[0] && !find_look(c, g_ed)) {
            say("There is nobody, or nothing, of that name");
            return 0;
        }
        if (g_ed[0] && !g_c[c].text && !number(g_ed)) {
            say("A number belongs there");
            return 0;
        }
        set_val(c, g_ed);
        g_null[c] = !g_ed[0];
        g_dirty[c] = 1;
    } else if (g_view == NEWTAB) {
        g_ed[35] = 0;
        strcpy(new_(g_cur), g_ed);
    } else if (g_view == REPORT && g_cur < 4) {
        if (g_cur > 1 && !is_col(g_ed)) {
            say("There is no column of that name");
            return 0;
        }
        n = g_cur == 0 ? 41 : g_cur == 1 ? 59 : 15;
        g_ed[(int)strlen(g_ed) > n ? bytes_of(g_ed, n / 2) : n] = 0;
        strcpy(r_text(g_cur), g_ed);
    } else {
        struct Col *q = &g_c[g_cur - first()];
        if (g_prop == 0) {
            n = strlen(g_ed);
            g_ed[n > LAB ? bytes_of(g_ed, LAB / 2) : n] = 0;
            strcpy(q->label, g_ed);
        } else if (g_view == DESIGN) {
            strcpy(g_note, q->from);
            if (strlen(g_ed) > 45)
                g_ed[45] = 0;
            strcpy(q->from, g_ed);
            char a[16], b[16], d[16];
            if (g_ed[0] && !parts(g_cur - first(), a, b, d)) {
                strcpy(q->from, g_note);
                say("Like this: customers.id.name");
                return 0;
            }
            memset((char *)g_look, 0, sizeof g_look);
            g_nlook = 0;
        } else {
            n = atoi(g_ed);
            q->rw = n < 1 ? 1 : n > 60 ? 60 : n;
        }
    }
    g_on = 0;
    return 1;
}

int key_is(char *q)                     // " WHERE key = 'the value it had'" behind q: 0 there is no key
{
    if (g_key < 0) {
        say("This table has no key: it can only be looked at");
        return 0;
    }
    strcat(q, " WHERE ");
    strcat(q, g_c[g_key].name);
    strcat(q, " = ");
    return 1;
}

char g_old[130];                        // the key of the row as it is in the table

int save()                              // what is new in the row goes into the table: 1 there is nothing left to do
{
    int c, n = 0, many = 0;
    char *e;
    if (g_view != FORM || g_table < 0)
        return 1;
    if (!done())
        return 0;
    for (c = 0; c < g_nc; c++)
        many += g_dirty[c];
    if (!many)
        return 1;
    busy(1);
    if (g_fresh) {
        strcpy(g_q, "INSERT INTO ");
        strcat(g_q, g_tb[g_table]);
        strcat(g_q, " (");
    } else {
        strcpy(g_q, "UPDATE ");
        strcat(g_q, g_tb[g_table]);
        strcat(g_q, " SET ");
    }
    for (int pass = 0; pass < (g_fresh ? 2 : 1); pass++) {
        for (c = n = 0; c < g_nc; c++) {
            if (!g_dirty[c] || (g_fresh && g_null[c] && !g_c[c].kept))
                continue;
            if (strlen(g_q) + 2 * strlen(val(c)) > 560) {
                busy(0);
                say("It is too long for one statement: save in between");
                return 0;
            }
            if (n++)
                strcat(g_q, ",");
            if (!pass)
                strcat(g_q, g_c[c].name);
            if (!g_fresh)
                strcat(g_q, "=");
            if (pass || !g_fresh) {
                e = g_q + strlen(g_q);
                if (!val(c)[0] && (!g_c[c].kept || !g_c[c].text))
                    strcpy(e, g_c[c].kept ? "0" : "NULL");
                else if (g_c[c].text)
                    db_quote(e, val(c));
                else
                    strcpy(e, val(c));
            }
        }
        if (g_fresh)
            strcat(g_q, pass ? ")" : ") VALUES (");
    }
    if (!g_fresh) {
        if (!key_is(g_q)) {
            busy(0);
            return 0;
        }
        db_quote(g_q + strlen(g_q), g_old);
    }
    c = db_do(g_q);
    if (!c) {
        busy(0);
        wrong();
        return 0;
    }
    if (g_fresh) {
        counted();
        g_pos = g_count - 1;
    }
    memset(g_dirty, 0, NC);
    busy(0);
    return 1;
}

void shown_row()                        // the row g_pos, as the form has its columns
{
    g_on = 0;
    busy(1);
    if (g_pos >= g_count)
        g_pos = g_count - 1;
    if (g_pos < 0)
        g_pos = 0;
    g_fresh = !g_count;
    empty();
    if (g_count) {
        table_of(all_of(g_q) + strlen(g_q));
        if (db_one(limit(g_q, g_pos, 1), g_ln, sizeof g_ln))
            split(g_ln);
    }
    g_old[0] = 0;
    if (g_key >= 0 && strlen(val(g_key)) < 130)
        strcpy(g_old, val(g_key));
    busy(0);
}

// ---- going from one thing to the other ---------------------------------------------------------------------------
int leave()                             // what is being done here is finished: 0 it cannot be
{
    if (!done())
        return 0;
    if (g_view == FORM)
        return save();
    if (g_view == DESIGN || g_view == REPORT)
        keep();
    return 1;
}

void hint()
{
    if (g_view == PICK) say("RETURN opens it");
    else if (g_view == FORM) say(g_key < 0 ? "No key: it can only be looked at" : "RETURN next line, left and right: rows");
    else if (g_view == TABLE) say("RETURN: as a form");
    else if (g_view == DESIGN) say("SPACE yes or no, + - up and down");
    else if (g_view == REPORT) say("RETURN takes it. Menu Report: Show");
    else say("Menu Base: Make it");
}

void view(int v)
{
    if (v != PICK && v != NEWTAB && g_table < 0) {
        say("Choose a table first");
        return;
    }
    g_view = v;
    g_cur = g_top = g_prop = g_on = 0;
    if (v == FORM) {
        lines();
        shown_row();
    } else if (v == TABLE)
        g_top = (int)g_pos - 5 < 0 ? 0 : (int)g_pos - 5;
    else if (v == DESIGN)
        g_cur = first();
    all();
    hint();
}

void to_row(long k)
{
    if (!save())
        return;
    if (k >= g_count)
        k = g_count - 1;
    if (k < 0)
        k = 0;
    g_pos = k;
    if (g_view == FORM) {
        shown_row();
        all();
        hint();
    } else {
        if (g_pos < g_top)
            g_top = (int)g_pos;
        else if (g_pos >= g_top + BODY - 1)
            g_top = (int)g_pos - BODY + 2;
        all();
        hint();
    }
}

void fresh_row()
{
    if (g_view != FORM)
        view(FORM);
    if (g_view != FORM || !save())
        return;
    empty();
    g_fresh = 1;
    g_cur = g_top = 0;
    while (g_cur < g_nl - 1 && g_c[g_line[g_cur]].auto_)
        g_cur++;
    all();
    say("Write it. RETURN: the next line");
}

int ask(const char *title, const char *what, const char *yes, char *text)     // text: a line to write in (0: none). 1 yes
{
    struct DeskEvent e;
    int w = win_new(title, 14, 50, 40, 40), f = 0, b, ok = 0;
    if (w < 0)
        return 0;
    ctl_label(w, 2, 3, what);
    if (text)
        f = ctl_field(w, 2, 12, 34, text);
    b = ctl_button(w, 6, 26, 12, yes);
    ctl_button(w, 22, 26, 12, "Cancel");
    win_show(w);
    while (!ok && desk_event(&e, -1) > 0)
        if (e.win == w) {
            if (e.kind == EV_ENTER && e.ctl == f) {
                strcpy(text, e.text);
                ok = text[0] != 0;
            } else if (e.kind == EV_CLICK && e.ctl == b) {
                if (!text)
                    ok = 1;
                else
                    ctl_text(w, 1, "RETURN takes it");
            } else if (e.kind == EV_CLICK || e.kind == EV_CLOSE)
                break;
        }
    win_close(w);
    return ok;
}

void delete_row()
{
    if (g_table < 0 || !g_count || g_fresh || (g_view != FORM && g_view != TABLE)) {
        say("There is no row to delete");
        return;
    }
    if (g_view == TABLE)
        view(FORM);
    strcpy(g_q, "DELETE FROM ");
    strcat(g_q, g_tb[g_table]);
    if (!key_is(g_q) || !ask("Delete", "This row, for good?", "Delete", 0))
        return;
    strcpy(g_q, "DELETE FROM ");        // (the question's window may have drawn over what was in it)
    strcat(g_q, g_tb[g_table]);
    key_is(g_q);
    db_quote(g_q + strlen(g_q), g_old);
    if (!db_do(g_q)) {
        wrong();
        return;
    }
    memset(g_dirty, 0, NC);
    g_on = 0;
    counted();
    shown_row();
    all();
    say("It is gone");
}

void find()                             // in the column where the cursor is
{
    char t[60], *e;
    int c;
    if (g_table < 0 || !save())
        return;
    if (g_view != FORM)
        view(FORM);
    c = g_nl ? g_line[g_cur] : 0;
    strcpy(g_note, "In ");
    strcat(g_note, g_c[c].label);
    strcat(g_note, ":");
    t[0] = 0;
    if (!ask("Find", g_note, "Find", t))
        return;
    if (g_c[c].from[0] && !find_look(c, t)) {
        say("There is nobody, or nothing, of that name");
        return;
    }
    strcpy(g_find, " WHERE ");
    strcat(g_find, g_c[c].name);
    e = g_find + strlen(g_find);
    if (!g_c[c].text) {
        strcpy(e, " = ");
        strcat(e, number(t) ? t : "0");
    } else {
        strcpy(e, " LIKE ");
        memmove(t + 1, t, strlen(t) + 1);
        t[0] = '%';
        strcat(t, "%");
        db_quote(e + 6, t);
    }
    counted();
    if (!g_count) {
        g_find[0] = 0;
        counted();
        shown_row();
        all();
        say("Nothing is found");
        return;
    }
    g_pos = 0;
    shown_row();
    all();
    say("Only what was found. Record, All: all again");
}

// ---- the report --------------------------------------------------------------------------------------------------
int g_rc[NC + 1], g_nr;                 // its columns; behind them the one it is grouped by
long g_sub[NC], g_sum[NC];

void w_cell(const char *s, int n, int right)            // in n letters
{
    int k = bytes_of(s, n), have;
    have = 0;
    for (int i = 0; i < k; i++)
        have += (s[i] & 0xC0) != 0x80;
    w(" ");
    if (right)
        for (; have < n; have++)
            w(" ");
    for (int i = 0; i < k; i++) {       // (a | would end the cell)
        char c[2];
        c[0] = s[i] == '|' ? '/' : s[i];
        c[1] = 0;
        w(c);
    }
    for (; have < n; have++)
        w(" ");
    w(" |");
}

void r_head()
{
    int i, k;
    w("|");
    for (i = 0; i < g_nr; i++)
        w_cell(g_c[g_rc[i]].label, g_c[g_rc[i]].rw, !g_c[g_rc[i]].text && !g_c[g_rc[i]].from[0]);
    w("\n|");
    for (i = 0; i < g_nr; i++) {
        for (k = g_c[g_rc[i]].rw + 1; k; k--)
            w("-");
        w(!g_c[g_rc[i]].text && !g_c[g_rc[i]].from[0] ? ":|" : "-|");
    }
    w("\n");
}

void r_sums(long *s, int n, const char *what)          // a line with the sums, if there are some
{
    char t[14];
    int i, k, any = 0, neg;
    for (i = 0; i < g_nr; i++)
        any |= g_c[g_rc[i]].sum;
    if (any) {
        w("|");
        for (i = 0; i < g_nr; i++) {
            long v = s[i];
            if (!g_c[g_rc[i]].sum) {
                w_cell(i ? "" : "Sum", g_c[g_rc[i]].rw, 0);
                continue;
            }
            neg = v < 0;
            if (neg)
                v = -v;
            k = 13;
            t[k] = 0;
            do
                t[--k] = '0' + (int)(v % 10);
            while (v /= 10);
            if (neg)
                t[--k] = '-';
            w_cell(t + k, g_c[g_rc[i]].rw, 1);
        }
        w("\n");
    }
    w("\n");
    w(what);
    w_num(n);
    w(n == 1 ? " row\n\n" : " rows\n\n");
    for (i = 0; i < g_nr; i++)
        s[i] = 0;
}

int report(const char *path)            // 1 it is there
{
    char raw[24], was[64], *v;
    int c, i, n = 0, part = 0, fd, k, grouped = -1, got, at;
    busy(1);
    say("The rows are read ...");
    g_nr = 0;
    for (c = 0; c < g_nc; c++)
        if (g_c[c].rshow && strcmp(g_c[c].name, g_group))
            g_rc[g_nr++] = c;
    if (!g_nr) {
        busy(0);
        say("No column is shown");
        return 0;
    }
    strcpy(g_q, "SELECT ");
    for (i = 0; i < g_nr; i++) {
        if (i)
            strcat(g_q, ",");
        strcat(g_q, g_c[g_rc[i]].name);
        g_sub[i] = g_sum[i] = 0;
    }
    if (g_group[0]) {
        for (grouped = 0; strcmp(g_c[grouped].name, g_group); grouped++)
            ;
        strcat(g_q, ",");
        strcat(g_q, g_group);
    }
    strcat(g_q, " FROM ");
    strcat(g_q, g_tb[g_table]);
    if (g_where[0]) {
        strcat(g_q, " WHERE ");
        strcat(g_q, g_where);
    }
    if (g_group[0] || g_sort[0]) {
        strcat(g_q, " ORDER BY ");
        strcat(g_q, g_group);
        if (g_group[0] && g_sort[0])
            strcat(g_q, ",");
        strcat(g_q, g_sort);
    }
    // the answer into a file first: names of other tables are asked for while it is read
    strcpy(raw, "/tmp/.fr");
    u_num(raw, getpid());
    g_out = open(raw, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    db_ask(g_q);
    db_line(g_ln, sizeof g_ln);
    while (db_line(g_ln, sizeof g_ln - 2)) {
        strcat(g_ln, "\n");
        w(g_ln);
    }
    if (close(g_out) < 0 && !db_err[0])
        strcpy(db_err, "There is no room for it");
    if (db_err[0]) {
        busy(0);
        wrong();
        unlink(raw);
        return 0;
    }
    fd = open(raw, O_RDONLY, 0);
    g_out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || g_out < 0) {
        busy(0);
        say("The report cannot be written");
        return 0;
    }
    w("# ");
    w(g_title);
    w("\n\n");
    if (grouped < 0)
        r_head();
    was[0] = 1;
    was[1] = 0;
    for (got = at = k = 0;;) {
        if (at == got) {
            at = 0;
            got = read(fd, u_buf, U_BUF);
            if (got <= 0)
                break;
        }
        c = u_buf[at++];
        if (c != '\n') {
            if (k < 390)
                g_q[k++] = c;
            continue;
        }
        g_q[k] = 0;
        k = 0;
        // (g_q is needed for the names: the line goes into the row's place)
        for (i = 0; i < NC; i++)
            g_at[i] = 0;
        strcpy(g_rec, g_q);
        if (grouped >= 0) {
            v = field(g_rec, g_nr);
            if (strcmp(v, was)) {
                if (was[0] != 1)
                    r_sums(g_sub, part, "");
                part = 0;
                v[strlen(v) < 63 ? strlen(v) : 63] = 0;
                strcpy(was, v);
                w("## ");
                w(g_c[grouped].label);
                w(": ");
                v = look(grouped, was);
                w(!strcmp(was, "NULL") ? "-" : *v ? v : was);
                w("\n\n");
                r_head();
            }
        }
        w("|");
        for (i = 0, v = g_rec; i < g_nr; i++) {
            char *e = strchr(v, '\t');
            c = g_rc[i];
            if (e)
                *e = 0;
            if (!strcmp(v, "NULL"))
                *v = 0;
            if (g_c[c].sum) {
                g_sub[i] += atol(v);
                g_sum[i] += atol(v);
            }
            char *s = look(c, v);
            w_cell(*s ? s : v, g_c[c].rw, !g_c[c].text && !g_c[c].from[0]);
            v = e ? e + 1 : "";
        }
        w("\n");
        n++;
        part++;
    }
    if (grouped >= 0) {
        if (n)
            r_sums(g_sub, part, "");
        w("## All of it\n\n");
        for (i = c = 0; i < g_nr; i++)
            c |= g_c[g_rc[i]].sum;
        if (c)
            r_head();
    }
    r_sums(g_sum, n, "");
    close(fd);
    unlink(raw);
    i = close(g_out);
    empty();
    busy(0);
    say(i < 0 ? "There is no room for it" : "The report is made");
    return i >= 0;
}

void reports(int k)                     // Show, Print, Save
{
    char p[64];
    if (g_table < 0) {
        say("Choose a table first");
        return;
    }
    if (!leave())
        return;
    if (k < 2)
        u_prn(p, ".md");
    else {
        p[0] = 0;
        if (u_dialog(1, "md", p) <= 0)
            return;
    }
    if (!report(p))
        return;
    if (k == 0)
        u_open(p);
    else if (k == 1 && u_print(p, g_title) < 0)
        say("To print: cpk install print");
    if (g_view == FORM) {
        shown_row();
        all();
    }
}

// ---- a new base, a new table -------------------------------------------------------------------------------------
int word(const char **s, char *to, int n)       // the next word, in small letters: 0 none
{
    int k = 0;
    while (**s == ' ')
        (*s)++;
    for (; **s && **s != ' '; (*s)++)
        if (k < n - 1)
            to[k++] = **s >= 'A' && **s <= 'Z' ? **s + 32 : **s;
    to[k] = 0;
    return k;
}

void make_table()
{
    char name[16], t[16], of[16], key[16];
    char from[NC][46];
    const char *s;
    int k, n = 1;
    if (g_view != NEWTAB || !done())
        return;
    s = new_(0);
    if (!word(&s, name, 13)) {
        say("It wants a name");
        return;
    }
    strcpy(g_q, "CREATE TABLE ");
    strcat(g_q, name);
    strcat(g_q, " (id INT NOT NULL AUTO_INCREMENT PRIMARY KEY");
    from[0][0] = 0;
    for (k = 1; k < NC; k++) {
        s = new_(k);
        if (!word(&s, t, 16) || n == NC)
            continue;
        strcat(g_q, ", ");
        strcat(g_q, t);
        from[n][0] = 0;
        if (!word(&s, t, 16))
            strcpy(t, "text");
        if (!strcmp(t, "number") || !strcmp(t, "int")) {
            strcat(g_q, " INT");
            if (word(&s, t, 16) && strcmp(t, "of"))
                t[0] = 0;
        } else if (strcmp(t, "of")) {
            int len = word(&s, t, 16) ? atoi(t) : 30;
            strcat(g_q, " VARCHAR(");
            u_num(g_q, len < 1 ? 30 : len > 255 ? 255 : len);
            strcat(g_q, ")");
            t[0] = 0;
        } else
            strcat(g_q, " INT");
        if (!strcmp(t, "of") && word(&s, of, 14))
            strcpy(from[n], of);
        n++;
    }
    strcat(g_q, ")");
    if (n == 1) {
        say("It wants a column at least");
        return;
    }
    if (!db_do(g_q)) {
        wrong();
        return;
    }
    tables();
    for (k = 0; k < g_ntb && strcmp(g_tb[k], name); k++)
        ;
    if (k == g_ntb)
        return;
    // what a column takes from another table: that one's key, and its first text
    for (int c = 1; c < n; c++)
        if (from[c][0]) {
            strcpy(g_q, "SHOW COLUMNS FROM ");
            strcat(g_q, from[c]);
            db_ask(g_q);
            db_line(g_ln, sizeof g_ln);
            key[0] = t[0] = 0;
            while (db_line(g_ln, sizeof g_ln)) {
                int text = field(g_ln, 1)[0] != 'i', pk = field(g_ln, 3)[0] == 'P';
                strchr(g_ln, '\t')[0] = 0;
                g_ln[15] = 0;
                if (pk)
                    strcpy(key, g_ln);
                if (text && !t[0])
                    strcpy(t, g_ln);
            }
            if (key[0] && t[0]) {
                strcat(from[c], ".");
                strcat(from[c], key);
                strcat(from[c], ".");
                strcat(from[c], t);
            } else
                from[c][0] = 0;
        }
    if (!open_table(k)) {
        wrong();
        return;
    }
    for (int c = 1; c < n && c < g_nc; c++)
        strcpy(g_c[c].from, from[c]);
    keep();
    memset(new_(0), 0, sizeof g_look);
    view(FORM);
}

void base_menu(int k)                   // Open, New base, New table, Make it, Drop table, Quit
{
    char t[40];
    if (k == 0) {
        bases();
        if (g_base >= 0)
            tables();
        view(PICK);
    } else if (k == 1) {
        t[0] = 0;
        if (!ask("New base", "Its name, 12 letters:", "Make it", t))
            return;
        strcpy(g_q, "CREATE DATABASE ");
        strcat(g_q, t);
        if (!db_do(g_q)) {
            wrong();
            return;
        }
        bases();
        for (k = 0; k < g_ndb && strcmp(g_db[k], t); k++)
            ;
        if (k < g_ndb)
            use(k);
        view(PICK);
    } else if (k == 2) {
        if (g_base < 0)
            say("Choose a base first");
        else
            view(NEWTAB);
    } else if (k == 3) {
        if (g_view == NEWTAB)
            make_table();
        else
            say("That is for a new table");
    } else if (k == 4) {
        int b, tb;
        if (g_view != PICK || !picked(g_cur, &b, &tb) || tb < 0) {
            say("Choose a table in the list first");
            return;
        }
        strcpy(t, g_tb[tb]);
        if (!ask("Delete the table with all in it?", t, "Delete", 0))
            return;
        strcpy(g_q, "DROP TABLE ");
        strcat(g_q, t);
        if (!db_do(g_q))
            wrong();
        else {
            tables();
            g_table = -1;
            view(PICK);
        }
    }
}

// ---- keys --------------------------------------------------------------------------------------------------------
void move(int by)                       // the cursor to another line
{
    int was = g_cur, k = g_cur + by, top = g_top;
    if (g_view == TABLE) {
        if (g_pos + by >= 0 && g_pos + by < g_count)
            to_row(g_pos + by);
        return;
    }
    if (!done())
        return;
    if (g_view == REPORT && k == 4)
        k += by;
    if (k < (g_view == DESIGN ? first() : 0) || k >= total())
        k = was;
    g_cur = k;
    if (k < top)
        top = k;
    if (k >= top + BODY)
        top = k - BODY + 1;
    if (top != g_top) {
        g_top = top;
        all();
    } else {
        draw(was);
        draw(k);
    }
}

void swap(int by)                       // a column of the design goes up or down
{
    struct Col t;
    int c = g_cur - first();
    if (c < 0 || c + by < 0 || c + by >= g_nc)
        return;
    memcpy((char *)&t, (char *)&g_c[c], sizeof t);
    memcpy((char *)&g_c[c], (char *)&g_c[c + by], sizeof t);
    memcpy((char *)&g_c[c + by], (char *)&t, sizeof t);
    g_key = g_key == c ? c + by : g_key == c + by ? c : g_key;
    for (c = 0; c < NLOOK; c++)
        g_look[c].name[0] = 0;
    g_nlook = 0;
    move(by);
}

void chosen()                           // RETURN
{
    int b, t;
    if (g_view == PICK) {
        if (!picked(g_cur, &b, &t))
            return;
        busy(1);
        if (t < 0) {
            t = g_base == b ? g_base = -1, 1 : use(b);
            busy(0);
            if (!t)
                wrong();
            else {
                all();
                say(g_base < 0 ? "" : g_ntb ? "RETURN opens it" : "It has no tables yet: the menu Base");
            }
        } else {
            t = open_table(t);
            busy(0);
            if (!t)
                wrong();
            else
                view(FORM);
        }
    } else if (g_view == TABLE)
        view(FORM);
    else if (g_view == FORM) {
        if (!done())
            return;
        if (g_cur < g_nl - 1)
            move(1);
        else if (save()) {
            int more = g_fresh;
            shown_row();
            if (more) {
                fresh_row();
                say("It is in the table. The next one:");
            } else {
                all();
                say("It is in the table");
            }
        }
    } else
        move(1);
}

void key(int c)
{
    int n, des = g_view == DESIGN || g_view == REPORT;
    if (c == K_UP || c == K_DOWN) {
        move(c == K_UP ? -1 : 1);
        return;
    }
    if (c == K_LEFT || c == K_RIGHT) {
        n = c == K_LEFT ? -1 : 1;
        if (g_view == FORM)
            to_row(g_fresh ? g_count - 1 : g_pos + n);
        else if (g_view == TABLE) {
            if (g_left + n >= 0 && g_left + n < g_nc) {
                g_left += n;
                all();
                hint();
            }
        } else if (des && g_cur >= first() && done()) {
            n += g_prop;
            if (n >= 0 && n < (g_view == REPORT ? 4 : 3))
                g_prop = n;
            draw(g_cur);
        }
        return;
    }
    if (c >= 256)
        return;
    if (c == 13 || c == 9)
        chosen();
    else if (c == 14)
        fresh_row();
    else if (c == 6)
        find();
    else if (c == 27) {
        if (g_on) {
            g_on = 0;
            draw(g_cur);
        } else if (g_view == FORM) {
            memset(g_dirty, 0, NC);
            shown_row();
            all();
            say("As it was");
        }
    } else if (g_view == PICK || g_view == TABLE)
        ;
    else if (des && g_cur >= first() && g_prop != 0 && !g_on && (c == ' ' || c == '+' || c == '-')) {
        struct Col *q = &g_c[g_cur - first()];
        if (c != ' ')
            swap(c == '+' ? -1 : 1);
        else if (g_prop == 1) {
            if (g_view == DESIGN)
                q->show = !q->show;
            else
                q->rshow = !q->rshow;
            draw(g_cur);
        } else if (g_prop == 3 && !q->text) {
            q->sum = !q->sum;
            draw(g_cur);
        }
    } else if (!(des && g_cur >= first() && (g_prop == 1 || g_prop == 3)) && (g_view != FORM || g_nl)) {
        begin();
        n = strlen(g_ed);
        if (c == 127 || c == 8) {
            if (n) {
                do
                    n--;
                while (n && (g_ed[n] & 0xC0) == 0x80);
                g_ed[n] = 0;
            }
        } else if (c == 21)
            g_ed[0] = 0;
        else if (c >= 32) {
            int most = g_view == FORM ? g_c[g_line[g_cur]].from[0] ? 30 : g_c[g_line[g_cur]].text ? g_c[g_line[g_cur]].text : 11 : g_view == NEWTAB ? 35 : 59;
            if (n < most || (c & 0xC0) == 0x80 && n < most) {
                g_ed[n] = c;
                g_ed[n + 1] = 0;
            }
        }
        draw(g_cur);
    }
}

void grid(struct DeskEvent *e)          // a click on the cells
{
    int k = g_top + e->key, p;
    if (e->key >= BODY)
        return;
    if (g_view == TABLE) {
        if (e->key && g_top + e->key - 1 < (int)g_count) {
            if (g_pos == g_top + e->key - 1)
                view(FORM);
            else
                to_row(g_top + e->key - 1);
        }
        return;
    }
    if (k >= total() || (g_view == DESIGN && k < 1) || (g_view == REPORT && k == 4))
        return;
    if (g_view == PICK && k == g_cur) {
        chosen();
        return;
    }
    if (k != g_cur)
        move(k - g_cur);
    if ((g_view == DESIGN || g_view == REPORT) && k >= first() && done()) {
        for (p = g_view == REPORT ? 3 : 2; p && e->col < prop_at(p); p--)
            ;
        if (p == g_prop && p && !(p == 2)) {
            key(' ');
            return;
        }
        g_prop = p;
        draw(g_cur);
    }
}

void record(int k)                      // New, Save, Delete, Undo, Find, All
{
    if (g_table < 0) {
        say("Choose a table first");
        return;
    }
    if (k == 0)
        fresh_row();
    else if (k == 1) {
        if (save()) {
            shown_row();
            all();
            say("It is in the table");
        }
    } else if (k == 2)
        delete_row();
    else if (k == 3) {
        g_on = 0;
        key(27);
    } else if (k == 4)
        find();
    else if (save()) {
        g_find[0] = 0;
        g_pos = 0;
        counted();
        view(FORM);
    }
}

int main(int argc, char **argv)
{
    char words[80];
    const char *base = 0, *table = 0;
    struct DeskEvent e;
    int i, k;
    words[0] = 0;
    for (i = 1; i < argc; i++)
        if (argv[i][0] == '-') {
            k = strlen(words);
            if (k + strlen(argv[i]) + 2 < sizeof words) {
                strcat(words, argv[i]);
                strcat(words, " ");
            }
            if (!argv[i][2] && argv[i][1] != 'p' && i + 1 < argc && strlen(words) + strlen(argv[i + 1]) + 2 < sizeof words) {
                strcat(words, argv[++i]);
                strcat(words, " ");
            }
        } else if (!base)
            base = argv[i];
        else
            table = argv[i];
    if (desk_open() < 0) {
        printf("deskforms: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Forms", 4, 4, COLS + 5, ROWS * 7 + 20);
    if (g_win < 0)
        return 1;
    win_menu(g_win, "Base|Open|New base|New table|Make it|Delete table|Quit");
    win_menu(g_win, "View|Bases|Form|Table|Design|Report");
    win_menu(g_win, "Record|New|Save|Delete|Undo|Find|All");
    win_menu(g_win, "Report|Show|Print|Save");
    g_bar = ctl_scroll(g_win, 1, 3, ROWS * 7);
    g_grid = ctl_sgrid(g_win, 4, 3, COLS, ROWS);
    g_b[0] = ctl_button(g_win, 1, 6 + ROWS * 7, 5, "|<");
    g_b[1] = ctl_button(g_win, 7, 6 + ROWS * 7, 5, "<");
    g_b[2] = ctl_button(g_win, 13, 6 + ROWS * 7, 5, ">");
    g_b[3] = ctl_button(g_win, 19, 6 + ROWS * 7, 5, ">|");
    g_b[4] = ctl_button(g_win, 26, 6 + ROWS * 7, 7, "New");
    g_b[5] = ctl_button(g_win, 34, 6 + ROWS * 7, 8, "Save");
    g_b[6] = ctl_button(g_win, 43, 6 + ROWS * 7, 8, "Find");
    g_b[7] = ctl_button(g_win, 56, 6 + ROWS * 7, 10, "Delete");
    win_show(g_win);
    say("hellendb starts ...");
    busy(1);
    i = db_start(words);
    if (!i)
        bases();
    busy(0);
    if (i < 0)
        say("hellendb is missing: cpk install hellendb");
    else {
        for (k = 0; base && k < g_ndb; k++)
            if (!strcmp(g_db[k], base) && use(k))
                for (i = 0; table && i < g_ntb; i++)
                    if (!strcmp(g_tb[i], table) && open_table(i))
                        break;
        view(g_table >= 0 ? FORM : PICK);
        if (db_err[0])
            wrong();
    }
    for (;;) {
        i = desk_event(&e, k_wait());
        if (i < 0)
            break;
        if (!i) {
            k_alone();
            continue;
        }
        if (e.kind == EV_CLOSE || (e.kind == EV_MENU && e.ctl == 0 && e.key == 5)) {
            if (leave())
                break;
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 2)
                record(e.key);
            else if (e.ctl == 0 && e.key == 3)
                base_menu(3);
            else if (leave()) {
                if (e.ctl == 0)
                    base_menu(e.key);
                else if (e.ctl == 1)
                    view(e.key);
                else
                    reports(e.key);
            }
        } else if (e.kind == EV_CLICK) {
            for (k = 0; k < 8 && e.ctl != g_b[k]; k++)
                ;
            if (g_table < 0 || g_view == NEWTAB)
                say("Choose a table first");
            else if (k < 4 && g_view != FORM && g_view != TABLE) {
                if (leave())
                    view(FORM);
            } else if (k < 4)
                to_row(k == 0 ? 0 : k == 1 ? g_fresh ? g_count - 1 : g_pos - 1 : k == 2 ? g_pos + 1 : g_count - 1);
            else if (g_view == DESIGN || g_view == REPORT) {
                if (leave()) {
                    view(FORM);
                    if (k != 5)
                        record(k == 4 ? 0 : k == 6 ? 4 : 2);
                }
            } else
                record(k == 4 ? 0 : k == 5 ? 1 : k == 6 ? 4 : 2);
        } else if (e.kind == EV_SCROLL) {
            k = e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? 2 - BODY : BODY - 2;
            if (g_view == TABLE)
                to_row(g_pos + k < 0 ? 0 : g_pos + k);
            else if (g_view == PICK)
                move(k);
        } else if (e.kind == EV_GRID)
            grid(&e);
        else if (e.kind == EV_KEY)
            k_text(e.text);
    }
    db_stop();
    win_close(g_win);
    desk_close();
    return 0;
}
