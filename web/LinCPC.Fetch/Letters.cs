using System.Globalization;
using System.Text;

namespace LinCPC.Fetch;

/// <summary>What the web writes, in the letters that the desktop of an Amstrad has.</summary>
public static class Letters
{
    /// <summary>As text in a page.</summary>
    public static string Safe(string s) => s.Replace("&", "&amp;").Replace("<", "&lt;").Replace(">", "&gt;").Replace("\"", "&quot;");

    /// <summary>In the letters of the desktop's font: ASCII, Greek with its accents, and what Web itself makes of Latin-1.</summary>
    public static string Of(string s, bool lines = false)
    {
        bool plain = true;
        foreach (char c in s)
            if (c > 126 || c < 32 && c != '\n')
            {
                plain = false;
                break;
            }
        if (plain)
            return s;
        var o = new StringBuilder(s.Length + 16);
        foreach (var r in s.Normalize(NormalizationForm.FormC).EnumerateRunes())
            One(o, r, lines);
        return o.ToString();
    }

    static void One(StringBuilder o, Rune r, bool lines)
    {
        int c = r.Value;
        if (c is >= 32 and < 127 or >= 0x386 and <= 0x3CE and not (0x387 or 0x38B or 0x38D or 0x3A2) || c == '\n' && lines)
        {
            o.Append((char)c);
            return;
        }
        if (c < 32 || c is 0xA0 or 0x3000 or >= 0x2000 and <= 0x200A or 0x202F or 0x205F)
        {
            o.Append(c == '\t' && lines ? "    " : " ");
            return;
        }
        string? to = c switch
        {
            0x2018 or 0x2019 or 0x201A or 0x2032 or 0x2BC => "'", 0x201C or 0x201D or 0x201E or 0xAB or 0xBB or 0x2033 => "\"",
            >= 0x2010 and <= 0x2015 or 0x2212 => "-", 0x2022 or 0xB7 or 0x387 or 0x25CF or 0x25A0 or 0x2023 => "*", 0x2026 => "...", 0x20AC => "EUR", 0xA3 => "GBP ",
            0xA9 => "(c)", 0xAE => "(R)", 0x2122 => "(TM)", 0xB0 => "o", 0xB1 => "+/-", 0xD7 => "x", 0xF7 => "/", 0xBD => "1/2", 0xBC => "1/4", 0xBE => "3/4",
            0x2190 => "<-", 0x2192 or 0x203A or 0x25B6 or 0x27A1 => ">", 0x2191 => "^", 0x2193 => "v", 0x2039 => "<", 0x2264 => "<=", 0x2265 => ">=", 0x2260 => "!=",
            0x2248 => "~", 0x221E => "infinite", 0xDF => "ss", 0xC6 => "AE", 0xE6 => "ae", 0x152 => "OE", 0x153 => "oe", 0xD8 => "O", 0xF8 => "o", 0x141 => "L", 0x142 => "l",
            0x110 or 0xD0 => "D", 0x111 or 0xF0 => "d", 0x131 => "i", 0xDE => "Th", 0xFE => "th", 0xAD or 0x200B or 0x200C or 0x200D or 0x2060 or 0xFEFF => "",
            >= 0x2070 and <= 0x2079 => ((char)('0' + c - 0x2070)).ToString(), 0xB9 => "1", 0xB2 => "2", 0xB3 => "3", 0x3D5 => "\u03C6", 0x3D1 => "\u03B8", 0xB5 => "\u03BC",
            _ => null
        };
        if (to != null)
        {
            o.Append(to);
            return;
        }
        bool some = false;                                  // an accent the font has not: the letter without it
        foreach (var d in r.ToString().Normalize(NormalizationForm.FormKD).EnumerateRunes())
            if (d.Value is >= 32 and < 127 or >= 0x391 and <= 0x3C9)
            {
                o.Append((char)d.Value);
                some = true;
            }
        if (some || Rune.GetUnicodeCategory(r) is UnicodeCategory.NonSpacingMark or UnicodeCategory.OtherSymbol or UnicodeCategory.Format
            or UnicodeCategory.PrivateUse or UnicodeCategory.ModifierSymbol or UnicodeCategory.EnclosingMark)
            return;                                         // (emblems and marks: nothing)
        if (Cyrillic(c) is { } y)
            o.Append(y);
        else
            o.Append('?');
    }

    const string FromRussian = "абвгдезийклмнопрстуфыэіїґ", ToRussian = "abvgdeziyklmnoprstufyeiig";

    static string? Cyrillic(int c)
    {
        if (c is < 0x400 or > 0x4FF)
            return null;
        char low = char.ToLowerInvariant((char)c);
        int i = FromRussian.IndexOf(low);
        string? to = i >= 0 ? ToRussian[i].ToString() : low switch
        {
            'ж' => "zh", 'х' => "kh", 'ц' => "ts", 'ч' => "ch", 'ш' => "sh", 'щ' => "shch", 'ю' => "yu", 'я' => "ya", 'ё' => "yo", 'є' => "ye", 'ъ' or 'ь' => "",
            'ј' => "j", 'љ' => "lj", 'њ' => "nj", 'ћ' => "c", 'ђ' => "dj", 'џ' => "dz", _ => "?"
        };
        return low == c || to.Length == 0 ? to : char.ToUpperInvariant(to[0]) + to[1..];
    }
}
