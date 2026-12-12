// lists.cs - List<T> and StringBuilder
using System.Text;

class Item
{
    public string Name;
    public int Qty;
    public Item(string name, int qty) { Name = name; Qty = qty; }
    public override string ToString() => $"{Qty}x{Name}";
}

class Lists
{
    static string Show(List<int> l)
    {
        var sb = new StringBuilder();
        foreach (int v in l) { if (sb.Length > 0) sb.Append(' '); sb.Append(v); }
        return sb.ToString();
    }

    static void Main()
    {
        var nums = new List<int>();
        for (int i = 1; i <= 10; i++) nums.Add(i * i);
        Console.WriteLine($"{nums.Count}: {Show(nums)}");
        nums.RemoveAt(0);
        nums.Insert(2, -5);
        nums.Remove(49);
        nums[0] += 1000;
        Console.WriteLine($"{nums.Count}: {Show(nums)}");
        Console.WriteLine($"{nums.Contains(81)} {nums.Contains(82)} {nums.IndexOf(100)} {nums.IndexOf(7)} {nums.Remove(7)}");
        var names = new List<string> { "delta", "alpha", "charlie" };
        names.Add("bra" + "vo");
        Console.WriteLine($"{string.Join(",", names)} {names.Contains("bravo")} {names.IndexOf("charlie")}");
        var items = new List<Item>();
        items.Add(new Item("disc", 3));
        items.Add(new Item("tape", 12));
        int total = 0;
        foreach (Item it in items) total += it.Qty;
        Console.WriteLine($"{items[0]} {items[1]} total {total}");
        int[] arr = nums.ToArray();
        nums.Clear();
        Console.WriteLine($"{arr.Length} {arr[arr.Length - 1]} {nums.Count}");
        var bytes = new List<byte>(); bytes.Add(255); bytes.Add(1);
        var flags = new List<bool> { true, false, true };
        Console.WriteLine($"{bytes[0] + bytes[1]} {flags[1]} {flags.Count}");
        var grid = new List<List<int>>();
        for (int i = 0; i < 3; i++) { grid.Add(new List<int>()); for (int j = 0; j <= i; j++) grid[i].Add(i * 10 + j); }
        Console.WriteLine($"{grid.Count} {grid[2].Count} {grid[2][1]}");
    }
}
