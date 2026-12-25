// jsonobj.cs - JsonSerializer: classes, structs, records, lists and dictionaries as JSON and back
// long output
// pages: 60
#:property PublishAot=false
#nullable disable
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

enum Kind { Home = 1, Work = 4 }

class Address
{
    public string Street { get; set; }
    public Kind Kind { get; set; }
}

class Animal
{
    public string Name { get; set; }
}

class Dog : Animal
{
    public int Age { get; set; }
    public bool Good { get; set; } = true;
}

struct Point
{
    public int X { get; set; }
    public int Y { get; set; }
}

record Track(string Title, int Seconds);

class Person
{
    public string Name { get; set; }
    public int Age { get; set; }
    public double Height { get; set; }
    public int? Shoe { get; set; }
    public decimal Money { get; set; }
    public char Letter { get; set; }
    public DateTime Born { get; set; }
    [JsonPropertyName("home-address")]
    public Address Home { get; set; }
    public List<string> Tags { get; set; } = new List<string>();
    public int[] Marks { get; set; }
    public Dictionary<string, int> Scores { get; set; }
    public byte[] Raw { get; set; }
    public Person Friend { get; set; }
    [JsonIgnore]
    public int Secret { get; set; }
    public string Initial => Name == null ? "?" : Name.Substring(0, 1);
    public int Count;
}

class Program
{
    static void Main()
    {
        var p = new Person
        {
            Name = "Ada \"A\" <x>", Age = 36, Height = 1.65, Shoe = 38, Money = 12.50m, Letter = 'q', Born = new DateTime(1815, 12, 10),
            Home = new Address { Street = "12 St", Kind = Kind.Work }, Marks = new[] { 7, 8, 9 }, Secret = 99, Count = 5,
            Scores = new Dictionary<string, int> { ["maths"] = 10, ["poetry"] = 6 }, Raw = new byte[] { 1, 2, 250, 251 },
            Friend = new Person { Name = "Charles", Born = new DateTime(1791, 12, 26, 9, 30, 5) }
        };
        p.Tags.Add("first");
        p.Tags.Add(null);
        string json = JsonSerializer.Serialize(p);
        for (int i = 0; i < json.Length; i += 200)
            Console.WriteLine(json.Substring(i, Math.Min(200, json.Length - i)));
        var q = JsonSerializer.Deserialize<Person>(json);
        Console.WriteLine($"{q.Name} {q.Age} {q.Height} {q.Shoe} {q.Money} {q.Letter} {q.Born.Year}-{q.Born.Month} {q.Home.Street} {q.Home.Kind}");
        Console.WriteLine($"{q.Tags.Count} {q.Tags[1] == null} {q.Marks[2]} {q.Scores["poetry"]} {q.Raw[3]} {q.Friend.Name} {q.Friend.Born.Minute} {q.Friend.Shoe == null} {q.Secret} {q.Count}");
        Console.WriteLine(JsonSerializer.Serialize(q) == json);

        Console.WriteLine(JsonSerializer.Serialize(new Dog { Name = "Rex", Age = 3 }));
        var dog = JsonSerializer.Deserialize<Dog>("{ \"Age\": 4, \"Other\": [1, {\"x\": 2}], \"Name\": \"Fido\" }");
        Console.WriteLine($"{dog.Name} {dog.Age} {dog.Good}");
        Console.WriteLine(JsonSerializer.Serialize(new Track("Song", 185)) + JsonSerializer.Serialize(new Point { X = 1, Y = -2 }));
        var track = JsonSerializer.Deserialize<Track>("{\"Seconds\":61,\"Title\":\"Tune\"}");
        Console.WriteLine($"{track} {JsonSerializer.Deserialize<Point>("{\"Y\":5}").Y}");

        var web = new JsonSerializerOptions { WriteIndented = true, PropertyNamingPolicy = JsonNamingPolicy.CamelCase, PropertyNameCaseInsensitive = true };
        Console.WriteLine(JsonSerializer.Serialize(new Address { Street = "a" }, web));
        Console.WriteLine(JsonSerializer.Deserialize<Address>("{\"STREET\":\"b\",\"kind\":1}", web).Street);
        Console.WriteLine(JsonSerializer.Serialize(new[] { new Point { X = 1 }, new Point { Y = 2 } }, new JsonSerializerOptions { WriteIndented = true }));

        Console.WriteLine(JsonSerializer.Serialize("text") + JsonSerializer.Serialize(5) + JsonSerializer.Serialize(true) + JsonSerializer.Serialize(new List<double> { 1, 0.1, 1e30 }));
        var list = JsonSerializer.Deserialize<List<Track>>("[{\"Title\":\"one\",\"Seconds\":1},{\"Title\":\"two\"}]");
        Console.WriteLine($"{list.Count} {list[1].Title} {list[1].Seconds}");
        var byId = JsonSerializer.Deserialize<Dictionary<int, string>>("{\"3\":\"three\",\"5\":null}");
        Console.WriteLine($"{byId[3]} {byId[5] == null} {JsonSerializer.Serialize(byId)}");
        Console.WriteLine(JsonSerializer.Deserialize<Person>("null") == null);

        string[] wrong = { "{\"Age\":\"x\"}", "{\"Age\":1.5}", "{\"Age\":null}", "{\"Name\":5}", "[1]", "{\"Marks\":3}", "{\"Good\":1}", "{" };
        int refused = 0;
        foreach (string w in wrong)
            try { JsonSerializer.Deserialize<Dog>(w); Console.WriteLine("taken: " + w); }
            catch (JsonException) { refused++; }
        Console.WriteLine($"{refused} refused");

        var ms = new MemoryStream();
        JsonSerializer.Serialize(ms, new Track("To a stream", 9));
        ms.Position = 0;
        Console.WriteLine(ms.Length + " " + JsonSerializer.Deserialize<Track>(ms).Title);
    }
}
