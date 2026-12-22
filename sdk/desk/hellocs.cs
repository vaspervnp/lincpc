// hellocs.cs - a window on the desktop from C# (LinCPC.Desktop, docs/DESKTOP.md): every part of
// the library, at work.
//
//      deskhellocs [-2]            (from Terminal; -2: a mailbox of two pages, and Wait without a limit)
//
//      on the PC:   tools/lcs.py sdk/desk/hellocs.cs -o DESKHICS --pages 20
using System;
using LinCPC.Desktop;

class HelloCs
{
    static void Main(string[] args)
    {
        bool two = args.Length > 0 && args[0] == "-2";
        if (!(two ? Desk.Open(2) : Desk.Open()))
        {
            Console.WriteLine("deskhellocs: no desktop runs (startx)");
            return;
        }
        var w = new Window("Hello C#", 30, 40, 40, 90);
        w.Adapt();                      // (it lays its window out for its size: EventKind.Size, below)
        w.Menu("Demo|Fill the list|Empty it|Scroll|Clear|Settings again|Quit");
        w.Label(2, 2, "C# on the desktop");
        int grid = w.Grid(2, 12, 30, 3);
        int field = w.Field(2, 36, 24, "");
        int list = w.List(2, 52, 20, 2);
        int count = w.Button(2, 76, 10, "Count");
        int star = w.IconAt(14, 78, Icon.Hello);
        int bar = w.ScrollBar(34, 12, 24);
        int lines = 3, top = 0;
        w.SetScroll(bar, top, lines, 3);
        int ok = w.Button(26, 76, 10, "OK");
        w.Show();
        w.GridPut(grid, 0, 0, "Hello from C#");
        w.GridCursor(grid, -1, 0);
        int clicks = 0;
        bool done = false;
        while (!done)
        {
            Event e = two ? Desk.Wait() : Desk.Wait(50);
            switch (e.Kind)
            {
                case EventKind.None:
                    break;
                case EventKind.Quit:
                case EventKind.Close:
                    done = true;
                    break;
                case EventKind.Click:
                    if (e.Control == ok)
                        done = true;
                    else if (e.Control == star)
                        w.GridPut(grid, 2, 0, Desk.IconChar(Icon.Hello) + " the icon      ");
                    else if (e.Control == count)
                    {
                        clicks++;
                        w.GridPut(grid, 1, 0, "Clicks: " + clicks);
                    }
                    break;
                case EventKind.Key:
                    w.GridPut(grid, 2, 0, "Keys: " + e.Text + "     ");
                    break;
                case EventKind.Enter:
                    w.GridPut(grid, 2, 0, "Hello, " + e.Text + "     ");
                    w.KeysTo(0);
                    break;
                case EventKind.Select:
                    w.GridPut(grid, 2, 0, "Line " + e.Key + " of the list");
                    break;
                case EventKind.Scroll:
                    if (e.Key == Scrolling.Down || e.Key == Scrolling.PageDown)
                    {
                        w.GridScroll(grid, 1);
                        lines++;
                        top++;
                    }
                    else if (e.Key == Scrolling.Up || e.Key == Scrolling.PageUp)
                        top = top > 0 ? top - 1 : 0;
                    w.SetScroll(bar, top, lines, 3);
                    break;
                case EventKind.Grid:
                    w.GridMark(grid, e.Key);
                    w.GridCursor(grid, e.Key, e.Column);
                    break;
                case EventKind.Size:        // the user gave the window another size: the grid as
                    {                       // wide as the window, the scroll bar after it
                        int cols = e.Control - 10 > 60 ? 60 : e.Control - 10 < 10 ? 10 : e.Control - 10;
                        w.Place(grid, 2, 12, cols, 3);
                        w.Place(bar, cols + 4, 12, 2, 24);
                        w.GridPut(grid, 0, 0, "Hello from C#");
                        w.GridPut(grid, 1, 0, "Size " + e.Control + " x " + e.Key);
                        w.GridCursor(grid, -1, 0);
                    }
                    break;
                case EventKind.Menu:
                    if (e.Key == 0)
                    {
                        w.ListAdd(list, Desk.IconChar(Icon.Ok) + "One");
                        w.ListAdd(list, "Two");
                        w.ListAdd(list, "Three");
                    }
                    else if (e.Key == 1)
                        w.ListClear(list);
                    else if (e.Key == 2)
                        w.GridScroll(grid, 1);
                    else if (e.Key == 3)
                        w.GridClear(grid);
                    else if (e.Key == 4)
                        Desk.Reload();
                    else
                        done = true;
                    break;
            }
            if (e.Kind == EventKind.Click && e.Control == count && clicks == 3)
                w.SetText(count, "More");
            if (e.Kind == EventKind.Click && e.Control == count)
                w.KeysTo(field);
        }
        w.Close();
        Desk.Close();
        Console.WriteLine("deskhellocs: window " + w.Id + " closed");
    }
}
