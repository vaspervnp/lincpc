// A program that is larger than a bank: cc makes several parts of it (plan item 217).
using System;
using System.Collections.Generic;
using System.Text;

interface IShape { int Area(); string Name { get; } }

abstract class Base : IShape
{
    protected int w;
    static int made = 0;
    protected Base(int w) { this.w = w; made++; }
    public abstract int Area();
    public virtual string Name { get { return "shape"; } }
    public static int Made() { return made; }
}
class Square : Base
{
    public Square(int w) : base(w) { }
    public override int Area() { return w * w; }
    public override string Name { get { return "square"; } }
}
class Strip : Base
{
    int h;
    public Strip(int w, int h) : base(w) { this.h = h; }
    public override int Area() { return w * h; }
}

class Node { public int Key; public Node? Left, Right; public Node(int k) { Key = k; } }

class Tree
{
    Node? root;
    int count;
    public void Add(int k)
    {
        if (root == null) { root = new Node(k); count = 1; return; }
        Node n = root;
        while (true)
        {
            if (k == n.Key) return;
            if (k < n.Key)
            {
                if (n.Left == null) { n.Left = new Node(k); break; }
                n = n.Left;
            }
            else
            {
                if (n.Right == null) { n.Right = new Node(k); break; }
                n = n.Right;
            }
        }
        count++;
    }
    static void Walk(Node? n, List<int> to)
    {
        if (n == null) return;
        Walk(n.Left, to);
        to.Add(n.Key);
        Walk(n.Right, to);
    }
    public List<int> Sorted() { var l = new List<int>(); Walk(root, l); return l; }
    public int Count { get { return count; } }
    static int Deep(Node? n) { return n == null ? 0 : 1 + Math.Max(Deep(n.Left), Deep(n.Right)); }
    public int Depth() { return Deep(root); }
}

class Calc                      // sums with brackets: 2*(3+4)-5
{
    string s;
    int at;
    public Calc(string text) { s = text; }
    char Now() { while (at < s.Length && s[at] == ' ') at++; return at < s.Length ? s[at] : '\0'; }
    int Atom()
    {
        char c = Now();
        if (c == '(') { at++; int v = Sum(); if (Now() == ')') at++; return v; }
        if (c == '-') { at++; return -Atom(); }
        int n = 0;
        while (at < s.Length && char.IsDigit(s[at])) { n = n * 10 + (s[at] - '0'); at++; }
        return n;
    }
    int Product()
    {
        int v = Atom();
        while (true)
        {
            char c = Now();
            if (c == '*') { at++; v *= Atom(); }
            else if (c == '/') { at++; v /= Atom(); }
            else if (c == '%') { at++; v %= Atom(); }
            else return v;
        }
    }
    int Sum()
    {
        int v = Product();
        while (true)
        {
            char c = Now();
            if (c == '+') { at++; v += Product(); }
            else if (c == '-') { at++; v -= Product(); }
            else return v;
        }
    }
    public static int Of(string text) { return new Calc(text).Sum(); }
}

