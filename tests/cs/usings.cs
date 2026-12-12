// usings.cs - using lines of every kind, namespaces, and the libraries a using line brings in
// libraries: Shapes.cs Units.cs
global using System.Text;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using static System.Console;
using static System.Math;
using static Shapes.ShapeTools;
using static Shapes.Kind;
using Map = System.Collections.Generic.Dictionary<string, int>;
using Sb = System.Text.StringBuilder;
using IO = System.IO;
using Pair = (int a, int b);
using Ints = int[];
using System.Net;
using System.Net.Sockets;
using Shapes;
using Solid = Shapes.Solid;
using Shop.Models;

// using static: the members of Console and Math, of a class and of an enum of the library
WriteLine(Max(3, 4) + " " + Abs(-5) + " " + Min(2, 1) + " " + Sign(-9));
Write("no line");
WriteLine();
Out.WriteLine("to the output");
WriteLine(Sides + " " + Square + " " + (int)Square + " " + Kind.Round + " " + Made);

// other names for types and for a namespace
var m = new Map { ["a"] = 1 };
m["b"] = m["a"] + 1;
Sb sb = new Sb();
sb.Append("x").Append(m.Count);
Pair p = (1, 2);
Ints three = { 3, 4, 5 };
WriteLine(sb + " " + IO.Path.GetFileName("/a/b.txt") + " " + IO.File.Exists("nothing") + " " + (p.a + p.b) + " " + three.Length);
WriteLine(new Solid.Cube(2).Volume() + " " + new Solid.Cube(3).Face());

// names in full, in types and in expressions
System.Collections.Generic.List<int> full = new System.Collections.Generic.List<int> { 7 };
System.Console.WriteLine(full[0] + System.Math.Abs(-2) + " " + System.IO.Path.GetExtension("a.txt") + " " + System.String.Join("-", "a", "b"));
System.Diagnostics.Stopwatch watch = Stopwatch.StartNew();
System.Text.StringBuilder text = new StringBuilder("sb");
WriteLine(watch.IsRunning + " " + text.Length + " " + typeof(Shapes.Solid.Cube).Name + " " + Shapes.ShapeTools.Sides);

// the library: classes, an extension method, a generic method, a generic class
var shapes = new List<Shape> { new Circle(1), new Rect(2, 3), new Rect(1, 1) };
WriteLine(shapes.TotalArea() + " " + Largest(shapes) + " " + Describe(shapes[0]) + " / " + Describe(shapes[2]) + " " + Made);
var tray = new Tray<Circle>();
tray.Put(new Circle(2));
WriteLine(tray.Count + " " + tray[0].Area() + " " + tray[0].Kind + " " + (tray[0].Kind == Kind.Round));

// types of libraries that are named and never made: they cost nothing, and must still be types
object o = "text";
NetworkStream? none = null;
System.IO.Stream? stream = none;
WriteLine((o is NetworkStream) + " " + (o is TcpClient) + " " + (none == null) + " " + (stream == null) + " " + (o as IPAddress == null));
try
{
    WriteLine(IPAddress.TryParse("1.2.3.4", out IPAddress? address) + " " + address + " " + IPAddress.Loopback);
}
catch (SocketException)
{
    WriteLine("never");
}
Shape? nothing = null;
Tray<Rect>? empty = null;
WriteLine((nothing?.Area() ?? -1) + " " + (empty?.Count ?? -2) + " " + Name(null) + " " + Name(new Solid.Cube(1)));

static string Name(Solid.Cube? c) => c == null ? "no cube" : c.ToString() ?? "";

// the namespaces of the file itself
var it = new Item("disc", 3);
WriteLine(it + " " + Shop.Tools.Twice(4) + " " + new Shop.Models.Item("tape", 1).Name + " " + Shop.Level.High);

namespace Shop
{
    public static class Tools
    {
        public const int Limit = 9;
        public static int Twice(int x) => x + x;
    }

    public enum Level { Low, High }

    namespace Models
    {
        public class Item
        {
            public string Name;
            public int Count;
            public Item(string name, int count) { Name = name; Count = count; }
            public override string ToString() => Name + "x" + Tools.Twice(Count) + " of " + Tools.Limit;
        }
    }
}
