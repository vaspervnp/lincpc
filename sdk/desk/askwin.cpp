// askwin.cpp - Assistant: a conversation with a model on the PC, or with Claude, by way of LinCPC Bridge (plan item 256)
//
//      deskask
//
//      on the PC:   tools/lcc.py sdk/desk/askwin.cpp -o DESKASK --pages 41
//
// What was said lies in a file of /tmp as it came, lines as long as they were; where its rows begin and how long they are is in
// memory, with whose each is. An answer is seen as it comes, and may be stopped (ESC). The last answer, or the last program
// in one, can be saved as a file; a file's text can be sent along with a question.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE
#include <desk.h>
#include <http.h>
#define U_BUF 512
#include "util.h"
#include "keys.h"
#define FD_NOFILE
#include "filedlg.h"
#include "../bridge/brask.h"
#include "../bridge/asker.h"

enum { COLS = 74, C0 = 58, R0 = 18, FORM = 3, ROWS = 20, NROW = 700, LONG = 222 };
enum { MINE = 1, PROG, HINT };          // whose a row is: 0 the model's, MINE the user's, a program's, ours
int g_win, g_grid, g_bar, g_say, g_b;
int g_cols = C0, g_rows = R0;
unsigned g_row[NROW];                   // where a row begins in the file; its bytes; whose it is
char g_rn[NROW], g_rw[NROW];
int g_nrow, g_top;
unsigned g_len;                         // of the file
int g_fd = -1;
char g_tmp[20];
char g_cur[2 * COLS + 4];               // the last row, while it grows: its bytes, its columns, the cut behind the last blank
int g_cn, g_cc, g_cut;
int g_who;                              // whose it is
char g_q[LONG + 4];                     // the question that is being written
char g_file[64];                        // what goes along with it
unsigned g_a0, g_a1, g_p0, g_p1;        // the last answer, the last program in the file
int g_model, g_about, g_busy, g_gone, g_stop;
char g_st[COLS], g_t[2 * COLS + 8], g_note[82];

void say(const char *s)                 // below; a label shows 31 letters, two stand side by side
{
    char t[34];
    for (int k = 0; k < 2; k++) {
        int n = 0;
        while (s[n] && n < 31)
            n++;
        while (n && s[n] && (s[n] & 0xC0) == 0x80)
            n--;
        memcpy(t, s, n);
        t[n] = 0;
        s += n;
        ctl_text(g_win, g_say + k, t);
    }
}

// ---- rows ---------------------------------------------------------------------------------------------------
void put_row(int r, char *t, int style) // t, UTF-8 with room behind it, as row r of the grid
{
    int n = strlen(t), col = 0, k, c;
    char *p = t;
    for (k = 0; k < n; k++)
        col += (t[k] & 0xC0) != 0x80;
    for (; col < g_cols; col++)
        t[n++] = ' ';
    t[n] = 0;
    for (col = 0; *p;) {
        for (n = k = 0; p[n] && (n < 54 || (p[n] & 0xC0) == 0x80); n++)
            k += (p[n] & 0xC0) != 0x80;
        c = p[n];
        p[n] = 0;
        grid_put(g_win, g_grid, r, col, p);
        p[n] = c;
        p += n;
        col += k;
    }
    if (style) {
        memset(g_st, style, g_cols);
        grid_style(g_win, g_grid, r, 0, g_st, g_cols);
    }
}

int style_of(int who) { return who == MINE ? GA_STRONG : who == PROG ? GA_CODE : who == HINT ? GA_EM : GA_PLAIN; }

int shown() { return g_rows - FORM; }

void row(int k)                         // row k of what was said, if it is in sight
{
    int r = k - g_top;
    if (r < 0 || r >= shown())
        return;
    g_t[0] = 0;
    if (k < g_nrow) {
        lseek(g_fd, g_row[k]);
        read(g_fd, g_t, g_rn[k]);
        g_t[g_rn[k]] = 0;
    } else if (k == g_nrow && g_cn) {
        memcpy(g_t, g_cur, g_cn);
        g_t[g_cn] = 0;
    }
    int n = strlen(g_t);
    if (n && g_t[n - 1] == ' ')         // (the blank at which it was cut may stand behind the edge)
        g_t[n - 1] = 0;
    put_row(r, g_t, style_of(k < g_nrow ? g_rw[k] : k == g_nrow ? g_who : 0));
}

void bar() { scroll_set(g_win, g_bar, g_top, g_nrow + (g_cn > 0), shown()); }

