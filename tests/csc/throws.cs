// An exception that nothing catches ends the program as in .NET: what was written
// stays, the message goes to the error output, the exit status is not 0.
using System;

var stock = new Stock();
stock.Take(3);
Console.WriteLine($"left: {stock.Count}");
stock.Take(10);
Console.WriteLine("not reached");

class Stock
{
    public int Count { get; private set; } = 5;
    public void Take(int n)
    {
        if (n > Count)
            throw new InvalidOperationException($"only {Count} left, {n} wanted");
        Count -= n;
    }
}
