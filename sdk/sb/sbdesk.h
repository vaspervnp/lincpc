// sbdesk.h - SuperBASIC's words for the desktop (plan item 186): a program opens windows on the
// desktop, puts labels, buttons, fields, lists and grids of text in them, and waits for what the
// user does with them.
//
//      w = window("Title", x, y, width, height)    a window: its number (shown at the next event)
//      wlabel(w, x, y, "text")                     each of these is a control of window w, and its
//      wbutton(w, x, y, width, "text")             value is the control's number; as a statement,
//      wfield(w, x, y, width, "text")              without `n =`, the number is not kept
//      wlist(w, x, y, width, rows)
//      wgrid(w, x, y, columns, rows)
//      wtext w, c, "text"            a label's or a button's text; c = 0: the window's title
//      wadd w, c, "text"             a line more in a list;  wclear w, c: none
//      wput w, c, row, column, "text"      text in a grid
//      wmenu w, "File|Open|Save"     a menu on the window's bar (before the window is shown)
//      wclose w
//      e = event(t)                  what happened, waiting up to t fiftieths of a second (-1: for
//                                    ever): 0 nothing, ev_click, ev_close, ev_key, ev_enter,
//                                    ev_select, ev_menu, ev_grid; then evwin, evctl, evkey, evcol
//                                    and evtext$ say where and what
//
// The words of a window's things start with w: label, list, grid and menu are names that
// programs have for their own things (the help's own example of dim has an array grid).
// x and width count columns (a letter of the desktop, four pixels), y and height lines of the
// screen, as in desk.h, whose functions these are. The program runs where sb runs, in a Terminal
// window (the editor's Run) or on a console: print still goes there.
// It is at the end of sb.cpp, behind sbgfx.h: its code is in the last parts, away from the
// statements a loop is made of.
#ifdef PC
int dfunc(int c)                        // (the PC has no desktop: the tests read these programs with -c)
{
    fail(R_NODESK);
    return 0;
}

void dstmt(int c)
{
    fail(R_NODESK);
}

int dtext(char *t)
{
    return 0;
}

void dclose()
{
}
#else
#include <desk.h>

char g_dopen;                           // the desktop is joined
int g_dnew;                             // windows made and not shown yet: a bit each
int g_dwins;                            // the windows the program has
struct DeskEvent g_dev;                 // the last event

void dneed()                            // the desktop, or the program ends saying there is none
{
    if (g_dopen)
        return;
    if (desk_open() < 0)
        fail(R_NODESK);
    g_dopen = 1;
}

void dclose()                           // at the program's end: its windows go with it
{
    if (!g_dopen)
        return;
    for (int w = 1; w < 16; w++)
        if (g_dwins & (1 << w))
            win_close(w);
    desk_close();
    g_dopen = 0;
}

int devent(int ticks)                   // event(t)
{
    dneed();
    for (int w = 1; w < 16; w++)        // what was made since the last one is shown now, whole
        if (g_dnew & (1 << w))
            win_show(w);
    g_dnew = 0;
    if (desk_event(&g_dev, ticks) < 0) {        // the desktop ends: every window is to be closed
        g_dev.kind = EV_CLOSE;
        g_dev.win = 0;
    }
    if (g_dev.kind == EV_GRID)          // (its column came as the text's first byte: evcol has it)
        g_dev.text[0] = 0;
    return g_dev.kind > EV_GRID ? 0 : g_dev.kind;
}

int dtext(char *t)                      // evtext$: into t, its length
{
    int n = strlen(g_dev.text);
    memcpy(t, g_dev.text, n);
    return n;
}

// A function of the desktop: ip behind its word. Its value.
int dfunc(int c)
{
    char t[64];
    int a[5], n, k, r = 0;
    if (c == F_EVWIN)
        return g_dev.win;
    if (c == F_EVCTL)
        return g_dev.ctl;
    if (c == F_EVKEY)
        return g_dev.key;
    if (c == F_EVCOL)
        return g_dev.col;
    need('(');
    if (c == F_EVENT) {
        k = inum();
        need(')');
        return devent(k);
    }
    t[0] = 0;
    if (c == F_WINDOW) {                // the title, then four numbers
        str();
        cstr(t);
        for (n = 0; n < 4; n++) {
            need(',');
            a[n] = inum();
        }
    } else {                            // the window and the numbers, then the text of what has one
        k = c == F_LABEL ? 3 : c == F_LIST || c == F_GRID ? 5 : 4;
        for (n = 0; n < k; n++) {
            if (n)
                need(',');
            a[n] = inum();
        }
        if (k < 5) {
            need(',');
            str();
            cstr(t);
        }
    }
    need(')');
    dneed();
    if (c == F_WINDOW) {
        r = win_new(t, a[0], a[1], a[2], a[3]);
        if (r > 0 && r < 16) {
            g_dnew |= 1 << r;
            g_dwins |= 1 << r;
        }
    } else if (c == F_LABEL)
        r = ctl_label(a[0], a[1], a[2], t);
    else if (c == F_BUTTON)
        r = ctl_button(a[0], a[1], a[2], a[3], t);
    else if (c == F_FIELD)
        r = ctl_field(a[0], a[1], a[2], a[3], t);
    else if (c == F_LIST)
        r = ctl_list(a[0], a[1], a[2], a[3], a[4]);
    else
        r = ctl_grid(a[0], a[1], a[2], a[3], a[4]);
    if (r <= 0)
        fail(R_NOROOM);                 // (15 windows a program, 10 controls a window, six grids)
    return r;
}

// A statement of the desktop: ip behind its word.
void dstmt(int c)
{
    char t[64];
    int a[4], n, k;
    if (c >= F_WINDOW) {                // a function as a statement: its number is not kept
        dfunc(c);
        return;
    }
    k = c == K_GRIDPUT ? 4 : c == K_CLOSEWIN || c == K_MENU ? 1 : 2;
    for (n = 0; n < k; n++) {
        if (n)
            need(',');
        a[n] = inum();
    }
    t[0] = 0;
    if (c != K_CLOSEWIN && c != K_CLEARLIST) {
        need(',');
        str();
        cstr(t);
    }
    dneed();
    if (c == K_SETTEXT) {
        if (a[1])
            ctl_text(a[0], a[1], t);
        else
            win_title(a[0], t);
    } else if (c == K_ADDITEM)
        list_add(a[0], a[1], t);
    else if (c == K_CLEARLIST)
        list_clear(a[0], a[1]);
    else if (c == K_GRIDPUT)
        grid_put(a[0], a[1], a[2], a[3], t);
    else if (c == K_MENU)
        win_menu(a[0], t);
    else {
        win_close(a[0]);
        if (a[0] > 0 && a[0] < 16) {
            g_dnew &= ~(1 << a[0]);
            g_dwins &= ~(1 << a[0]);
        }
    }
}
#endif
