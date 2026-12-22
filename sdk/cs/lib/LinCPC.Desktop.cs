// LinCPC.Desktop.cs - a library of the SDK: windows on LinCPC's desktop (startx, docs/DESKTOP.md),
// for 1MB machines. The C++ side is sdk/include/desk.h.
//
//     using LinCPC.Desktop;
//
//     if (!Desk.Open()) return;                       // no desktop runs
//     var w = new Window("Hello", 20, 30, 34, 50);    // title, x, y, width, height
//     int label = w.Label(2, 6, "Hello from C#");
//     int ok = w.Button(18, 24, 12, "OK");
//     w.Show();
//     for (;;)
//     {
//         Event e = Desk.Wait();                      // the next thing that happened
//         if (e.Kind == EventKind.Quit || e.Kind == EventKind.Close) break;
//         if (e.Kind == EventKind.Click && e.Control == ok) break;
//     }
//     w.Close();
//     Desk.Close();
//
//     Desk        joining the desktop, the events
//     Window      a window and its controls: labels, buttons, fields, lists, grids, menus
//     Event       what happened: its kind, the window, the control, a key, a column, a text
//     Icon        the desktop's icons: Window.IconAt, Desk.IconChar in the text of grids and lists
//
// The program does not draw: it says what its windows hold, and the desktop draws them and sends
// back what happened. Places and widths are in columns of 4 pixels across and in lines down; a
// window's controls are placed from under its title bar (and its menu bar). A control is known by
// the number its method gives.
using System;
using System.Runtime.InteropServices;

namespace LinCPC.Desktop
{
    public enum EventKind
    {
        None,       // nothing came in the time Wait was given
        Click,      // button Control of Window
        Close,      // the window's x: the program decides
        Key,        // keys typed in Window (no field takes them): the first in Key, all in Text
        Quit,       // the desktop ends (or is gone): the program should end
        Enter,      // RETURN in field Control: its text in Text
        Select,     // line Key of list Control chosen
        Menu,       // item Key of menu Control (0: the first the window was given)
        Grid,       // a click on grid Control: row Key, column Column
        Scroll,     // scroll bar Control asks Key: Scrolling.Up, Down, PageUp, PageDown (the program
                    // moves, and says so with SetScroll)
        Size        // the user gave Window another size (desk 2.23): Control columns wide, Key lines
                    // under its title and its menus. The program may lay it out with Window.Place;
                    // one that does nothing keeps what it made, and the desktop shows what fits
    }

    // what EventKind.Scroll asks
    public static class Scrolling
    {
        public const int Up = 1, Down = 2, PageUp = 3, PageDown = 4;
    }

    // the desktop's icons, 8x7 pixels (tools/mkicons.py)
    public enum Icon
    {
        Up, Down, Left, Right, Close, Folder, File, Terminal, Notepad, Settings, Tasks, Info, Hello,
        Ok, Warn, Disk, Home, Leave, Window, Play, Sheet, Doc, Mail, Web
    }

    public class Event
    {
        public EventKind Kind;
        public int Window, Control, Key, Column;
        public string Text;
    }

    public static class Desk
    {
        [DllImport("deskcs.h")] static extern short desk_join(short pages);
        [DllImport("deskcs.h")] static extern void desk_close();
        [DllImport("deskcs.h")] static extern void desk_reload();
        [DllImport("deskcs.h")] static extern short deskcs_event(byte[] b, short ticks);
        [DllImport("deskcs.h")] static extern string deskcs_text();

        static byte[] ev = new byte[5];

        // Joins the desktop: false when none runs. pages: the mailbox, 4 messages a page (1-4);
        // a program that gets many keys wants 2.
        public static bool Open() => desk_join(1) >= 0;
        public static bool Open(int pages) => desk_join((short)pages) >= 0;

        public static void Close() { desk_close(); }

        // In the text of a grid or of a list line, this character is the icon (in a grid it is two
        // cells wide: a space after it; in a list, first in the line).
        public static char IconChar(Icon icon) => (char)((int)icon + 1);

        // The desktop reads ~/.deskrc again (Settings).
        public static void Reload() { desk_reload(); }

        // The next event, waiting for it as long as it takes.
        public static Event Wait() => Wait(-1);

        // The same, waiting `ticks` fiftieths of a second at most (0: not at all): EventKind.None
        // when nothing came in that time.
        public static Event Wait(int ticks)
        {
            deskcs_event(ev, (short)ticks);
            var e = new Event();
            e.Kind = (EventKind)ev[0];
            e.Window = ev[1];
            e.Control = ev[2];
            e.Key = ev[3];
            e.Column = ev[4];
            e.Text = e.Kind == EventKind.Key || e.Kind == EventKind.Enter ? deskcs_text() : "";
            return e;
        }
    }

