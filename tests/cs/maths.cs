// maths.cs - Math: the functions worked out with series, to the digits they are good for
// pages: 28
using System;

class Maths
{
    static void Main()
    {
        double x = 0.7;
        Console.WriteLine($"{Math.Sin(x):F12} {Math.Cos(x):F12} {Math.Tan(x):F12} {Math.Atan(x):F12}");
        Console.WriteLine($"{Math.Exp(x):F12} {Math.Log(x):F12} {Math.Log10(1000):F12} {Math.Log2(1024):F10}");
        Console.WriteLine($"{Math.Pow(2, 10)} {Math.Pow(1.5, 3)} {Math.Pow(10, -2)} {Math.Pow(2, 0.5):F12} {Math.Pow(9, 0.5):F10}");
        Console.WriteLine($"{Math.Sin(100):F10} {Math.Cos(-3):F10} {Math.Atan2(1, -1):F12} {Math.Atan2(-2, 3):F12}");
        Console.WriteLine($"{Math.Asin(0.5):F12} {Math.Acos(0.5):F12} {Math.Cbrt(27):F12} {Math.Exp(50):F4}");
        Console.WriteLine($"{Math.Atan(5):F12} {Math.Atan(-0.3):F12} {Math.Log(1e100):F9} {Math.Sin(Math.PI / 6):F12}");
        float f = 2f;
        Console.WriteLine($"{MathF.Sqrt(f)} {MathF.Abs(-f)} {Math.Pow(1.0001, 10000):F9} {Math.Exp(1) - Math.E:F12}");
        Console.WriteLine($"{Math.Sign(-2.5)} {Math.Sign(7)} {Math.Sign(0L)} {Math.Exp(-5):F12} {Math.Sqrt(-1)} {Math.Log(0)}");
        double sum = 0;
        for (int i = 1; i <= 20; i++)
            sum += Math.Sin(i * 0.25) * Math.Cos(i * 0.5) + Math.Sqrt(i);
        Console.WriteLine($"{sum:F9} {Math.Pow(2, -1074)} {Math.Pow(-8, 1.0 / 3)} {Math.Pow(0, 5)} {Math.Pow(5, 0)}");
    }
}
