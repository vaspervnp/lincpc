using System;
using System.Collections.Generic;

// delegates, lambdas, captured variables
Func<int, int> twice = x => x * 2;
Func<int, int, int> add = (a, b) => a + b;
Action<string> say = s => Console.WriteLine("say: " + s);
Console.WriteLine(twice(21));
Console.WriteLine(add(3, 4));
say("hello");

int total = 0;
Action<int> acc = n => total += n;
for (int i = 1; i <= 10; i++)
    acc(i);
Console.WriteLine($"total {total}");

var makers = new List<Func<int>>();
foreach (int k in new[] { 1, 2, 3 })
    makers.Add(() => k * 100);
for (int j = 0; j < 3; j++)
    makers.Add(() => j);
foreach (var f in makers)
    Console.Write(f() + " ");
Console.WriteLine();

Func<int, Func<int, int>> adder = a => b => a + b;
var add5 = adder(5);
Console.WriteLine(add5(10));

// a counter made by a method: each has its own variable
var c1 = Counter.Make(10);
var c2 = Counter.Make(100);
Console.WriteLine($"{c1()} {c1()} {c2()} {c1()} {c2()}");

// functions inside the method, before and after their use
Console.WriteLine(Square(7));
Console.WriteLine(Fact(10));
int calls = 0;
Bump(); Bump(); Bump();
Console.WriteLine($"calls {calls}");
Console.WriteLine(IsEven(10) + " " + IsOdd(7) + " " + IsEven(3));

int Square(int n) => n * n;
int Fact(int n) { return n <= 1 ? 1 : n * Fact(n - 1); }
void Bump() { calls++; }
bool IsEven(int n) => n == 0 || IsOdd(n - 1);
bool IsOdd(int n) => n != 0 && IsEven(n - 1);

// the name of a method as a delegate
Func<int, int> sq = Square;
Console.WriteLine(sq(9));
Action<string> w = Console.WriteLine;
w("through a delegate");
var t = new Tool("T");
Func<string, string> tag = t.Tag;
t = new Tool("other");
Console.WriteLine(tag("x") + " " + Apply(Tool.Upper, "abc"));

static string Apply(Func<string, string> f, string s) => f(s);

// generic methods and classes
Console.WriteLine(Util.Max(3, 9) + " " + Util.Max("pear", "apple") + " " + Util.Max(2.5, 1.5));
int p = 1, q = 2;
Util.Swap(ref p, ref q);
Console.WriteLine($"{p} {q}");
string s1 = "a", s2 = "b";
Util.Swap(ref s1, ref s2);
Console.WriteLine(s1 + s2);
var pair = new Pair<string, int>("age", 42);
Console.WriteLine(pair);
var swapped = pair.Swap();
Console.WriteLine($"{swapped.First} {swapped.Second}");
var box = new Box<Tool>(new Tool("boxed"));
Console.WriteLine(box.Value.Tag("!"));
var st = new MyStack<int>();
for (int i = 0; i < 5; i++)
    st.Push(i * i);
Console.Write(st.Count + ":");
while (st.Count > 0)
    Console.Write(" " + st.Pop());
Console.WriteLine();
var names = new MyStack<string>();
names.Push("x"); names.Push("y");
Console.WriteLine(names.Peek() + names.Count);
Console.WriteLine(Util.Map(new[] { 1, 2, 3 }, x => x * 1.5)[2]);
Console.WriteLine(string.Join(",", Util.Map(new[] { "a", "bb", "ccc" }, x => x.Length.ToString())));
Console.WriteLine(Util.Count(new List<int> { 5, 6, 7, 8 }, x => x % 2 == 0));

// named and default arguments, params
Console.WriteLine(Fmt.Line("a"));
Console.WriteLine(Fmt.Line("a", 3));
Console.WriteLine(Fmt.Line("a", sep: '+'));
Console.WriteLine(Fmt.Line(sep: '=', text: "b", width: 4));
Console.WriteLine(Fmt.Sum() + " " + Fmt.Sum(1) + " " + Fmt.Sum(1, 2, 3) + " " + Fmt.Sum(new[] { 4, 5 }));
Console.WriteLine(Fmt.Join("-", "x", "y", "z"));

// extension methods
Console.WriteLine("hello".Shout() + " " + 5.Squared() + " " + "abc".Repeat(2));
Console.WriteLine(new[] { 3, 1, 2 }.Largest());

// a delegate type of one's own, a delegate in a field
Compare<int> desc = (a, b) => b - a;
Console.WriteLine(desc(1, 2));
var btn = new Button();
btn.Click = () => Console.WriteLine("clicked");
btn.Press();
btn.Press();
btn.Click = null;
btn.Press();
Console.WriteLine(btn.Presses);

delegate int Compare<T>(T a, T b);

class Button
{
    public Action? Click;
    public int Presses;
    public void Press()
    {
        Presses++;
        Click?.Invoke();
    }
}

static class Counter
{
    public static Func<int> Make(int start)
    {
        int n = start;
        return () => n++;
    }
}

class Tool
{
    string name;
    public Tool(string name) { this.name = name; }
    public string Tag(string s) => name + ":" + s;
    public static string Upper(string s) => s.ToUpper();
}

static class Util
{
    public static T Max<T>(T a, T b) where T : IComparable<T> => a.CompareTo(b) > 0 ? a : b;
    public static void Swap<T>(ref T a, ref T b) { T t = a; a = b; b = t; }
    public static R[] Map<T, R>(T[] items, Func<T, R> f)
    {
        var r = new R[items.Length];
        for (int i = 0; i < items.Length; i++)
            r[i] = f(items[i]);
        return r;
    }
    public static int Count<T>(List<T> items, Func<T, bool> test)
    {
        int n = 0;
        foreach (var x in items)
            if (test(x))
                n++;
        return n;
    }
}

class Pair<A, B>
{
    public A First { get; }
    public B Second { get; }
    public Pair(A a, B b) { First = a; Second = b; }
    public Pair<B, A> Swap() => new Pair<B, A>(Second, First);
    public override string ToString() => $"({First}, {Second})";
}

class Box<T> where T : class
{
    public T Value;
    public Box(T v) { Value = v; }
}

class MyStack<T>
{
    T[] items = new T[2];
    int n;
    public int Count => n;
    public void Push(T x)
    {
        if (n == items.Length)
        {
            var bigger = new T[n * 2];
            for (int i = 0; i < n; i++)
                bigger[i] = items[i];
            items = bigger;
        }
        items[n++] = x;
    }
    public T Pop() => items[--n];
    public T Peek() => items[n - 1];
}

static class Fmt
{
    public static string Line(string text, int width = 2, char sep = '-')
        => new string(sep, width) + text + new string(sep, width);
    public static int Sum(params int[] xs)
    {
        int s = 0;
        foreach (int x in xs)
            s += x;
        return s;
    }
    public static string Join(string sep, params string[] parts) => string.Join(sep, parts);
}

static class Ext
{
    public static string Shout(this string s) => s.ToUpper() + "!";
    public static int Squared(this int n) => n * n;
    public static string Repeat(this string s, int n)
    {
        string r = "";
        for (int i = 0; i < n; i++)
            r += s;
        return r;
    }
    public static int Largest(this int[] xs)
    {
        int m = xs[0];
        foreach (int x in xs)
            if (x > m)
                m = x;
        return m;
    }
}
