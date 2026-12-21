// sbedit.cpp - SuperBASIC: the editor of the desktop for programs of sb (plan item 156)
//
//      desksb [file.sb]
//
//      on the PC:   tools/lcc.py sdk/desk/sbedit.cpp -o DESKSB --pages 52
//
// Notepad's editor (edit.h) with what a language wants around it:
//   TAB       completes the word at the cursor: a word of the language, or a name the program
//             has already; when several fit, as far as they agree, and they are shown
//   CTRL+W    help on the word at the cursor: how it is written, and what it does
//   CTRL+A    all the words of the language, in a window of their own (ESC closes it)
//   CTRL+R    saves, and runs the program in a Terminal window (sb -w: it waits for a key at the end)
//   CTRL+K    saves, and has sb look for mistakes (sb -c); the cursor goes to the line of one
// and the menus: File, Run (Run, Check), Help (This word, All words, Keys). "All words" is a second
// window with every word of the language, two lines a word.
//
// The words and what is said of them are a file, /usr/share/sb/help.txt: a word, how it is written
// and what it does, with a TAB between them. It is read when asked, not kept.
// A program that takes the screen (mode, plot, sprites) draws nothing in a window: such a one is
// run from a console, `sb file.sb`.
// The desktop starts it, and a program's pages and those of the one that starts it are 127 at
// most: desk has 86, so this has 41 (the Makefile's --pages), and the text what fits in them.
enum { TMAX = 6000, COLS = 56, ROWS = 17 };
#define ED_FULL "The program is full (6000 bytes)"
#define ED_LONG "Too long: the editor holds 6000 bytes"
#define U_BUF 512
#define ED_TITLE "SuperBASIC"
#define ED_EXT "sb"
#include "edit.h"

enum { HR = 16, HMAX = 150, NC = 12, CW = 20 };
const char *HELP = "/usr/share/sb/help.txt";
int g_hints;                            // two lines under the status: help, or the words that fit
int g_hwin = -1, g_hgrid, g_hbar;       // the window of all words
int g_htop, g_hn;                       // its first word, how many there are
unsigned h_off[HMAX];                   // where each word's line starts in the file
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
    for (int k = 0; k < 2; k++) {
        const char *t = k ? b : a;
        int n = strlen(t);
        memset(row, ' ', 56);
        row[56] = 0;
        memcpy(row, t, n > 56 ? 56 : n);
        grid_put(g_win, g_hints, k, 0, row);
    }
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

void help_page();

void help_word()                        // CTRL+W
{
    int a = word_start(), e = word_end(), n = e - a, k = 0;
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
            if (g_hwin >= 0) {          // the window of all words goes there too
                g_htop = k;
                help_page();
            }
            return;
        }
        k++;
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

void run_prog()
{
    char args[100];
    if (!saved())
        return;
    strcpy(args, "/usr/bin/sb -w ");
    strcat(args, g_path);
    if (spawn("/usr/bin/deskterm", args) < 0)
        status("The Terminal does not start (/usr/bin/deskterm)");
    else
        status("Runs in a Terminal window");
}