void form()                             // the question: three rows, their end where the cursor is
{
    int k, n, r, cells = 0, room = g_cols - 2, skip;
    char *s = g_q;
    for (k = 0; g_q[k]; k++)
        cells += (g_q[k] & 0xC0) != 0x80;
    for (skip = 0; cells - skip >= room * FORM; skip += room)   // (longer than they are: its end)
        for (k = 0; k < room; k++)
            do
                s++;
            while ((*s & 0xC0) == 0x80);
    cells -= skip;
    for (r = 0; r < FORM; r++) {
        strcpy(g_t, r ? "  " : g_file[0] ? "+ " : "> ");
        n = 2;
        for (k = 0; k < room && *s; k++)
            do
                g_t[n++] = *s++;
            while ((*s & 0xC0) == 0x80);
        g_t[n] = 0;
        put_row(shown() + r, g_t, GA_HEAD);
    }
    grid_cursor(g_win, g_grid, shown() + cells / room, 2 + cells % room);
}

void all()
{
    for (int r = 0; r < shown(); r++)
        row(g_top + r);
    bar();
    form();
}

void to(int top)
{
    int most = g_nrow + (g_cn > 0) - shown();
    if (top > most)
        top = most;
    if (top < 0)
        top = 0;
    if (top == g_top)
        return;
    g_top = top;
    for (int r = 0; r < shown(); r++)
        row(g_top + r);
    bar();
}

void keep(int n)                        // the first n bytes of g_cur are a row
{
    if (g_nrow == NROW) {               // (the oldest quarter is forgotten here, the model has it)
        int k = NROW / 4;
        memmove((char *)g_row, (char *)(g_row + k), (NROW - k) * 2);
        memmove(g_rn, g_rn + k, NROW - k);
        memmove(g_rw, g_rw + k, NROW - k);
        g_nrow -= k;
        g_top = g_top > k ? g_top - k : 0;
    }
    g_row[g_nrow] = g_len;
    g_rn[g_nrow] = n;
    g_rw[g_nrow] = g_who;
    lseek(g_fd, g_len);
    write(g_fd, g_cur, n);
    g_len += n;
    row(g_nrow++);
    // the last row in sight, unless the user looks at an earlier one
    if (g_nrow - g_top == shown() + 1) {
        if (g_who != HINT && !(g_nrow & 1) && g_busy) {         // (two rows at once: half the drawing)
            g_top += 2;
        } else
            g_top++;
        for (int r = 0; r < shown(); r++)
            row(g_top + r);
        bar();
    }
}

void add(int c)                         // a byte of what is said
{
    if (c == '\n') {
        keep(g_cn);
        g_cn = g_cc = g_cut = 0;
        lseek(g_fd, g_len++);
        write(g_fd, "\n", 1);
        return;
    }
    if (c == ' ' && g_cc == g_cols && g_who != PROG) {
        g_cur[g_cn++] = c;
        keep(g_cn);
        g_cn = g_cc = g_cut = 0;
        return;
    }
    if ((c & 0xC0) != 0x80 && g_cc == g_cols) {
        int n = g_who != PROG && g_cut && c != ' ' ? g_cut : g_cn;
        keep(n);
        g_cn -= n;
        memmove(g_cur, g_cur + n, g_cn);
        for (g_cc = n = 0; n < g_cn; n++)
            g_cc += (g_cur[n] & 0xC0) != 0x80;
        g_cut = 0;
    }
    g_cur[g_cn++] = c;
    g_cc += (c & 0xC0) != 0x80;
    if (c == ' ')
        g_cut = g_cn;
}

void text(const char *s, int who)
{
    g_who = who;
    for (; *s; s++)
        add(*s & 255);
}

void end_row()                          // what stands there is a line
{
    if (g_cn)
        add('\n');
}

// ---- the conversation ------------------------------------------------------------------------------------------
int event(int wait);

int begin()                             // a new one: 1 it can begin
{
    int r;
    desk_busy(1);
    say("The bridge is asked ...");
    r = ak_new(g_model, g_about);
    desk_busy(0);
    if (r != 200) {
        say(ak_why);
        return 0;
    }
    strcpy(g_note, ak_who);
    strcat(g_note, ", ");
    strcat(g_note, ak_model);
    win_title(g_win, g_note);
    say(g_about ? "About SuperBASIC. Write, then RETURN" : "Write your question, then RETURN");
    return 1;
}

void clear()
{
    if (g_fd >= 0)
        close(g_fd);
    g_fd = open(g_tmp, O_RDWR | O_CREAT | O_TRUNC, 0600);
    g_len = g_a0 = g_a1 = g_p0 = g_p1 = 0;
    g_nrow = g_top = g_cn = g_cc = g_cut = 0;
    all();
}

