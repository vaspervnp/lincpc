// doubles.cs - double and float: IEEE 754 arithmetic done by hand, bit for bit what a PC gives
// pages: 32
using System;
using System.Collections.Generic;

class Doubles
{
    static double seed = 0.5;
    double mass = 1.5;
    public double Mass { get => mass; set => mass = value; }
    public float Speed { get; set; } = 2.5f;

    static string Hex(double d) => BitConverter.DoubleToInt64Bits(d).ToString("X16");

    static double Next()                // numbers all over the range, from a recurrence a PC repeats exactly
    {
        seed = seed * 3.9999 * (1.0 - seed);
        return seed;
    }

    static double Mean(double[] xs)
    {
        double sum = 0;
        foreach (double x in xs)
            sum += x;
        return sum / xs.Length;
    }

    static double Root(double x)        // Newton's method
    {
        double r = x / 2;
        for (int i = 0; i < 30; i++)
            r = (r + x / r) / 2;
        return r;
    }

    static bool Halve(ref double x, out double half)
    {
        half = x / 2;
        x += 1;
        return half > 1;
    }

    static void Main()
    {
        double a = 0.1, b = 0.2;
        int n = 7;
        long big = 9007199254740993;
        Console.WriteLine($"{a + b} {a * b} {a - b} {a / b} {1.0 / 3} {n / 2.0} {n / 2}");
        Console.WriteLine($"{a + b == 0.3} {a + b > 0.3} {a < b} {a >= b} {a != b} {-a} {-(a - a)}");
        Console.WriteLine($"{1e15} {1e16} {1e17} {123456789.125} {0.0001} {0.00001} {-2.5e-10} {1e300 * 1e10}");
        Console.WriteLine($"{(double)big} {(double)n} {(double)-3L} {(double)4000000000u} {(float)big} {12345678.9}");
        double x = 1234.5678;
        Console.WriteLine($"{(int)x} {(long)-x} {(byte)x} {(uint)x} {(float)x} {(int)3.99} {(int)-3.99}");

        // four hundred results, added up as bits: one wrong bit anywhere changes the two numbers
        ulong mix = 0;
        double total = 0;
        for (int i = 0; i < 100; i++)
        {
            double p = Next() * 1000 - 500, q = Next() + 0.001;
            double r1 = p + q, r2 = p - q, r3 = p * q, r4 = p / q;
            mix = mix * 31 + (ulong)BitConverter.DoubleToInt64Bits(r1) + (ulong)BitConverter.DoubleToInt64Bits(r2) * 3
                + (ulong)BitConverter.DoubleToInt64Bits(r3) * 5 + (ulong)BitConverter.DoubleToInt64Bits(r4) * 7;
            total += r1 + r2 + r3 + r4;
        }
        Console.WriteLine($"{mix:X16} {total} {Hex(total)} {seed}");

        Console.WriteLine($"{Math.Sqrt(2)} {Math.Sqrt(1e10)} {Root(2)} {Math.Sqrt(0.0001)} {Hex(Math.Sqrt(3))}");
        Console.WriteLine($"{Math.Floor(-2.5)} {Math.Ceiling(2.1)} {Math.Truncate(-7.9)} {Math.Round(2.5)} " +
                          $"{Math.Round(3.5)} {Math.Round(3.14159, 2)} {Math.Round(-0.5)} {Math.Floor(1e20)}");
        Console.WriteLine($"{Math.Abs(-x)} {Math.Max(a, b)} {Math.Min(a, 5)} {Math.Abs(-2.5f)} {a.CompareTo(b)}");
        Console.WriteLine($"{x:F2} {x:F0} {2.5:F0} {3.5:F0} {0.125:F2} {-0.001:F2} {1234567.891:N2} {n:F2} {a:F20}");
        Console.WriteLine($"{7.0 % 2.5} {-7.5 % 2} {1e20 % 3} {5.5f % 2f} {x % 0.1}");

        float f = 0.1f, g = 3;
        float h = f * g + 1f / g;
        Console.WriteLine($"{f + 0.2f} {h} {(double)f} {f * g == 0.3f} {1e10f} {16777217f} {g / 7} {(int)(h * 100)}");
        Console.WriteLine($"{f + 1} {f + 1.0} {g * n} {(float)a} {float.MaxValue} {1f / 3 + 1L}");

        var o = new Doubles();
        o.Mass *= 2;
        o.Mass += 0.25;
        o.Speed++;
        o.Speed /= 4;
        double[] xs = { 1.5, 2.5, 4, -0.25 };
        xs[2] += 0.5;
        xs[3]--;
        var list = new List<double> { 1.5, 2.25 };
        list.Add(Mean(xs));
        list[0] /= 4;
        double y = 3;
        bool more = Halve(ref y, out double half);
        Console.WriteLine($"{o.Mass} {o.Speed} {Mean(xs)} {list[0]} {list[2]} {list.Count} {y} {half} {more}");

        Console.WriteLine($"{double.Parse("3.25e2")} {double.Parse("-0.1")} {double.Parse("1e-320")} " +
                          $"{double.TryParse("12x", out double bad)} {bad} {float.Parse("0.3")} {double.Parse("1,234.5")}");
        Console.WriteLine($"{double.Parse("179769313486231570000000000000000000000000000000000000000e250")} " +
                          $"{double.Parse("4.9e-324")} {double.Parse(".5")} {double.Parse("  7  ")}");
        double zero = 0, inf = 1 / zero, nan = zero / zero, nan2 = nan, e30 = 1e30;
        Console.WriteLine($"{inf} {-inf} {nan} {nan == nan2} {nan != nan2} {inf > 1e308} {double.IsNaN(nan)} " +
                          $"{double.IsInfinity(inf)} {inf - inf} {1 / inf} {-1 / inf}");
        Console.WriteLine($"{double.MaxValue} {double.Epsilon} {double.MinValue} {(long)e30} {(int)e30} {(uint)-e30}");
        double tiny = 1e-310, sum = 0;
        for (int i = 0; i < 10; i++) sum += 0.1;
        Console.WriteLine($"{tiny} {tiny * 0.001} {tiny / 1e10} {sum} {sum == 1.0} {Math.PI} {Math.E:F5}");
        seed = 0.5;                     // the two sides of an operator, left to right
        double left = Next() - Next() * 2, right = Next() / (Next() + 1);
        Console.WriteLine($"{left} {right} {Next() < Next()} {seed}");
    }
}
