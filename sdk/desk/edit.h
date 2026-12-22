// edit.h - the text editor of Notepad and Markdown (sdk/desk): a text of up to TMAX bytes in a
// grid of COLS x ROWS, with a scroll bar and a status line; the file's name is in the window's
// title and its path in a label (g_name), and Open and Save as ask for it with the desktop's
// dialog (filedlg.h, plan item 162).
//
// The program defines TMAX, COLS and ROWS (an enum) and ED_FULL and ED_LONG (what the status says
// when the text is full, and when a file is too long) before it includes this, and makes the
// window: g_win, g_grid, g_name, g_status, g_bar. Only the lines that changed go to the desktop.
// The keys (ed_key): what is typed goes in at the cursor, RETURN a new line, DEL rubs out the
// character before the cursor, CLR the one under it, the cursor keys move it, CTRL+S saves.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#include "util.h"
#include "filedlg.h"

char g_text[TMAX + 1];
int g_len, g_cur;                       // the text, the cursor's place in it
int g_top, g_left;                      // the first line and column shown
int g_changed, g_quit;
int g_naming;                           // 1: Open was asked for with the text not saved (a second one opens)
#ifndef ED_TITLE                        // the program's name, for the title: "Notepad - name.txt"
#define ED_TITLE "Notepad"
#endif
#ifndef ED_EXT                          // the kind of file the dialog shows first (filedlg.h)
#define ED_EXT "txt"
#endif
#ifdef ED_UTF8
enum { SW = 2 * COLS };                 // (ED_UTF8, Mail: the text is UTF-8, a column a character;
int g_usum[ROWS];                       // a Greek letter two bytes: a row is known by a sum of its
#else                                   // text, not kept, which took three pages of Mail's memory)
enum { SW = COLS };
#endif
char g_shown[ROWS][COLS + 1];           // what the desktop shows (spaces after the text)
int g_slen[ROWS];                       // how much of each is text
// The grid is COLS x ROWS. With ED_SIZE (plan item 172: a window whose size the user changes) those
// are the most it can be, and it is ED_COLS x ED_ROWS, which ed_size sets: ED_C0 x ED_R0 at first.
#ifdef ED_SIZE
int g_vc = ED_C0, g_vr = ED_R0;
#define ED_COLS g_vc
#define ED_ROWS g_vr
#else
#define ED_COLS COLS
#define ED_ROWS ROWS
#endif
int g_ocl = -1, g_occ = -1;
int g_win, g_grid, g_name, g_status, g_bar;
int g_follow = 1;                       // the view goes where the cursor is (not after the scroll bar)
int g_btop = -1, g_blines = -1;         // what the scroll bar was told
char g_path[64];

int line_start(int line)                // where a line begins (the end if there are fewer)
{
    char *p = g_text;
    for (int i = 0; i < line; i++) {
        char *e = strchr(p, '\n');
        if (!e)
            return g_len;
        p = e + 1;
    }
    return p - g_text;
}

int cur_line(int *col)                  // the cursor's line, and its column
{
    int line = 0, at = 0;
    for (;;) {
        char *e = strchr(g_text + at, '\n');
        if (!e || e - g_text >= g_cur)
            break;
        at = e - g_text + 1;
        line++;
    }
#ifdef ED_UTF8
    *col = 0;                           // (UTF-8: a column a character)
    for (int i = at; i < g_cur; i++)
        if ((g_text[i] & 0xC0) != 0x80)
            ++*col;
#else
    *col = g_cur - at;
#endif
    return line;
}

int ed_adv(int at, int end, int col)    // col columns from at, at most to end
{
#ifdef ED_UTF8
    while (at < end && col > 0) {
        at++;
        while (at < end && (g_text[at] & 0xC0) == 0x80)
            at++;
        col--;
    }
    return at;
#else
    return at + col < end ? at + col : end;
#endif
}

void status(const char *s)
{
    ctl_text(g_win, g_status, s);
}

int lines()                             // how many lines the text has (memcount: plan item 128)
{
    return 1 + memcount(g_text, g_len, '\n');
}

#ifdef ED_GREEK
#define ED_PUTROW 1
// Greek (plan item 116): a file whose characters past ASCII are all Greek letters (UTF-8, U+0386 to
// 03CE) is kept with a byte a letter, 0x80 and the low bits of U+0380 + it, so that the editor's
// columns are characters; it goes back to the file and to the desktop as UTF-8. A file with any other
// byte past ASCII is kept as its bytes, as before (g_greek 0).
int g_greek;

