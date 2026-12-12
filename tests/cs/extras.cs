// extras.cs - the corners of the library the other tests do not turn: one call of each
// pages: 48
// long output
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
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

// exceptions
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
