// shop.cs - statements first, the classes they use after them: a small stock list
var stock = new Stock();
stock.Add(new Product("disc 3 inch", 450, 12));
stock.Add(new Product("joystick", 1299, 3));
stock.Add(new Boxed("monitor GT65", 9900, 1, 5));
stock.Add(new Product("tape C15", 99, 40));
Console.WriteLine(stock.Report());
Console.WriteLine($"{stock.Count} lines, worth {Money.Show(stock.Worth())}");
stock.Sell("tape C15", 15);
stock.Sell("joystick", 5);
stock.Sell("ribbon", 1);
Product best = stock.Dearest();
best.Price -= best.Price / 10;
Console.WriteLine($"{best.Name} now {Money.Show(best.Price)}; worth {Money.Show(stock.Worth())}; {Product.Sold} sold");
Console.WriteLine($"{stock.Find("monitor GT65")!.Label} / {stock.Find("joystick")!.Label} / {stock.Find("nothing") == null}");

static class Money
{
    public const int Cents = 100;
    public static string Show(int cents) => $"{cents / Cents}.{cents % Cents:D2}";
}

class Product
{
    public static int Sold { get; private set; }
    public string Name { get; }
    public int Price { get; set; }
    public int Qty { get; protected set; }
    public virtual string Label => Name;
    public virtual int Unit { get { return 1; } }

    public Product(string name, int price, int qty)
    {
        Name = name;
        Price = price;
        Qty = qty;
    }

    public bool Take(int n)
    {
        if (n * Unit > Qty) return false;
        Qty -= n * Unit;
        Sold += n * Unit;
        return true;
    }

    public int Worth() => Price * Qty;
}

class Boxed : Product
{
    readonly int perBox;
    public Boxed(string name, int price, int boxes, int perBox) : base(name, price, boxes * perBox) { this.perBox = perBox; }
    public override string Label => base.Label + " (box of " + perBox + ")";
    public override int Unit => perBox;
}

class Stock
{
    List<Product> items = new List<Product>();
    public int Count => items.Count;

    public void Add(Product p) { items.Add(p); }

    public Product? Find(string name)
    {
        foreach (var p in items)
            if (p.Name == name) return p;
        return null;
    }

    public void Sell(string name, int n)
    {
        Product? p = Find(name);
        if (p == null) Console.WriteLine($"no {name} here");
        else if (!p.Take(n)) Console.WriteLine($"only {p.Qty} of {name}");
        else Console.WriteLine($"sold {n} {name}, {p.Qty} left");
    }

    public int Worth()
    {
        int w = 0;
        for (int i = 0; i < items.Count; i++) w += items[i].Worth();
        return w;
    }

    public Product Dearest()
    {
        Product best = items[0];
        foreach (var p in items)
            if (p.Price > best.Price) best = p;
        return best;
    }

    public string Report()
    {
        string s = "";
        foreach (var p in items)
            s += (s.Length > 0 ? "; " : "") + p.Qty + " " + p.Label;
        return s;
    }
}
