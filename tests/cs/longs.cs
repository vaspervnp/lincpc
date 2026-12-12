// longs.cs - long and ulong: 64 bits on a machine of 8
// pages: 28
using System;
using System.Collections.Generic;

class Longs
{
    static long total;
    long held = 5_000_000_000;
    public long Held { get { return held; } set { held = value; } }
    public ulong Bits { get; set; } = 0xFFFF_0000_FFFF_0000;

    static long Factorial(int n) => n <= 1 ? 1 : n * Factorial(n - 1);

    static long Fib(int n)
    {
        long a = 0, b = 1;
        for (int i = 0; i < n; i++)
        {
            long t = a + b;
            a = b;
            b = t;
        }
        return a;
    }

    static ulong Hash(string s)
    {
        ulong h = 14695981039346656037;
        foreach (char c in s)
        {
            h ^= c;
            h *= 1099511628211;
        }
        return h;
    }

    static void Swap(ref long x, ref long y)
    {
        long t = x;
        x = y;
        y = t;
    }

    static bool Split(long v, out long high, out long low)
    {
        high = v >> 32;
        low = v & 0xFFFFFFFF;
        return high != 0;
    }

    static long Gcd(long a, long b)
    {
        while (b != 0)
        {
            long t = a % b;
            a = b;
            b = t;
        }
        return a;
    }

    static int mark;
    static int Step(int by) { mark = mark * 10 + by; return mark; }

    static void Main()
    {
        long a = 123456789012345;
        long b = -987654321;
        int i = 100000;
        uint u = 4000000000;
        Console.WriteLine($"{a + b} {a - b} {a * 1000} {a / b} {a % b}");
        Console.WriteLine($"{i * (long)i} {(long)i * i * i} {u + i} {u * 2L} {-u}");
        Console.WriteLine($"{long.MaxValue} {long.MinValue} {ulong.MaxValue} {int.MaxValue + 1L}");
        Console.WriteLine($"{a << 10} {a >> 7} {b >> 3} {(ulong)b >> 60} {~a} {a & 0xFFFF} {a | 1} {a ^ b}");
        Console.WriteLine($"{a > b} {a < b} {a == a + 0} {a != b} {b >= -987654321} {(ulong)a <= 5UL}");
        Console.WriteLine($"{Factorial(20)} {Fib(90)} {Hash("LinCPC")} {Gcd(1071L * 1000003, 462L * 1000003)}");

        long x = 1, y = 2;
        Swap(ref x, ref y);
        x += 40;
        x *= x;
        y -= 10000000000;
        x++;
        --y;
        long z = x++ + y--;
        Console.WriteLine($"{x} {y} {z}");
        Split(a, out long hi, out long lo);
        Console.WriteLine($"{hi} {lo} {hi * 4294967296 + lo == a}");

        int back = (int)a;
        short s = (short)a;
        byte by = (byte)b;
        uint ub = (uint)b;
        long fromInt = i, fromShort = s, fromByte = by, fromUint = ub, fromChar = 'A';
        Console.WriteLine($"{back} {s} {by} {ub} {fromInt} {fromShort} {fromByte} {fromUint} {fromChar}");

        var o = new Longs();
        o.Held += 5;
        o.Held++;
        o.Bits >>= 4;
        total = o.Held * 3;
        total -= 1;
        Console.WriteLine($"{o.Held} {o.Bits} {o.Bits:X} {total} {total:X16} {b:X} {a:D20} {15L:X4}");

        long[] arr = new long[5];
        for (int k = 0; k < arr.Length; k++)
            arr[k] = (long)1 << (k * 15);
        arr[2] += arr[4];
        arr[3]++;
        long sum = 0;
        foreach (long v in arr)
            sum += v;
        var list = new List<long> { 5, 10000000000, -3 };
        list.Add(sum);
        list.Insert(1, a);
        list[0] *= 2;
        Console.WriteLine($"{sum} {arr.Length} {list.Count} {list[1]} {list[0]} {list.IndexOf(-3)}");
        Console.WriteLine(list.Contains(10000000000) + " " + list.Contains(7) + " " + list[4].ToString());

        Console.WriteLine($"{long.Parse("-9223372036854775808")} {long.TryParse("12x", out long bad)} {bad}");
        Console.WriteLine($"{ulong.Parse("18446744073709551615")} {long.TryParse(" 77 ", out long good)} {good}");
        Console.WriteLine($"{Math.Abs(b)} {Math.Max(a, b)} {Math.Min(a, 5)} {a.CompareTo(b)} {b.CompareTo(a)}");
        Console.WriteLine($"{a / 7} {a % 7} {a / 100000} {a % 100000} {long.MinValue / 3} {-a / 1000000007}");
        Console.WriteLine($"{ulong.MaxValue / 3} {ulong.MaxValue % 1000} {ulong.MaxValue / 10000000000}");
        Console.WriteLine((a > 0 ? a : b) + " " + (5 > 6 ? 1L : 2L) + " " + (long)(i * 3) + " " + a.ToString());
        sbyte sb = -100;
        sb -= 100;
        sbyte sc = unchecked((sbyte)200);
        sb++;
        Console.WriteLine($"{sb} {sc} {sbyte.MinValue} {(sbyte)(sc * 3)} {sb + sc}");

        // with a long every operator is a call of the runtime: its two sides still go left to right
        long first = 5;
        first = first * 31 + Step(1) + Step(2) + Step(3);
        long later = Step(4) + first * Step(5) - Step(6);
        Console.WriteLine($"{first} {later} {Step(7) + first > Step(8) + later} {(first << Step(1)) / Step(2)} {mark}");

        // division by what does not fit in 16 bits
        long big = 1234567890123456789, mid = 9876543210;
        ulong top = 18446744073709551615, half = 9223372036854775809;
        Console.WriteLine($"{big / mid} {big % mid} {big / 2147483647} {big % 2147483647} {-big / mid} {-big % mid} {mid / big}");
        Console.WriteLine($"{top / half} {top % half} {top / 4294967296} {top % 4294967297} {half / 10000000000} " +
                          $"{long.MinValue / 123456789012} {long.MinValue % 123456789012} {big / big} {(big - 1) / big}");
        long mix = 0, shifty = 88172645463325252;
        for (int turn = 0; turn < 40; turn++)
        {
            shifty ^= shifty << 13; shifty ^= shifty >> 7; shifty ^= shifty << 17;
            long under = (shifty >> turn) | 65536;
            ulong us = (ulong)shifty, uunder = (ulong)under | 1;
            mix = mix * 31 + shifty / under + shifty % under + (long)(us / uunder) + (long)(us % uunder);
        }
        Console.WriteLine(mix);
    }
}