int ed_in(int n)                        // g_text[0..n) so, when it can be: its length then
{                                       // (grpack, grunpack of the library: plan item 128)
    int j = grpack(g_text, n);
    g_greek = j >= 0;
    return g_greek ? j : n;
}

// n bytes of the text from `from` as UTF-8: into fd (0, or -1), or with fd -1 into to (its length)
int ed_out(const char *from, int n, int fd, char *to)
{
    char b[64];
    int all = 0;
    while (n > 0) {
        int used = n > 62 ? 62 : n, k = used;
        if (g_greek) {
            k = grunpack(b, from, used, 62);
            used = k & 255;
            k = (k >> 8) & 255;
            if (!used)
                break;
        } else
            memcpy(b, from, k);
        if (fd >= 0 && write(fd, b, k) != k)
            return -1;
        if (fd < 0)
            memcpy(to + all, b, k);
        all += k;
        from += used;
        n -= used;
    }
    return fd >= 0 ? 0 : all;
}

// row r of the grid: t (ED_COLS bytes of the text), as UTF-8, in messages of whole characters (55 bytes
// is what one holds; a last column of a space alone is left as it is, as before)
void ed_putrow(int r, int col, const char *t)   // (from column col on)
{
    char piece[56];
    int first = 1;
    while (*t) {
        if (!first && col >= ED_COLS - 1 && t[0] == ' ' && !t[1])
            break;
        first = 0;
        int c;                          // (a Greek letter is two bytes: grunpack)
        if (g_greek)
            c = grunpack(piece, t, 255, 55) & 255;
        else {
            c = strlen(t);
            if (c > 55)
                c = 55;
            memcpy(piece, t, c);
            piece[c] = 0;
        }
        grid_put(g_win, g_grid, r, col, piece);
        t += c;
        col += c;
    }
}
#endif

#ifdef ED_UTF8
#define ED_PUTROW 1
// row r of the grid: t, UTF-8, in messages of whole characters (55 bytes is what one holds; a 56th
// column of nothing but a space is left as it is, as before)
void ed_putrow(int r, int col, const char *t)
{
    char piece[56];
    while (*t) {
        int b = memrun(t, 55, 1, 127), c = b;   // (plain letters: counted by the library)
        while (t[b]) {
            int l = (t[b] & 0xE0) == 0xC0 ? 2 : (t[b] & 0xF0) == 0xE0 ? 3 : 1;
            if (b + l > 55)
                break;
            b += l;
            c++;
        }
        if (col && col + c >= ED_COLS && t[0] == ' ' && !t[1])
            break;
        memcpy(piece, t, b);
        piece[b] = 0;
        grid_put(g_win, g_grid, r, col, piece);
        t += b;
        col += c;
    }
}
#endif

void ed_redraw()                        // every line goes to the desktop again, and the cursor
{
    for (int r = 0; r < ED_ROWS; r++)
        g_shown[r][0] = 1;
    g_ocl = -2;
    g_blines = -1;
}

#ifdef ED_SIZE
void show();

// The window is w columns wide and has h lines under its title and menus (EV_SIZE): the grid, the
// scroll bar beside it and the status under it for that, as the program made them for ED_C0 x
// ED_R0. Every row goes to the desktop again (a grid placed is empty).
#ifndef ED_BELOW                        // the lines under the grid: the status (SuperBASIC has its
#define ED_BELOW 11                     // hints there too)
#endif
void ed_place(int w, int h)
{
    int cols = w - 5, rows = (h - 14 - ED_BELOW) / 7;
    if (cols > COLS) cols = COLS;
    if (cols < 8) cols = 8;
    if (rows > ROWS) rows = ROWS;
    if (rows < 2) rows = 2;
    g_vc = cols;
    g_vr = rows;
    ctl_place(g_win, g_grid, 1, 14, cols, rows);
    ctl_place(g_win, g_bar, cols + 2, 14, 2, rows * 7);
    ctl_place(g_win, g_status, 1, 14 + rows * 7 + 2, 0, 0);
    g_left = 0;
    ed_redraw();
}

void ed_size(int w, int h)              // and the text in it
{
    ed_place(w, h);
    show();
}
#endif

