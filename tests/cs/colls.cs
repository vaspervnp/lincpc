// long output
// pages: 48
using System;
using System.Collections.Generic;
using System.Linq;

var ages = new Dictionary<string, int>();
ages["ann"] = 31;
ages["bob"] = 25;
ages.Add("cy", 40);
ages["bob"] = 26;
Console.WriteLine($"{ages.Count} {ages["ann"]} {ages["bob"]} {ages.ContainsKey("cy")} {ages.ContainsKey("dee")}");
if (ages.TryGetValue("cy", out int cy))
    Console.WriteLine("cy is " + cy);
Console.WriteLine(ages.TryGetValue("zed", out var zed) + " " + zed);
foreach (var kv in ages)
    Console.Write(kv.Key + "=" + kv.Value + " ");
Console.WriteLine();
ages.Remove("bob");
ages["eve"] = 22;
ages["fay"] = 23;
foreach (var (name, age) in ages)
    Console.Write($"{name}:{age} ");
Console.WriteLine();
Console.WriteLine(string.Join(",", ages.Keys) + " | " + string.Join(",", ages.Values));

var words = "the quick brown fox jumps over the lazy dog the end".Split(' ');
var counts = new Dictionary<string, int>();
foreach (var w in words)
{
    if (!counts.ContainsKey(w))
        counts[w] = 0;
    counts[w]++;
}
foreach (var kv in counts)
    if (kv.Value > 1)
        Console.WriteLine($"{kv.Key} x{kv.Value}");
var tally = new Dictionary<char, int>();
foreach (char c in "mississippi")
    tally[c] = tally.GetValueOrDefault(c) + 1;
foreach (var kv in tally)
    Console.Write($"{kv.Key}{kv.Value} ");
Console.WriteLine();
var squares = new Dictionary<int, long> { { 1, 1 }, { 2, 4 } };
squares[3] = 9;
var codes = new Dictionary<string, int> { ["a"] = 1, ["b"] = 2 };
long sum = codes["b"];
for (int i = 1; i <= 3; i++)
    sum += squares[i];
Console.WriteLine(sum + " " + squares.Count);
var big = new Dictionary<int, string>();
for (int i = 0; i < 40; i++)
    big[i * 7] = "v" + i;
for (int i = 0; i < 40; i += 3)
    big.Remove(i * 7);
big[1000] = "new";
Console.WriteLine(big.Count + " " + big[7] + " " + big[266] + " " + big.ContainsKey(0) + " " + big.Keys.First() + " " + big.Keys.Skip(1).First());

var set = new HashSet<string> { "red", "green" };
Console.WriteLine(set.Add("blue") + " " + set.Add("red") + " " + set.Count + " " + set.Contains("green"));
set.Remove("green");
set.Add("amber");
Console.WriteLine(string.Join(" ", set));
var odd = new HashSet<int>(new[] { 1, 3, 5, 7, 9 });
odd.IntersectWith(new List<int> { 3, 4, 5, 6, 7 });
Console.WriteLine(string.Join(" ", odd) + " " + odd.Overlaps(new[] { 7, 8 }));

var stack = new Stack<int>();
for (int i = 1; i <= 5; i++)
    stack.Push(i * 10);
Console.Write(stack.Peek() + " " + stack.Pop() + " " + stack.Count + ":");
foreach (int x in stack)
    Console.Write(" " + x);
Console.WriteLine();
var queue = new Queue<string>();
foreach (var w in new[] { "a", "b", "c", "d", "e", "f" })
    queue.Enqueue(w);
Console.Write(queue.Dequeue() + queue.Dequeue() + " " + queue.Peek() + " " + queue.Count + ":");
queue.Enqueue("g");
foreach (var w in queue)
    Console.Write(" " + w);
Console.WriteLine();

// List<T> beyond the basics
var nums = new List<int> { 5, 3, 9, 1, 7, 3, 8 };
nums.Sort();
Console.WriteLine(string.Join(" ", nums));
nums.Sort((a, b) => b - a);
Console.WriteLine(string.Join(" ", nums));
nums.Reverse();
nums.AddRange(new[] { 20, 30 });
Console.WriteLine(string.Join(" ", nums) + " | " + nums.Find(x => x > 6) + " " + nums.FindIndex(x => x > 6) + " "
                  + nums.Exists(x => x == 30) + " " + nums.RemoveAll(x => x % 2 == 1) + " " + nums.Count);
nums.ForEach(x => Console.Write(x + ";"));
Console.WriteLine();
var names = new List<string> { "pear", "Apple", "fig", "apple", "Banana", "cherry" };
names.Sort();
Console.WriteLine(string.Join(" ", names));
string[] arr = { "delta", "alpha", "charlie", "bravo" };
Array.Sort(arr);
Console.WriteLine(string.Join(" ", arr) + " " + Array.IndexOf(arr, "charlie"));
var people = new List<Person>
{
    new Person("Ann", 31, "Paris"), new Person("Bob", 25, "Rome"), new Person("Cy", 40, "Paris"),
    new Person("Dee", 25, "Oslo"), new Person("Eve", 31, "Rome"), new Person("Fay", 19, "Paris"),
};
people.Sort((a, b) => a.Age - b.Age);
Console.WriteLine(string.Join(" ", people));

class Person
{
    public string Name { get; }
    public int Age { get; }
    public string City { get; }
    public Person(string name, int age, string city) { Name = name; Age = age; City = city; }
    public override string ToString() => Name + Age;
}
