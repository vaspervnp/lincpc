/* deskdraw.h - a picture in a window that the program draws in itself (desk 2.33, plan item 199)

       #define DESK_DRAW                       // before desk.h: the events EV_UP, EV_MODE, EV_STORE
       #include <desk.h>
       #include <deskdraw.h>

   A picture of <deskimg.h> is sent to the desktop a row at a time. Here the desktop keeps the
   picture's bytes as before, in a bank of its own, but tells the program where they are: the
   program maps the bank (the kernel's bank_set), draws there, and says which part changed.
   Nothing is copied twice, and a picture the size of the whole screen (80 bytes by 200 lines, in
   every mode) shows through a window as small as the user likes: canvas_view says which part.

   The bytes are the screen's own: kind 0 four pixels a byte (Mode 1), 1 two (Mode 0's sixteen
   pens), 2 eight (Mode 2). They show only on a desktop of that mode; anywhere else a box does. A
   column is four pixels of Mode 1, eight of Mode 2, and four of Mode 0 (two bytes).

   The routines that touch the store run from the program's private memory (HIGH, #8000 up), never
   from its code, which the bank hides: sdk/desk/paint.asm shows how. At EV_QUIT the desktop waits
   for the program to end before the memory goes: draw nothing more then.

   Paint (sdk/desk/paint.cpp) is written with it. A header of its own, since a program carries the
   functions of the headers it includes. */
#ifndef DESKDRAW_H
#define DESKDRAW_H

/* a picture, w columns by h lines (at most 200, and 16128 bytes): ctl 0 makes a control for it, a
   number of one makes it anew in that control. inks: the colours of pens 4 to 15 (kind 1). Then an
   event comes, EV_STORE, with the control in ctl, its desktop's mode in key, and in text, a byte
   each and low bytes first: [0] the bank's byte for bank_set, 0 when there is no memory for the
   picture, [1..2] the address in the window at #4000, [3..4] the address of bank_set, [5..6] that
   of cur_bank. What the store holds is not zeroes. The picture shows from canvas_view on. */
int canvas_new(int win, int ctl, int kind, int w, int h, const char *inks)
{
    int id = ctl ? ctl : ++desk_nctl[win & 15];
    desk_msg[0] = 'C';
    desk_msg[1] = win;
    desk_msg[2] = id;
    desk_msg[3] = 0;
    desk_msg[4] = 0;
    desk_msg[5] = w;
    desk_msg[6] = h;
    desk_msg[7] = kind | 4;
    if (kind == 1)
        memcpy(desk_msg + 8, inks, 12);
    return desk_send(kind == 1 ? 20 : 8) < 0 ? -1 : id;
}

/* the picture stands at x, y and shows cols columns and lines lines of it (0: none), from its line
   `line` on and from byte `at` of its lines */
void canvas_view(int win, int ctl, int x, int y, int at, int line, int cols, int lines)
{
    desk_msg[0] = 'v';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = x;
    desk_msg[4] = y;
    desk_msg[5] = line;
    desk_msg[6] = lines;
    desk_msg[7] = at;
    desk_msg[8] = cols;
    desk_send(9);
}

/* this part of the picture changed (columns and lines of the whole of it): on to the screen */
void canvas_show(int win, int ctl, int col, int line, int cols, int lines)
{
    desk_msg[0] = 'q';
    desk_msg[1] = win;
    desk_msg[2] = ctl;
    desk_msg[3] = col;
    desk_msg[4] = line;
    desk_msg[5] = cols;
    desk_msg[6] = lines;
    desk_send(7);
}

/* the colours (0-26) of pens 4 to 15, now */
void canvas_inks(int win, const char *inks)
{
    desk_msg[0] = 'i';
    desk_msg[1] = win;
    memcpy(desk_msg + 2, inks, 12);
    desk_send(14);
}

/* Where the pointer is on the picture, of EV_GRID (a click), EV_DRAG (held, at another place) and
   EV_UP (let go), whose key is the line shown (0 the first): in the pointer's own steps, pixels of
   Mode 1 (four to a column; eight in Mode 0, whose columns are twice as wide), from its left. A
   pointer left of it or above it is at 0; right of it or below it, past what shows. */
int canvas_x(const struct DeskEvent *e)
{
    return ((e->text[0] - 1) << 6) | (e->text[1] - 1);
}

/* The window holds a drawing that another mode would clear: EV_MODE comes before its desktop's mode
   changes (ctl 0: Settings changed it) and before the box in its title takes it to a desktop of
   another mode (ctl 1), with the new mode in key, and nothing changes. A program that agrees calls
   this once more (the drawing may go), then desk_reload() or win_next(win). When the mode is another
   EV_MODE comes with ctl 2, to every window with such a picture, asked or not: make it anew. */
void win_draws(int win)
{
    desk_msg[0] = 'd';
    desk_msg[1] = win;
    desk_send(2);
}

void win_next(int win)                  /* to the next desktop, as by the box in its title */
{
    desk_msg[0] = 'n';
    desk_msg[1] = win;
    desk_send(2);
}

#endif
