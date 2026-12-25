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
//     Picture     a picture in a window that the program draws: dots, lines, boxes
//     Dialog      a question in a window of its own, and its answer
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
        Size,       // the user gave Window another size (desk 2.23): Control columns wide, Key lines
                    // under its title and its menus. The program may lay it out with Window.Place;
                    // one that does nothing keeps what it made, and the desktop shows what fits
        Drag,       // after Window.Drags: the button is held since a click on grid Control, and the
                    // pointer has come to row Key, column Column (desk 2.31)
        Up, Mode, Store,        // (of C++'s deskdraw.h: they do not come here)
        Right       // a click of the right button on grid Control, as Grid (desk 2.34)
    }

    // how the cells of a StyledGrid look (Window.GridStyle); Style.Strong | Style.Line is both
    [Flags]
    public enum Style
    {
        Plain, Strong, Em, Code, Head,  // black, blue, orange, black on orange, yellow on blue
        Line = 8                        // underlined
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
        Ok, Warn, Disk, Home, Leave, Window, Play, Sheet, Doc, Mail, Web, Paint, Music, Cards, Mine,
        Slides, Calendar, Chess, Zip
    }

    public class Event
    {
        public EventKind Kind;
        public int Window, Control, Key, Column;
        public string Text;
        public bool Shift => Kind == EventKind.Key && Control == 2;     // SHIFT was down (desk 2.31)
    }

    public static class Desk
    {
        [DllImport("deskcs.h")] static extern short desk_join(short pages);
        [DllImport("deskcs.h")] static extern void desk_close();
        [DllImport("deskcs.h")] static extern void desk_reload();
        [DllImport("deskcs.h")] static extern short deskcs_event(byte[] b, short ticks);
        [DllImport("deskcs.h")] static extern string deskcs_text();
        [DllImport("deskcs.h")] static extern void desk_busy(short on);
        [DllImport("deskcs.h")] static extern void desk_run(string command);

        static byte[] ev = new byte[5];
        static bool over;               // the desktop ends: every Wait says so from then on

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

        // true: the pointer is an hourglass while this program is at work, until false
        public static void Busy(bool on) { desk_busy(on ? (short)1 : (short)0); }

        // The desktop starts a program, "/usr/bin/desknote /tmp/a.txt" (61 characters): it has room for
        // large ones that a program's own child does not have.
        public static void Run(string command) { desk_run(command); }

        // The next event, waiting for it as long as it takes.
        public static Event Wait() => Wait(-1);

        // The same, waiting `ticks` fiftieths of a second at most (0: not at all): EventKind.None
        // when nothing came in that time.
        public static Event Wait(int ticks)
        {
            var e = new Event();
            if (over)
            {
                e.Kind = EventKind.Quit;
                e.Text = "";
                return e;
            }
            deskcs_event(ev, (short)ticks);
            e.Kind = (EventKind)ev[0];
            over = e.Kind == EventKind.Quit;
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
        [DllImport("deskcs.h")] static extern void win_title(short win, string title);
        [DllImport("deskcs.h")] static extern void win_select(short win);
        [DllImport("deskcs.h")] static extern short ctl_sgrid(short win, short x, short y, short cols, short rows);
        [DllImport("deskcs.h")] static extern void grid_restyle(short win, short ctl, short row, short col, byte[] styles, short n);

        short id;

        // The window's number, as events give it (Event.Window).
        public int Id => id;

        // A window, not shown yet: its title, where (on the screen) and how large, in columns and
        // lines (the height under the title bar).
        public Window(string title, int x, int y, int width, int height)
        {
            this.title = title;
            id = win_new(title, (short)x, (short)y, (short)width, (short)height);
            if (id < 0)
                throw new InvalidOperationException("The desktop has no room for another window.");
        }

        string title;

        // The window's title, 25 characters; it can be another one at any time (desk 2.17).
        public string Title
        {
            get { return title; }
            set
            {
                title = value;
                win_title(id, value);
            }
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

        // A grid whose cells have styles: GridPut writes plain text (UTF-8, Greek letters too), GridStyle
        // says how cells look. A desktop holds six grids, and this one counts for two.
        public int StyledGrid(int x, int y, int cols, int rows) => ctl_sgrid(id, (short)x, (short)y, (short)cols, (short)rows);

        // `count` cells of a StyledGrid from row, col on in this style
        public void GridStyle(int control, int row, int col, int count, Style style)
        {
            var all = new byte[count];
            Array.Fill(all, (byte)style);
            grid_restyle(id, (short)control, (short)row, (short)col, all, (short)count);
        }

        // From now on a click on a grid of the window that is held gives EventKind.Drag for every cell
        // the pointer comes to.
        public void Drags() { win_select(id); }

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

    // A picture in a window: `width` columns of 4 pixels by `height` lines (200 at most), in the four pens
    // of the desktop (0 yellow, 1 black, 2 orange, 3 blue, if ~/.deskrc says nothing else). The program keeps
    // it, a byte for four pixels, draws in it, and Update sends the lines that changed. It shows on a
    // desktop in Mode 1; elsewhere a box stands there. A desktop has room for two such pictures.
    public class Picture
    {
        [DllImport("deskpic.h")] static extern short ctl_image(short win, short x, short y, short w, short h);
        [DllImport("deskpic.h")] static extern void deskpic_send(short win, short ctl, byte[] px, short w, short line);
        [DllImport("deskpic.h")] static extern void deskpic_box(byte[] px, short w, short x, short y, short cols, short lines, byte pen);
        [DllImport("deskpic.h")] static extern void deskpic_line(byte[] px, short w, short h, short x, short y, short x2, short y2, byte pen);

        short win, ctl, wide, high;
        byte[] px;
        bool[] changed;

        public Picture(Window window, int x, int y, int width, int height)
        {
            if (width < 1 || width > 80 || height < 1 || height > 200)
                throw new ArgumentOutOfRangeException("width", "A picture has 80 columns and 200 lines at most.");
            win = (short)window.Id;
            wide = (short)width;
            high = (short)height;
            px = new byte[width * height];
            changed = new bool[height];
            Array.Fill(changed, true);
            ctl = ctl_image(win, (short)x, (short)y, wide, high);
        }

        public int Control => ctl;
        public int Width => wide * 4;           // in pixels
        public int Height => high;

        public void Clear(int pen) { Box(0, 0, Width, high, pen); }

        // one pixel, from the left and from the top; one outside of the picture is left out
        public void Dot(int x, int y, int pen) { Line(x, y, x, y, pen); }

        public void Line(int x, int y, int x2, int y2, int pen)
        {
            deskpic_line(px, wide, high, (short)x, (short)y, (short)x2, (short)y2, (byte)pen);
            Touch(y < y2 ? y : y2, y < y2 ? y2 : y);
        }

        // a filled box
        public void Box(int x, int y, int width, int height, int pen)
        {
            int right = x + width > Width ? Width : x + width, low = y + height > high ? high : y + height;
            if (x < 0)
                x = 0;
            if (y < 0)
                y = 0;
            if (x >= right || y >= low)
                return;
            deskpic_box(px, wide, (short)x, (short)y, (short)(right - x), (short)(low - y), (byte)pen);
            Touch(y, low - 1);
        }

        public void Frame(int x, int y, int width, int height, int pen)
        {
            int right = x + width - 1, low = y + height - 1;
            Line(x, y, right, y, pen);
            Line(x, low, right, low, pen);
            Line(x, y, x, low, pen);
            Line(right, y, right, low, pen);
        }

        public int Pen(int x, int y)            // what pen a pixel has
        {
            int b = px[y * wide + x / 4] << (x & 3);
            return ((b >> 7) & 1) | ((b >> 2) & 2);
        }

        void Touch(int from, int to)
        {
            if (from < 0)
                from = 0;
            for (int i = from; i <= to && i < high; i++)
                changed[i] = true;
        }

        // what was drawn since the last time goes to the desktop
        public void Update()
        {
            for (int i = 0; i < high; i++)
                if (changed[i])
                {
                    deskpic_send(win, ctl, px, wide, (short)i);
                    changed[i] = false;
                }
        }
    }

    // A window with a text and buttons, or a line to type in, in the middle of the desktop. The program
    // waits for its answer; what happens in its other windows meanwhile is passed over.
    public static class Dialog
    {
        static Window Make(string title, string[] lines, int width, int more, out int x)
        {
            foreach (string l in lines)
                if (l.Length + 4 > width)
                    width = l.Length + 4;
            int height = lines.Length * 8 + more;
            x = width;
            var w = new Window(title, (80 - width) / 2, (190 - height) / 2, width, height);
            for (int i = 0; i < lines.Length; i++)
                if (lines[i].Length > 0)
                    w.Label(2, 4 + i * 8, lines[i]);
            return w;
        }

        // Which button was pressed: 0 the first; -1: the window was closed. Without buttons there is an OK.
        // The text may have several lines (\n), of 31 characters each. RETURN is the first button, ESC closes.
        public static int Show(string title, string text, params string[] buttons)
        {
            if (buttons.Length == 0)
                buttons = new[] { "OK" };
            int width = 2;
            foreach (string b in buttons)
                width += b.Length + 6;
            string[] lines = text.Split('\n');
            var w = Make(title, lines, width, 24, out int all);
            int first = 0, at = all - width + 2;
            foreach (string b in buttons)
            {
                int id = w.Button(at, 8 + lines.Length * 8, b.Length + 4, b);
                if (first == 0)
                    first = id;
                at += b.Length + 6;
            }
            w.Show();
            int answer = -2;
            while (answer == -2)
            {
                Event e = Desk.Wait();
                if (e.Kind == EventKind.Quit)
                    answer = -1;
                else if (e.Window != w.Id)
                    continue;
                else if (e.Kind == EventKind.Close || e.Kind == EventKind.Key && e.Text == "\x1b")
                    answer = -1;
                else if (e.Kind == EventKind.Click)
                    answer = e.Control - first;
                else if (e.Kind == EventKind.Key && (e.Key == 13 || e.Key == 10))
                    answer = 0;
            }
            w.Close();
            return answer;
        }

        // A line of text (32 characters), RETURN ends it; null: the window was closed or Cancel pressed.
        public static string Input(string title, string text, string value = "")
        {
            string[] lines = text.Split('\n');
            var w = Make(title, lines, 38, 42, out int all);
            w.Field(2, 6 + lines.Length * 8, all - 4, value);
            int cancel = w.Button(all - 12, 24 + lines.Length * 8, 10, "Cancel");
            w.Show();
            while (true)
            {
                Event e = Desk.Wait();
                if (e.Kind == EventKind.Quit || e.Window == w.Id && (e.Kind == EventKind.Close || e.Kind == EventKind.Click && e.Control == cancel))
                    value = null;
                else if (e.Window == w.Id && e.Kind == EventKind.Enter)
                    value = e.Text;
                else
                    continue;
                w.Close();
                return value;
            }
        }
    }
}
