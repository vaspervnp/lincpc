/* desk.h - a program's windows on LinCPC's desktop (desktop.md, plan item 87)

       #include <desk.h>
       int main() {
           if (desk_open() < 0) return 1;              // no desktop runs
           int w = win_new("Hello", 20, 30, 40, 60);   // title, x, y, width, height
           ctl_label(w, 2, 8, "Hello, world");         // in the window: x, y
           int ok = ctl_button(w, 14, 30, 12, "OK");   // x, y, width, its text
           win_show(w);
           struct DeskEvent e;
           while (desk_event(&e, -1) > 0)              // waits; 0 when the desktop ends
               if (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == ok)) break;
           desk_close();
           return 0;
       }

   Controls: ctl_label, ctl_button, ctl_field (a line to type in), ctl_list (lines to choose from),
   ctl_grid (cells of text the program writes: an editor's page, a terminal); win_menu gives a
   window a menu bar.
   The desktop (sdk/desk/desk.cpp) draws the windows and their controls itself, from what a
   program says they are; the program gets only what happened (a button clicked, the window to be
   closed). Places and widths are in columns of 4 pixels across (a character of the desktop's
   font) and in lines down; a window's own places start under its title bar. Messages go through
   the desktop's kernel module (system call 61): desk_open joins with a mailbox.
   Not in the programs of cc. */
#ifndef DESK_H
#define DESK_H
#include <unistd.h>
#include <string.h>
#include <errno.h>

int desk_sys(int op, const void *p, int de, int bc);

enum { EV_NONE, EV_CLICK, EV_CLOSE, EV_KEY, EV_QUIT, EV_ENTER, EV_SELECT, EV_MENU, EV_GRID, EV_SCROLL,
       EV_SIZE,                         /* (EV_SIZE: with DESK_SIZE defined before this is included) */
       EV_DRAG,                         /* (EV_DRAG: with DESK_SELECT, after win_select) */
       EV_UP, EV_MODE, EV_STORE,        /* (with DESK_DRAW: <deskdraw.h>) */
       EV_RIGHT };                      /* (with DESK_DRAW or DESK_RIGHT: the right button on a grid or on
                                           such a picture of the window in front, as EV_GRID; desk 2.34) */
enum { SCROLL_UP = 1, SCROLL_DOWN, SCROLL_PAGEUP, SCROLL_PAGEDOWN };   /* what EV_SCROLL asks (key) */

/* the desktop's icons, 8x7 pixels (tools/mkicons.py): ctl_icon shows one; in the text of a grid
   or a list line, the character icon_char(icon) is that icon (two cells wide in a grid: put a
   space after it; first in a list line) */
enum { ICON_UP, ICON_DOWN, ICON_LEFT, ICON_RIGHT, ICON_CLOSE, ICON_FOLDER, ICON_FILE, ICON_TERMINAL,
       ICON_NOTEPAD, ICON_SETTINGS, ICON_TASKS, ICON_INFO, ICON_HELLO, ICON_OK, ICON_WARN, ICON_DISK,
       ICON_HOME, ICON_LEAVE, ICON_WINDOW, ICON_PLAY, ICON_SHEET, ICON_DOC, ICON_MAIL, ICON_WEB,
       ICON_PAINT, ICON_MUSIC, ICON_CARDS, ICON_MINE, ICON_SLIDES, ICON_CALENDAR, ICON_CHESS, ICON_ZIP };
char icon_char(int icon)
{
    return icon + 1;
}
struct DeskEvent {
    int kind;                           /* EV_CLICK: button ctl of win; EV_CLOSE: win is to be closed;
                                           EV_KEY: keys typed in win (no field takes them): the first in
                                           key, all of them in text (a cursor key is ESC [ A, B, C or D;
                                           ctl is 2 when SHIFT was down, desk 2.31);
                                           EV_ENTER: RETURN in field ctl, its text in text; EV_SELECT:
                                           line key of list ctl chosen; EV_MENU: item key of menu ctl
                                           (0: the first of win_menu); EV_GRID: a click on grid ctl, at
                                           row key, column col; EV_SCROLL: scroll bar ctl asks key
                                           (SCROLL_UP, SCROLL_DOWN, SCROLL_PAGEUP, SCROLL_PAGEDOWN): the
                                           program moves and says so with scroll_set; EV_QUIT: the
                                           desktop ends */
    int win, ctl, key, col;
    char text[60];
};

