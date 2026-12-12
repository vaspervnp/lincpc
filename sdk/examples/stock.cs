// stock.cs - a dictionary of tuples, decimal prices, LINQ.   tools/lcs.py sdk/examples/stock.cs -o STOCK
using System;
using System.Collections.Generic;
using System.Linq;

var stock = new Dictionary<string, (int count, decimal price)>
{
    ["disc"] = (12, 2.50m), ["joystick"] = (3, 14.99m), ["tape"] = (40, 0.80m),
};
foreach (var (name, item) in stock.OrderByDescending(kv => kv.Value.count * kv.Value.price))
    Console.WriteLine($"{name,-9}{item.count,4} x {item.price,6} = {item.count * item.price,7}");
Console.WriteLine($"in all {stock.Values.Sum(i => i.count * i.price)}");
