// plotcs.cs - a drawing in a window from C# (LinCPC.Desktop, docs/DESKTOP.md): Picture, StyledGrid,
// Dialog, EventKind.Drag and EventKind.Right. hellocs.cs shows the rest of the library.
//
//      deskplotcs                  (from Terminal)
//
//      on the PC:   tools/lcs.py sdk/desk/plotcs.cs -o DESKPLCS --pages 40
using System;
using LinCPC.Desktop;

class PlotCs
{
    const int Cols = 40, Lines = 60;
    static readonly string[] Names = { "Parabola", "Waves", "Boxes" };

    static void Draw(Picture p, int which)
    {
        p.Clear(0);
        p.Frame(0, 0, p.Width, p.Height, 3);
        if (which == 2)
        {
            for (int i = 0; i < 5; i++)
                p.Box(8 + i * 30, 50 - i * 9, 22, 6 + i * 9, 1 + i % 3);
            return;
        }
        p.Line(4, 30, p.Width - 5, 30, 1);
        p.Line(80, 3, 80, p.Height - 4, 1);
        int was = 0;
        for (int x = 4; x < p.Width - 4; x += 4)
        {
            int y;
            if (which == 0)
                y = (x - 80) * (x - 80) / 120 + 5;
            else
            {
                int t = x % 40;                 // a wave of straight pieces
                y = 10 + (t < 20 ? t : 40 - t) * 2;
            }
            if (x > 4)
                p.Line(x - 4, was, x, y, 2);
            was = y;
        }
    }

    static void Main()
    {
        if (!Desk.Open())
        {
            Console.WriteLine("deskplotcs: no desktop runs (startx)");
            return;
        }
        var w = new Window(Names[0], 16, 30, Cols + 4, 108);
        var p = new Picture(w, 2, 4, Cols, Lines);
        int grid = w.StyledGrid(2, 68, Cols, 3);
        int next = w.Button(2, 93, 10, "Next"), name = w.Button(14, 93, 10, "Name"), clear = w.Button(26, 93, 10, "Clear");
        w.Drags();
        w.Show();
        w.GridPut(grid, 0, 0, "A picture drawn by a C# program");
        w.GridStyle(grid, 0, 2, 7, Style.Strong | Style.Line);
        w.GridStyle(grid, 0, 21, 2, Style.Head);
        w.GridPut(grid, 1, 0, "drag here: the cells change");
        int which = 0, fromRow = 0, fromCol = 0;
        Draw(p, which);
        p.Update();
        while (true)
        {
            Event e = Desk.Wait();
            if (e.Kind == EventKind.Quit || e.Kind == EventKind.Close)
                break;
            if (e.Kind == EventKind.Click && e.Control == next)
            {
                Desk.Busy(true);
                which = (which + 1) % Names.Length;
                w.Title = Names[which];
                Draw(p, which);
                p.Update();
                Desk.Busy(false);
            }
            else if (e.Kind == EventKind.Click && e.Control == name)
            {
                string s = Dialog.Input("Name", "A name for the drawing:", w.Title);
                if (s != null)
                    w.Title = s;
            }
            else if (e.Kind == EventKind.Click && e.Control == clear)
            {
                int answer = Dialog.Show("Clear", "The drawing goes away.\nClear it?", "Yes", "No");
                w.GridPut(grid, 2, 0, "answer " + answer + "  ");
                if (answer == 0)
                {
                    p.Clear(0);
                    p.Dot(80, 30, 3);
                    p.Update();
                }
            }
            else if (e.Kind == EventKind.Grid)
            {
                fromRow = e.Key;
                fromCol = e.Column;
            }
            else if (e.Kind == EventKind.Drag && e.Key == fromRow && e.Column >= fromCol && e.Column < Cols)
                w.GridStyle(grid, fromRow, fromCol, e.Column - fromCol + 1, Style.Code);
            else if (e.Kind == EventKind.Right)
                w.GridPut(grid, 2, 0, "right at " + e.Key + "," + e.Column + "  ");
            else if (e.Kind == EventKind.Key)
                w.GridPut(grid, 2, 0, "key " + e.Key + (e.Shift ? " with SHIFT " : "            "));
        }
        w.Close();
        Desk.Close();
        Console.WriteLine($"deskplotcs: {p.Pen(80, 30)} {p.Pen(0, 0)} {p.Control}");
    }
}