char desk_msg[64];
int desk_nctl[16];

/* the message in desk_msg, n bytes, to the desktop: 0, or -1 when there is none */
int desk_send(int n)
{
    for (int tries = 0; tries < 500; tries++) {
        if (desk_sys(6, desk_msg, 0, n << 8) >= 0)
            return 0;
        if (errno != EAGAIN)
            return -1;
        msleep(20);                     /* its mailbox is full: it is drawing (a whole window of a
                                           1MB desktop can take more than a second; then what was
                                           sent was lost, and a terminal showed empty rows) */
    }
    return -1;
}

int desk_join(int pages)                /* desk_open with a mailbox of pages (1-4), each 4 messages:
                                           a program that gets many keys (a terminal) wants 2 */
{
    if (desk_sys(4, 0, 0, pages << 8) < 0)
        return -1;
    return desk_sys(8, 0, 0, 0) > 0 ? 0 : -1;
}

int desk_open(void)                     /* 0, or -1: no desktop runs */
{
    return desk_join(1);
}

void desk_close(void)
{
    desk_sys(5, 0, 0, 0);
}

int desk_text(int at, const char *s)     /* s into desk_msg from at, with its 0: the length
                                           (62 bytes at most, what the module takes: s is cut short) */
{
    int n = strlen(s);                    /* (strlen and memcpy: a loop of C a byte at a time
                                             was a good part of a key's time in Notepad) */
    if (n > 61 - at)
        n = 61 - at;
    memcpy(desk_msg + at, s, n);
    desk_msg[at + n] = 0;
    return at + n + 1;
}

/* a window, not shown yet: its number (1-15), or -1 */
int win_new(const char *title, int x, int y, int w, int h)
{
    desk_msg[0] = 'W';
    desk_msg[1] = x;
    desk_msg[2] = x >> 8;
    desk_msg[3] = y;
    desk_msg[4] = y >> 8;
    desk_msg[5] = w;
    desk_msg[6] = h;
    if (desk_send(desk_text(7, title)) < 0)
        return -1;
    char m[64];
    for (int i = 0; i < 100; i++) {
        int n = desk_sys(7, m, 50, 0);
        if (n < 0)
            return -1;
        if (n >= 3 && m[1] == 'w')
            return m[2] ? m[2] : -1;
    }
    return -1;
}

int desk_ctl(int kind, int win, int x, int y, int w, const char *text)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = kind;
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    return desk_send(desk_text(6, text)) < 0 ? -1 : id;
}

int ctl_label(int win, int x, int y, const char *text)   /* the control's number */
{
    return desk_ctl('L', win, x, y, 0, text);
}

int ctl_button(int win, int x, int y, int w, const char *text)
{
    return desk_ctl('B', win, x, y, w, text);
}

int ctl_field(int win, int x, int y, int w, const char *text)   /* a line to type in (32 characters):
                                           the first of a window gets the keys; a click gives them to another */
{
    return desk_ctl('F', win, x, y, w, text);
}

int ctl_list(int win, int x, int y, int w, int rows)  /* lines to choose from (24 at most, 21 characters
                                           shown), rows of them seen at once: list_add fills it */
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'I';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = rows;
    return desk_send(7) < 0 ? -1 : id;
}

void list_add(int win, int ctl, const char *text)
{
    desk_msg[0] = 'A';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_send(desk_text(3, text));
}

void list_clear(int win, int ctl)
{
    desk_msg[0] = 'Z';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_send(3);
}

/* a menu on the window's menu bar (4 at most, before win_show): its title and items, each
   after a |, 59 characters in all: "File|Open|Save|Quit". A choice comes as EV_MENU. */
