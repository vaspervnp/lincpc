// long output
// pages: 40
#nullable disable
using System;
using System.Collections.Generic;
using System.Threading.Tasks;

// patterns
object[] things = { new Circle(2), new Rect(3, 4), new Circle(10), null, new Rect(5, 5) };
foreach (var o in things)
{
    if (o is Circle c && c.Radius > 5)
        Console.Write("big circle ");
    else if (o is Circle)
        Console.Write("circle ");
    else if (o is Rect { Width: var w, Height: var h } && w == h)
        Console.Write($"square {w} ");
    else if (o is Rect r)
        Console.Write($"rect {r.Width}x{r.Height} ");
    else if (o is null)
        Console.Write("nothing ");
    if (o is not null and not Circle)
        Console.Write("(no circle) ");
}
Console.WriteLine();
foreach (var o in things)
    Console.Write(Describe(o) + "; ");
Console.WriteLine();
foreach (int n in new[] { -5, 0, 3, 12, 99, 100, 1000 })
    Console.Write(Size(n) + " " + Grade(n) + ", ");
Console.WriteLine();
foreach (var day in new[] { Day.Mon, Day.Sat, Day.Sun, Day.Wed })
    Console.Write((day switch { Day.Sat or Day.Sun => "rest", Day.Mon => "start", _ => "work" }) + " ");
Console.WriteLine();
foreach (var s in new[] { "go", "stop", "wait", null })
{
    switch (s)
    {
        case "go":
            Console.Write("green ");
            break;
        case string t when t.Length > 3 && t[0] == 's':
            Console.Write("red(" + t + ") ");
            break;
        case null:
            Console.Write("off ");
            break;
        default:
            Console.Write("amber ");
            break;
    }
}
Console.WriteLine();
long bigNumber = 5000000000;
string label0 = "Ab";
double d = 2.5;
Console.WriteLine((bigNumber is > 4000000000 and < 6000000000) + " " + (d is < 0 or > 2) + " " + (label0[1] is >= 'a' and <= 'z'));

static string Describe(object o) => o switch
{
    Circle { Radius: 0 } => "a point",
    Circle c when c.Radius > 5 => "a big circle of " + c.Area(),
    Circle c => "a circle of " + c.Area(),
    Rect { Width: > 4 } r => "a wide rect " + r.Area(),
    Rect r => "a rect " + r.Area(),
    null => "null",
    _ => "?"
};

static string Size(int n) => n switch
{
    < 0 => "negative",
    0 => "zero",
    < 10 => "small",
    < 100 => "medium",
    _ => "large"
};

static char Grade(int n)
{
    switch (n)
    {
        case >= 100: return 'A';
        case > 10 and < 100: return 'B';
        case int x when x % 2 == 1: return 'O';
        default: return 'E';
    }
}

// ?., ??, ??=
Rect none = null, some = new Rect(2, 9);
Console.WriteLine((none?.Name() ?? "no name") + " " + (some?.Name() ?? "no name") + " " + (none?.Width ?? -1) + " " + (some?.Width ?? -1)
                  + " " + (none?.Name()?.Length ?? 0) + " " + (some?.Name()?.ToUpper()));
string label = null;
label ??= "first";
label ??= "second";
List<int> maybe = null;
maybe ??= new List<int>();
maybe.Add(4);
none?.Grow();
some?.Grow();
Console.WriteLine(label + " " + maybe.Count + " " + some.Width);

// operators, conversions, an indexer of one's own
var a = new Vec(1, 2);
var b = new Vec(10, 20);
var sum = a + b * 2 - new Vec(1, 1);
Console.WriteLine($"{sum} {-a} {a == new Vec(1, 2)} {a != b} {a.Equals(new Vec(1, 2))} {sum[0]} {sum[1]}");
a += b;
a++;
Vec fromInt = 7;
int len = (int)new Vec(3, 4);
Console.WriteLine($"{a} {fromInt} {len}");
var grid = new Grid(3, 2);
grid[1, 1] = 5;
grid[2, 0] = 7;
grid[1, 1] += 10;
grid["a"] = 1;
Console.WriteLine(grid[1, 1] + " " + grid[2, 0] + " " + grid[0, 0] + " " + grid["a"] + " " + grid.Total());

// a class with Equals and GetHashCode of its own as a key
var seen = new Dictionary<Vec, string>();
seen[new Vec(1, 1)] = "one";
seen[new Vec(2, 2)] = "two";
seen[new Vec(1, 1)] = "uno";
var vecs = new List<Vec> { new Vec(5, 5), new Vec(6, 6) };
Console.WriteLine(seen.Count + " " + seen[new Vec(1, 1)] + " " + vecs.Contains(new Vec(6, 6)) + " " + vecs.IndexOf(new Vec(7, 7))
                  + " " + new HashSet<Vec> { new Vec(1, 2), new Vec(1, 2), new Vec(2, 1) }.Count);

