// convert.cs - Convert: numbers from text in another base and back, base 64, and what does not fit
// long output
// pages: 40
#nullable disable
using System;

Console.WriteLine($"{Convert.ToInt32("42")} {Convert.ToInt32(2.5)} {Convert.ToInt32(3.5)} {Convert.ToInt32("ff", 16)} {Convert.ToInt32("0x1F", 16)} {Convert.ToInt32("1010", 2)} {Convert.ToInt32("777", 8)}");
Console.WriteLine($"{Convert.ToString(255, 2)} {Convert.ToString(-1, 16)} {Convert.ToString(64, 8)} {Convert.ToDouble("1.25")} {Convert.ToBoolean("true")} {Convert.ToByte("200")} {Convert.ToChar(65)}");
for (int n = 0; n < 5; n++)
{
    var bytes = new byte[n];
    for (int i = 0; i < n; i++)
        bytes[i] = (byte)(250 + i * 3);
    string b64 = Convert.ToBase64String(bytes);
    Console.Write($"[{b64}] {Convert.ToHexString(Convert.FromBase64String(b64))} ");
}
Console.WriteLine();
foreach (string s in new[] { "abc", "a*c=", "=abc" })
    try { Convert.FromBase64String(s); Console.WriteLine("taken: " + s); }
    catch (FormatException) { Console.Write("refused "); }
Console.WriteLine(Convert.FromHexString("00ff10")[1]);
foreach (string s in new[] { "true", "False", " TRUE ", "yes", null })
    Console.Write($"{bool.TryParse(s, out bool b)}/{b} ");
Console.WriteLine();
try { bool.Parse("no"); } catch (FormatException e) { Console.WriteLine(e.Message); }
try { Convert.ToInt32(3e9); } catch (OverflowException) { Console.Write("too large "); }
try { Convert.ToInt32(1L << 40); } catch (OverflowException) { Console.Write("too large "); }
try { Convert.ToByte(256); } catch (OverflowException) { Console.Write("too large "); }
try { Convert.ToInt32("1ffffffff", 16); } catch (OverflowException) { Console.Write("too large "); }
try { Convert.ToInt32("12", 2); } catch (FormatException) { Console.Write("no digit "); }
try { Convert.ToString(5, 7); } catch (ArgumentException e) { Console.WriteLine(e.Message); }
Console.WriteLine($"{Convert.ToInt32(null)} {Convert.ToInt32(true)} {Convert.ToInt32('A')} {Convert.ToInt64("12345678901")} {Convert.ToInt64(-2.5)} {Convert.ToDouble(3)} {Convert.ToDecimal("1.50")} {Convert.ToBoolean(0)} {Convert.ToString(1.5)} {Convert.ToString(true)} {Convert.ToString('x')}");