void win_menu(int win, const char *menu)
{
    desk_msg[0] = 'M';
    desk_msg[1] = win;
    desk_send(desk_text(2, menu));
}

/* cells of text, cols x rows (80x25 at most; six at once on the desktop), 4x7 pixels each: the
   program writes them (grid_put), the desktop keeps and draws them. Bit 7 of a character:
   inverse video. A click comes as EV_GRID. */
int ctl_grid(int win, int x, int y, int cols, int rows)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'G';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = cols;
    desk_msg[6] = rows;
    return desk_send(7) < 0 ? -1 : id;
}

/* a grid whose cells have styles too (grid_style; a page of Markdown): it takes two of the six;
   on a desktop before 2.0, or with no room for its styles, a plain one. Its text is UTF-8, a cell a
   character: Greek letters are drawn (desk 2.5, plan item 116), others past ASCII as ?; the
   cursor and grid_mark show inverse video there, not bit 7 */
int ctl_sgrid(int win, int x, int y, int cols, int rows)
{
    int id = ++desk_nctl[win & 15];
    desk_msg[0] = 'G';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = cols;
    desk_msg[6] = rows;
    desk_msg[7] = 1;
    return desk_send(8) < 0 ? -1 : id;
}

/* the styles of a cell: GA_PLAIN is the text's own (black), GA_STRONG blue, GA_EM orange,
   GA_CODE black on orange, GA_HEAD pale yellow on blue; + GA_LINE: underlined */
enum { GA_PLAIN, GA_STRONG, GA_EM, GA_CODE, GA_HEAD, GA_LINE = 8 };

/* the styles of cells col to col + n - 1 of a row of a styled grid, one byte each; runs of one
   style go in a message, 18 to a message. all 0: the plain cells are not sent (grid_put made what
   it wrote plain); 1: they are, for a row whose text stays and whose styles change */
void desk_styles(int win, int ctl, int row, int col, const char *st, int n, int all)
{
    int i = 0;
    while (i < n) {
        int k = 0, at = 5;
        while (i < n && k < 18) {
            int e = n - i < 255 ? n - i : 255;      /* (the library's memrun: this loop of C was 7 ms a
                                                       row, between a row's text and its styles) */
            e = i + memrun(st + i, e, st[i] & 255, st[i] & 255);
            if (st[i] || all) {
                desk_msg[at] = col + i;
                desk_msg[at + 1] = e - i;
                desk_msg[at + 2] = st[i];
                at += 3;
                k++;
            }
            i = e;
        }
        if (k) {
            desk_msg[0] = 'E';
            desk_msg[1] = win;
            desk_msg[2] = ctl;
            desk_msg[3] = row;
            desk_msg[4] = k;
            desk_send(at);
        }
    }
}

void grid_style(int win, int ctl, int row, int col, const char *st, int n)
{
    desk_styles(win, ctl, row, col, st, n, 0);
}

/* the same with the plain cells too: the styles of a row whose text is as it was (the row of the
   cell chosen in a sheet), one message instead of the text again and its styles */
void grid_restyle(int win, int ctl, int row, int col, const char *st, int n)
{
    desk_styles(win, ctl, row, col, st, n, 1);
}

int desk_cell(int kind, int win, int ctl, int row, int col)
{
    desk_msg[0] = kind;
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = row;
    desk_msg[4] = col;
    return 5;
}

void grid_put(int win, int ctl, int row, int col, const char *text)   /* up to 56 characters */
{
    desk_send(desk_text(desk_cell('R', win, ctl, row, col), text));
}

void grid_cursor(int win, int ctl, int row, int col)    /* row -1: none */
{
    desk_cell('U', win, ctl, row, col);
    desk_send(5);
}

void grid_mark(int win, int ctl, int row)                /* a row shown chosen (-1: none) */
{
    desk_cell('H', win, ctl, row, 0);
    desk_send(5);
}

