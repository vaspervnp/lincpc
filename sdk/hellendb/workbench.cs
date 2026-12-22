// workbench.cs - HellenDB Workbench: HellenDB on the desktop, in C# (plan item 90)
//
//      workbench [-d directory]        (the start menu runs it; -d: hellendb's data directory)
//
//      on the PC:   tools/lcs.py sdk/hellendb/workbench.cs -o WORKBNCH --pages 32
//
// It runs hellendb beside it, its input and output through two pipes: hellendb reads statements
// from a pipe and answers as `mysql -B` does (the names of the columns, then the rows, tabs
// between them; an error as a line ERROR ...), and after each statement this sends
// SELECT '~wb~', whose answer marks where the answer before it ends. One hellendb for all the
// statements, so its 67K are loaded once.
//
// On the left the databases and the tables of the one chosen; a click on a database uses it,
// on a table shows its rows. On the right the statement, typed into its line (RETURN runs it,
// DEL rubs out, the cursor keys move; Query, Run too), and the answer below: the names of the
// columns in inverse, the rows, a scroll bar, and the arrows under it move it across.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using LinCPC.Desktop;

static class Hdb
{
    [DllImport("libc")] static extern short pipe(short[] fds);
    [DllImport("libc")] static extern short spawnfd(string path, string args, byte[] fds);
    [DllImport("libc")] static extern short write(short fd, string text, short count);
    [DllImport("libc")] static extern short read(short fd, byte[] buffer, short count);
    [DllImport("libc")] static extern short close(short fd);

    const string Mark = "~wb~";
    static short toDb, fromDb;
    static byte[] buf = new byte[128];
    static int got, at;

    // hellendb started, its pipes ours: false if it is not there
    public static bool Start(string dir)
    {
        var a = new short[2];
        var b = new short[2];
        if (pipe(a) < 0 || pipe(b) < 0)
            return false;
        var fds = new byte[] { (byte)a[0], (byte)b[1], (byte)b[1], 1 };
        short pid = spawnfd("/usr/bin/hellendb", dir == null ? "" : "-d " + dir, fds);
        close(a[0]);
        close(b[1]);
        toDb = a[1];
        fromDb = b[0];
        return pid >= 0;
    }

    public static void Stop()
    {
        close(toDb);                    // (at the end of its input hellendb ends)
        close(fromDb);
    }

    static void Send(string s)
    {
        write(toDb, s, (short)s.Length);
    }

    // a line of what hellendb says, null at its end
    static string Line()
    {
        var sb = new System.Text.StringBuilder();
        for (;;)
        {
            if (at == got)
            {
                got = read(fromDb, buf, (short)buf.Length);
                at = 0;
                if (got <= 0)
                {
                    got = 0;
                    return sb.Length > 0 ? sb.ToString() : null;
                }
            }
            byte c = buf[at++];
            if (c == 10)
                return sb.ToString();
            if (c != 13)
                sb.Append((char)c);
        }
    }

    // A statement and its answer: the lines before the mark (the names of the columns first);
    // an error in `error`.
    public static List<string> Ask(string statement, out string error)
    {
        error = null;
        string s = statement.Trim();
        if (!s.EndsWith(";"))
            s += ";";
        Send(s + "\nselect '" + Mark + "';\n");
        var lines = new List<string>();
        for (;;)
        {
            string l = Line();
            if (l == null)
            {
                error = "hellendb has ended";
                break;
            }
            if (l == Mark)
            {
                Line();                 // (the mark's value, after its name)
                break;
            }
            if (l.StartsWith("ERROR"))
                error = l;
            else
                lines.Add(l);
        }
        return lines;
    }
}

class Workbench
{
    const int SqlCols = 58, ResCols = 58, Max = 200;
    static int resRows = 16;            // the answer's rows shown: as many as the window holds (EventKind.Size)
    static Window w;
    static int dbList, tableList, sqlGrid, resGrid, bar, statusLine, left, right;
    static string sql = "";
    static int cursor, sqlFrom;
    static List<string> dbs = new List<string>(), tables = new List<string>();
    static List<string> answer = new List<string>();    // the lines, laid out: the names first
    static int top, across, width;
    static int esc;

    static void Status(string s)
    {
        w.SetText(statusLine, s.Length > 56 ? s.Substring(0, 56) : s);
    }

    static string Cut(string s, int from, int n)        // n characters of s from `from`, padded
    {
        if (from >= s.Length)
            return new string(' ', n);
        s = s.Substring(from);
        return s.Length >= n ? s.Substring(0, n) : s.PadRight(n);
    }