static class Sorting
{
    public static void Bubble(int[] a)
    {
        for (int i = 0; i < a.Length; i++)
            for (int j = 0; j + 1 < a.Length - i; j++)
                if (a[j] > a[j + 1]) { int t = a[j]; a[j] = a[j + 1]; a[j + 1] = t; }
    }
    public static void Quick(int[] a, int lo, int hi)
    {
        int i = lo, j = hi, p = a[(lo + hi) / 2];
        while (i <= j)
        {
            while (a[i] < p) i++;
            while (a[j] > p) j--;
            if (i <= j) { int t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
        }
        if (lo < j) Quick(a, lo, j);
        if (i < hi) Quick(a, i, hi);
    }
}

static class Words
{
    public static string Roman(int n)
    {
        int[] v = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
        string[] r = { "M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I" };
        var sb = new StringBuilder();
        for (int i = 0; i < v.Length; i++)
            while (n >= v[i]) { sb.Append(r[i]); n -= v[i]; }
        return sb.ToString();
    }
    public static string Reverse(string s)
    {
        var sb = new StringBuilder();
        for (int i = s.Length - 1; i >= 0; i--) sb.Append(s[i]);
        return sb.ToString();
    }
    public static string Caesar(string s, int by)
    {
        var sb = new StringBuilder();
        foreach (char c in s)
        {
            if (c >= 'a' && c <= 'z') sb.Append((char)('a' + (c - 'a' + by + 26) % 26));
            else sb.Append(c);
        }
        return sb.ToString();
    }
    public static string Day(int d)
    {
        switch (d % 7)
        {
            case 0: return "Monday";
            case 1: return "Tuesday";
            case 2: return "Wednesday";
            case 3: return "Thursday";
            case 4: return "Friday";
            case 5: return "Saturday";
            default: return "Sunday";
        }
    }
}

class Life                      // five by five, a few generations
{
    int[] a = new int[25];
    public Life(string s) { for (int i = 0; i < 25; i++) a[i] = s[i] == '#' ? 1 : 0; }
    int At(int x, int y) { return x < 0 || y < 0 || x > 4 || y > 4 ? 0 : a[y * 5 + x]; }
    public void Step()
    {
        int[] b = new int[25];
        for (int y = 0; y < 5; y++)
            for (int x = 0; x < 5; x++)
            {
                int n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (dx != 0 || dy != 0) n += At(x + dx, y + dy);
                b[y * 5 + x] = n == 3 || (n == 2 && At(x, y) == 1) ? 1 : 0;
            }
        a = b;
    }
    public string Row(int y)
    {
        var sb = new StringBuilder();
        for (int x = 0; x < 5; x++) sb.Append(At(x, y) == 1 ? '#' : '.');
        return sb.ToString();
    }
}

class Program
{
    static int Ackermann(int m, int n)
    {
        if (m == 0) return n + 1;
        if (n == 0) return Ackermann(m - 1, 1);
        return Ackermann(m - 1, Ackermann(m, n - 1));
    }
    static void Main()
    {
        var shapes = new List<IShape>();
        for (int i = 1; i < 5; i++)
        {
            if (i % 2 == 0) shapes.Add(new Strip(i, 10)); else shapes.Add(new Square(i));
        }
        foreach (var s in shapes) Console.Write($"{s.Name} {s.Area()}; ");
        Console.WriteLine($"{Base.Made()} made");

        var t = new Tree();
        int seed = 7;
        for (int i = 0; i < 16; i++) { seed = (seed * 13 + 5) % 97; t.Add(seed); }
        Console.WriteLine($"tree: {t.Count} keys, {t.Depth()} deep: {string.Join(" ", t.Sorted())}");

        string[] sums = { "2*(3+4)-5", "100/7%5", "-(2+3)*-4", "((1))+ 2 * 3" };
        foreach (string e in sums)
            Console.Write($"{e} = {Calc.Of(e)}; ");
        Console.WriteLine(".");

        int[] a = new int[12], b = new int[12];
        for (int i = 0; i < 12; i++) { a[i] = (i * 37 + 11) % 50; b[i] = a[i]; }
        Sorting.Bubble(a);
        Sorting.Quick(b, 0, b.Length - 1);
        bool same = true;
        for (int i = 0; i < 12; i++) if (a[i] != b[i]) same = false;
        Console.WriteLine($"{string.Join(",", a)} {same}");

        int[] years = { 4, 49, 1984, 2026 };
        foreach (int n in years) Console.Write(Words.Roman(n) + " ");
        Console.WriteLine(".");
        string secret = Words.Caesar("hello from the cpc", 3);
        Console.WriteLine($"{secret} / {Words.Caesar(secret, -3)} / {Words.Reverse("abcdef")}");
        for (int d = 0; d < 9; d += 2) Console.Write(Words.Day(d) + " ");
        Console.WriteLine(".");

        var counts = new Dictionary<string, int>();
        foreach (string w in "the cat and the dog and the bird".Split(' '))
        {
            if (counts.ContainsKey(w)) counts[w]++; else counts[w] = 1;
        }
        foreach (string w in "the cat and".Split(' ')) Console.Write($"{w}={counts[w]} ");
        Console.WriteLine(counts.Count);

        var life = new Life(".#...  #...###..........." .Replace(" ", "."));
        for (int g = 0; g < 3; g++) life.Step();
        for (int y = 0; y < 5; y++) Console.Write(life.Row(y) + (y < 4 ? "/" : "\n"));
        Console.WriteLine(Ackermann(2, 3));
        int zero = counts.Count - 5;
        Console.WriteLine(10 / zero);
    }
}