void grid_scroll(int win, int ctl, int n)                /* up by n rows, blank ones below */
{
    desk_cell('V', win, ctl, n, 0);
    desk_send(5);
}

void grid_clear(int win, int ctl)
{
    list_clear(win, ctl);
}

void win_keys(int win, int ctl)          /* what is typed goes to field ctl; 0: to the program */
{
    desk_msg[0] = 'K';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_send(3);
}

/* an icon (ICON_...), 2 columns by 7 lines: a click on it is EV_CLICK, as a button's */
int ctl_icon(int win, int x, int y, int icon)
{
    return desk_ctl('N', win, x, y, icon, "");
}

/* a scroll bar, 2 columns wide and h lines high (24 or more): its arrows and track give
   EV_SCROLL; scroll_set says where the program is */
int ctl_scroll(int win, int x, int y, int h)
{
    return desk_ctl('Y', win, x, y, h, "");
}

/* `shown` of `total` lines are seen, from line `top`: the thumb's place and size */
void scroll_set(int win, int ctl, int top, int total, int shown)
{
    desk_msg[0] = 'J';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = top;
    desk_msg[4] = top >> 8;
    desk_msg[5] = total;
    desk_msg[6] = total >> 8;
    desk_msg[7] = shown;
    desk_msg[8] = shown >> 8;
    desk_send(9);
}

/* (a picture in a window: ctl_image and image_put, in <deskimg.h>) */

/* 1: the pointer is an hourglass while this program is at work (until desk_busy(0), or it
   ends); 0: done */
void desk_busy(int on)
{
    desk_msg[0] = 'D';
    desk_msg[1] = 0;
    desk_msg[2] = on != 0;
    desk_send(3);
}

/* the desktop starts a program: "/usr/bin/sbhelp for" (61 characters; desk 2.18). A window that
   goes with this program's own is better started so than with spawn: a program's child may be
   given the desktop's memory to lie over, and then the two exchange it at every turn. And a
   large program (sb: 96 pages) has room only so: a program's child may not lie over the
   program, the desktop's may lie over all but the desktop.
   "!command" (desk 2.27): with no console as its input and output. For a shell: one that runs a
   command sets the modes of its input's line, and that line would be the desktop's own */
void desk_run(const char *cmd)
{
    desk_msg[0] = 'O';
    desk_send(desk_text(1, cmd));
}

void desk_reload(void)                  /* the desktop reads ~/.deskrc again (Settings) */
{
    desk_msg[0] = 'P';
    desk_send(1);
}

void ctl_text(int win, int ctl, const char *text)        /* a label's or a button's text */
{
    desk_msg[0] = 'T';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_send(desk_text(3, text));
}

void win_title(int win, const char *text)                /* another title (25 characters): desk 2.17 */
{
    ctl_text(win, 0, text);
}

void win_show(int win)
{
    desk_msg[0] = 'S';
    desk_msg[1] = win;
    desk_send(2);
}

void win_close(int win)
{
    desk_msg[0] = 'X';
    desk_msg[1] = win;
    desk_send(2);
}

#ifdef DESK_SIZE
/* A window whose size the user changes (desk 2.23, plan item 172): by its right edge, its bottom
   or its corner, by letting its title go at a side of the desktop (that half of it), by the box
   in its title (the whole desktop). A program that defines DESK_SIZE before it includes this
   gets EV_SIZE then (ctl: the window's columns; key: the lines under its title and menus) and
   lays its window out for that size: ctl_place puts a control at x, y and gives it another size
   (a grid's columns and rows, a list's width and rows, a scroll bar's lines in h, a button's or
   a field's width). A grid placed is empty: its text is put again. A program without DESK_SIZE
   is not told: its window shows what fits of it (of a grid the cells that do). */
void ctl_place(int win, int ctl, int x, int y, int w, int h)
{
    desk_msg[0] = 'p';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = w;
    desk_msg[6] = h;
    desk_send(7);
}

