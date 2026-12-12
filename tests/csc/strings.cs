// Strings, enums, switch, numbers and formats.
using System;

string s = "  Hello, World  ";
string t = s.Trim();
Console.WriteLine($"[{t}] {t.ToUpper()} {t.ToLower()} {t.Substring(7)} {t.Substring(0, 5)} {t.IndexOf('o')} {t.IndexOf("World")}");
Console.WriteLine($"{t.Replace("World", "CPC")} {t.StartsWith("Hell")} {t.EndsWith("x")} {t.Contains("lo, W")}");
Console.WriteLine($"[{"7".PadLeft(3, '0')}] [{"ab".PadRight(4)}|] {new string('*', 5)} {t[0]}{t[t.Length - 1]}");
foreach (Color c in new[] { Color.Red, Color.Blue, Color.Green })
    Console.WriteLine($"{c} {(int)c} {Describe(c)}");
Console.WriteLine(Grade(95) + Grade(85) + Grade(70) + Grade(10));
Console.WriteLine($"{Kind("apple")} {Kind("carrot")} {Kind("rock")}");
int x = 17;
Console.WriteLine($"{x / 5} {x % 5} {-x / 5} {x << 2} {x >> 1} {x & 6} {x | 8} {x ^ 1} {~x}");
Console.WriteLine($"{x:D4} {255:X} {255:x4} {12345:N0}");
Console.WriteLine(string.Format("{0} + {1} = {2,3}", 2, 3, 2 + 3));
Console.WriteLine($"{Math.Max(3, 8)} {Math.Min(3, 8)} {Math.Abs(-5)} {int.Parse("123") + 1} {char.IsDigit('7')} {char.ToUpper('q')}");

static string Describe(Color c)
{
    switch (c)
    {
        case Color.Red:
            return "warm";
        case Color.Blue:
        case Color.Green:
            return "cool";
        default:
            return "?";
    }
}

static string Grade(int score)
{
    if (score >= 90) return "A";
    else if (score >= 80) return "B";
    else if (score >= 60) return "C";
    return "F";
}

static string Kind(string thing)
{
    switch (thing)
    {
        case "apple":
        case "pear":
            return "fruit";
        case "carrot":
            return "vegetable";
    }
    return "unknown";
}

enum Color { Red, Green = 5, Blue }
