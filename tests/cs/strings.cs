// strings.cs - what a string can do
using System.Text;

string s = "Hello, World";
Console.WriteLine($"{s.Length} {s[0]} {s[s.Length - 1]} {s.ToUpper()} {s.ToLower()}");
Console.WriteLine($"{s.Substring(7)}|{s.Substring(0, 5)}|{s.IndexOf("World")}|{s.IndexOf('o')}|{s.IndexOf('o', 5)}|{s.IndexOf("xyz")}");
Console.WriteLine($"{s.Contains("lo, W")} {s.StartsWith("Hell")} {s.EndsWith("d")} {s.EndsWith("x")} {s.LastIndexOf('o')}");
string t = "  padded  ";
Console.WriteLine($"[{t.Trim()}] [{t.TrimStart()}] [{t.TrimEnd()}] [{"7".PadLeft(3, '0')}] [{"ab".PadRight(5)}]");
Console.WriteLine(s.Replace("l", "L") + " " + s.Replace('o', '0') + " " + "a-b-c".Replace("-", ""));
string[] parts = "red,green,blue".Split(',');
Console.WriteLine($"{parts.Length} parts: {string.Join(" / ", parts)}");
string built = "";
for (int i = 1; i <= 5; i++)
    built += i + (i < 5 ? "+" : "=");
Console.WriteLine(built + (1 + 2 + 3 + 4 + 5));
Console.WriteLine("a" + 1 + 2 + 'c' + true + null + 3u);
Console.WriteLine(1 + 2 + "a" + (char)('a' + 1));
int n = 255;
Console.WriteLine($"{n:X} {n:x4} {n:D5} [{n,6}] [{n,-6}] [{"ab",4}] {n.ToString()} {(-n).ToString()} {(-n):X}");
Console.WriteLine($"{int.Parse("12345") + 1} {int.Parse("-77")} {int.TryParse("12x", out int bad)} {bad} {int.TryParse(" 42 ", out int good)} {good}");
string name = "LinCPC";
bool same = name == "Lin" + "CPC";
string upper = name.ToUpper();
Console.WriteLine($"{same} {upper == "LINCPC"} {name != upper} {string.IsNullOrEmpty("")} {string.IsNullOrEmpty(name)} {string.CompareOrdinal("abc", "abd") < 0}");
char[] letters = name.ToCharArray();
letters[0] = 'W';
Console.WriteLine(new string(letters) + new string('!', 3));
var sb = new StringBuilder();
for (int i = 0; i < 5; i++) sb.Append(i).Append(',');
sb.Append("end").Append('.');
Console.WriteLine($"{sb.ToString()} ({sb.Length})");
foreach (char ch in "abc") Console.Write((char)(ch - 32));
Console.WriteLine();
Console.WriteLine($"{char.IsDigit('7')} {char.IsLetter('7')} {char.ToUpper('q')} {char.IsWhiteSpace(' ')} {{braces}}");
string? none = null;
string either = none ?? "fallback";
Console.WriteLine($"[{none}] {none == null} {either} {"x" + none + "y"} {@"C:\dir"} {"a\tb".Length}{(int)"\t"[0]}");
switch (name.Substring(0, 3))
{
    case "Win": Console.WriteLine("windows"); break;
    case "Lin": Console.WriteLine("linux, of a kind"); break;
    default: Console.WriteLine("other"); break;
}