/* The program lays this window out for the size it is given (EV_SIZE, ctl_place), and says so
   once, after win_new (desk 2.27, plan item 174). The desktop then gives the window a desktop's
   width where that is less than the window's own (a desktop in Mode 0 has 40 columns), and the
   width it had when there is room for it again; and it draws the window once it is laid out. A
   window whose program does not say so keeps its size on every desktop. */
void win_adapt(int win)
{
    desk_msg[0] = 'a';
    desk_msg[1] = win;
    desk_send(2);
}
#endif

#ifdef DESK_SELECT
/* A window whose program selects text (desk 2.31, plan item 190). After win_select, while the
   mouse's button stays down after a click on a grid of the window (EV_GRID), the program gets
   EV_DRAG for each cell the pointer comes to (ctl the grid, key the row, col the column: 0 when
   the pointer is above or left of the grid, past its last when below or right of it), the last
   of them where the button is let go. With the keys (EV_KEY) every program is told whether SHIFT
   was down (ctl 2): SHIFT and a cursor key select. What is selected, and how it shows
   (grid_restyle), is the program's: sdk/desk/edit.h does it for the editors. */
void win_select(int win)
{
    desk_msg[0] = 'b';
    desk_msg[1] = win;
    desk_send(2);
}
#endif

/* the next event, waiting up to ticks fiftieths of a second (-1: for ever): 1, 0 when none came
   in that time, -1 when the desktop is gone (EV_QUIT: it is ending) */
int desk_event(struct DeskEvent *e, int ticks)
{
    char m[64];
    for (;;) {
        int n = desk_sys(7, m, ticks, 0);
        if (n < 0)
            return -1;
        e->kind = EV_NONE;
        if (n < 2)
            return 0;
        e->win = n > 2 ? m[2] : 0;
        e->ctl = n > 3 ? m[3] : 0;
        e->key = n > 4 ? m[4] & 255 : 0;
        e->text[0] = 0;
        e->col = 0;
        if (n > 5)
            strcpy(e->text, m + 5);
        if (m[1] == 'c')
            e->kind = EV_CLICK;
        else if (m[1] == 'q')
            e->kind = EV_CLOSE;
        else if (m[1] == 'k')
            e->kind = EV_KEY;
        else if (m[1] == 'e')
            e->kind = EV_ENTER;
        else if (m[1] == 's')
            e->kind = EV_SELECT;
        else if (m[1] == 'm')
            e->kind = EV_MENU;
        else if (m[1] == 'g') {
            e->kind = EV_GRID;
            e->col = (m[5] & 255) - 1;
        }
#ifdef DESK_SELECT
        else if (m[1] == 'h') {         /* the button held, the pointer at another cell of the grid */
            e->kind = EV_DRAG;
            e->col = (m[5] & 255) - 1;
        }
#endif
        else if (m[1] == 'y')
            e->kind = EV_SCROLL;
        else if (m[1] == 'Q') {
            e->kind = EV_QUIT;
            return -1;
        }
#ifdef DESK_DRAW                        /* (deskdraw.h: a picture the program draws in itself) */
#define DESK_RIGHT 1
        else if (m[1] == 'h')           /* the button held on it, the pointer elsewhere */
            e->kind = EV_DRAG;
        else if (m[1] == 'u')           /* the button let go */
            e->kind = EV_UP;
        else if (m[1] == 'M')           /* the mode: asked (ctl 0, 1), or it has changed (2) */
            e->kind = EV_MODE;
        else if (m[1] == 'i') {         /* where picture ctl's store is: canvas_at */
            e->kind = EV_STORE;
            memcpy(e->text, m + 5, 7);
        }
#endif
#ifdef DESK_RIGHT
        else if (m[1] == 'r') {
            e->kind = EV_RIGHT;
            e->col = (m[5] & 255) - 1;
        }
#endif
#ifdef DESK_SIZE
        else if (m[1] == 'z')           /* the user gave win another size: ctl columns wide, key */
            e->kind = EV_SIZE;          /* lines under its title and menus */
#endif
        else
            continue;
        return 1;
    }
}

#endif
