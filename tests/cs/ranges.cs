// ranges.cs - int variables that lcs keeps in 16 bits where it can prove they stay there
// (tools/cs/ranges.py), and the ones it must not: every line is what .NET says.
using System;

byte[] bs = { 0, 1, 127, 128, 200, 255 };
short[] ss = { -32768, -1, 0, 1, 32767 };

// counters that pass 32767: kept in 32 bits
int count = 0;
for (int i = 32700; i < 32800; i++)
    count += i & 1;
Console.WriteLine($"past 32767: {count}");
long total = 0;
for (int i = 0; i <= 33000; i += 1000)
    total += i;
Console.WriteLine($"steps of 1000: {total}");

// bytes and shorts: their sums fit, their products and some differences do not
int lo = 0, hi = 0;
for (int i = 0; i < bs.Length; i++)
    for (int j = 0; j < bs.Length; j++)
    {
        int d = bs[i] - bs[j];
        int p = bs[i] * bs[j] * 2;
        lo = Math.Min(lo, d);
        hi = Math.Max(hi, p);
    }
Console.WriteLine($"bytes: {lo} {hi}");
int sum = ss[4] + ss[4];
int neg = -ss[0];
int quo = ss[0] / -1;
int rem = ss[0] % 7;
Console.WriteLine($"shorts: {sum} {neg} {quo} {rem}");

// a variable in 16 bits, and what it makes beyond them
int dx = bs[5] - bs[0];
dx *= 3;
int sq = dx * dx + dx * dx;
Console.WriteLine($"squares: {dx} {sq} {dx * dx > 500000} {dx * 200}");

// it grows until it leaves 16 bits
int pw = 1;
while (pw < 100000)
    pw *= 2;
int down = 5;
while (down != 0)
    down--;
Console.WriteLine($"grows: {pw} {down}");

// shifts
int sh = bs[5] << 8;
int sh2 = (bs[4] << 7) >> 3;
int sh3 = ss[0] >> 4;
Console.WriteLine($"shifts: {sh} {sh2} {sh3} {~ss[2]} {-(ss[3] - 2)}");

// effects in conditions and other places that run only sometimes
int k = 0, m = 0;
for (int i = 0; i < 20; i++)
    if (k++ < 10 && (m += 3) > 0)
        m++;
int? none = null;
int took = 7;
int got = none ?? (took = took * 1000);
int sw = 0;
switch (k % 3)
{
    case 0: sw = 30000; break;
    case 1: sw = 30000 * 2; break;
    default: sw = -5; break;
}
int caught = 1;
try
{
    caught = 30000;
    caught += bs[9];
}
catch (IndexOutOfRangeException)
{
    caught += 3000;
}
Console.WriteLine($"sometimes: {k} {m} {got} {took} {sw} {caught}");

// a bound that comes from outside: anything
Console.WriteLine($"outside: {Upto(40000)} {Upto(10)} {Budget(4)}");

// ternaries, chars, unsigned and long beside them
char c = 'a';
int ch = c + 25;
uint u = 4000000000;
int small = bs[2];
long big = 5000000000;
Console.WriteLine($"mixed: {(ch > 100 ? ch : -ch)} {small < u} {small + u} {small * big} {(char)ch}");

// an enum and a byte as ints, and what is worked out from them; / and % of small numbers; shifts by a
// count in a variable (16 bits where the result fits, 32 where it does not)
int bits = 0, divs = 0, mods = 0;
byte[] row = { 1, 2, 4, 8, 16, 32, 64, 128, 255, 0 };
foreach (Hue h in new[] { Hue.Red, Hue.Blue, Hue.Far })
{
    int i = (int)h;
    bits += (row[i >> 3 & 7] >> (i & 7)) & 1;
    bits += (int)h >> 2;
}
for (int q = 0; q < 40; q++)
{
    divs += q / 20 * 1000 + q / 7;
    mods += q % 20 + q % 7 * 100;
}
int top = 32767, one = 1, seven = 7;
Console.WriteLine($"converted: {bits} {divs} {mods} {top / one} {top % seven} {-top / seven} {-top % seven}");
int shs = 0;
for (int n = 0; n < 16; n++)
    shs += (row[8] >> n) + (row[7] << n) / 3;
int wide = 0;
for (int n = 8; n < 16; n++)
    wide += (row[8] << n) >> 4;
Console.WriteLine($"shifted: {shs} {wide} {(byte)(row[8] << 4)} {1 << seven + 8}");

// casts to 16 bits and fewer of int arithmetic: worked out in 16 bits (plan item 69), the numbers
// leaving 16 bits on the way or not
int huge = 100000, odd = -70001;
short[] keep = { 30000, -30000, 12345, 0 };
Sums.A = 30000;
Sums.B = 25000;
short s1 = (short)(Sums.A + Sums.B), s2 = (short)(Sums.A * 3 - huge), s3 = (short)(-Sums.A - Sums.B);
ushort u1 = (ushort)(odd * 7 + huge), u2 = (ushort)~huge, u3 = (ushort)(huge << 3);
byte b1 = (byte)(huge + 77), b2 = (byte)(odd * odd), b3 = (byte)(keep[1] ^ huge | 5);
sbyte y1 = (sbyte)(huge + 200), y2 = (sbyte)(odd & 0xFFF);
Console.WriteLine($"cast: {s1} {s2} {s3} {u1} {u2} {u3} {b1} {b2} {b3} {y1} {y2}");
for (int q = 0; q < 4; q++)
    keep[q] = (short)(keep[q] * 3 + Sums.Next() + (q << 14));
Console.WriteLine($"kept: {keep[0]} {keep[1]} {keep[2]} {keep[3]} {Sums.A}");
Sums.A = (short)(Sums.A + Sums.Next() * 2);         // (the field is read before Next changes it)
Console.WriteLine($"order: {Sums.A} {(short)(Sums.Next() - Sums.A)} {(short)(huge >> 2)} {(short)(huge / 3)}");

int Upto(int n)
{
    int last = 0;
    for (int i = 0; i < n; i++)
        last = i;
    return last;
}

int Budget(int b)
{
    int budget = 4, used = 0;
    for (int i = 0; i < 10; i++)
    {
        if (budget == 0)
            continue;
        budget--;
        used += b;
    }
    return used * budget + used;
}

enum Hue { Red = 3, Blue = 12, Far = 300 }

static class Sums
{
    public static short A, B;
    public static int Next() { A += 1000; return A; }
}
