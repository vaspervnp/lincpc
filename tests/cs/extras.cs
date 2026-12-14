// extras.cs - the corners of the library the other tests do not turn: one call of each
// pages: 48
// long output
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

// List<T>
var nums = new List<int> { 5, 3, 8, 1, 9, 2, 7 };
var evens = nums.FindAll(x => x % 2 == 0);
Console.WriteLine($"{string.Join(",", evens)} {nums.FindLast(x => x < 5)} {nums.TrueForAll(x => x > 0)} {nums.TrueForAll(x => x > 1)}");
var texts = nums.ConvertAll(x => "n" + x);
Console.WriteLine(string.Join(" ", texts) + " " + string.Join(",", nums.GetRange(2, 3)));
nums.InsertRange(1, new[] { 40, 50 });
nums.RemoveRange(4, 2);
Console.WriteLine(string.Join(",", nums));
nums.Sort();
Console.WriteLine($"{nums.BinarySearch(8)} {nums.BinarySearch(6)} {nums.BinarySearch(100)} {nums.BinarySearch(0)}");

// Dictionary, HashSet, Stack, Queue
var ages = new Dictionary<string, int> { ["ann"] = 31, ["bob"] = 25 };
Console.WriteLine($"{ages.TryAdd("cid", 40)} {ages.TryAdd("ann", 1)} {ages.ContainsValue(25)} {ages.ContainsValue(99)} {ages.Count} {ages["ann"]}");
var pair = new KeyValuePair<string, int>("key", 7);
Console.WriteLine($"{pair.Key} {pair.Value}");
var a = new HashSet<int> { 1, 2, 3, 4 };
var b = new HashSet<int> { 3, 4, 5 };
var all = a.ToHashSet();
all.UnionWith(b);
var less = a.ToHashSet();
less.ExceptWith(b);
Console.WriteLine($"{string.Join(",", all)} {string.Join(",", less)} {less.IsSubsetOf(a)} {a.IsSubsetOf(less)} {a.Overlaps(b)} {less.Overlaps(b)}");
var stack = new Stack<string>();
stack.Push("x");
Console.WriteLine($"{stack.TryPeek(out string? top)} {top} {stack.TryPop(out string? got)} {got} {stack.TryPop(out string? none)} {none == null} {stack.TryPeek(out _)}");
var queue = new Queue<int>();
queue.Enqueue(4);
Console.WriteLine($"{queue.TryPeek(out int head)} {head} {queue.TryDequeue(out int first)} {first} {queue.TryDequeue(out int zero)} {zero}");

// arrays
int[] arr = new int[4];
Array.Fill(arr, 7);
Array.Resize(ref arr, 6);
arr[5] = 1;
Console.Write(string.Join(",", arr));
Array.Resize(ref arr, 2);
Console.WriteLine(" " + string.Join(",", arr) + " " + arr.Length);
int[] wiped = { 1, 2, 3, 4, 5 };
Array.Clear(wiped, 1, 3);
Console.Write(string.Join(",", wiped));
Array.Clear(wiped);
string[] names = { "a", "b" };
Array.Clear(names);
Console.WriteLine(" " + string.Join(",", wiped) + " " + (names[0] == null) + (names[1] == null));
try { Array.Clear(wiped, 3, 4); }
catch (IndexOutOfRangeException) { Console.WriteLine("nothing to clear out there"); }

// Copy, Fill and Clear of bytes, chars, shorts and ints (prelude.cs: a memmove, a memset), overlapping too
byte[] bs = { 1, 2, 3, 4, 5, 6, 7, 8 };
Array.Copy(bs, 0, bs, 2, 5);
Console.Write(string.Join(",", bs));
Array.Copy(bs, 3, bs, 1, 4);
Console.Write(" " + string.Join(",", bs));
var bd = new byte[3];
Array.Copy(bs, bd, 3);
Array.Fill(bs, (byte)9, 6, 2);
Console.Write(" " + string.Join(",", bd) + " " + string.Join(",", bs));
Array.Fill(bd, (byte)200);
Array.Clear(bs, 0, 2);
Console.WriteLine(" " + string.Join(",", bd) + " " + bs[0] + bs[1] + bs[2]);
Array.Clear(bd);
char[] cs1 = "abcdef".ToCharArray(), cs2 = new char[4];
Array.Copy(cs1, 2, cs2, 0, 4);
Array.Copy(cs1, cs2, 1);
Array.Fill(cs1, 'z');
Array.Clear(cs1, 0, 1);
Console.Write(new string(cs2) + " " + (int)cs1[0] + cs1[1] + " " + bd[0] + bd[2]);
Array.Clear(cs1);
short[] ss = { -1, 2, -3, 4 }, ss2 = new short[4];
Array.Copy(ss, 1, ss2, 0, 3);
Array.Copy(ss, ss2, 1);
Array.Fill(ss, (short)-7);
Array.Clear(ss, 2, 2);
Console.Write(" " + string.Join(",", ss2) + " " + string.Join(",", ss) + " " + (int)cs1[3]);
Array.Clear(ss);
int[] is1 = { 100000, -2, 3, 70000 }, is2 = new int[5];
Array.Copy(is1, 0, is2, 1, 4);
Array.Copy(is1, is2, 1);
Console.Write(" " + string.Join(",", is2) + " " + ss[0]);
Array.Fill(is1, -70000);
Array.Clear(is1, 1, 2);
Console.WriteLine(" " + string.Join(",", is1));
int[] gs = { 1, 2, 3, 4 };
Array.Fill(gs, 5, 1, 2);
Console.Write(string.Join(",", gs));
try { Array.Copy(bs, 4, bd, 0, 5); }
catch (ArgumentException) { Console.Write(" too long"); }
try { Array.Fill(bs, (byte)1, 7, 2); }
catch (ArgumentOutOfRangeException) { Console.Write(" beyond the end"); }
try { Array.Clear(cs2, 3, 2); }
catch (IndexOutOfRangeException) { Console.WriteLine(" nothing there"); }