void ask()                              // RETURN: the question goes, the answer comes
{
    int r, c, again, drawn = 0, dots = 0;
    if (g_busy || !g_q[0])
        return;
    if (!ak_id[0] && !begin())
        return;
    if (g_len > 50000u) {
        say("It is long: begin a new one (menu Assistant)");
        return;
    }
    to(NROW);
    end_row();
    if (g_nrow)
        add('\n');
    text(g_q, MINE);
    if (g_file[0]) {
        text(" [", MINE);
        text(g_file, MINE);
        text("]", MINE);
    }
    end_row();
    say("It thinks. ESC stops it");
    desk_busy(1);
    g_busy = 1;
    g_stop = 0;
    for (again = 0; again < 2; again++) {
        r = ak_say(g_q, g_file[0] ? g_file : 0);
        if (r != 404 || ak_new(g_model, g_about) != 200)
            break;                      // (404: the bridge has started again and knows nothing of it)
    }
    if (r == 200) {
        g_q[0] = g_file[0] = 0;
        form();
        g_who = 0;
        g_a0 = g_len;
        unsigned p = 0;
        for (int turns = 1;; turns++) {
            int ready = ak_ready();
            if (!ready || !(turns & 63)) {      // (also where more comes than can be drawn)
                if (drawn && !ready) {  // (all that has come is shown: the row that grows)
                    row(g_nrow);
                    drawn = 0;
                }
                if (event(ready ? 0 : 3) < 0)
                    g_gone = g_stop = 1;
                if (g_stop) {
                    ak_stop();
                    strcpy(ak_why, "Stopped");
                    break;
                }
                if (!ready)
                    continue;
            }
            c = ak_next();
            if (c < 0)
                break;
            if (c == 1) {
                strcpy(g_note, "It thinks");
                for (int k = 0; k <= dots; k++)
                    strcat(g_note, ".");
                dots = (dots + 1) & 7;
                say(g_note);
            } else if (c == 3) {
                end_row();
                g_who = PROG;
                p = g_len;
            } else if (c == 4) {
                end_row();
                g_who = 0;
                if (g_len > p) {
                    g_p0 = p;
                    g_p1 = g_len;
                }
            } else if (c >= ' ' || c == '\n') {
                if (!g_cn && c == '\n' && g_len == g_a0)
                    continue;           // (no empty lines first)
                add(c);
                drawn = 1;
            }
        }
        row(g_nrow);
        end_row();
        g_a1 = g_len;
    }
    g_busy = 0;
    desk_busy(0);
    if (g_gone)
        return;
    bar();
    say(ak_why[0] ? ak_why : g_p1 > g_a0 ? "Save program keeps what it wrote" : "RETURN asks, cursor keys: up, down");
}

// ---- files -------------------------------------------------------------------------------------------------------
void save(unsigned a, unsigned b, const char *kind)
{
    char path[64];
    int fd, n, r;
    if (a >= b) {
        say("There is none yet");
        return;
    }
    path[0] = 0;
    r = u_dialog(1, kind, path);
    if (r <= 0) {
        if (r < 0)
            say("The file dialog is missing");
        return;
    }
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    r = fd >= 0;
    while (r && a < b) {
        n = b - a > U_BUF ? U_BUF : b - a;
        lseek(g_fd, a);
        n = read(g_fd, u_buf, n);
        r = n > 0 && write(fd, u_buf, n) == n;
        a += n;
    }
    if (fd >= 0)
        close(fd);
    strcpy(g_note, r ? "Saved: " : "It cannot be written: ");
    strcat(g_note, path);
    say(g_note);
}

int g_list, g_lw;

void ak_line(int k, char *t)
{
    if (k > 23)
        return;
    t[21] = 0;
    list_add(g_lw, g_list, t);
}

void choose()                           // which model: a list in a window
{
    struct DeskEvent e;
    int n, done = 0;
    g_lw = win_new("Who is asked", 20, 40, 34, 96);
    if (g_lw < 0)
        return;
    g_list = ctl_list(g_lw, 2, 4, 30, 8);
    desk_busy(1);
    n = ak_models();
    desk_busy(0);
    if (n < 0) {
        win_close(g_lw);
        say(ak_why);
        return;
    }
    win_show(g_lw);
    while (!done && desk_event(&e, -1) > 0)
        if (e.win == g_lw && e.kind == EV_CLOSE)
            done = 1;
        else if (e.win == g_lw && e.kind == EV_SELECT) {
            g_model = e.key;
            done = 2;
        }
    win_close(g_lw);
    if (done == 2) {
        clear();
        begin();
    }
}

