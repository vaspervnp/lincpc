using System.Text.RegularExpressions;

namespace LinCPC.Bridge.Live;

/// <summary>
/// The addresses of a page that is open in the PC's browser (docs/DESKTOP.md): l-TAB/HOST, l2-TAB/HOST its second
/// part, l-TAB.WHAT/HOST something done in it. The host is only to be seen.
/// What: N something pressed; oN a list to choose from, oN-I the choice; fS?N=VALUE a field; dS further down; aS all of
/// the page some moments later, wS with its menus, tS without; vS as it stands; pS as a picture, cN a drawing in it (an i in front, as for
/// all pictures). S counts what was done in it: Web keeps pages by their addresses, so each state has its own.
/// </summary>
public sealed record LiveWish(bool Picture, int Part, string Tab, string What, int N, int Option, string Query);

public static partial class LiveAddress
{
    [GeneratedRegex(@"^(i?)l(\d{0,3})-([a-z2-9]{8})(?:\.([a-z]?)(\d{0,7})(?:-(\d{1,5}))?)?(?:/[^?]*)?(?:\?(.*))?$", RegexOptions.Singleline)]
    private static partial Regex Form();

    public static LiveWish? Read(string raw)
    {
        int at = raw.IndexOf(Reader.PageAddress.Root, StringComparison.Ordinal);
        if (at < 0 || Form().Match(raw[(at + Reader.PageAddress.Root.Length)..]) is not { Success: true } m)
            return null;
        int I(int g) => m.Groups[g].Length > 0 ? int.Parse(m.Groups[g].ValueSpan) : g == 6 ? -1 : 0;
        return new LiveWish(m.Groups[1].Length > 0, Math.Max(1, I(2)), m.Groups[3].Value, m.Groups[4].Value, I(5), I(6), m.Groups[7].Value);
    }

    public static string Make(LiveTab t, string what = "", int part = 1, bool picture = false)
    {
        string host = t.At.Host.Length > 30 ? t.At.Host[^30..] : t.At.Host;
        return $"{Reader.PageAddress.Root}{(picture ? "i" : "")}l{(part > 1 ? part.ToString() : "")}-{t.Id}{(what.Length > 0 ? "." + what : "")}/{host}";
    }

    /// <summary>The fields of a form as they came: a number and a value each.</summary>
    public static List<(int N, string Value)> Fields(string query)
    {
        var all = new List<(int, string)>();
        foreach (string one in query.Split('&'))
        {
            int e = one.IndexOf('=');
            if (e > 0 && int.TryParse(one[..e], out int n))
                all.Add((n, Uri.UnescapeDataString(one[(e + 1)..].Replace('+', ' '))));
        }
        return all;
    }
}
