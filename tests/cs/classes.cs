// classes.cs - classes, inheritance, virtual methods, properties, enums
enum Color { Red, Green = 5, Blue }

abstract class Shape
{
    static int made;
    protected string name;
    public Color Color { get; set; } = Color.Green;
    public int Id { get; }
    public static int Made => made;

    protected Shape(string name)
    {
        this.name = name;
        Id = ++made;
    }

    public abstract int Area();
    public virtual string Describe() => $"{name} #{Id} ({Color}) area {Area()}";
    public override string ToString() => "Shape:" + name;
}

class Rect : Shape
{
    int w, h;
    public Rect(int w, int h) : base("rect") { this.w = w; this.h = h; }
    public Rect(int side) : this(side, side) { name = "square"; }
    public override int Area() => w * h;
    public int Width { get { return w; } set { w = value < 0 ? 0 : value; } }
}

class Circle : Shape
{
    public int R;
    public Circle(int r) : base("circle") { R = r; Color = Color.Blue; }
    public override int Area() => 314 * R * R / 100;
    public override string Describe() => base.Describe() + ", round";
}

class Counter
{
    int n;
    public int Next() => ++n;
    public Counter Twice() { n *= 2; return this; }
}

class Program
{
    static int Total(Shape[] shapes)
    {
        int t = 0;
        foreach (Shape s in shapes) t += s.Area();
        return t;
    }

    static void Main()
    {
        Shape[] shapes = { new Rect(3, 4), new Circle(10), new Rect(5) { Color = Color.Red } };
        foreach (var s in shapes) Console.WriteLine(s.Describe());
        Console.WriteLine($"{Total(shapes)} in {Shape.Made} shapes; {shapes[0]} {shapes[2]}");
        Rect r = (Rect)shapes[0];
        r.Width = -5;
        r.Width += 7;
        Console.WriteLine($"{r.Width} {r.Area()} {shapes[1] is Circle} {shapes[1] is Rect} {shapes[0] as Circle == null}");
        if (shapes[1] is Circle c) Console.WriteLine($"radius {c.R}, {c.Color}, {(int)c.Color}, {Color.Red}");
        var k = new Counter();
        k.Next(); k.Next();
        Console.WriteLine($"{k.Twice().Next()} {k} {new Counter().Next()}");
        Color col = Color.Blue;
        switch (col)
        {
            case Color.Red: Console.WriteLine("red"); break;
            case Color.Green:
            case Color.Blue: Console.WriteLine("green or blue"); break;
            default: Console.WriteLine("?"); break;
        }
        object o = k;
        Console.WriteLine(o is Counter ? "a counter" : "something else");
        Shape first = shapes[0], again = r;
        Console.WriteLine($"{first == again} {first == shapes[1]} {first != null} {(Color)5} {(Color)9}");
    }
}
