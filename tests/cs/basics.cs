// basics.cs - numbers, operators, loops. An int has 32 bits here as in .NET.
class Basics
{
    static int Gcd(int a, int b)
    {
        while (b != 0)
        {
            int t = a % b;
            a = b;
            b = t;
        }
        return a;
    }

    static int Fib(int n) => n < 2 ? n : Fib(n - 1) + Fib(n - 2);

    static bool IsPrime(int n)
    {
        if (n < 2) return false;
        for (int d = 2; d * d <= n; d++)
            if (n % d == 0) return false;
        return true;
    }

    static void Main()
    {
        int a = 100000, b = 70000;
        Console.WriteLine(a * b);
        Console.WriteLine(a + b);
        Console.WriteLine($"{a / 7} {a % 7} {-a / 7} {-a % 7} {a / -7} {a % -7}");
        Console.WriteLine($"{Gcd(1071, 462)} {Gcd(123456, 7890)} {Fib(20)}");
        int count = 0, sum = 0;
        for (int i = 0; i < 2000; i++)
            if (IsPrime(i)) { count++; sum += i; }
        Console.WriteLine($"{count} primes below 2000, their sum {sum}");
        uint u = 4000000000;
        u += 500000000;
        Console.WriteLine(u);
        byte small = 250;
        small += 10;
        short s = 32767;
        s++;
        ushort us = 65535;
        us++;
        Console.WriteLine($"{small} {s} {us}");
        Console.WriteLine($"{1 << 20} {-1 >> 4} {0xFF & 0x3C} {5 | 8} {6 ^ 3} {~7} {a << 20} {u >> 3}");
        Console.WriteLine($"{int.MaxValue} {int.MinValue} {a > b} {a == b} {!(a < b)} {a >= b && b > 0 || a < 0}");
        char c = 'A';
        c++;
        int code = c + 1;
        int v300 = 300, v40000 = 40000, minus = -1;
        Console.WriteLine($"{c} {code} {(char)code} {'a' < 'b'} {(int)'z'} {(byte)v300} {(short)v40000} {(uint)minus}");
        int x = 7;
        x *= x; x -= 9; x /= 3; x %= 10; x <<= 3; x >>= 1; x |= 1; x &= 0xFD; x ^= 0x10;
        Console.WriteLine(x);
        int n = 27, steps = 0;
        do { n = n % 2 == 0 ? n / 2 : 3 * n + 1; steps++; } while (n != 1);
        Console.WriteLine($"Collatz from 27: {steps} steps");
        int big = int.MaxValue;
        big++;
        const int Dozen = 12;
        Console.WriteLine($"{big} {Dozen * Dozen} {Math.Abs(-5)} {Math.Max(a, b)} {Math.Min(3, -3)} {7.CompareTo(9)}");
        int i2 = 5;
        int j2 = i2++ + ++i2;
        Console.WriteLine($"{i2} {j2} {i2-- - --i2} {i2}");
        for (int i = 10, j = 0; i > j; i -= 3, j++)
            Console.Write($"{i}-{j} ");
        Console.WriteLine();
    }
}