void show()                             // the lines that changed, and the cursor
{
    int col, line = cur_line(&col);
    if (g_follow) {
        if (line < g_top) g_top = line;
        if (line >= g_top + ED_ROWS) g_top = line - ED_ROWS + 1;
        if (col < g_left) g_left = col;
        if (col >= g_left + ED_COLS) g_left = col - ED_COLS + 1;
    }
    g_follow = 1;
    char t[SW + 1];
    int at = line_start(g_top);
    for (int r = 0; r < ED_ROWS; r++) {    // (a row the same as before costs a memcmp of its text:
        const char *p = g_text;         // building every row and comparing all its columns
        int n = 0, k = 0;               // took most of a key's time)
        if (at < g_len || (at == g_len && r == 0)) {
            char *e = strchr(g_text + at, '\n');
            int end = e ? e - g_text : g_len;
#ifdef ED_UTF8
            int a = ed_adv(at, end, g_left), z = a;
            p = g_text + a;
            for (k = 0; z < end && k < ED_COLS; k++)       // (k: its characters)
                z = ed_adv(z, end, 1);
            n = z - a;
#else
            p = g_text + at + g_left;
            n = end - at - g_left;
            if (n > ED_COLS)
                n = ED_COLS;
            if (n < 0)
                n = 0;
            k = n;
#endif
            at = e ? end + 1 : g_len + 1;
        }
#ifdef ED_UTF8
        int sum = n;
        for (int i = 0; i < n; i++)
            sum = ((sum << 3) | ((sum >> 13) & 7)) ^ (p[i] & 255);
        if (g_slen[r] == n && (g_shown[r][0] & 255) > 2 && g_usum[r] == sum)
            continue;
        g_usum[r] = sum;
        g_shown[r][0] = 3;
#else
        if (g_slen[r] == n && (g_shown[r][0] & 255) > 2 && !memcmp(g_shown[r], p, n))
            continue;                   // (1 or 2 in its first byte: to be drawn again)
#endif
        memset(t, ' ', n + ED_COLS - k);
        t[n + ED_COLS - k] = 0;
        memcpy(t, p, n);
        int from = 0;
#ifndef ED_UTF8
        // Only the part of the row that changed goes to the desktop (plan item 127): from the first
        // column that differs to the end of the longer of the two texts (spaces in both behind it).
        // A letter typed at the end of a line is a message of one character, not two of a whole row.
        if ((g_shown[r][0] & 255) > 2) {
            int end = n > g_slen[r] ? n : g_slen[r];
            from = memdiff(g_shown[r], t, ED_COLS);
            if (from < end && end <= ED_COLS) {
                strcpy(g_shown[r], t);
                t[end] = 0;
            } else
                from = 0;
        }
        if (!from)
            strcpy(g_shown[r], t);
#endif
        g_slen[r] = n;
#ifdef ED_PUTROW
        ed_putrow(r, from, t + from);
#else
        grid_put(g_win, g_grid, r, from, t + from);
#endif
    }
    int cl = line - g_top >= 0 && line - g_top < ED_ROWS ? line - g_top : -1;
    if (cl != g_ocl || col - g_left != g_occ) {
        g_ocl = cl;
        g_occ = col - g_left;
        grid_cursor(g_win, g_grid, g_ocl, g_occ);
    }
    int n = lines();
    if (n != g_blines || g_top != g_btop) {     // the scroll bar
        g_blines = n;
        g_btop = g_top;
        scroll_set(g_win, g_bar, g_top, n, ED_ROWS);
    }
}

void changed()
{
    if (!g_changed) {
        g_changed = 1;
        status("Changed: CTRL+S or File, Save");
    }
}

void insert(int c)
{
    if (g_len >= TMAX) {
        status(ED_FULL);
        return;
    }
    memmove(g_text + g_cur + 1, g_text + g_cur, g_len - g_cur + 1);
    g_text[g_cur++] = c;
    g_len++;
    changed();
}

void erase(int at)                      // the character at `at`
{
    if (at < 0 || at >= g_len)
        return;
    memmove(g_text + at, g_text + at + 1, g_len - at);
    g_len--;
    if (g_cur > at)
        g_cur--;
    changed();
}

void up_down(int d)
{
    int col, line = cur_line(&col) + d;
    if (line < 0)
        return;
    int at = line_start(line);
    if (at > g_len || (at == g_len && d > 0 && (g_len == 0 || g_text[g_len - 1] != '\n')))
        return;
    char *e = strchr(g_text + at, '\n');
    int end = e ? e - g_text : g_len;
    g_cur = ed_adv(at, end, col);
}

#ifdef ED_DOCX
// Document (docedit.cpp): the file is a .docx, the text its Markdown; docx (docx.cpp) makes the one
// of the other, in a process of its own while this waits (its memory is not ours)
char g_md[20];                          // /tmp/docPID.md, and .e for what docx says when it fails

