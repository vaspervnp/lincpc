using System.Globalization;
using System.Text;

namespace LinCPC.Bridge.Map;

/// <summary>Names in the letters that LinCPC has: ASCII and Greek. Accents that it lacks are left out.</summary>
public static class MapText
{
    static readonly Dictionary<char, string> Others = new()
    {
        ['ß'] = "ss", ['æ'] = "ae", ['Æ'] = "Ae", ['œ'] = "oe", ['Œ'] = "Oe", ['ø'] = "o", ['Ø'] = "O", ['ł'] = "l", ['Ł'] = "L",
        ['đ'] = "d", ['Đ'] = "D", ['ð'] = "d", ['Ð'] = "D", ['þ'] = "th", ['Þ'] = "Th", ['ı'] = "i", ['ə'] = "e", ['Ə'] = "E",
        ['–'] = "-", ['—'] = "-", ['‐'] = "-", ['‑'] = "-", ['’'] = "'", ['‘'] = "'", ['ʼ'] = "'", ['ʻ'] = "'", ['`'] = "'", ['´'] = "'",
        ['“'] = "\"", ['”'] = "\"", ['„'] = "\"", ['«'] = "\"", ['»'] = "\"", ['\u00a0'] = " ", ['·'] = ".", ['…'] = "...", ['µ'] = "μ",
    };

    /// <summary>Which letter of the fonts it is, or -1.</summary>
    public static int Glyph(char c) => c is >= ' ' and < '\u007f' ? c - ' ' : c == '.' ? 14 : MapFonts.Greek.IndexOf(c) is >= 0 and var k ? 95 + k : -1;

    /// <summary>The name in those letters; null when another script is in it.</summary>
    public static string? Plain(string name)
    {
        var s = new StringBuilder();
        foreach (char c in name.Normalize(NormalizationForm.FormC))
        {
            if (Glyph(c) >= 0)
                s.Append(c);
            else if (Others.TryGetValue(c, out var o))
                s.Append(o);
            else
                foreach (char d in c.ToString().Normalize(NormalizationForm.FormD))
                    if (Glyph(d) >= 0)
                        s.Append(d);
                    else if (CharUnicodeInfo.GetUnicodeCategory(d) is not (UnicodeCategory.NonSpacingMark or UnicodeCategory.Format))
                        return null;
        }
        return s.ToString().Trim();
    }

    /// <summary>Its own name where it can be written here, else its English one, else nothing.</summary>
    public static string Of(Feature f)
    {
        foreach (string key in new[] { "name", "name_en" })
            if (f.Text(key) is { Length: > 0 } name && Plain(name) is { Length: > 0 } s)
                return s;
        return "";
    }

    /// <summary>A long name in two or three lines, parted where there is a space.</summary>
    public static string[] Lines(string s, int wide)
    {
        if (s.Length <= wide || !s.Contains(' '))
            return [s];
        int want = s.Length / ((s.Length + wide - 1) / wide), at = -1;
        for (int k = 1; k < s.Length - 1; k++)
            if (s[k] == ' ' && (at < 0 || Math.Abs(k - want) < Math.Abs(at - want)))
                at = k;
        return at < 0 ? [s] : [s[..at], .. Lines(s[(at + 1)..], wide)];
    }
}