// what is added is worked out before the list grows
var grown = new List<int>();
grown.Add(grown.Count + 1);
grown.Add(grown.Count + 1);
grown.Insert(0, grown.Count * 10);
Console.WriteLine(string.Join(",", grown));

// LINQ
int[] xs = { 4, 8, 15, 16, 23, 42 };
int[] ys = { 8, 16, 99 };
Console.WriteLine($"{xs.ElementAt(2)} {string.Join(",", xs.Except(ys))} {string.Join(",", xs.Intersect(ys))} {string.Join(",", xs.Union(ys))}");
Console.WriteLine($"{xs.LastOrDefault(x => x < 10)} {xs.LastOrDefault(x => x > 100)} {xs.Single(x => x > 40)} {xs.SingleOrDefault(x => x > 100)} " +
                  $"{xs.SequenceEqual(ys)} {xs.SequenceEqual(new[] { 4, 8, 15, 16, 23, 42 })}");
Console.WriteLine($"{string.Join(",", xs.TakeWhile(x => x < 16))} {string.Join(",", xs.SkipWhile(x => x < 16))} {xs.Concat(ys).ToHashSet().Count}");
string[] fruit = { "pear", "fig", "banana", "kiwi" };
Console.WriteLine($"{fruit.MinBy(s => s.Length)} {fruit.MaxBy(s => s.Length)}");
try
{
    Console.WriteLine(xs.Single(x => x > 10));
}
catch (InvalidOperationException e)
{
    Console.WriteLine(e.Message);
}

// strings, characters, numbers
string? blank = null;
Console.WriteLine($"{string.IsNullOrWhiteSpace("  ")} {string.IsNullOrWhiteSpace("a")} {string.IsNullOrWhiteSpace(blank)} " +
                  $"{"Hello".Equals("HELLO", StringComparison.OrdinalIgnoreCase)} {"Hello".Equals("HELLO", StringComparison.Ordinal)} " +
                  $"{string.Compare("a", "B", StringComparison.Ordinal) > 0} {string.Compare("a", "B", StringComparison.OrdinalIgnoreCase) < 0}");
Console.WriteLine($"{char.IsLetterOrDigit('x')} {char.IsLetterOrDigit('-')} {char.IsLower('x')} {char.IsLower('X')} {char.IsUpper('X')} {char.IsUpper('3')}");
double nan = double.NaN, same = nan;
Console.WriteLine($"{nan} {double.IsNaN(nan)} {nan == same} {double.PositiveInfinity} {double.NegativeInfinity > 0}");

// text as bytes
string accent = "caf\u00E9 ok";
byte[] u8 = Encoding.UTF8.GetBytes(accent), l1 = Encoding.Latin1.GetBytes(accent), a7 = Encoding.ASCII.GetBytes(accent);
Console.WriteLine($"{u8.Length} {string.Join(",", u8)} / {l1.Length} {l1[3]} / {a7.Length} {a7[3]} / {Encoding.UTF8.GetByteCount(accent)} {Encoding.ASCII.GetByteCount(accent)}");
Console.WriteLine($"{Encoding.UTF8.GetString(u8) == accent} {Encoding.Latin1.GetString(l1) == accent} {Encoding.ASCII.GetString(a7)[3]} " +
                  $"{Encoding.ASCII.GetString(u8, 5, 3)} {Encoding.UTF8.GetString(new byte[] { 104, 105 })} {Encoding.Default.GetBytes("x").Length}");
try
{
    Encoding.ASCII.GetString(u8, 5, 9);
}
catch (ArgumentOutOfRangeException)
{
    Console.WriteLine("out of range");
}

// exceptions
try
{
    throw new ObjectDisposedException("Thing");
}
catch (InvalidOperationException e)
{
    Console.WriteLine(e.GetType().Name + " " + e.Message.Contains("Thing"));
}
try
{
    throw new NotImplementedException();
}
catch (NotImplementedException e)
{
    Console.WriteLine(e.Message);
}
try
{
    Console.WriteLine(File.ReadAllText("nodir/x.txt"));
}
catch (DirectoryNotFoundException e)
{
    Console.WriteLine(e.GetType().Name + " " + e.Message.Contains("nodir/x.txt"));
}

// files and directories
Directory.CreateDirectory("xdir");
Directory.CreateDirectory("xdir/sub");
using (var w = File.CreateText("xdir/a.txt"))
{
    w.WriteLine("one");
    w.Write(2);
}
string was = Directory.GetCurrentDirectory();
Directory.SetCurrentDirectory("xdir");
Console.WriteLine($"{File.ReadAllText("a.txt").Length} {Directory.GetCurrentDirectory() == was + "/xdir"} {Path.GetFullPath("a.txt") == was + "/xdir/a.txt"} " +
                  $"{Directory.GetDirectories(".").Length} {Path.GetFileName(Directory.GetDirectories(".")[0])}");
Directory.SetCurrentDirectory(was);
File.Delete("xdir/a.txt");
Directory.Delete("xdir/sub");
Directory.Delete("xdir");
Console.WriteLine(Directory.Exists("xdir"));

// the system
await Task.WhenAll(Task.Delay(1), Task.CompletedTask);
Console.WriteLine($"{Environment.MachineName.Length > 0} {Random.Shared.Next(5) < 5} {GC.CollectionCount(0) >= 0}");
