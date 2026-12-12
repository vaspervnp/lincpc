using Money;

namespace Stock.Model;

public partial class Inventory
{
    /// Take `count` of an item off the shelf: what they bring in.
    public Amount Sell(string name, int count)
    {
        Item? item = Find(name);
        if (item == null)
            throw new InvalidOperationException($"there is no {name}");
        if (count > item.Count)
            throw new InvalidOperationException($"only {item.Count} of {name} left");
        item.Count -= count;
        if (item.Count == 0)
            items.Remove(item);
        return item.Price * count;
    }
}