    public class Window
    {
        [DllImport("deskcs.h")] static extern short win_new(string title, short x, short y, short w, short h);
        [DllImport("deskcs.h")] static extern void win_adapt(short win);
        [DllImport("deskcs.h")] static extern void win_show(short win);
        [DllImport("deskcs.h")] static extern void win_close(short win);
        [DllImport("deskcs.h")] static extern void win_menu(short win, string menu);
        [DllImport("deskcs.h")] static extern void win_keys(short win, short ctl);
        [DllImport("deskcs.h")] static extern short ctl_label(short win, short x, short y, string text);
        [DllImport("deskcs.h")] static extern short ctl_button(short win, short x, short y, short w, string text);
        [DllImport("deskcs.h")] static extern short ctl_field(short win, short x, short y, short w, string text);
        [DllImport("deskcs.h")] static extern short ctl_list(short win, short x, short y, short w, short rows);
        [DllImport("deskcs.h")] static extern short ctl_grid(short win, short x, short y, short cols, short rows);
        [DllImport("deskcs.h")] static extern void ctl_text(short win, short ctl, string text);
        [DllImport("deskcs.h")] static extern void list_add(short win, short ctl, string text);
        [DllImport("deskcs.h")] static extern void list_clear(short win, short ctl);
        [DllImport("deskcs.h")] static extern void grid_put(short win, short ctl, short row, short col, string text);
        [DllImport("deskcs.h")] static extern void grid_cursor(short win, short ctl, short row, short col);
        [DllImport("deskcs.h")] static extern void grid_mark(short win, short ctl, short row);
        [DllImport("deskcs.h")] static extern void grid_scroll(short win, short ctl, short n);
        [DllImport("deskcs.h")] static extern short ctl_icon(short win, short x, short y, short icon);
        [DllImport("deskcs.h")] static extern short ctl_scroll(short win, short x, short y, short h);
        [DllImport("deskcs.h")] static extern void scroll_set(short win, short ctl, short top, short total, short shown);
        [DllImport("deskcs.h")] static extern void ctl_place(short win, short ctl, short x, short y, short w, short h);

        short id;

        // The window's number, as events give it (Event.Window).
        public int Id => id;

        // A window, not shown yet: its title, where (on the screen) and how large, in columns and
        // lines (the height under the title bar).
        public Window(string title, int x, int y, int width, int height)
        {
            id = win_new(title, (short)x, (short)y, (short)width, (short)height);
            if (id < 0)
                throw new InvalidOperationException("The desktop has no room for another window.");
        }

        public void Show() { win_show(id); }
        public void Close() { win_close(id); }

        // A menu on the menu bar (4 at most, before Show): its title and its items, each after a |,
        // 59 characters in all: "File|Open|Save|Quit". A choice is EventKind.Menu.
        public void Menu(string menu) { win_menu(id, menu); }

        // What is typed goes to field `control`; 0: to the program (EventKind.Key).
        public void KeysTo(int control) { win_keys(id, (short)control); }

        public int Label(int x, int y, string text) => ctl_label(id, (short)x, (short)y, text);
        public int Button(int x, int y, int width, string text) => ctl_button(id, (short)x, (short)y, (short)width, text);

        // a line to type in (32 characters): RETURN gives EventKind.Enter with its text
        public int Field(int x, int y, int width, string text) => ctl_field(id, (short)x, (short)y, (short)width, text);

        // lines to choose from (24 at most), `rows` of them seen at once: EventKind.Select
        public int List(int x, int y, int width, int rows) => ctl_list(id, (short)x, (short)y, (short)width, (short)rows);

        // cells of text the program writes, cols x rows (80x25 at most), 4x7 pixels each: EventKind.Grid
        public int Grid(int x, int y, int cols, int rows) => ctl_grid(id, (short)x, (short)y, (short)cols, (short)rows);

        // a label's, a button's or a field's text
        public void SetText(int control, string text) { ctl_text(id, (short)control, text); }

        public void ListAdd(int control, string text) { list_add(id, (short)control, text); }
        public void ListClear(int control) { list_clear(id, (short)control); }

        // text into a grid at row, column (56 characters at most a call)
        public void GridPut(int control, int row, int col, string text) { grid_put(id, (short)control, (short)row, (short)col, text); }

        // the grid's cursor (row -1: none)
        public void GridCursor(int control, int row, int col) { grid_cursor(id, (short)control, (short)row, (short)col); }

        // a row of the grid shown chosen (-1: none)
        public void GridMark(int control, int row) { grid_mark(id, (short)control, (short)row); }

        // the grid up by n rows, blank ones below
        public void GridScroll(int control, int n) { grid_scroll(id, (short)control, (short)n); }

        public void GridClear(int control) { list_clear(id, (short)control); }

        // an icon, 2 columns by 7 lines: a click on it is EventKind.Click, as a button's
        public int IconAt(int x, int y, Icon icon) => ctl_icon(id, (short)x, (short)y, (short)icon);

        // a scroll bar, 2 columns wide and `height` lines high (24 or more): EventKind.Scroll
        public int ScrollBar(int x, int y, int height) => ctl_scroll(id, (short)x, (short)y, (short)height);

        // `shown` of `total` lines are seen, from line `top`: where the thumb is, and how long
        public void SetScroll(int control, int top, int total, int shown) { scroll_set(id, (short)control, (short)top, (short)total, (short)shown); }

        // A control at another place and of another size, for a window whose size the user changed
        // (EventKind.Size): a grid of `width` columns by `height` rows (it is empty then: its text
        // is put again), a list `width` wide with `height` rows, a scroll bar `height` lines high,
        // a button or a field `width` wide; a label or an icon only moves.
        public void Place(int control, int x, int y, int width, int height) { ctl_place(id, (short)control, (short)x, (short)y, (short)width, (short)height); }
        // This program lays the window out for the size it is given (EventKind.Size, Place): said
        // once, after the window is made. The desktop then gives it a desktop's width where that
        // is less than its own (40 columns in Mode 0), and draws it once it is laid out.
        public void Adapt() { win_adapt(id); }
    }
}
