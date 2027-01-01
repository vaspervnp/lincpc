using System.Text;
using System.Text.RegularExpressions;
using LinCPC.Web.Data;

namespace LinCPC.Web.Services;

/// <summary>What a work may be: its name, its texts, and whether the bytes are what the kind says.</summary>
public static partial class WorkRules
{
    [GeneratedRegex(@"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,13}$")]
    private static partial Regex Name();

    public static string One(Kind k) => k switch { Kind.Source => "Source code", Kind.Room => "Rooms for Boxes", _ => k.ToString() };
    public static string Many(Kind k) => k switch { Kind.Program => "Programs", Kind.Picture => "Pictures", _ => One(k) };

    public static bool IsName(string s) => Name().IsMatch(s);

    /// <summary>One line of plain text, or null: too long, or with characters that are no text.</summary>
    public static string? Line(string? s, int most)
    {
        s = (s ?? "").Trim();
        return s.Length > most || s.Any(char.IsControl) ? null : s;
    }

    /// <summary>Text of some lines (written in a browser).</summary>
    public static string? Text(string? s, int most)
    {
        s = (s ?? "").Replace("\r\n", "\n").Trim();
        return s.Length > most || s.Any(c => char.IsControl(c) && c != '\n') ? null : s;
    }

    /// <summary>Why the file is not of that kind (in English: an Amstrad is told), or null: it is.</summary>
    public static string? Wrong(Kind kind, string name, ReadOnlySpan<byte> file)
    {
        if (file.IsEmpty)
            return "the file is empty";
        switch (kind)
        {
            case Kind.Picture when !Screens.Is(file):
                return "a picture is a CPC screen of 16K (.scr, as Paint saves it)";
            case Kind.Music when !IsSong(file):
                return "music is a song of Music's (.mus)";
            case Kind.Room when Rooms.Wrong(file) is { } why:
                return why;
            case Kind.Source when file.Length > 256 * 1024:
                return "source code of more than 256K";
            case Kind.Source when file.Contains((byte)0):
                return "source code is text, and this is not";
        }
        return null;
    }

    static bool IsSong(ReadOnlySpan<byte> b)            // sdk/include/music.h
    {
        if (b.Length < 272 + 1 + 192 || !b[..4].SequenceEqual("LMU1"u8) || b[4] is 0 or > 31 || b[5] is 0 or > 64)
            return false;
        int positions = b[5];
        foreach (byte p in b.Slice(272, positions))
            if (272 + positions + (p + 1) * 192 > b.Length)
                return false;
        return true;
    }

    /// <summary>Source code as a page shows it: UTF-8 if it is that, or else each byte a character.</summary>
    public static string Source(byte[] file)
    {
        try { return new UTF8Encoding(false, true).GetString(file); }
        catch (DecoderFallbackException) { return Encoding.Latin1.GetString(file); }
    }
}
