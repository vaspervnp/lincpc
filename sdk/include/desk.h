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

   Controls: ctl_label, ctl_button, ctl_field (a line to type in), ctl_list (lines to choose from).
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

enum { EV_NONE, EV_CLICK, EV_CLOSE, EV_KEY, EV_QUIT, EV_ENTER, EV_SELECT };
struct DeskEvent {
    int kind;                           /* EV_CLICK: button ctl of win; EV_CLOSE: win is to be closed;
                                           EV_KEY: key typed in win (no field takes it); EV_ENTER: RETURN
                                           in field ctl, its text in text; EV_SELECT: line key of list
                                           ctl chosen; EV_QUIT: the desktop ends */
    int win, ctl, key;
    char text[60];
};

char desk_msg[64];
int desk_nctl[16];

/* the message in desk_msg, n bytes, to the desktop: 0, or -1 when there is none */
int desk_send(int n)
{
    for (int tries = 0; tries < 50; tries++) {
        if (desk_sys(6, desk_msg, 0, n << 8) >= 0)
            return 0;
        if (errno != EAGAIN)
            return -1;
        msleep(20);                     /* its mailbox is full: it is drawing */
    }
    return -1;
}

int desk_open(void)                     /* 0, or -1: no desktop runs */
{
    if (desk_sys(4, 0, 0, 1 << 8) < 0)
        return -1;
    return desk_sys(8, 0, 0, 0) > 0 ? 0 : -1;
}

void desk_close(void)
{
    desk_sys(5, 0, 0, 0);
}

int desk_text(int at, const char *s)     /* s into desk_msg from at, with its 0: the length */
{
    int n = 0;
    while (s[n] && at + n < 63) {
        desk_msg[at + n] = s[n];
        n++;
    }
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
        else if (m[1] == 'Q') {
            e->kind = EV_QUIT;
            return -1;
        } else
            continue;
        return 1;
    }
}

#endif
