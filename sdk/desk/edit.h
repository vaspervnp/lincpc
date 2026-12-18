// edit.h - the text editor of Notepad and Markdown (sdk/desk): a text of up to TMAX bytes in a
// grid of COLS x ROWS, with a field for the file's name, a scroll bar and a status line.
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

char g_text[TMAX + 1];
int g_len, g_cur;                       // the text, the cursor's place in it
int g_top, g_left;                      // the first line and column shown
int g_changed, g_quit;
int g_naming;                           // RETURN in the name: 0 opens it, 1 saves under it, 2 opens
                                        // it although the text was changed
char g_shown[ROWS][COLS + 1];           // what the desktop shows (spaces after the text)
int g_slen[ROWS];                       // how much of each is text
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
    *col = g_cur - at;
    return line;
}

void status(const char *s)
{
    ctl_text(g_win, g_status, s);
}

int lines()                             // how many lines the text has
{
    int n = 1;
    for (char *p = strchr(g_text, '\n'); p; p = strchr(p + 1, '\n'))
        n++;
    return n;
}

#ifdef ED_GREEK
// Greek (plan item 116): a file whose characters past ASCII are all Greek letters (UTF-8, U+0386 to
// 03CE) is kept with a byte a letter, 0x80 and the low bits of U+0380 + it, so that the editor's
// columns are characters; it goes back to the file and to the desktop as UTF-8. A file with any other
// byte past ASCII is kept as its bytes, as before (g_greek 0).
int g_greek;

int ed_in(int n)                        // g_text[0..n) so, when it can be: its length then
{
    g_greek = 0;
    for (int i = 0; i < n; i++) {
        int c = g_text[i] & 255;
        if (c < 128)
            continue;
        if ((c == 0xCE || c == 0xCF) && i + 1 < n && (g_text[i + 1] & 0xC0) == 0x80) {
            int cp = (c & 31) << 6 | (g_text[i + 1] & 63);
            if (cp >= 0x386 && cp <= 0x3CE) {
                i++;
                continue;
            }
        }
        return n;
    }
    int j = 0;
    for (int i = 0; i < n; i++) {
        int c = g_text[i] & 255;
        if (c >= 128) {
            int cp = (c & 31) << 6 | (g_text[++i] & 63);
            c = 0x80 | (cp & 0x7F);
        }
        g_text[j++] = c;
    }
    g_greek = 1;
    return j;
}

// n bytes of the text from `from` as UTF-8: into fd (0, or -1), or with fd -1 into to (its length)
int ed_out(const char *from, int n, int fd, char *to)
{
    char b[64];
    int k = 0, all = 0;
    for (int i = 0; i < n; i++) {
        int c = from[i] & 255;
        if (c >= 128 && g_greek) {
            int cp = 0x380 | (c & 0x7F);
            b[k++] = 0xC0 | (cp >> 6);
            b[k++] = 0x80 | (cp & 63);
        } else
            b[k++] = c;
        if (k >= 62 || i == n - 1) {
            if (fd >= 0 && write(fd, b, k) != k)
                return -1;
            if (fd < 0)
                memcpy(to + all, b, k);
            all += k;
            k = 0;
        }
    }
    return fd >= 0 ? 0 : all;
}

// row r of the grid: t (COLS bytes of the text), as UTF-8, in messages of whole characters (55 bytes
// is what one holds; a last column of a space alone is left as it is, as before)
void ed_putrow(int r, const char *t)
{
    char piece[56];
    int col = 0;
    while (*t) {
        int b = 0, c = 0;
        while (t[c] && b + ((t[c] & 0x80) && g_greek ? 2 : 1) <= 55) {
            b += ed_out(t + c, 1, -1, piece + b);
            c++;
        }
        if (col >= COLS - 1 && t[0] == ' ' && !t[1])
            break;
        piece[b] = 0;
        grid_put(g_win, g_grid, r, col, piece);
        t += c;
        col += c;
    }
}
#endif

void ed_redraw()                        // every line goes to the desktop again, and the cursor
{
    for (int r = 0; r < ROWS; r++)
        g_shown[r][0] = 1;
    g_ocl = -2;
    g_blines = -1;
}

