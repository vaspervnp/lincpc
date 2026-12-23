// sbedit.cpp - SuperBASIC: the editor of the desktop for programs of sb (plan item 156)
//
//      desksb [file.sb]
//
//      on the PC:   tools/lcc.py sdk/desk/sbedit.cpp -o DESKSB --pages 41
//
// Notepad's editor (edit.h) with what a language wants around it:
//   TAB       completes the word at the cursor: a word of the language, or a name the program
//             has already; when several fit, as far as they agree, and they are shown
//   CTRL+W    help on the word at the cursor: how it is written, and what it does
//   CTRL+A    the help's book, sbhelp, in a window of its own, at the page of that word
//   CTRL+R    saves, and runs the program in a Terminal window (sb -w: it waits for a key at the end)
//   CTRL+K    saves, and has sb look for mistakes (sb -c); the cursor goes to the line of one
// and the menus: File, Run (Run, Check), Help (This word, Help pages, Keys).
//
// The words and what is said of them are a file, /usr/share/sb/help.txt: a word, how it is written
// and what it does, with a TAB between them. It is read when asked, not kept. tools/mksbhelp.py
// makes it, and the book, of sdk/sb/help.src (plan item 165).
// A program that takes the screen (mode, plot, sprites) draws nothing in a window: such a one is
// run from a console, `sb file.sb`.
// The desktop starts it, and a program's pages and those of the one that starts it are 127 at
// most: desk has 86, so this has 41 (the Makefile's --pages), and the text what fits in them.
// The window's size is the user's (plan item 172), but the text's rows as the desktop shows them
// are kept for 17 lines of 56 columns, and there is no page left for more: in a smaller window the
// grid, the status and the hints are laid out for it; in a larger one they stay as they come.
#define DESK_SIZE
#define ED_SIZE
#define ED_C0 56
#define ED_R0 17
#define ED_BELOW 28
enum { TMAX = 6000, COLS = 56, ROWS = 17 };
#define ED_FULL "The program is full (6000 bytes)"
#define ED_LONG "Too long: the editor holds 6000 bytes"
#define U_BUF 512
#define ED_TITLE "SuperBASIC"
#define ED_EXT "sb"
#include "edit.h"

enum { NC = 12, CW = 20 };
const char *HELP = "/usr/share/sb/help.txt";
int g_hints;                            // two lines under the status: help, or the words that fit
int h_fd = -1, h_n, h_p;                // the file as it is read: u_buf holds h_n bytes of it
char h_line[180];
char *h_syn, *h_desc;                   // the line's second and third part
char c_w[NC][CW];                       // the words that fit
int c_n;

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int is_word(int c) { return (c >= '0' && c <= '9') || (lower(c) >= 'a' && lower(c) <= 'z') || c == '_'; }

int same(const char *a, const char *b, int n)   // n characters, whatever their case
{
    for (int i = 0; i < n; i++)
        if (lower(a[i]) != lower(b[i]))
            return 0;
    return 1;
}

// ---------------------------------------------------------------- the help file
int h_open()
{
    if (h_fd >= 0)
        close(h_fd);
    h_fd = open(HELP, O_RDONLY, 0);
    h_n = h_p = 0;
    return h_fd;
}

int h_next()                            // the next line into h_line, cut in three: 0 at the end
{
    int n = 0;
    for (;;) {
        if (h_p >= h_n) {
            h_n = read(h_fd, u_buf, 512);
            h_p = 0;
            if (h_n <= 0)
                break;
        }
        int c = u_buf[h_p++];
        if (c == '\n')
            break;
        if (n < 178)
            h_line[n++] = c;
    }
    h_line[n] = 0;
    if (!n && h_n <= 0)
        return 0;
    h_syn = h_desc = h_line + n;
    char *t = strchr(h_line, '\t');
    if (t) {
        *t = 0;
        h_syn = t + 1;
        t = strchr(h_syn, '\t');
        if (t) {
            *t = 0;
            h_desc = t + 1;
        }
    }
    return 1;
}

