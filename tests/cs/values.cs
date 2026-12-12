// long output
// pages: 48
#nullable disable
using System;
using System.Collections.Generic;
using System.Linq;

// structs: a copy wherever C# copies
var a = new Point(1, 2);
var b = a;
b.X = 10;
b.Move(5, 5);
Console.WriteLine($"{a} {b} {a.Equals(b)} {a.Equals(new Point(1, 2))} {a == new Point(1, 2)} {a.GetHashCode() == new Point(1, 2).GetHashCode()}");
Point zero = default;
Point fresh = new Point();
Point later;
later.X = 7;
later.Y = 8;
Console.WriteLine($"{zero} {fresh} {later} {zero.Equals(fresh)}");
var pts = new Point[3];
pts[1].X = 4;
pts[2] = a;
pts[2].Y = 99;
Point taken = pts[1];
taken.X = 400;
Console.WriteLine(string.Join(" ", pts) + " " + taken + " " + a);
var list = new List<Point> { a, new Point(3, 3) };
a.X = -1;
Point first = list[0];
first.Y = 50;
list.Add(first);
Console.WriteLine(string.Join(" ", list) + " " + list.Contains(new Point(3, 3)) + " " + list.IndexOf(new Point(1, 50)));
Console.WriteLine(Shifted(a) + " " + a + " " + Twice(a) + " " + a);
Grow(ref a);
Make(out Point made);
Console.WriteLine(a + " " + made);
var seg = new Segment(new Point(0, 0), new Point(3, 4));
var seg2 = seg;
seg2.To.X = 30;
seg.From = seg.To;
seg.From.Y = -4;
Console.WriteLine($"{seg} {seg2} {seg.Length2()}");
var holder = new Holder();
holder.Where.X = 5;
Point copy = holder.Where;
copy.X = 6;
holder.Bump();
Console.WriteLine(holder.Where + " " + copy + " " + holder.Get() + " " + Holder.Origin);
foreach (var p in pts)
{
    var q = p;
    q.X += 1000;
}
int sumX = 0;
foreach (var p in list)
    sumX += p.X;
Console.WriteLine(pts[1] + " " + sumX + " " + list.Where(p => p.Y > 2).Count() + " " + list.Max(p => p.Y));
var byPoint = new Dictionary<Point, string> { [new Point(1, 1)] = "one", [new Point(2, 2)] = "two" };
byPoint[new Point(1, 1)] = "uno";
Console.WriteLine(byPoint.Count + " " + byPoint[new Point(1, 1)] + " " + byPoint.ContainsKey(new Point(9, 9)));
object boxed = list[1];
Point? maybe = null;
Point? there = new Point(8, 9);
IShape shape = new Box2(3, 4);
Console.WriteLine(boxed + " " + (boxed is Point bp && bp.X == 3) + " " + maybe.HasValue + " " + there.Value.Y + " " + shape.Area()
                  + " " + ((Point)boxed).X);
var money = new Money(150) + new Money(275);
Console.WriteLine(money + " " + (money > new Money(400)) + " " + (money == new Money(425)));

static Point Shifted(Point p)
{
    p.X += 100;
    return p;
}

static int Twice(Point p) => p.X * 2;
static void Grow(ref Point p) { p.X *= 3; p.Y *= 3; }
static void Make(out Point p) { p = new Point(11, 12); }

// tuples
var pair = (1, "one");
(int id, string name) named = (2, "two");
var other = pair;
other.Item1 = 100;
Console.WriteLine($"{pair} {pair.Item1} {pair.Item2} {named.id} {named.name} {named} {other} {pair == (1, "one")} {pair != other}");
var (q1, r1) = Divide(17, 5);
(int q2, int r2) = Divide(20, 6);
int q3, r3;
(q3, r3) = Divide(9, 4);
var whole = Divide(100, 7);
Console.WriteLine($"{q1} {r1} {q2} {r2} {q3} {r3} {whole.quotient} {whole.remainder} {whole}");
int x = 1, y = 2;
(x, y) = (y, x);
string s1 = "a", s2 = "b", s3 = "c";
(s1, s2, s3) = (s3, s1, s2);
Console.WriteLine($"{x} {y} {s1}{s2}{s3}");
var (lo, hi, mean) = Stats(new[] { 4, 8, 15, 16, 23, 42 });
Console.WriteLine($"{lo} {hi} {mean}");
var table = new List<(string word, int count)> { ("pear", 3), ("fig", 9), ("apple", 3) };
table.Add(("kiwi", 1));
foreach (var (word, count) in table.OrderByDescending(t => t.count).ThenBy(t => t.word))
    Console.Write($"{word}:{count} ");
