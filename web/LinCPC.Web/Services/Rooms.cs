using System.Net;
using System.Text;

namespace LinCPC.Web.Services;

/// <summary>Rooms for the game Boxes (.box): text, as sdk/games/boxes/board.h reads it on the Amstrad.</summary>
public static class Rooms
{
    public const int Across = 20, Down = 11, Most = 99;

    /// <param name="Rows">the squares, all rows of one length; a space inside the walls is floor, '_' is outside</param>
    public record Room(string? Name, int Pushes, string[] Rows)
    {
        public int Boxes => Rows.Sum(r => r.Count(c => c is '$' or '*'));
    }

    /// <summary>The rooms of a file, or null: it is no such text. Those that are too large for the Amstrad are left out, as it does.</summary>
    public static List<Room>? Read(ReadOnlySpan<byte> file)
    {
        if (file.Length > 64 * 1024 || file.Contains((byte)0))
            return null;
        var rooms = new List<Room>();
        var rows = new List<string>();
        string? name = null;
        int pushes = 0;
        foreach (string l in (WorkRules.Source(file.ToArray()) + "\n\n").Split('\n'))
        {
            string line = l.TrimEnd('\r', ' ');
            if (line.Contains('#') && line.All(c => "#@$.*+ _-".Contains(c)))
            {
                rows.Add(line.Replace('_', ' ').Replace('-', ' ').TrimEnd());
                continue;
            }
            if (rows.Count > 0)
            {
                int w = rows.Max(r => r.Length);
                if (w <= Across && rows.Count <= Down && rooms.Count < Most)
                    rooms.Add(new Room(name, pushes, Outside(rows, w)));
                rows.Clear();
                name = null;
                pushes = 0;
            }
            if (!line.StartsWith(';'))
                continue;
            string t = line[1..].Trim();
            if (t.StartsWith("pushes "))
                _ = int.TryParse(t[7..].Trim(), out pushes);
            else if (t.Length > 0)
                name ??= t.Length > 20 ? t[..20].TrimEnd() : t;
        }
        return rooms;
    }

    /// <summary>What the player cannot come to is outside. A room that has an opening has no outside: it is as it was.</summary>
    static string[] Outside(List<string> rows, int w)
    {
        var at = rows.Select(r => r.PadRight(w).ToCharArray()).ToArray();
        var seen = new bool[at.Length, w];
        var todo = new Stack<(int Y, int X)>();
        for (int y = 0; y < at.Length; y++)
            for (int x = 0; x < w; x++)
                if (at[y][x] is '@' or '+')
                    todo.Push((y, x));
        while (todo.TryPop(out var p))
        {
            if (p.Y < 0 || p.X < 0 || p.Y >= at.Length || p.X >= w || seen[p.Y, p.X] || at[p.Y][p.X] == '#')
                continue;
            seen[p.Y, p.X] = true;
            foreach (var (dy, dx) in new[] { (0, 1), (0, -1), (1, 0), (-1, 0) })
                todo.Push((p.Y + dy, p.X + dx));
        }
        for (int y = 0; y < at.Length; y++)
            for (int x = 0; x < w; x++)
                if (at[y][x] == ' ' && !seen[y, x])
                    at[y][x] = '_';
        return at.Select(r => new string(r)).ToArray();
    }

    /// <summary>Why a file is not to be had here (an Amstrad is told), or null: every room can be played.</summary>
    public static string? Wrong(ReadOnlySpan<byte> file)
    {
        var rooms = Read(file);
        if (rooms == null || rooms.Count == 0)
            return "there is no room for boxes in it (boxedit makes them)";
        for (int k = 0; k < rooms.Count; k++)
            if (Wrong(rooms[k]) is { } why)
                return $"room {k + 1}: {why}";
        return null;
    }

    static string? Wrong(Room r)
    {
        int men = r.Rows.Sum(l => l.Count(c => c is '@' or '+')), goals = r.Rows.Sum(l => l.Count(c => c is '.' or '*' or '+'));
        if (men != 1)
            return men == 0 ? "no player" : "more than one player";
        if (r.Boxes == 0 || r.Boxes != goals)
            return $"{r.Boxes} boxes, {goals} goals";
        int h = r.Rows.Length, w = r.Rows[0].Length;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (r.Rows[y][x] is not ('#' or '_') && (y == 0 || x == 0 || y == h - 1 || x == w - 1))
                    return "a wall is open";
        return r.Rows.Any(l => l.Contains('$')) ? null : "it is done already";
    }

    /// <summary>A room as a picture, in the colours that it has on the Amstrad.</summary>
    public static string Svg(Room r)
    {
        const int s = 16;
        int w = r.Rows[0].Length, h = r.Rows.Length, x0 = (Across - w) / 2, y0 = (Down + 1 - h) / 2;
        var o = new StringBuilder($"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 {Across * s} {(Down + 1) * s}\" shape-rendering=\"crispEdges\">");
        if (r.Name != null)
            o.Append($"<title>{WebUtility.HtmlEncode(r.Name)}</title>");
        o.Append($"<rect width=\"{Across * s}\" height=\"{(Down + 1) * s}\" fill=\"#000\"/>");
        void Box(int x, int y, int a, int b, int c, int d, string fill) => o.Append($"<rect x=\"{x + a}\" y=\"{y + b}\" width=\"{c}\" height=\"{d}\" fill=\"{fill}\"/>");
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++)
            {
                int x = (x0 + i) * s, y = (y0 + j) * s;
                char c = r.Rows[j][i];
                if (c == '#')
                {
                    Box(x, y, 0, 0, 15, 7, "#00f");
                    Box(x, y, 0, 8, 7, 7, "#00f");
                    Box(x, y, 8, 8, 8, 7, "#00f");
                }
                if (c is '.' or '+')
                    o.Append($"<circle cx=\"{x + 8}\" cy=\"{y + 8}\" r=\"4\" fill=\"none\" stroke=\"#f00\" stroke-width=\"2\"/>");
                if (c is '$' or '*')
                {
                    Box(x, y, 1, 1, 14, 14, c == '*' ? "#0f0" : "#ff0");
                    Box(x, y, 3, 3, 10, 10, c == '*' ? "#080" : "#f80");
                }
                if (c is '@' or '+')
                {
                    Box(x, y, 5, 1, 6, 5, "#f88");
                    Box(x, y, 3, 6, 10, 5, "#f00");
                    Box(x, y, 4, 11, 3, 4, "#00f");
                    Box(x, y, 9, 11, 3, 4, "#00f");
                }
            }
        return o.Append("</svg>").ToString();
    }
}