void h_close()
{
    if (h_fd >= 0)
        close(h_fd);
    h_fd = -1;
}

void hints(const char *a, const char *b)       // the two lines under the status (a label holds
{                                               // 32 characters: these are a grid's rows, of 56)
    char row[60];
    int n = strlen(a), cut = n;
    if (!*b && n > ED_COLS) {           // one line, longer than the window is wide (a desktop of 40
        for (cut = ED_COLS; cut > 0 && a[cut] != ' '; cut--)        // columns, plan item 174): its
            ;                           // last words on the second line
        if (cut)
            b = a + cut + 1;
        else
            cut = n;
    }
    for (int k = 0; k < 2; k++) {
        const char *t = k ? b : a;
        n = k ? strlen(t) : cut;
        memset(row, ' ', 56);
        row[ED_COLS] = 0;               // (the grid is as wide as the text's)
        memcpy(row, t, n > ED_COLS ? ED_COLS : n);
        grid_put(g_win, g_hints, k, 0, row);
    }
}

void hints0()                           // the keys, as the window first shows them (^: CTRL, where
{                                       // the window is narrow)
    if (ED_COLS < 55)
        hints("TAB completes  ^W explains  ^A help", "^R runs  ^K checks  ^S saves");
    else
        hints("TAB completes a word  CTRL+W explains it  CTRL+A: help", "CTRL+R runs the program  CTRL+K checks it  CTRL+S saves");
}

// ---------------------------------------------------------------- the word at the cursor
int word_start()
{
    int a = g_cur;
    if (a > 0 && (g_text[a - 1] == '$' || g_text[a - 1] == '!'))
        a--;
    while (a > 0 && is_word(g_text[a - 1]))
        a--;
    return a;
}

int word_end()
{
    int e = g_cur;
    while (e < g_len && is_word(g_text[e]))
        e++;
    if (e < g_len && g_text[e] == '$')  // (chr$, inkey$: the $ is part of the word)
        e++;
    return e;
}

void help_word()                        // CTRL+W
{
    int a = word_start(), e = word_end(), n = e - a;
    if (!n) {
        hints("The cursor is on no word", "");
        return;
    }
    if (h_open() < 0) {
        hints("The help is not there (/usr/share/sb/help.txt)", "");
        return;
    }
    while (h_next()) {
        if ((int)strlen(h_line) == n && same(h_line, g_text + a, n)) {
            hints(h_syn, h_desc);
            h_close();
            return;
        }
    }
    h_close();
    hints("Not a word of the language: a name of the program's", "");
}

// ---------------------------------------------------------------- TAB: the word completed
void c_add(const char *w, int n)
{
    if (n >= CW || c_n >= NC)
        return;
    for (int i = 0; i < c_n; i++)
        if ((int)strlen(c_w[i]) == n && same(c_w[i], w, n))
            return;
    memcpy(c_w[c_n], w, n);
    c_w[c_n++][n] = 0;
}

void complete()
{
    int a = word_start(), n = g_cur - a, i, k;
    if (!n) {                           // no word: two columns in
        insert(' ');
        insert(' ');
        return;
    }
    c_n = 0;
    for (i = 0; i < g_len; ) {          // the names the program has, this one left out
        if (!is_word(g_text[i])) {
            i++;
            continue;
        }
        if (g_text[i] >= '0' && g_text[i] <= '9') {     // (a number, with its letters: 1e, 0FF)
            while (i < g_len && is_word(g_text[i]))
                i++;
            continue;
        }
        k = i;
        while (k < g_len && is_word(g_text[k]))
            k++;
        if (k < g_len && (g_text[k] == '$' || g_text[k] == '!'))
            k++;
        if (i != a && k - i > n && same(g_text + i, g_text + a, n))
            c_add(g_text + i, k - i);
        i = k;
    }
    if (h_open() >= 0) {                // the words of the language
        while (h_next())
            if ((int)strlen(h_line) > n && same(h_line, g_text + a, n))
                c_add(h_line, strlen(h_line));
        h_close();
    }
    if (!c_n) {
        hints("No word starts like that", "");
        return;
    }
    int all = strlen(c_w[0]);           // as far as they all agree
    for (i = 1; i < c_n; i++) {
        for (k = 0; k < all && lower(c_w[i][k]) == lower(c_w[0][k]); k++)
            ;
        all = k;
    }
    for (k = n; k < all; k++)
        insert(c_w[0][k]);
    if (c_n == 1) {
        hints("", "");
        return;
    }
    char line[60];
    line[0] = 0;
    for (i = 0; i < c_n; i++) {
        if (strlen(line) + strlen(c_w[i]) + 2 > 55) {
            strcat(line, "...");
            break;
        }
        strcat(line, c_w[i]);
        strcat(line, "  ");
    }
    hints(line, c_n == NC ? "(and perhaps more)" : "");
}

