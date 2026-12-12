// Shapes.cs - a library for tests/cs/usings.cs: two namespaces, classes that inherit, an enum, a generic
// class, an extension method and a generic one; it uses another library itself
using System;
using System.Collections.Generic;
using System.Text;
using Units;

namespace Shapes
{
    public enum Kind { Round, Square }

    public abstract class Shape
    {
        public abstract int Area();                 // in square mm
        public abstract Kind Kind { get; }
        public override string ToString() => GetType().Name + " " + Area();
    }

    public class Circle : Shape
    {
        int r;
        public Circle(int cm) { r = Length.FromCm(cm); }
        public override int Area() => 314 * r * r / 100;
        public override Kind Kind => Kind.Round;
    }

    public class Rect : Shape
    {
        int w, h;
        public Rect(int wcm, int hcm) { w = Length.FromCm(wcm); h = Length.FromCm(hcm); }
        public override int Area() => w * h;
        public override Kind Kind => Kind.Square;
    }

    public static class ShapeTools
    {
        public const int Sides = 4;
        public static int Made;

        public static int TotalArea(this List<Shape> shapes)
        {
            int sum = 0;
            foreach (Shape s in shapes)
                sum += s.Area();
            return sum;
        }

        public static T Largest<T>(List<T> shapes) where T : Shape
        {
            T best = shapes[0];
            foreach (T s in shapes)
                if (s.Area() > best.Area())
                    best = s;
            return best;
        }

        public static string Describe(Shape s)
        {
            Made++;
            var sb = new StringBuilder();
            sb.Append(s.Kind == Kind.Round ? "round " : "square ").Append(Length.Show(s.Area()));
            return sb.ToString();
        }
    }

    public class Tray<T>
    {
        List<T> items = new List<T>();
        public void Put(T item) { items.Add(item); }
        public int Count => items.Count;
        public T this[int i] => items[i];
    }
}

namespace Shapes.Solid
{
    public class Cube
    {
        public int Side;
        public Cube(int cm) { Side = Length.FromCm(cm); }
        public int Volume() => Side * Side * Side;
        public Shapes.Rect Face() => new Shapes.Rect(Side / 10, Side / 10);
    }
}
