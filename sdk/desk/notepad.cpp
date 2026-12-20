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
// there opens it. The File menu: New, Open (the field), Save, Quit. The editor is edit.h's, which
// Markdown (markdown.cpp) has too.
enum { TMAX = 3000, COLS = 56, ROWS = 17 };
#define ED_FULL "The file is full (3000 bytes)"
#define ED_LONG "Too long: Notepad holds 3000 bytes"
#define ED_GREEK                        // (Greek letters a byte each, as Markdown: plan item 121)
#include "edit.h"

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("desknote: no desktop runs (startx)\n");
        return 1;
    }
    g_win = win_new("Notepad", 6, 8, COLS + 5, 14 + ROWS * 7 + 11);
    win_menu(g_win, "File|New|Open|Save|Quit");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_bar = ctl_scroll(g_win, COLS + 2, 14, ROWS * 7);
    ctl_label(g_win, 1, 2, "File:");
    g_name = ctl_field(g_win, 7, 0, COLS - 6, "");
    g_status = ctl_label(g_win, 1, 14 + ROWS * 7 + 2, "");
    if (argc > 1) {
        set_path(argv[1]);
        ctl_text(g_win, g_name, g_path);
        load(g_path);
    }
    show();
    win_show(g_win);                    // (with its text: drawn once)
    struct DeskEvent e;
    while (!g_quit && desk_event(&e, -1) > 0) {
        if (e.kind == EV_KEY) {
            for (char *p = e.text; *p; p++)
                ed_key(*p & 255);
            show();
        } else if (e.kind == EV_ENTER) {        // RETURN in the name: open it, or save
            if (ed_enter(e.text))
                show();
        } else if (e.kind == EV_GRID) {         // a click: the cursor goes there
            ed_click(e.key, e.col);
            show();
        } else if (e.kind == EV_SCROLL) {       // the view moves, the cursor stays
            if (ed_scroll(e.key))
                show();
        } else if (e.kind == EV_MENU) {
            ed_file(e.key);
            show();
        } else if (e.kind == EV_CLOSE)
            g_quit = 1;
    }
    win_close(g_win);
    desk_close();
    return 0;
}
