// Arrays, lists, dictionaries, StringBuilder, foreach.
using System;
using System.Collections.Generic;
using System.Text;

int[] nums = { 5, 3, 9, 1, 7 };
Array.Sort(nums);
Console.WriteLine(string.Join(", ", nums));
int[] squares = new int[5];
for (int i = 0; i < squares.Length; i++)
    squares[i] = i * i;
Console.WriteLine(string.Join(" ", squares) + " total " + Sum(squares));
var words = new List<string> { "pear", "apple", "fig" };
words.Add("banana");
words.Insert(0, "kiwi");
words.Sort();
Console.WriteLine(string.Join(",", words) + $" ({words.Count})");
words.Remove("fig");
words.RemoveAt(0);
Console.WriteLine($"{words[0]} {words.Contains("pear")} {words.IndexOf("pear")} {words.Contains("fig")}");
var counts = new Dictionary<string, int>();
foreach (var w in "the cat and the dog and the bird".Split(' '))
{
    if (counts.ContainsKey(w))
        counts[w]++;
    else
        counts[w] = 1;
}
foreach (var kv in counts)
    Console.WriteLine($"{kv.Key} = {kv.Value}");
if (counts.TryGetValue("the", out int n))
    Console.WriteLine("the: " + n);
Console.WriteLine(counts.ContainsKey("cow") + " " + counts.Count);
var sb = new StringBuilder();
for (char ch = 'a'; ch <= 'e'; ch++)
    sb.Append(ch).Append(',');
sb.Append(42);
sb.AppendLine();
sb.Append("end");
Console.Write(sb.ToString());
Console.WriteLine();
var grid = new int[3][];
for (int i = 0; i < 3; i++)
{
    grid[i] = new int[i + 1];
    for (int j = 0; j <= i; j++)
        grid[i][j] = i + j;
}
foreach (var row in grid)
    Console.WriteLine(string.Join("-", row));
var stack = new List<int>();
for (int i = 1; i <= 5; i++)
    stack.Add(i * 10);
stack.Reverse();
int[] back = stack.ToArray();
Console.WriteLine($"{back[0]} {back.Length} {Array.IndexOf(back, 30)}");
char[] letters = "hello".ToCharArray();
Array.Reverse(letters);
Console.WriteLine(new string(letters));
static int Sum(int[] a)
{
    int total = 0;
    foreach (var v in a)
        total += v;
    return total;
}

