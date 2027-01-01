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
//   CTRL+R    saves, and runs the program (sb -w: it waits for a key at the end): in a Terminal
//             window, or on the whole screen if it draws (mode, plot, ...: draws(), plan item 195)
//   CTRL+K    saves, and has sb look for mistakes (sb -c); the cursor goes to the line of one
// and the menus: File, Edit, Run (Run, Check, Compile, Window), Help (This word, Help pages, Keys). Text is
// selected with SHIFT and the cursor keys or the mouse, and from Edit (all, the word, the line);
// CTRL+C copies it, CTRL+X cuts it, CTRL+V pastes: also what the help's Copy buttons took (plan
// items 190, 191). (CTRL+A is the help here: Select all is in the menu.)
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
#define U_BUF 256                       // (512 before the Edit menu: plan item 190 took the rest)
#define ED_TITLE "SuperBASIC"
#define ED_EXT "sb"
void sel_hint();                        // (something is selected: the keys for it in the hint lines)
#define ED_SELSAY sel_hint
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
            h_n = read(h_fd, u_buf, U_BUF);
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

int g_hk;                               // which keys the hints show: asked for again, the others

void hints0()                           // the keys, as the window first shows them (^: CTRL, where
{                                       // the window is narrow); Help, Keys again: those of Edit
    if (g_hk)                           // (one text for every width: there is no memory for two)
        hints("SHIFT+arrows or the mouse select", "^C copies  ^X cuts  ^V pastes");
    else if (ED_COLS < 55)
        hints("TAB completes  ^W explains  ^A help", "^R runs  ^K checks  ^S saves");
    else
        hints("TAB completes a word  CTRL+W explains it  CTRL+A: help", "CTRL+R runs the program  CTRL+K checks it  CTRL+S saves");
}

void sel_hint()                         // the keys of Edit, as Help, Keys shows them the second time
{
    g_hk = 1;
    hints0();
    g_hk = 0;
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

// "/usr/bin/sb<how><the file>" [> the answer, and behind it "kill <out>": check_prog]: 0, or -1
int sb_script(const char *how, int out)
{
    char cmd[144];                      // (a path of 63, the answer's file twice, the three commands)
    strcpy(g_scr, "/tmp/sbs");
    u_num(g_scr, getpid());
    strcpy(cmd, "/usr/bin/sb");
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
        strcat(cmd, "\nkill ");
        u_num(cmd, out);
    }
    strcat(cmd, "\n");
    int fd = open(g_scr, O_WRONLY | O_CREAT | O_TRUNC, 0600), n = strlen(cmd);
    if (fd < 0)
        return -1;
    n = write(fd, cmd, n) == n ? 0 : -1;
    close(fd);
    return n;
}

void sh_script(char *cmd, int how)      // "!/bin/sh <the file>" for the desktop to run, or "=" (desk.h, desk_run)
{
    strcpy(cmd, "!/bin/sh ");
    strcat(cmd, g_scr);
    cmd[0] = how;
}

// Does the program draw? sb draws on a screen of its own, and a window has none: Run gives such a
// program the whole screen (plan item 195). It draws if it says mode, plot, line, fill, blit,
// blitx, blitm, sprites, tile, drawmap, scroll or preshift outside a string and a remark: words
// of the language, so nothing of the program's is named so (mode$ is a name, though). A word is
// known here by how long it is, its first letter and a number: the sum of its letters, each time
// 33 times the sum so far, in 16 bits. A list of the words would be sixty bytes of this program's
// memory, which has none left; the numbers are in the code (tests/sbdesk.py makes them again
// from the words). Looked through fast: a name's letters are counted by the library (memrun), and
// most names are let go by their length and first letter: 5,856 bytes take 0.64 s (with is_word
// and lower called for every letter it was 7.3 s; sb itself needs 25 s to read such a program).
int draws()
{
    char *p = g_text, *a;
    unsigned c, n;
    int h;
    g_text[g_len] = 0;                  // (the text's end: nothing in it is 0)
    for (;;) {
        c = *p++;
        if (c < 'A') {                  // no letter:
            if (c > '\'' || c == ' ')   // a sign, a digit, a space
                continue;
            if (c == '"') {             // a string: to its end, or the line's
                while (*p && *p != '\n' && *p++ != '"')
                    ;
            } else if (c == '\'') {     // a remark: the rest of the line
                while (*p && *p != '\n')
                    p++;
            } else if (!c)
                return 0;
            continue;
        }
        a = p - 1;                      // a name, to its end: letters (and _), digits
        for (;;) {
            p += memrun(p, 100, 'A', 'z');
            if ((unsigned)(*p - '0') >= 10)
                break;
            p++;
        }
        n = p - a;
        c |= 32;
        if (n == 4) {                   // mode, plot, line, fill, blit, tile
            if (c != 'm' && c != 'p' && c != 'l' && c != 'f' && c != 'b' && c != 't')
                continue;
        } else if (n == 3) {            // rem
            if (c != 'r')
                continue;
        } else if (n == 5) {            // blitx, blitm
            if (c != 'b')
                continue;
        } else if (n == 6) {            // scroll
            if (c != 's')
                continue;
        } else if (n == 7) {            // sprites, drawmap
            if (c != 's' && c != 'd')
                continue;
        } else if (n != 8 || c != 'p')  // preshift
            continue;
        if (*p == '$' || *p == '!')
            continue;
        for (h = 0; a < p; a++)
            h = (h << 5) + h + (*a | 32);
        if (h == -21819 || h == 17567 || h == 1576 || h == -17497 || h == -26997 || h == 26723
            || h == 26712 || h == -30390 || h == 26862 || h == 14764 || h == 9199 || h == 3461)
            return 1;
        if (h == -3484)                 // (rem: the rest of the line says nothing)
            while (*p && *p != '\n')
                p++;
    }
}