// IComparable, static constructor, nested and partial classes, new(), [a, b]
var temps = new List<Temp> { new(30), new(12), new(21) };
temps.Sort();
Console.WriteLine(string.Join(" ", temps) + " " + Temp.Made + " " + Registry.Names.Count + " " + Registry.Names[1]);
Outer.Inner inner = new Outer.Inner(6);
var outer = new Outer();
Console.WriteLine(inner.Twice() + " " + outer.Make(4).Twice() + " " + Outer.Kind.B + " " + Parts.One() + Parts.Two());
int[] primes = [2, 3, 5, 7];
List<string> letters = ["x", "y"];
Vec origin = new();
Console.WriteLine(primes.Length + " " + letters.Count + " " + origin);

// async methods run when they are called
int answer = await ComputeAsync(20);
await ReportAsync("done " + answer);
Console.WriteLine(Task.FromResult(5).Result + " " + SlowTwice(4).Result + " " + await Task.Run(() => 6 * 7));

static async Task<int> ComputeAsync(int n)
{
    await Task.Delay(1);
    return n * 2 + await Task.FromResult(2);
}

static async Task ReportAsync(string s)
{
    await Task.CompletedTask;
    Console.WriteLine(s);
}

static Task<int> SlowTwice(int n) => Task.FromResult(n * 2);

enum Day { Mon, Tue, Wed, Thu, Fri, Sat, Sun }

class Circle
{
    public int Radius { get; }
    public Circle(int r) { Radius = r; }
    public int Area() => 3 * Radius * Radius;
}

class Rect
{
    public int Width { get; private set; }
    public int Height { get; }
    public Rect(int w, int h) { Width = w; Height = h; }
    public int Area() => Width * Height;
    public string Name() => Width == Height ? "square" : null;
    public void Grow() { Width++; }
}

class Vec
{
    public int X, Y;
    public Vec() { }
    public Vec(int x, int y) { X = x; Y = y; }
    public static Vec operator +(Vec a, Vec b) => new Vec(a.X + b.X, a.Y + b.Y);
    public static Vec operator -(Vec a, Vec b) => new Vec(a.X - b.X, a.Y - b.Y);
    public static Vec operator *(Vec a, int k) => new Vec(a.X * k, a.Y * k);
    public static Vec operator -(Vec a) => new Vec(-a.X, -a.Y);
    public static Vec operator ++(Vec a) => new Vec(a.X + 1, a.Y + 1);
    public static bool operator ==(Vec a, Vec b) => a.X == b.X && a.Y == b.Y;
    public static bool operator !=(Vec a, Vec b) => !(a == b);
    public static implicit operator Vec(int n) => new Vec(n, n);
    public static explicit operator int(Vec v) => v.X * v.X + v.Y * v.Y;
    public int this[int i] => i == 0 ? X : Y;
    public override bool Equals(object o) => o is Vec v && v.X == X && v.Y == Y;
    public override int GetHashCode() => X * 31 + Y;
    public override string ToString() => $"({X},{Y})";
}

class Grid
{
    int[] cells;
    int width;
    Dictionary<string, int> named = new Dictionary<string, int>();
    public Grid(int w, int h) { width = w; cells = new int[w * h]; }
    public int this[int x, int y]
    {
        get => cells[y * width + x];
        set => cells[y * width + x] = value;
    }
    public int this[string name]
    {
        get { return named[name]; }
        set { named[name] = value; }
    }
    public int Total()
    {
        int t = 0;
        foreach (int c in cells)
            t += c;
        return t;
    }
}

class Temp : IComparable<Temp>
{
    public static int Made;
    int degrees;
    public Temp(int d) { degrees = d; Made++; }
    public int CompareTo(Temp other) => degrees - other.degrees;
    public override string ToString() => degrees + "C";
}

static class Registry
{
    public static readonly List<string> Names = new List<string>();
    static Registry()
    {
        Names.Add("first");
        Names.Add("second");
    }
}

class Outer
{
    public enum Kind { A, B }
    public class Inner
    {
        int n;
        public Inner(int n) { this.n = n; }
        public int Twice() => n * 2;
    }
    public Inner Make(int n) => new Inner(n);
}

static partial class Parts
{
    public static string One() => "1";
}

static partial class Parts
{
    public static string Two() => "2";
}
