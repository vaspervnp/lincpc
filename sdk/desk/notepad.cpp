// notepad.cpp - Notepad: a text file in a window of the desktop (desktop.md, plan item 87)
//
//      desknote [file]
//
//      on the PC:   tools/lcc.py sdk/desk/notepad.cpp -o DESKNOTE --pages 26
//
// The text is held here (up to TMAX bytes); the window shows 17 lines of 56 columns of it in a
// grid, and only the lines that changed go to the desktop. The keys: what is typed goes in at
// the cursor, RETURN a new line, DEL rubs out the character before the cursor, CLR the one under
// it, the cursor keys move it, CTRL+S saves. The field at the top holds the file's name: RETURN
// there opens it. The File menu: New, Open (the field), Save, Quit.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#include "util.h"

enum { TMAX = 3000, COLS = 56, ROWS = 17 };
char g_text[TMAX + 1];
int g_len, g_cur;                       // the text, the cursor's place in it
int g_top, g_left;                      // the first line and column shown
int g_changed, g_quit;
int g_naming;                           // RETURN in the name: 0 opens it, 1 saves under it, 2 opens
                                        // it although the text was changed
char g_shown[ROWS][COLS + 1];           // what the desktop shows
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
    for (int r = 0; r < ROWS; r++) {
        memset(t, ' ', COLS);
        t[COLS] = 0;
        if (at < g_len || (at == g_len && r == 0)) {
            char *e = strchr(g_text + at, '\n');
            int end = e ? e - g_text : g_len;
            for (int c = 0; c < COLS && at + g_left + c < end; c++)
                t[c] = g_text[at + g_left + c];
            at = e ? end + 1 : g_len + 1;
        }
        if (strcmp(t, g_shown[r])) {
            strcpy(g_shown[r], t);
            grid_put(g_win, g_grid, r, 0, t);
        }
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
        status("The file is full (3000 bytes)");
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

void load(const char *path)
{
    int fd = open(path, O_RDONLY, 0);
    g_len = g_cur = g_top = g_left = 0;
    if (fd >= 0) {
        g_len = read(fd, g_text, TMAX + 1);
        close(fd);
        if (g_len < 0)
            g_len = 0;
        if (g_len > TMAX) {
            g_len = 0;
            status("Too long: Notepad holds 3000 bytes");
        } else
            status("Opened");
    } else
        status(path[0] ? "A new file" : "");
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
    int fd = open(g_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || write(fd, g_text, g_len) != g_len) {
        status("Not saved: cannot write there");
        if (fd >= 0)
            close(fd);
        return;
    }
    close(fd);
    g_changed = 0;
    status("Saved");
}

int g_esc;                              // where we are in ESC [ x

void key(int c)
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
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desknote: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Notepad", 6, 8, COLS + 5, 14 + ROWS * 7 + 11);
    win_menu(g_win, "File|New|Open|Save|Quit");
    g_grid = ctl_grid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_field(g_win, 7, 0, COLS - 6, "");
    g_status = ctl_label(g_win, 1, 14 + ROWS * 7 + 2, "");
    if (argc > 1) {
        set_path(argv[1]);
        ctl_text(g_win, g_name, g_path);
        load(g_path);
    }
    win_show(g_win);
    show();
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            for (char *p = e.text; *p; p++)
                key(*p & 255);
            show();
        } else if (e.kind == EV_ENTER) {        // RETURN in the name: open it, or save
            if (g_naming == 0 && g_changed) {
                status("Not saved: RETURN again opens it");
                g_naming = 2;
                continue;
            }
            set_path(e.text);
            ctl_text(g_win, g_name, g_path);
            if (g_naming == 1)
                save();
            else
                load(g_path);
            g_naming = 0;
            win_keys(g_win, 0);
            show();
        } else if (e.kind == EV_GRID) {         // a click: the cursor goes there
            int at = line_start(g_top + e.key);
            char *n = strchr(g_text + at, '\n');
            int end = n ? n - g_text : g_len;
            if (at <= g_len) {
                g_cur = at + g_left + e.col < end ? at + g_left + e.col : end;
                show();
            }
        } else if (e.kind == EV_SCROLL) {       // the view moves, the cursor stays
            int n = lines(), top = g_top;
            top += e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? -(ROWS - 1) : ROWS - 1;
            if (top > n - ROWS) top = n - ROWS;
            if (top < 0) top = 0;
            if (top != g_top) {
                g_top = top;
                g_follow = 0;
                show();
            }
        } else if (e.kind == EV_MENU) {
            if (e.key == 0) {                   // New
                g_path[0] = 0;
                ctl_text(g_win, g_name, "");
                load("");
                show();
            } else if (e.key == 1) {            // Open: the name, then RETURN
                status("Type the name, then RETURN");
                g_naming = 0;
                win_keys(g_win, g_name);
            } else if (e.key == 2)
                save();
            else if (g_changed && g_quit == 0 && e.key == 3) {
                g_changed = 0;                  // (a second Quit leaves)
                status("Not saved: Quit again to leave it so");
            } else
                g_quit = 1;
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    return 0;
}