void show()                             // the lines that changed, and the cursor
{
    int col, line = cur_line(&col);
    if (g_follow) {
        if (line < g_top) g_top = line;
        if (line >= g_top + ROWS) g_top = line - ROWS + 1;
        if (col < g_left) g_left = col;
        if (col >= g_left + COLS) g_left = col - COLS + 1;
    }
    g_follow = 1;
    char t[COLS + 1];
    int at = line_start(g_top);
    for (int r = 0; r < ROWS; r++) {    // (a row the same as before costs a memcmp of its text:
        const char *p = g_text;         // building every row and comparing all its columns
        int n = 0;                      // took most of a key's time)
        if (at < g_len || (at == g_len && r == 0)) {
            char *e = strchr(g_text + at, '\n');
            int end = e ? e - g_text : g_len;
            p = g_text + at + g_left;
            n = end - at - g_left;
            if (n > COLS)
                n = COLS;
            if (n < 0)
                n = 0;
            at = e ? end + 1 : g_len + 1;
        }
        if (g_slen[r] == n && (g_shown[r][0] & 255) > 2 && !memcmp(g_shown[r], p, n))
            continue;                   // (1 or 2 in its first byte: to be drawn again)
        memset(t, ' ', COLS);
        t[COLS] = 0;
        memcpy(t, p, n);
        g_slen[r] = n;
        strcpy(g_shown[r], t);
#ifdef ED_GREEK
        ed_putrow(r, t);
#else
        grid_put(g_win, g_grid, r, 0, t);
#endif
    }
    int cl = line - g_top >= 0 && line - g_top < ROWS ? line - g_top : -1;
    if (cl != g_ocl || col - g_left != g_occ) {
        g_ocl = cl;
        g_occ = col - g_left;
        grid_cursor(g_win, g_grid, g_ocl, g_occ);
    }
    int n = lines();
    if (n != g_blines || g_top != g_btop) {     // the scroll bar
        g_blines = n;
        g_btop = g_top;
        scroll_set(g_win, g_bar, g_top, n, ROWS);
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
    g_cur = at + col < end ? at + col : end;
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
    if (!g_path[0]) {
        status("Type a name above, then RETURN");
        win_keys(g_win, g_name);
        g_naming = 1;
        return;
    }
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
            g_cur++;
        else if (c == 'D' && g_cur > 0)
            g_cur--;
        else if (c == '3')              // CLR (the consoles send ESC [ 3)
            erase(g_cur);
        return;
    }
    if (c == 27)
        g_esc = 1;
    else if (c == 13 || c == 10)
        insert('\n');
    else if (c == 127 || c == 8)
        erase(g_cur - 1);
    else if (c == 19)                   // CTRL+S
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
        g_cur = at + g_left + col < end ? at + g_left + col : end;
}

int ed_scroll(int how)                  // the scroll bar: the view moves, the cursor stays (1)
{
    int n = lines(), top = g_top;
    top += how == SCROLL_UP ? -1 : how == SCROLL_DOWN ? 1 : how == SCROLL_PAGEUP ? -(ROWS - 1) : ROWS - 1;
    if (top > n - ROWS) top = n - ROWS;
    if (top < 0) top = 0;
    if (top == g_top)
        return 0;
    g_top = top;
    g_follow = 0;
    return 1;
}

// RETURN in the name field: open the file, or save under that name; 0 when it waits for a second
// RETURN (the text was changed)
int ed_enter(const char *name)
{
    if (g_naming == 0 && g_changed) {
        status("Not saved: RETURN again opens it");
        g_naming = 2;
        return 0;
    }
    set_path(name);
    ctl_text(g_win, g_name, g_path);
    if (g_naming == 1)
        save();
    else
        load(g_path);
    g_naming = 0;
    win_keys(g_win, 0);
    return 1;
}

// the File menu (New, Open, Save, Quit): item k
void ed_file(int k)
{
    if (k == 0) {                       // New
        g_path[0] = 0;
        ctl_text(g_win, g_name, "");
        load("");
    } else if (k == 1) {                // Open: the name, then RETURN
        status("Type the name, then RETURN");
        g_naming = 0;
        win_keys(g_win, g_name);
    } else if (k == 2)
        save();
    else if (g_changed && g_quit == 0 && k == 3) {
        g_changed = 0;                  // (a second Quit leaves)
        status("Not saved: Quit again to leave it so");
    } else
        g_quit = 1;
}