    static void ShowSql()
    {
        int seen = SqlCols * 2 - 1;
        if (cursor < sqlFrom)
            sqlFrom = cursor;
        if (cursor > sqlFrom + seen)
            sqlFrom = cursor - seen;
        w.GridPut(sqlGrid, 0, 0, Cut(sql, sqlFrom, SqlCols));
        w.GridPut(sqlGrid, 1, 0, Cut(sql, sqlFrom + SqlCols, SqlCols));
        int c = cursor - sqlFrom;
        w.GridCursor(sqlGrid, c / SqlCols, c % SqlCols);
    }

    // the answer laid out in columns: each as wide as what it holds (20 at most), | between them
    static void Layout(List<string> lines)
    {
        answer.Clear();
        width = 0;
        if (lines.Count == 0)
            return;
        var rows = new List<string[]>();
        int n = 0;
        foreach (var l in lines)
        {
            if (rows.Count > Max)
                break;
            var f = l.Split('\t');
            rows.Add(f);
            if (f.Length > n)
                n = f.Length;
        }
        var wide = new int[n];
        foreach (var f in rows)
            for (int i = 0; i < f.Length; i++)
                if (f[i].Length > wide[i])
                    wide[i] = Math.Min(f[i].Length, 20);
        for (int k = 0; k < rows.Count; k++)
        {
            var sb = new System.Text.StringBuilder();
            var f = rows[k];
            for (int i = 0; i < n; i++)
            {
                string v = i < f.Length ? f[i] : "";
                if (v.Length > wide[i])
                    v = v.Substring(0, wide[i]);
                sb.Append(v.PadRight(wide[i]));
                sb.Append(i < n - 1 ? "|" : "");
            }
            string line = sb.ToString();
            if (k == 0)                 // the names of the columns: inverse
            {
                var h = new System.Text.StringBuilder();
                foreach (char c in line)
                    h.Append((char)(c | 0x80));
                line = h.ToString();
            }
            answer.Add(line);
            if (line.Length > width)
                width = line.Length;
        }
    }

    static void ShowAnswer()
    {
        for (int r = 0; r < resRows; r++)
        {
            int k = r == 0 ? 0 : top + r;
            string line = k < answer.Count && (r == 0 || k > 0) ? answer[k] : "";
            string part = Cut(line, across, ResCols);
            w.GridPut(resGrid, r, 0, part.Substring(0, 56));
            w.GridPut(resGrid, r, 56, part.Substring(56));
        }
        w.SetScroll(bar, top, Math.Max(answer.Count - 1, 0), resRows - 1);
    }

    static void Run(string statement)
    {
        if (statement.Trim().Length == 0)
            return;
        Status("Running ...");
        string error;
        var lines = Hdb.Ask(statement, out error);
        Layout(lines);
        if (error != null)              // the whole of it in the grid (the status line holds 32)
        {
            answer.Clear();
            answer.Add(error.Length > 56 ? error.Substring(0, 56) : error);
            answer.Add(error.Length > 56 ? error.Substring(56) : "");
            width = 0;
        }
        top = 0;
        across = 0;
        ShowAnswer();
        if (error != null)
            Status(error);
        else if (lines.Count == 0)
            Status("Done");
        else
            Status((lines.Count - 1) + (lines.Count == 2 ? " row" : " rows")
                   + (lines.Count - 1 > Max ? " (the first " + Max + " shown)" : ""));
        string low = statement.Trim().ToLower();
        if (low.StartsWith("create") || low.StartsWith("drop") || low.StartsWith("use"))
            Refresh(false);
    }

    static void Fill(int list, List<string> into, string statement)
    {
        string error;
        var lines = Hdb.Ask(statement, out error);
        into.Clear();
        w.ListClear(list);
        for (int i = 1; i < lines.Count && into.Count < 24; i++)
        {
            into.Add(lines[i]);
            w.ListAdd(list, Desk.IconChar(list == dbList ? Icon.Disk : Icon.File) + lines[i]);
        }
    }

    static void Refresh(bool databases)
    {
        if (databases)
            Fill(dbList, dbs, "SHOW DATABASES");
        Fill(tableList, tables, "SHOW TABLES");
    }

    static void Key(int c)
    {
        if (esc == 1)
        {
            esc = c == '[' ? 2 : 0;
            return;
        }
        if (esc == 2)
        {
            esc = 0;
            if (c == 'D' && cursor > 0)
                cursor--;
            else if (c == 'C' && cursor < sql.Length)
                cursor++;
            else if (c == 'A' && top > 0)
            {
                top--;
                ShowAnswer();
            }
            else if (c == 'B' && top + resRows - 1 < answer.Count - 1)
            {
                top++;
                ShowAnswer();
            }
            else if (c == '3' && cursor < sql.Length)       // CLR
                sql = sql.Substring(0, cursor) + sql.Substring(cursor + 1);
            ShowSql();
            return;
        }
        if (c == 27)
            esc = 1;
        else if (c == 13 || c == 10)
            Run(sql);
        else if ((c == 127 || c == 8) && cursor > 0)
        {
            sql = sql.Substring(0, cursor - 1) + sql.Substring(cursor);
            cursor--;
        }
        else if (c >= 32 && c < 127 && sql.Length < 600)
        {
            sql = sql.Substring(0, cursor) + (char)c + sql.Substring(cursor);
            cursor++;
        }
        ShowSql();
    }