// sb -c, through the shell: sb's memory and this program's are more than a program and the one
// it starts can have between them (127 pages), and the shell is small
void check_prog()
{
    char tmp[24], args[100];
    if (!saved())
        return;
    strcpy(tmp, "/tmp/sbc");
    u_num(tmp, getpid());
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    char fds[4];
    fds[0] = 255;
    fds[1] = fd < 0 ? 255 : fd;
    fds[2] = 255;
    fds[3] = 0;
    strcpy(args, "-c \"/usr/bin/sb -c ");
    strcat(args, g_path);
    strcat(args, "\"");
    desk_busy(1);
    int pid = spawnfd("/bin/sh", args, fds), st = 1, n = 0;
    if (fd >= 0)
        close(fd);
    if (pid > 0)
        while (wait(&st) != pid)
            ;
    desk_busy(0);
    fd = open(tmp, O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, u_buf, 200);
        close(fd);
    }
    unlink(tmp);
    if (pid <= 0 || n <= 0) {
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

// ---------------------------------------------------------------- the window of all words
void help_page()
{
    char row[60];
    int r, k;
    if (g_htop > g_hn - HR / 2)
        g_htop = g_hn - HR / 2;
    if (g_htop < 0)
        g_htop = 0;
    if (h_open() < 0)
        return;
    lseek(h_fd, h_off[g_htop]);
    for (r = 0; r < HR / 2; r++) {
        int got = g_htop + r < g_hn && h_next();
        memset(row, ' ', 56);
        row[56] = 0;
        if (got) {
            k = strlen(h_syn);
            memcpy(row, h_syn, k > 56 ? 56 : k);
        }
        grid_put(g_hwin, g_hgrid, r * 2, 0, row);
        memset(row, ' ', 56);
        if (got) {
            k = strlen(h_desc);
            memcpy(row + 3, h_desc, k > 53 ? 53 : k);
        }
        grid_put(g_hwin, g_hgrid, r * 2 + 1, 0, row);
    }
    h_close();
    scroll_set(g_hwin, g_hbar, g_htop, g_hn, HR / 2);
}

void help_all()
{
    if (g_hwin >= 0) {
        help_page();
        return;
    }
    if (h_open() < 0) {
        hints("The help is not there (/usr/share/sb/help.txt)", "");
        return;
    }
    unsigned at = 0;
    g_hn = 0;
    while (g_hn < HMAX && h_next()) {   // where each line starts: its three parts and two TABs
        h_off[g_hn++] = at;             // and its end (h_syn and h_desc are in h_line)
        at += (h_desc - h_line) + strlen(h_desc) + 1;
    }
    h_close();
    g_hwin = win_new("SuperBASIC: the words", 12, 30, 56 + 5, HR * 7 + 4);
    g_hgrid = ctl_grid(g_hwin, 1, 1, 56, HR);
    g_hbar = ctl_scroll(g_hwin, 58, 1, HR * 7);
    help_page();
    win_show(g_hwin);
}

void help_event(struct DeskEvent *e)
{
    int key = e->kind == EV_KEY ? e->text[0] : 0;
    if (key == 27 && e->text[1] == '[')         // a cursor key: up or down a word
        key = e->text[2] == 'A' ? -1 : e->text[2] == 'B' ? -2 : 0;
    if (e->kind == EV_CLOSE || key == 27) {     // ESC closes it too
        win_close(g_hwin);
        g_hwin = -1;
        return;
    }
    if (key < 0) {
        g_htop += key == -1 ? -1 : 1;
        help_page();
        return;
    }
    if (e->kind == EV_SCROLL) {
        int k = e->key;
        g_htop += k == SCROLL_UP ? -1 : k == SCROLL_DOWN ? 1 : k == SCROLL_PAGEUP ? -(HR / 2) : HR / 2;
        help_page();
    }
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desksb: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("SuperBASIC", 4, 4, COLS + 5, 14 + ROWS * 7 + 28);
    win_menu(g_win, "File|New|Open|Save|Save as|Quit");
    win_menu(g_win, "Run|Run|Check");
    win_menu(g_win, "Help|This word|All words|Keys");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ROWS * 7 + 2, "");
    g_hints = ctl_grid(g_win, 1, 14 + ROWS * 7 + 12, 56, 2);
    hints("TAB completes a word  CTRL+W explains it  CTRL+A: all", "CTRL+R runs the program  CTRL+K checks it  CTRL+S saves");
    if (argc > 1) {
        set_path(argv[1]);
        ed_named();
        load(g_path);
    }
    show();
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (g_hwin >= 0 && e.win == g_hwin) {
            help_event(&e);
            continue;
        }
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
                    help_all();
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
                help_all();
            else
                hints("TAB completes a word  CTRL+W explains it  CTRL+A: all", "CTRL+R runs the program  CTRL+K checks it  CTRL+S saves");
            show();
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    if (g_hwin >= 0)
        win_close(g_hwin);
    win_close(g_win);
    desk_close();
    return 0;
}
