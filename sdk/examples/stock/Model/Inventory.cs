using Money;

namespace Stock.Model;

/// What the shop has. (The class is written in two files: selling is in Inventory.Selling.cs.)
public partial class Inventory
{
    readonly List<Item> items = new List<Item>();

    public int Count => items.Count;

    public void Add(string name, int count, Amount price)
    {
        Item? known = Find(name);
        if (known != null)
            known.Count += count;       // (more of what is there already keeps its price)
        else
            items.Add(new Item(name, count, price));
    }

    public Item? Find(string name) => items.FirstOrDefault(item => item.Name == name);

    /// The items, the most valuable first.
    public List<Item> ByValue() => items.OrderByDescending(item => item.Value.Cents).ToList();

    public Amount Total
    {
        get
        {
            Amount sum = Amount.Of(0);
            foreach (Item item in items)
                sum += item.Value;
            return sum;
        }
    }
}