Console.WriteLine();
var lookup = new Dictionary<string, (int x, int y)> { ["home"] = (0, 0), ["work"] = (3, 4) };
var w = lookup["work"];
Console.WriteLine(w.x + w.y + " " + lookup["home"] + " " + table.Select(t => t.count).Sum() + " " + (1, 2, 3).Item3 + " " + (1.5, 'c', true, 9L));

static (int quotient, int remainder) Divide(int a, int b) => (a / b, a % b);

static (int, int, double) Stats(int[] xs)
{
    int min = xs[0], max = xs[0], sum = 0;
    foreach (int v in xs)
    {
        if (v < min) min = v;
        if (v > max) max = v;
        sum += v;
    }
    return (min, max, (double)sum / xs.Length);
}

// records
var ann = new Person("Ann", 31);
var twin = new Person("Ann", 31);
var older = ann with { Age = 32 };
Console.WriteLine($"{ann} {ann == twin} {ann.Equals(twin)} {ReferenceEquals(ann, twin)} {ann != older} {ann.Age}");
Console.WriteLine(older);
var (pn, pa) = ann;
var student = new Student("Bob", 20, "MIT");
Person asPerson = student;
Console.WriteLine($"{pn} {pa} {student} {asPerson.Name} {student == new Student("Bob", 20, "MIT")} {student.Equals(ann)} {new Empty()}");
var people = new HashSet<Person> { ann, twin, older };
var temp = new Celsius(21.5);
var hot = temp with { Degrees = 40 };
Console.WriteLine(people.Count + " " + people.Contains(new Person("Ann", 32)) + " " + temp + " " + hot.Fahrenheit + " " + (temp == new Celsius(21.5))
                  + " " + new Pair<int, string>(1, "x") + " " + new Line(new Point(1, 1), new Point(2, 2)));

record Person(string Name, int Age);
record Student(string Name, int Age, string School) : Person(Name, Age);
record Empty;
record Celsius(double Degrees)
{
    public double Fahrenheit => Degrees * 9 / 5 + 32;
}
record Pair<A, B>(A First, B Second);
record struct Line(Point From, Point To);

struct Point
{
    public int X, Y;
    public Point(int x, int y) { X = x; Y = y; }
    public void Move(int dx, int dy) { X += dx; Y += dy; }
    public override string ToString() => $"({X},{Y})";
    public static bool operator ==(Point a, Point b) => a.X == b.X && a.Y == b.Y;
    public static bool operator !=(Point a, Point b) => !(a == b);
    public override bool Equals(object o) => o is Point p && p == this;
    public override int GetHashCode() => X * 31 + Y;
}

struct Segment
{
    public Point From, To;
    public Segment(Point from, Point to) { From = from; To = to; }
    public int Length2() => (To.X - From.X) * (To.X - From.X) + (To.Y - From.Y) * (To.Y - From.Y);
    public override string ToString() => From + "-" + To;
}

class Holder
{
    public Point Where;
    public static Point Origin = new Point();
    public void Bump() { Where.X++; Where.Y--; }
    public Point Get() => Where;
}

interface IShape { int Area(); }

struct Box2 : IShape
{
    int w, h;
    public Box2(int w, int h) { this.w = w; this.h = h; }
    public int Area() => w * h;
}

readonly struct Money
{
    public int Cents { get; }
    public Money(int cents) { Cents = cents; }
    public static Money operator +(Money a, Money b) => new Money(a.Cents + b.Cents);
    public static bool operator >(Money a, Money b) => a.Cents > b.Cents;
    public static bool operator <(Money a, Money b) => a.Cents < b.Cents;
    public static bool operator ==(Money a, Money b) => a.Cents == b.Cents;
    public static bool operator !=(Money a, Money b) => a.Cents != b.Cents;
    public override bool Equals(object o) => o is Money m && m.Cents == Cents;
    public override int GetHashCode() => Cents;
    public override string ToString() => $"{Cents / 100}.{Cents % 100:D2}";
}