void menu(struct DeskEvent *e)
{
    int k = e->key;
    if (e->ctl == 1) {
        g_about = k;
        clear();
        begin();
    } else if (k == 0) {
        clear();
        begin();
    } else if (k == 1)
        choose();
    else if (k == 2) {
        char path[64];
        strcpy(path, g_file);
        if (u_dialog(0, "*", path) > 0)
            strcpy(g_file, path);
        form();
        if (g_file[0]) {
            strcpy(g_note, "Goes along: ");
            strcat(g_note, g_file);
            say(g_note);
        }
    } else if (k == 3)
        save(g_a0, g_a1, "txt");
    else if (k == 4)
        save(g_p0, g_p1, g_about ? "sb" : "txt");
    else
        g_gone = 1;
}

// ---- what the user does ----------------------------------------------------------------------------------------------
char *g_lines;

void size(struct DeskEvent *e)
{
    g_cols = e->ctl - 4;
    g_rows = (e->key - 16) / 7;
    if (g_cols > COLS) g_cols = COLS;
    if (g_cols < 30) g_cols = 30;
    if (g_rows > ROWS) g_rows = ROWS;
    if (g_rows < FORM + 3) g_rows = FORM + 3;
    ctl_place(g_win, g_grid, 1, 2, g_cols, g_rows);
    ctl_place(g_win, g_bar, g_cols + 1, 2, 2, g_rows * 7);
    ctl_place(g_win, g_say, 1, 4 + g_rows * 7, 0, 0);
    ctl_place(g_win, g_say + 1, 32, 4 + g_rows * 7, 0, 0);
    // what was said, in rows of the new width
    unsigned at = 0, end = g_len;
    int old = g_nrow, n = 0, k, who = 0, i = 0;
    if (g_busy) {                       // (not while an answer comes: its rows stay as they are, cut by the grid)
        all();
        return;
    }
    char *w = g_lines;                  // (whose each line was, by the rows that begin one)
    if (!w)
        w = g_lines = (char *)malloc(NROW);
    for (k = 0; k < old; k++)
        if (!k || g_row[k] != g_row[k - 1] + g_rn[k - 1])
            w[n++] = g_rw[k];
    if (old)
        at = g_row[0];
    g_nrow = g_cn = g_cc = g_cut = 0;
    g_top = NROW;                       // (nothing is drawn meanwhile)
    while (at < end && i < n) {
        lseek(g_fd, at);
        k = read(g_fd, u_buf, 256);
        if (k <= 0)
            break;
        who = w[i];
        for (int j = 0; j < k; j++, at++) {
            g_who = w[i];
            int c = u_buf[j] & 255;
            if (c == '\n') {
                g_len = at - g_cn;
                keep(g_cn);
                g_cn = g_cc = g_cut = 0;
                if (++i >= n)
                    break;
            } else {
                g_len = at - g_cn;
                add(c);
            }
        }
    }
    g_len = end;
    g_who = who;
    g_top = g_nrow > shown() ? g_nrow - shown() : 0;
    all();
}

void key(int c)
{
    int n = strlen(g_q);
    if (c == 27) {
        if (g_busy)
            g_stop = 1;
        else {
            g_q[0] = g_file[0] = 0;
            form();
        }
    } else if (c == K_UP)
        to(g_top - 1);
    else if (c == K_DOWN)
        to(g_top + 1);
    else if (c == K_LEFT)
        to(g_top - shown() + 1);
    else if (c == K_RIGHT)
        to(g_top + shown() - 1);
    else if (c == 13)
        ask();
    else if (c == 127 || c == 8) {
        while (n > 1 && (g_q[n - 1] & 0xC0) == 0x80)
            n--;
        if (n)
            g_q[n - 1] = 0;
        form();
    } else if (c >= ' ' && c < 256 && n < LONG) {
        g_q[n] = c;
        g_q[n + 1] = 0;
        if ((c & 0xC0) != 0xC0 && !k_esc)
            form();
    }
}

int event(int wait)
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
    else if (e.kind == EV_MENU && !g_busy)
        menu(&e);
    else if (e.kind == EV_SCROLL)
        to(g_top + (e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : (e.key == SCROLL_PAGEUP ? -1 : 1) * (shown() - 1)));
    return 1;
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskask: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_tmp, "/tmp/.da");
    u_num(g_tmp, getpid());
    g_win = win_new("Assistant", 6, 8, C0 + 4, 16 + R0 * 7);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "Assistant|New|Model|Send file|Save text|Save program|Quit");
    win_menu(g_win, "About|Anything|SuperBASIC");
    g_grid = ctl_sgrid(g_win, 1, 2, C0, R0);
    g_bar = ctl_scroll(g_win, C0 + 1, 2, R0 * 7);
    g_say = ctl_label(g_win, 1, 4 + R0 * 7, "");
    ctl_label(g_win, 32, 4 + R0 * 7, "");
    clear();
    win_show(g_win);
    begin();
    while (!g_gone && event(k_wait()) >= 0)
        ;
    unlink(g_tmp);
    win_close(g_win);
    desk_close();
    return 0;
}
