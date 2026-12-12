using Money;

namespace Stock.Model;

/// One kind of thing on the shelf.
public class Item
{
    public string Name { get; }
    public int Count { get; set; }
    public Amount Price { get; }

    public Item(string name, int count, Amount price)
    {
        Name = name;
        Count = count;
        Price = price;
    }

    public Amount Value => Price * Count;
}
