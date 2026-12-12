// long output
using System;
using System.Collections.Generic;
using System.Linq;

var nums = new List<int> { 8, 20, 30 };
var words = "the quick brown fox jumps over the lazy dog the end".Split(' ');
var people = new List<Person>
{
    new Person("Ann", 31, "Paris"), new Person("Bob", 25, "Rome"), new Person("Cy", 40, "Paris"),
    new Person("Dee", 25, "Oslo"), new Person("Eve", 31, "Rome"), new Person("Fay", 19, "Paris"),
};
people.Sort((a, b) => a.Age - b.Age);
// LINQ
var evens = nums.Where(x => x % 2 == 0).Select(x => x * x).ToList();
Console.WriteLine(string.Join(" ", evens) + " " + evens.Sum() + " " + evens.Max() + " " + evens.Min() + " " + evens.Count());
Console.WriteLine(people.Where(p => p.City == "Paris").Select(p => p.Name).Aggregate((a, b) => a + "+" + b));
Console.WriteLine(string.Join(" ", people.OrderBy(p => p.Name).Select(p => p.Name)));
Console.WriteLine(string.Join(" ", people.OrderByDescending(p => p.Age).ThenBy(p => p.Name)));
Console.WriteLine(string.Join(" ", people.OrderBy(p => p.City).ThenByDescending(p => p.Age).Select(p => $"{p.City[0]}{p.Age}")));
Console.WriteLine($"{people.Average(p => p.Age):F2} {people.Sum(p => p.Age)} {people.Max(p => p.Age)} {people.Min(p => p.Name)}");
Console.WriteLine(people.First(p => p.Age > 30).Name + " " + people.Last().Name + " " + (people.FirstOrDefault(p => p.Age > 90) == null)
                  + " " + people.Any(p => p.City == "Oslo") + " " + people.All(p => p.Age > 20) + " " + people.Count(p => p.Age == 25));
foreach (var g in people.GroupBy(p => p.City))
    Console.Write($"{g.Key}: {string.Join(",", g.Select(p => p.Name))} ({g.Count()}) ");
Console.WriteLine();
var byName = people.ToDictionary(p => p.Name, p => p.Age);
Console.WriteLine(byName["Cy"] + " " + byName.Count + " " + string.Join(" ", byName.Where(kv => kv.Value < 30).Select(kv => kv.Key)));
Console.WriteLine(string.Join(" ", Enumerable.Range(1, 10).Where(x => x % 3 != 0).Skip(1).Take(4).Reverse()));
Console.WriteLine(string.Join(" ", new[] { 3, 1, 3, 2, 1, 4 }.Distinct()) + " | " + string.Join(" ", new[] { 1, 2, 3 }.Concat(new[] { 9 }))
                  + " | " + new[] { 1.5, 2.5 }.Sum() + " " + new[] { 2, 4, 9 }.Average() + " " + "hello".Count(c => c == 'l')
                  + " " + new string("hello".Reverse().ToArray()) + " " + words.Contains("fox") + " " + words.Distinct().Count());
Console.WriteLine(string.Join(" ", words.OrderBy(w => w.Length).ThenBy(w => w).Distinct()));
Console.WriteLine(string.Join(" ", new[] { "b", "a", "c" }.Zip(new[] { 1, 2, 3 }, (s, n) => s + n)) + " "
                  + string.Join("", people.SelectMany(p => p.Name.ToCharArray()).Take(8)));
Console.WriteLine("{0} has {1} letters, {2,5:F1}|{3,-4}|{4:X4}", "word", 4, 2.25, "ab", 255);
Console.WriteLine(string.Format("{0}-{1}-{0}", 1, "x") + " " + string.Join(", ", 1, "two", 3.5));

class Person
{
    public string Name { get; }
    public int Age { get; }
    public string City { get; }
    public Person(string name, int age, string city) { Name = name; Age = age; City = city; }
    public override string ToString() => Name + Age;
}