int run_docx(const char *a, const char *b, const char *c)     // 0, or -1 with why in the status
{
    char args[140];
    strcpy(args, a);
    strcat(args, " \"");
    strcat(args, b);
    strcat(args, "\" \"");
    strcat(args, c);
    strcat(args, "\"");
    int k = strlen(g_md);
    g_md[k - 1] = 'e';
    int efd = open(g_md, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    char fds[4];
    fds[0] = 255;
    fds[1] = 255;
    fds[2] = efd < 0 ? 255 : efd;
    fds[3] = 0;
    desk_busy(1);
    int pid = spawnfd("/usr/bin/docx", args[0] == ' ' ? args + 1 : args, fds);
    if (efd >= 0)
        close(efd);
    int st = 1;
    if (pid > 0)
        while (wait(&st) != pid)
            ;
    desk_busy(0);
    int n = 0;
    if (!(pid > 0 && !st)) {
        int fd = open(g_md, O_RDONLY, 0);
        n = fd >= 0 ? read(fd, u_buf, 64) : 0;
        if (fd >= 0)
            close(fd);
    }
    unlink(g_md);
    g_md[k - 1] = 'd';
    if (pid > 0 && !st)
        return 0;
    u_buf[n > 0 ? n : 0] = 0;
    char *nl = strchr(u_buf, '\n');
    if (nl)
        *nl = 0;
    const char *m = u_buf;
    if (pid <= 0)
        m = "docx is not there (/usr/bin/docx)";
    else if (u_buf[0] == 'd' && u_buf[4] == ':')        // "docx: why"
        m = u_buf + 6;
    status(m);
    return -1;
}
#endif

void ed_named()                         // the file's name: in the title, its path under the menus
{
    ctl_text(g_win, g_name, g_path);
    u_title(g_win, ED_TITLE, g_path);
}

int ed_ask(int save)                    // the dialog (filedlg.h): 1 when g_path is the file chosen
{
    char p[64];
    strcpy(p, g_path);
    int r = u_dialog(save, ED_EXT, p);
    if (r < 0)
        status("No file dialog: /usr/bin/deskopen");
    if (r <= 0)
        return 0;
    strcpy(g_path, p);
    ed_named();
    return 1;
}

void load(const char *path)
{
#ifdef ED_DOCX
    struct stat st;
    if (path[0] && !stat(path, &st)) {  // the document as Markdown, read from there
        if (run_docx("", path, g_md) < 0) {
            g_len = g_cur = g_top = g_left = 0;
            g_text[0] = 0;
            g_changed = 0;
            return;
        }
        path = g_md;
    }
#endif
    int fd = open(path, O_RDONLY, 0);
    g_len = g_cur = g_top = g_left = 0;
    if (fd >= 0) {
        g_len = read(fd, g_text, TMAX + 1);
        close(fd);
        if (g_len < 0)
            g_len = 0;
        if (g_len > TMAX) {
            g_len = 0;
            status(ED_LONG);
        } else
            status("Opened");
    } else
        status(path[0] ? "A new file" : "");
#ifdef ED_DOCX
    if (path == g_md)
        unlink(g_md);
#endif
#ifdef ED_GREEK
    g_len = ed_in(g_len);
#endif
    for (int i = 0; i < g_len; i++)     // (a 0 would end the text)
        if (!g_text[i])
            g_text[i] = ' ';
    g_text[g_len] = 0;
    g_changed = 0;
}

void save()
{
    if (!g_path[0] && !ed_ask(1))       // no name yet: the Save dialog
        return;
#ifdef ED_DOCX
    const char *to = g_md;              // the Markdown, then docx -w makes the document of it
#else
    const char *to = g_path;
#endif
    int fd = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
#ifdef ED_GREEK
    if (fd < 0 || ed_out(g_text, g_len, fd, 0) < 0) {
#else
    if (fd < 0 || write(fd, g_text, g_len) != g_len) {
#endif
        status("Not saved: cannot write there");
        if (fd >= 0)
            close(fd);
        return;
    }
    close(fd);
#ifdef ED_DOCX
    int r = run_docx("-w", g_md, g_path);
    unlink(g_md);
    if (r < 0)
        return;
#endif
    g_changed = 0;
    status("Saved");
}

int g_esc;                              // where we are in ESC [ x
int g_lead;                             // the first byte of a character of UTF-8 typed

int ed_next(int at)                     // past the character at `at`
{
    at++;
#ifdef ED_UTF8
    while (at < g_len && (g_text[at] & 0xC0) == 0x80)
        at++;
#endif
    return at;
}

int ed_prev(int at)                     // the character before `at`
{
    at--;
#ifdef ED_UTF8
    while (at > 0 && (g_text[at] & 0xC0) == 0x80)
        at--;
#endif
    return at;
}

void ed_key(int c)
{
    if (g_esc == 1) {
        g_esc = c == '[' ? 2 : 0;
        return;
    }
    if (g_esc == 2) {
        g_esc = 0;
        if (c == 'A')
            up_down(-1);
        else if (c == 'B')
            up_down(1);
        else if (c == 'C' && g_cur < g_len)
            g_cur = ed_next(g_cur);
        else if (c == 'D' && g_cur > 0)
            g_cur = ed_prev(g_cur);
        else if (c == '3')              // CLR (the consoles send ESC [ 3)
            for (int e = ed_next(g_cur); g_cur < g_len && e > g_cur; e--)
                erase(g_cur);
        return;
    }
    if (c >= 128) {                     // UTF-8 (the language module's keyboard, CTRL+SPACE):
        if (c >= 0xC0) {                // Greek letters (plan item 121)
            g_lead = c;
            return;
        }
        int lead = g_lead;
        g_lead = 0;
        if (!lead)
            return;
#ifdef ED_GREEK
        int cp = (lead & 31) << 6 | (c & 63);
        if (lead >= 0xE0 || cp < 0x386 || cp > 0x3CE)
            return;
        if (!g_greek) {                 // a file with nothing past ASCII yet can take them
            for (int i = 0; i < g_len; i++)
                if (g_text[i] & 0x80) {
                    status("Greek cannot go into this file");
                    return;
                }
            g_greek = 1;
        }
        insert(0x80 | (cp & 0x7F));
#endif
#ifdef ED_UTF8
        if (lead < 0xE0 && g_len + 1 < TMAX) {
            insert(lead);
            insert(c);
        }
#endif
        return;
    }
    g_lead = 0;
    if (c == 27)
        g_esc = 1;
    else if (c == 13 || c == 10)
        insert('\n');
    else if (c == 127 || c == 8) {
        for (int a = ed_prev(g_cur); g_cur > 0 && g_cur > a; )
            erase(g_cur - 1);
    } else if (c == 19)                 // CTRL+S
        save();
    else if (c == 9 || (c >= 32 && c < 127))
        insert(c);
}

void set_path(const char *s)            // a name: from the home directory unless it starts with /
{
    if (s[0] == '/' || !s[0]) {
        if (strlen(s) < 64)
            strcpy(g_path, s);
        return;
    }
    u_home(g_path);
    if (strlen(g_path) + strlen(s) < 62) {
        if (strcmp(g_path, "/"))
            strcat(g_path, "/");
        strcat(g_path, s);
    }
#ifdef ED_DOCX
    const char *b = g_path;             // a name without .something: .docx
    for (const char *q = g_path; *q; q++)
        if (*q == '/')
            b = q + 1;
    if (*b && !strchr(b, '.') && strlen(g_path) < 58)
        strcat(g_path, ".docx");
#endif
}

void ed_click(int row, int col)         // a click in the grid: the cursor goes there
{
    int at = line_start(g_top + row);
    char *n = strchr(g_text + at, '\n');
    int end = n ? n - g_text : g_len;
    if (at <= g_len)
        g_cur = ed_adv(at, end, g_left + col);
}

int ed_scroll(int how)                  // the scroll bar: the view moves, the cursor stays (1)
{
    int n = lines(), top = g_top;
    top += how == SCROLL_UP ? -1 : how == SCROLL_DOWN ? 1 : how == SCROLL_PAGEUP ? -(ED_ROWS - 1) : ED_ROWS - 1;
    if (top > n - ED_ROWS) top = n - ED_ROWS;
    if (top < 0) top = 0;
    if (top == g_top)
        return 0;
    g_top = top;
    g_follow = 0;
    return 1;
}

// the File menu (New, Open, Save, Save as, Quit): item k
void ed_file(int k)
{
    int asked = g_naming;
    g_naming = 0;
    if (k == 0) {                       // New
        g_path[0] = 0;
        ed_named();
        load("");
    } else if (k == 1) {                // Open: the dialog (a second Open leaves a text not saved)
        if (g_changed && !asked) {
            status("Not saved: Open again to leave it so");
            g_naming = 1;
        } else if (ed_ask(0))
            load(g_path);
    } else if (k == 2)
        save();
    else if (k == 3) {                  // Save as
        if (ed_ask(1))
            save();
    } else if (g_changed && g_quit == 0) {
        g_changed = 0;                  // (a second Quit leaves)
        status("Not saved: Quit again to leave it so");
    } else
        g_quit = 1;
}
