using System.Text;

namespace LinCPC.Bridge.Dav;

/// <summary>The lines of an iCalendar or a vCard: "NAME;PARAM=V:VALUE", long ones folded (RFC 5545, 6350). What is not touched goes back as
/// it came.</summary>
public sealed class Lines
{
    public readonly List<string> All;

    public Lines(string text)
    {
        All = [];
        foreach (string l in text.Split('\n'))
        {
            string s = l.TrimEnd('\r');
            if (s.Length > 0 && s[0] is ' ' or '\t' && All.Count > 0)
                All[^1] += s[1..];
            else if (s.Length > 0)
                All.Add(s);
        }
    }

    /// <summary>A line in its parts: its name in capitals without a group's ("item1.EMAIL"), its parameters with the first ;, its value.</summary>
    public static (string Name, string Params, string Value) Part(string l)
    {
        bool quoted = false;
        int at = -1;
        for (int i = 0; i < l.Length && at < 0; i++)
            if (l[i] == '"')
                quoted = !quoted;
            else if (l[i] == ':' && !quoted)
                at = i;
        if (at < 0)
            return (l.ToUpperInvariant(), "", "");
        string head = l[..at];
        int p = head.IndexOf(';');
        string name = p < 0 ? head : head[..p];
        return (name[(name.LastIndexOf('.') + 1)..].ToUpperInvariant(), p < 0 ? "" : head[p..], l[(at + 1)..]);
    }

    public static string? Param(string ps, string name)
    {
        foreach (string p in ps.Split(';'))
            if (p.StartsWith(name + "=", StringComparison.OrdinalIgnoreCase))
                return p[(name.Length + 1)..].Trim('"');
        return null;
    }

    public static string Plain(string v)                    // \n \, \; \\ as what they stand for
    {
        var o = new StringBuilder();
        for (int i = 0; i < v.Length; i++)
            o.Append(v[i] != '\\' || i + 1 == v.Length ? v[i] : v[++i] is 'n' or 'N' ? ' ' : v[i]);
        return o.ToString();
    }

    public static string Quoted(string v) => v.Replace("\\", "\\\\").Replace(",", "\\,").Replace(";", "\\;").Replace("\n", "\\n");

    public override string ToString()
    {
        var o = new StringBuilder();
        foreach (string l in All)
        {
            var b = new StringBuilder();
            int n = 0;
            foreach (var r in l.EnumerateRunes())           // (75 bytes at most, no letter cut in two)
            {
                if (n + r.Utf8SequenceLength > 74)
                {
                    b.Append("\r\n ");
                    n = 1;
                }
                b.Append(r.ToString());
                n += r.Utf8SequenceLength;
            }
            o.Append(b).Append("\r\n");
        }
        return o.ToString();
    }

    /// <summary>Property name between the lines from and to: in the place of the first there is, or before `to`. null: away with it.</summary>
    public void Set(int from, ref int to, string name, string? line)
    {
        int at = Find(from, to, name);
        if (at >= 0 && line != null)
            All[at] = line;
        else if (at >= 0)
        {
            All.RemoveAt(at);
            to--;
        }
        else if (line != null)
        {
            All.Insert(to, line);
            to++;
        }
    }

    public int Find(int from, int to, string name)          // (not what is inside of another BEGIN)
    {
        int deep = 0;
        for (int i = from; i < to; i++)
        {
            var (n, _, _) = Part(All[i]);
            if (n == "BEGIN")
                deep++;
            else if (n == "END")
                deep--;
            else if (deep == 0 && n == name)
                return i;
        }
        return -1;
    }
}