// ---------------------------------------------------------------- Run, Check
int saved()                             // the program is in its file: 1
{
    if (!g_path[0] || g_changed)
        save();
    return g_path[0] && !g_changed;
}

// sb is started by the desktop (desk_run), not from here. This program and the desktop are 41 and
// 86 pages, all 127 there are, and what a program starts may not lie over it: a shell started
// from here got the first pages of the desktop's, and sb's 96 then had no room beside the shell
// ("sb does not start", in an editor that the start menu started: found by the user, 2026-12-22;
// an editor started from a Terminal lay elsewhere, and so did the test's). What the desktop
// starts lies over this program, at the bottom, and sb over the rest. What is to be run goes
// in a file: a message to the desktop holds some sixty characters, a file's name alone as many.
// (A check's shell is started with no console, "!": desk.h, desk_run.)
char g_scr[20];                         // /tmp/sbsN, N this process; a check's answer /tmp/sboN

int sb_script(const char *how, int out) // "/usr/bin/sb <how> <the file>" [> the answer]: 0, or -1
{
    char cmd[112];
    strcpy(g_scr, "/tmp/sbs");
    u_num(g_scr, getpid());
    strcpy(cmd, "/usr/bin/sb ");
    strcat(cmd, how);
    strcat(cmd, g_path);
    if (out) {                          // (a line after it: a sb that did not start leaves that one)
        g_scr[7] = 'o';
        strcat(cmd, " > ");
        strcat(cmd, g_scr);
        strcat(cmd, "\necho >> ");
        strcat(cmd, g_scr);
        unlink(g_scr);
        g_scr[7] = 's';
    }
    strcat(cmd, "\n");
    int fd = open(g_scr, O_WRONLY | O_CREAT | O_TRUNC, 0600), n = strlen(cmd);
    if (fd < 0)
        return -1;
    n = write(fd, cmd, n) == n ? 0 : -1;
    close(fd);
    return n;
}

// Terminal runs it (deskterm @file: the line of the file), with no shell between: sb's memory
// must not lie over the program that starts it, and Terminal's is one piece at the bottom
void run_prog()
{
    char cmd[40];
    struct stat st;
    if (!saved())
        return;
    if (stat("/usr/bin/deskterm", &st) < 0 || sb_script("-w ", 0) < 0) {
        status("The Terminal does not start (/usr/bin/deskterm)");
        return;
    }
    strcpy(cmd, "/usr/bin/deskterm @");
    strcat(cmd, g_scr);
    desk_run(cmd);
    status("Runs in a Terminal window");
}

