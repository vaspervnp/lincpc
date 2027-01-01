using System.Collections.Concurrent;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace LinCPC.Bridge.Reader;

/// <summary>What an Amstrad asks for: an address, whole or only its text, which part of it, a page or a picture, or with its programs.</summary>
public sealed record Wanted(Uri At, bool Whole, int Part, bool Picture, bool Live = false);

/// <summary>
/// The addresses under /api/web/ (docs/DESKTOP.md, "The web through a PC"): s/HOST/PATH?QUERY stands for
/// https://HOST/PATH?QUERY and h/... for http. S and H: the whole page, not only its text; a number behind the letter:
/// that part of it; i in front: a picture. j is https as s is, and k http, opened in the PC's browser (LiveAddress has
/// what comes then). Web keeps 200 letters of an address, and each takes it time, so a long one is s-ID/HOST/..., the ID
/// known here for a day (in memory: nothing is written down about who reads what), the rest of it only to be seen.
/// </summary>
public sealed partial class PageAddress
{
    public const string Root = "/api/web/";
    const int Longest = 90, Most = 200_000;

    readonly ConcurrentDictionary<string, (string Tail, DateTime Until)> _long = new();

    [GeneratedRegex(@"^(i?)([shSHjk])(\d{0,3})(?:-([a-z0-9]{12}))?/(.+)$", RegexOptions.Singleline)]
    private static partial Regex Form();

    /// <summary>raw: the request's target as it came. null: that is no address, or one that is not known any more.</summary>
    public Wanted? Read(string raw, out string why)
    {
        why = "That is no address.";
        int at = raw.IndexOf(Root, StringComparison.Ordinal);
        if (at < 0 || Form().Match(raw[(at + Root.Length)..]) is not { Success: true } m)
            return null;
        string rest = m.Groups[5].Value;
        if (m.Groups[4].Success)
        {
            if (!_long.TryGetValue(m.Groups[4].Value, out var o) || o.Until < DateTime.UtcNow)
            {
                why = "This link is too old. Go back, load the page again (r), and follow it from there.";
                return null;
            }
            int q = rest.IndexOf('?');          // a form that was sent: its fields instead of the address's own
            rest = q < 0 ? o.Tail : o.Tail.Split('?')[0] + rest[q..];
        }
        string kind = m.Groups[2].Value;
        if (!Uri.TryCreate((kind is "s" or "S" or "j" ? "https://" : "http://") + rest, UriKind.Absolute, out var u) || u.Host.Length == 0 || u.UserInfo.Length > 0)
            return null;
        return new Wanted(u, kind is "S" or "H", m.Groups[3].Length > 0 ? Math.Max(1, int.Parse(m.Groups[3].ValueSpan)) : 1, m.Groups[1].Length > 0, kind is "j" or "k");
    }

    /// <summary>The address here for that one: a path, of at most some 110 letters.</summary>
    public string Make(Uri to, bool whole = false, int part = 1, bool picture = false, bool live = false)
    {
        string kind = (picture ? "i" : "") + (to.Scheme == Uri.UriSchemeHttps ? live ? "j" : whole ? "S" : "s" : live ? "k" : whole ? "H" : "h") + (part > 1 ? part.ToString() : "");
        string rest = to.Authority + to.PathAndQuery;
        if (rest.Length <= Longest)
            return Root + kind + "/" + rest;
        string id = Id(rest);
        if (_long.Count > Most)
            foreach (var (k, o) in _long)
                if (o.Until < DateTime.UtcNow.AddHours(12))
                    _long.TryRemove(k, out _);
        _long[id] = (rest, DateTime.UtcNow.AddHours(24));
        string seen = to.Authority + to.AbsolutePath;
        if (seen.Length > 48)
            seen = seen[..48];
        for (int i = 1; i <= 2 && i < seen.Length; i++)     // (not half of a %CE)
            if (seen[^i] == '%')
                seen = seen[..^i];
        return Root + kind + "-" + id + "/" + seen;
    }

    static string Id(string rest)
    {
        const string letters = "abcdefghijklmnopqrstuvwxyz234567";
        byte[] h = SHA256.HashData(Encoding.UTF8.GetBytes(rest));
        return string.Create(12, h, (to, b) =>
        {
            for (int i = 0; i < to.Length; i++)
                to[i] = letters[b[i] & 31];
        });
    }
}