// A program that draws runs on the whole screen: the desktop gives its screen to a shell that
// runs the line of the file, and has it back when sb ends ("=": desk.h, desk_run; sb -w waits for
// a key at the end, with the picture or with what it said of a mistake). Any other runs in a
// window: Terminal runs it (deskterm @file: the line of the file), with no shell between: sb's
// memory must not lie over the program that starts it, and Terminal's is one piece at the bottom
void run_prog()
{
    char cmd[40];
    struct stat st;
    if (!saved())
        return;
    int whole = draws();
    strcpy(cmd, "/usr/bin/deskterm");   // (the name written once: there is no memory for twice)
    if ((!whole && stat(cmd, &st) < 0) || sb_script(" -w ", 0) < 0) {
        status("The Terminal does not start (/usr/bin/deskterm)");
        return;
    }
    if (whole)
        sh_script(cmd, '=');
    else {
        strcat(cmd, " @");
        strcat(cmd, g_scr);
        status("Runs in a Terminal window");
    }
    desk_run(cmd);
}

// sb -c, through a shell (above), its answer in a file: the first line of it. Or sbc, the compiler (plan item 240), which
// says the same of a mistake, and else what it made.
// The wait for it (plan item 197): sb's memory lies over this program's, and each time this one
// ran to look for the answer the two changed places, a third of a second there and back in which
// sb stood still (looked for ten times a second, a check of 20 s took 34; seldom, 10.8 where sb
// alone takes 7.9). So this program does not look: it starts a `sleep` of its own, three minutes
// long, which the script ends when sb has answered (its last line: kill), and sleeps in wait()
// until that child is gone.
void check_prog(const char *how)        // " -c " or "c "
{
    char cmd[32];
    if (!saved())
        return;
    int n = 0, fd, st, pid = spawn("/bin/sleep", "180");
    if (pid > 0 && sb_script(how, pid)) {     // (nothing to run: the child goes at once)
        kill(pid, 9);
        wait(&st);
        pid = 0;
    }
    if (pid > 0) {
        sh_script(cmd, '!');            // (!: with no console, or the shell would set its modes)
        desk_busy(1);
        desk_run(cmd);
        g_scr[7] = 'o';
        while ((fd = wait(&st)) != pid && fd > 0)
            ;
        for (int t = 0; t < 10 && n <= 0; t++) {       // its line (a moment more, if not all of it yet)
            fd = open(g_scr, O_RDONLY, 0);
            if (fd >= 0) {
                n = read(fd, u_buf, 200);
                close(fd);
                if (n > 0 && !memchr(u_buf, '\n', n))
                    n = 0;
            }
            if (n <= 0)
                msleep(100);
        }
        desk_busy(0);
        unlink(g_scr);
        g_scr[7] = 's';
        unlink(g_scr);
    }
    if (n > 0 && u_buf[0] == '\n')      // (the shell's line alone: sb did not start)
        n = 0;
    if (n <= 0) {
        status("/usr/bin/sb or sbc does not start");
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
    status(l ? "A mistake" : *how == 'c' ? "Compiled" : "Checked");
    hints(l ? u_buf : b, "");
    if (l) {                            // the cursor to the mistake's line
        int line = atoi(l + 9);
        if (line > 0) {
            g_cur = line_start(line - 1);
            g_anc = -1;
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
    strcpy(cmd, "/usr/bin/sbhelp");
    if (stat(cmd, &st) < 0) {
        hints("The help's pages are not there (/usr/bin/sbhelp)", "");
        return;
    }
    cmd[15] = ' ';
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

// ---------------------------------------------------------------- a window drawn with the mouse
// Run, Window (plan item 249): deskform, a window of its own, writes the lines that make a window and puts them in the
// clipboard. It is given this program's number, and sends it a message when it has (EV_ENTER: nothing here has a field that
// would give one). On a line that has to do with a window, those around it that have too are selected and go to it: it reads them, and what
// comes back takes their place.
int f_len, f_anc, f_cur;                // the text and the selection as they were

int of_window(int at)                   // a line of `w = window(` (f_cur 1), `b = wbutton(`, `wmenu w`: where the next begins, or 0
{                                       // (by letters, not words: there is no memory here for the words)
    char *p = g_text + at, *e = g_text + g_len, *q;
    while (p < e && *p == ' ')
        p++;
    for (q = p; q < e && is_word(*q); q++)
        ;
    while (q < e && *q == ' ')
        q++;
    if (q < e && *q == '=')
        for (p = q + 1; p < e && *p == ' '; p++)
            ;
    if (p + 5 > e || lower(*p) != 'w')
        return 0;
    int c = lower(p[1]), d = lower(p[2]);       // window, wlabel, wbutton, wfield, wlist, wgrid, wmenu
    if (!(c == 'i' && d == 'n' || c == 'l' && (d == 'a' || d == 'i') || c == 'b' && d == 'u' || c == 'f' && d == 'i'
          || c == 'g' && d == 'r' || c == 'm' && d == 'e'))
        return 0;
    f_cur = c == 'i';
    while (p < e && *p != '\n')
        p++;
    return p - g_text + (p < e);
}

void form()
{
    char cmd[44];
    struct stat st;
    strcpy(cmd, "/usr/bin/deskform");
    if (stat(cmd, &st) < 0) {
        hints(cmd, "");
        return;
    }
    if (ed_sel(&f_cur) < 0) {
        int a = g_cur, b, n;
        while (a && g_text[a - 1] != '\n')
            a--;
        b = of_window(a);
        if (b) {                        // up to the line that makes the window, and down to the last of its things
            while (a && !f_cur) {
                for (n = a - 1; n && g_text[n - 1] != '\n'; n--)
                    ;
                if (!of_window(n))
                    break;
                a = n;
            }
            while (b < g_len && (n = of_window(b)) && !f_cur)
                b = n;
            g_anc = a;
            g_cur = b;
        }
    }
    if (ed_sel(&f_cur) >= 0 && ed_copy())
        strcat(cmd, " -e");
    f_len = g_len;
    f_anc = g_anc;
    f_cur = g_cur;
    desk_run(u_num(strcat(cmd, " "), getpid()));
}

void formed()                           // it has been closed with Done: the lines go in
{
    if (g_len == f_len) {               // (nothing was typed meanwhile)
        g_anc = f_anc;
        g_cur = f_cur;
    }
    ed_paste();
    show();
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desksb: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("", 4, 4, ED_C0 + 5, 14 + ED_R0 * 7 + 28);  // (its title: ed_named, below)
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_select(g_win);                  // (the mouse held over the text selects: edit.h)
    win_menu(g_win, "File|New|Open|Save|Save as|Quit");
    win_menu(g_win, ED_MENU);
    win_menu(g_win, "Run|Run|Check|Compile|Window");
    win_menu(g_win, "Help|This word|Help pages|Keys");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ROWS * 7 + 2, "");
    g_hints = ctl_grid(g_win, 1, 14 + ROWS * 7 + 12, 56, 2);
    hints0();
    if (argc > 1)
        set_path(argv[1]);
    ed_named();                         // (the title, with the file's name if there is one)
    if (argc > 1)
        load(g_path);
    show();
    win_show(g_win);
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            ed_shift = e.ctl;           // (SHIFT with a cursor key selects)
            for (char *p = e.text; *p; p++) {
                int c = *p & 255;
                if (g_esc)
                    ed_key(c);
                else if (c == 9) {
                    g_anc = -1;         // (the word at the cursor: nothing is selected)
                    complete();
                }
                else if (c == 23)
                    help_word();
                else if (c == 1)
                    help_pages();
                else if (c == 18)
                    run_prog();
                else if (c == 11)
                    check_prog(" -c ");
                else
                    ed_key(c);
            }
            show();
        } else if (e.kind == EV_GRID) {
            ed_click(e.key, e.col);
            show();
        } else if (e.kind == EV_DRAG) {         // the button held: selected from the click to there
            ed_drag(e.key, e.col);
            show();
        } else if (e.kind == EV_SCROLL) {
            if (ed_scroll(e.key))
                show();
        } else if (e.kind == EV_MENU) {
            if (e.ctl == 0)
                ed_file(e.key);
            else if (e.ctl == 1)
                ed_edit(e.key);
            else if (e.ctl == 2) {
                if (e.key == 0)
                    run_prog();
                else if (e.key == 3)
                    form();
                else
                    check_prog(e.key == 1 ? " -c " : "c ");
            } else if (e.key == 0)
                help_word();
            else if (e.key == 1)
                help_pages();
            else {
                hints0();               // the keys; asked again: those of Edit, and so on
                g_hk = !g_hk;
            }
            show();
        } else if (e.kind == EV_SIZE) {         // the user gave the window another size
            ed_place(e.ctl, e.key);
            ctl_place(g_win, g_hints, 1, 14 + ED_ROWS * 7 + 12, ED_COLS, 2);
            g_hk = 0;
            hints0();                           // (a grid placed is empty)
            show();
        } else if (e.kind == EV_ENTER)
            formed();
        else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    unlink(g_scr);                      // (the line of a run on the whole screen: Terminal removes its own)
    return 0;
}