// sb -c, through a shell (above), its answer in a file: the first line of it
void check_prog()
{
    char cmd[32];
    if (!saved())
        return;
    int n = 0, fd;
    if (!sb_script("-c ", 1)) {
        strcpy(cmd, "!/bin/sh ");       // (!: with no console, or the shell would set its modes)
        strcat(cmd, g_scr);
        desk_busy(1);
        desk_run(cmd);
        g_scr[7] = 'o';
        for (int t = 0; t < 300 && n <= 0; t++) {      // (half a minute at most)
            msleep(100);
            fd = open(g_scr, O_RDONLY, 0);
            if (fd >= 0) {
                n = read(fd, u_buf, 200);
                close(fd);
                if (n > 0 && !memchr(u_buf, '\n', n))  // (not all of its line yet)
                    n = 0;
            }
        }
        desk_busy(0);
        unlink(g_scr);
        g_scr[7] = 's';
        unlink(g_scr);
    }
    if (n > 0 && u_buf[0] == '\n')      // (the shell's line alone: sb did not start)
        n = 0;
    if (n <= 0) {
        status("sb does not start (/usr/bin/sb)");
        return;
    }
    u_buf[n] = 0;
    char *e = strchr(u_buf, '\n');
    if (e)
        *e = 0;
    char *l = 0, *b = u_buf;
    for (char *q = u_buf; *q; q++) {
        if (!memcmp(q, " in line ", 9))
            l = q;
        if (!l && *q == '/')            // (in order: said without the file's directories)
            b = q + 1;
    }
    status(l ? "A mistake" : "Checked");
    hints(l ? u_buf : b, "");
    if (l) {                            // the cursor to the mistake's line
        int line = atoi(l + 9);
        if (line > 0) {
            g_cur = line_start(line - 1);
            g_follow = 1;
        }
    }
}

// ---------------------------------------------------------------- the help's book
// sbhelp, a window of its own (sdk/desk/sbhelp.cpp): at the page of the word at the cursor, if
// there is one. The desktop starts it (desk_run): started from here, its memory would lie over
// the desktop's, and the two would exchange it at every turn.
void help_pages()
{
    char cmd[48];
    struct stat st;
    if (stat("/usr/bin/sbhelp", &st) < 0) {
        hints("The help's pages are not there (/usr/bin/sbhelp)", "");
        return;
    }
    strcpy(cmd, "/usr/bin/sbhelp ");
    int a = word_start(), e = word_end(), n = e - a;
    if (n > 0 && n <= 16)
        memcpy(cmd + 16, g_text + a, n);
    else
        n = 0;
    cmd[16 + n] = 0;
    if (!n)
        cmd[15] = 0;
    desk_run(cmd);
    hints("The help opens in a window of its own", "");
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desksb: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("SuperBASIC", 4, 4, ED_C0 + 5, 14 + ED_R0 * 7 + 28);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_menu(g_win, "File|New|Open|Save|Save as|Quit");
    win_menu(g_win, "Run|Run|Check");
    win_menu(g_win, "Help|This word|Help pages|Keys");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ROWS * 7 + 2, "");
    g_hints = ctl_grid(g_win, 1, 14 + ROWS * 7 + 12, 56, 2);
    hints0();
    if (argc > 1) {
        set_path(argv[1]);
        ed_named();
        load(g_path);
    }
    show();
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            for (char *p = e.text; *p; p++) {
                int c = *p & 255;
                if (g_esc)
                    ed_key(c);
                else if (c == 9)
                    complete();
                else if (c == 23)
                    help_word();
                else if (c == 1)
                    help_pages();
                else if (c == 18)
                    run_prog();
                else if (c == 11)
                    check_prog();
                else
                    ed_key(c);
            }
            show();
        } else if (e.kind == EV_GRID) {
            ed_click(e.key, e.col);
            show();
        } else if (e.kind == EV_SCROLL) {
            if (ed_scroll(e.key))
                show();
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 0)
                ed_file(e.key);
            else if (e.ctl == 1) {
                if (e.key == 0)
                    run_prog();
                else
                    check_prog();
            } else if (e.key == 0)
                help_word();
            else if (e.key == 1)
                help_pages();
            else
                hints0();
            show();
        } else if (e.kind == EV_SIZE) {         // the user gave the window another size
            ed_place(e.ctl, e.key);
            ctl_place(g_win, g_hints, 1, 14 + ED_ROWS * 7 + 12, ED_COLS, 2);
            hints0();                           // (a grid placed is empty)
            show();
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    return 0;
}
