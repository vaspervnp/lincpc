// notepad.cpp - Notepad: a text file in a window of the desktop (desktop.md, plan item 87)
//
//      desknote [file]
//
//      on the PC:   tools/lcc.py sdk/desk/notepad.cpp -o DESKNOTE --pages 29
//
// The text is held here (up to TMAX bytes); the window shows 17 lines of 56 columns of it in a
// grid (more or fewer when the user gives the window another size), and only the lines that changed go to the desktop. The keys: what is typed goes in at
// the cursor, RETURN a new line, DEL rubs out the character before the cursor, CLR the one under
// it, the cursor keys move it, CTRL+S saves. The field at the top holds the file's name: RETURN
// there opens it. The File menu: New, Open (the field), Save, Print, Quit. The editor is edit.h's, which
// Markdown (markdown.cpp) has too. Text is selected with SHIFT and the cursor keys or the mouse;
// the Edit menu cuts, copies and pastes it (CTRL+X, CTRL+C, CTRL+V; plan item 190).
// The window's size is the user's (plan item 172): the grid is as large as fits it, up to 75
// columns of 20 lines, the whole desktop.
#define DESK_SIZE
#define ED_SIZE
#define ED_C0 56
#define ED_R0 17
enum { TMAX = 3000, COLS = 75, ROWS = 20 };
#define ED_FULL "The file is full (3000 bytes)"
#define ED_LONG "Too long: Notepad holds 3000 bytes"
#define ED_GREEK                        // (Greek letters a byte each, as Markdown: plan item 121)
#define ED_PRINT ".txt"
#include "edit.h"

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desknote: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Notepad", 6, 8, ED_C0 + 5, 14 + ED_R0 * 7 + 11);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    win_select(g_win);                  // (the mouse held over the text selects: edit.h)
    win_menu(g_win, "File|New|Open|Save|Save as|Print|Quit");
    win_menu(g_win, ED_MENU);
    g_grid = ctl_sgrid(g_win, 1, 14, ED_C0, ED_R0);
    g_bar = ctl_scroll(g_win, ED_C0 + 2, 14, ED_R0 * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_label(g_win, 7, 2, "");
    g_status = ctl_label(g_win, 1, 14 + ED_R0 * 7 + 2, "");
    if (argc > 1) {
        set_path(argv[1]);
        ed_named();
        load(g_path);
    }
    show();
    win_show(g_win);                    // (with its text: drawn once)
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            ed_shift = e.ctl;           // (SHIFT with a cursor key selects)
            for (char *p = e.text; *p; p++)
                ed_key(*p & 255);
            show();
        } else if (e.kind == EV_GRID) {         // a click: the cursor goes there
            ed_click(e.key, e.col);
            show();
        } else if (e.kind == EV_DRAG) {         // the button held: selected from the click to there
            ed_drag(e.key, e.col);
            show();
        } else if (e.kind == EV_SCROLL) {       // the view moves, the cursor stays
            if (ed_scroll(e.key))
                show();
        } else if (e.kind == EV_MENU) {
            if (e.ctl)
                ed_edit(e.key);
            else
                ed_file(e.key);
            show();
        } else if (e.kind == EV_SIZE)           // the user gave the window another size
            ed_size(e.ctl, e.key);
        else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    return 0;
}