    static void SetSql(string s)
    {
        sql = s;
        cursor = s.Length;
        sqlFrom = 0;
        ShowSql();
    }

    static void Main(string[] args)
    {
        string dir = args.Length > 1 && args[0] == "-d" ? args[1] : null;
        if (!Desk.Open(2))
        {
            Console.WriteLine("workbench: no desktop runs (startx)");
            return;
        }
        w = new Window("HellenDB Workbench", 0, 0, 80, 142);
        w.Menu("Database|Refresh|Quit");
        w.Menu("Query|Run|Clear|Tables|Databases");
        w.Label(1, 1, "Databases");
        dbList = w.List(1, 10, 18, 5);
        w.Label(1, 60, "Tables");
        tableList = w.List(1, 69, 18, 7);
        sqlGrid = w.Grid(20, 1, SqlCols, 2);
        resGrid = w.Grid(20, 18, ResCols, resRows);
        bar = w.ScrollBar(78, 18, resRows * 7);
        statusLine = w.Label(20, 132, "");
        left = w.IconAt(72, 132, Icon.Left);
        right = w.IconAt(75, 132, Icon.Right);
        w.Show();
        if (!Hdb.Start(dir))
        {
            Status("hellendb does not start: cpk install hellendb");
            for (;;)
            {
                Event q = Desk.Wait();
                if (q.Kind == EventKind.Quit || q.Kind == EventKind.Close || q.Kind == EventKind.Menu)
                    break;
            }
            w.Close();
            Desk.Close();
            return;
        }
        Status("Starting hellendb ...");
        Refresh(true);
        SetSql("SHOW DATABASES");
        Run(sql);
        bool done = false;
        while (!done)
        {
            Event e = Desk.Wait();
            switch (e.Kind)
            {
                case EventKind.Quit:
                case EventKind.Close:
                    done = true;
                    break;
                case EventKind.Size:        // the user gave the window another size: the answer's
                    {                       // rows that fit, and what is under them where it belongs
                        resRows = Math.Max(2, Math.Min(20, (e.Key - 30) / 7));
                        int under = 20 + resRows * 7;
                        w.Place(resGrid, 20, 18, ResCols, resRows);
                        w.Place(bar, 78, 18, 2, resRows * 7);
                        w.Place(statusLine, 20, under, 0, 0);
                        w.Place(left, 72, under, 0, 0);
                        w.Place(right, 75, under, 0, 0);
                        top = Math.Max(0, Math.Min(top, answer.Count - resRows));
                        ShowAnswer();
                    }
                    break;
                case EventKind.Key:
                    foreach (char c in e.Text)
                        Key(c);
                    break;
                case EventKind.Select:
                    if (e.Control == dbList && e.Key < dbs.Count)
                    {
                        Run("USE " + dbs[e.Key]);
                        Status("Database " + dbs[e.Key]);
                    }
                    else if (e.Control == tableList && e.Key < tables.Count)
                    {
                        SetSql("SELECT * FROM " + tables[e.Key] + " LIMIT 100");
                        Run(sql);
                    }
                    break;
                case EventKind.Grid:
                    if (e.Control == sqlGrid)
                    {
                        cursor = Math.Min(sqlFrom + e.Key * SqlCols + e.Column, sql.Length);
                        ShowSql();
                    }
                    break;
                case EventKind.Scroll:
                    int page = resRows - 2;
                    top += e.Key == Scrolling.Up ? -1 : e.Key == Scrolling.Down ? 1
                           : e.Key == Scrolling.PageUp ? -page : page;
                    top = Math.Max(0, Math.Min(top, answer.Count - resRows));
                    ShowAnswer();
                    break;
                case EventKind.Click:
                    if (e.Control == left || e.Control == right)
                    {
                        across += e.Control == left ? -20 : 20;
                        across = Math.Max(0, Math.Min(across, Math.Max(width - ResCols, 0)));
                        ShowAnswer();
                    }
                    break;
                case EventKind.Menu:
                    if (e.Control == 0)
                    {
                        if (e.Key == 0)
                            Refresh(true);
                        else
                            done = true;
                    }
                    else if (e.Key == 0)
                        Run(sql);
                    else if (e.Key == 1)
                        SetSql("");
                    else if (e.Key == 2)
                    {
                        SetSql("SHOW TABLES");
                        Run(sql);
                    }
                    else
                    {
                        SetSql("SHOW DATABASES");
                        Run(sql);
                    }
                    break;
            }
        }
        Hdb.Stop();
        w.Close();
        Desk.Close();
    }
}
