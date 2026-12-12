// long output
// pages: 40
#nullable disable
using System;
using System.Collections.Generic;

// a number, a string, an enum where an object is asked for
object o = 42;
object s = "text";
object e = Color.Green;
object d = 2.5;
object big = 5000000000L;
object n = null;
Console.WriteLine($"{o} {s} {e} {d} {big} [{n}] {o.GetType()} {s.GetType().Name} {d.GetType()} {e.GetType()}");
int back = (int)o;
string text = (string)s;
Color col = (Color)e;
Console.WriteLine(back + 1 + " " + text.Length + " " + col + " " + (double)d * 2 + " " + ((long)big + 1));
Console.WriteLine(o.Equals(42) + " " + o.Equals(43) + " " + s.Equals("text") + " " + o.Equals("42") + " " + (o is int) + " " + (o is string)
                  + " " + (s as string) + " " + ((n as string) == null) + " " + o.ToString().Length);
object[] things = { 1, "two", 3.5, 'c', true, Color.Red, null, new List<int> { 1 }, 7L, new int[2] };
foreach (object x in things)
    Console.Write(Kind(x) + "; ");
Console.WriteLine();
int total = 0;
foreach (object x in things)
    if (x is int i)
        total += i;
    else if (x is string str)
        total += str.Length;
    else if (x is > 3.0)
        total += 100;
Console.WriteLine(total);
var bag = new Dictionary<string, object> { ["age"] = 30, ["name"] = "Ann", ["ok"] = true };
bag["age"] = (int)bag["age"] + 1;
foreach (var kv in bag)
    Console.Write($"{kv.Key}={kv.Value} ");
Console.WriteLine();
var mixed = new List<object> { 3, "x", 3 };
Console.WriteLine(mixed.Contains(3) + " " + mixed.IndexOf("x") + " " + mixed.Contains(4) + " " + mixed.Count);
Console.WriteLine(Show(5) + Show("five") + Show(null) + Show(5.5));

static string Show(object x) => x == null ? "<null>" : "<" + x + ">";

static string Kind(object x)
{
    switch (x)
    {
        case int i when i > 0: return "int " + i;
        case int i: return "small int " + i;
        case string str: return "string " + str.ToUpper();
        case double dd: return "double " + dd;
        case char c: return "char " + c;
        case bool b: return "bool " + b;
        case Color c: return "color " + c;
        case long l: return "long " + l;
        case null: return "null";
        case int[] a: return "ints " + a.Length;
        default: return "other " + x.GetType().Name.Substring(0, 4);
    }
}

// numbers that may be missing
int? none = null;
int? five = 5;
int? none2 = null, five2 = 5;
Console.WriteLine($"{none.HasValue} {five.HasValue} {five.Value} [{none}] [{five}] {none ?? -1} {five ?? -1} {none.GetValueOrDefault()} {five.GetValueOrDefault(9)}");
Console.WriteLine((none == null) + " " + (five == 5) + " " + (five != none) + " " + (none == none2) + " " + (five > 3) + " " + (none > 3)
                  + " " + (none < 3) + " " + (five == five2));
int? sum = five + 1;
int? lost = five + none;
five += 10;
five++;
Console.WriteLine($"{sum} [{lost}] {five} {(five * 2) ?? 0} {-five}");
double? ratio = null;
ratio ??= 0.5;
bool? flag = null;
long? wide = 1L << 40;
Color? shade = Color.Blue;
Console.WriteLine($"{ratio} [{flag}] {wide} {shade} {wide.Value + 1} {(flag ?? true)}");
if (five is int v && v > 10)
    Console.WriteLine("five holds " + v);
if (none is null)
    Console.WriteLine("none is null");
Console.WriteLine(Half(10) + " [" + Half(7) + "] " + (Half(8) ?? 0) + " " + Find("b") + " [" + Find("z") + "]");
string maybe = null;
int? len = maybe?.Length;
Console.WriteLine($"[{len}] {"abc"?.Length} {(len ?? 0) + 1}");
var readings = new List<int?> { 3, null, 8 };
int known = 0;
foreach (int? r in readings)
    known += r ?? 0;
Console.WriteLine(known + " " + readings[1].HasValue + " " + readings[2].Value);
object boxed = five;
object empty = none;
Console.WriteLine(boxed + " " + (empty == null) + " " + (boxed is int) + " " + ((int?)boxed).Value);
try
{
    Console.WriteLine(none.Value);
}
catch (InvalidOperationException ex)
{
    Console.WriteLine(ex.Message);
}
try
{
    Console.WriteLine((string)o);
}
catch (InvalidCastException)
{
    Console.WriteLine("42 is no string");
}

static int? Half(int x) => x % 2 == 0 ? x / 2 : null;

static int? Find(string key)
{
    string[] keys = { "a", "b" };
    for (int i = 0; i < keys.Length; i++)
        if (keys[i] == key)
            return i;
    return null;
}

enum Color { Red, Green, Blue }
