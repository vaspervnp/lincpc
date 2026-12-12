// Classes: fields, constructors, properties, inheritance, virtual and abstract
// methods, interfaces, static members, ToString, is and as.
using System;
using System.Collections.Generic;

var shapes = new List<Shape> { new Circle(3), new Rect(4, 5), new Square(6) };
foreach (var s in shapes)
    Console.WriteLine($"{s.Name,-8} area {s.Area(),4}  {s}");
Console.WriteLine($"made: {Shape.Count}");
Shape big = shapes[0];
foreach (var s in shapes)
    if (s.Area() > big.Area())
        big = s;
Console.WriteLine("biggest: " + big.Name);
Console.WriteLine(shapes[2] is Rect);
Console.WriteLine(shapes[0] is Rect);
Rect? r = shapes[2] as Rect;
Console.WriteLine(r != null ? "a square is a rect, " + r.Width + " wide" : "no");
if (shapes[1] is Rect q)
    Console.WriteLine($"rect {q.Width}x{q.Height}");
IMovable m = new Point { X = 1, Y = 2 };
m.Move(3, 4);
Console.WriteLine(m.Where());
var p = new Point(7, 8);
p.Move(-1, -1);
Console.WriteLine(p);
var c = new Counter();
c.Add();
c.Add();
c.Value += 10;
Console.WriteLine($"counter {c.Value}, doubled {c.Doubled}");
var acct = new Account("Ann", 100);
acct.Deposit(50);
acct.Withdraw(30);
Console.WriteLine(acct);
Console.WriteLine(Util.Twice(21) + Util.Twice("ab").Length);

interface IMovable
{
    void Move(int dx, int dy);
    string Where();
}

abstract class Shape
{
    public static int Count;
    public string Name { get; }
    protected Shape(string name)
    {
        Name = name;
        Count++;
    }
    public abstract int Area();
    public override string ToString() => $"[{Name}]";
}

class Circle : Shape
{
    int radius;
    public Circle(int r) : base("circle") { radius = r; }
    public override int Area() => 3 * radius * radius;
}

class Rect : Shape
{
    public int Width, Height;
    public Rect(int w, int h) : this("rect", w, h) { }
    protected Rect(string name, int w, int h) : base(name)
    {
        Width = w;
        Height = h;
    }
    public override int Area() { return Width * Height; }
}

class Square : Rect
{
    public Square(int side) : base("square", side, side) { }
    public override string ToString() => "square of " + Width;
}

class Point : IMovable
{
    public int X { get; set; }
    public int Y { get; set; }
    public Point() { }
    public Point(int x, int y) { X = x; Y = y; }
    public void Move(int dx, int dy)
    {
        X += dx;
        Y += dy;
    }
    public string Where() => $"({X}, {Y})";
    public override string ToString() => "Point" + Where();
}

class Counter
{
    private int value;
    public int Value
    {
        get { return value; }
        set { this.value = value; }
    }
    public int Doubled => value * 2;
    public void Add() => value++;
}

class Account
{
    readonly string owner;
    int balance;
    public Account(string owner, int start = 0)
    {
        this.owner = owner;
        balance = start;
    }
    public void Deposit(int n) => balance += n;
    public bool Withdraw(int n)
    {
        if (n > balance)
            return false;
        balance -= n;
        return true;
    }
    public override string ToString() => $"{owner}: {balance}";
}

static class Util
{
    public static int Twice(int x) => x * 2;
    public static string Twice(string s) => s + s;
}
