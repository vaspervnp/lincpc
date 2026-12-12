// The stock of a small shop: the program of the project Stock.csproj.
//
//     stock                        the list
//     stock sell:tape:5 add:mouse:2:19.90 ...     the same after what the arguments say
//
// The statements at the top of a file are the program; the classes are in the other files of the
// project, in directories of their own, and Amount and Tax come from a second project, a library.
using Money;
using Stock.Model;
using Stock.Report;

var stock = new Inventory();
stock.Add("disc", 12, Amount.Parse("2.50"));
stock.Add("joystick", 3, Amount.Parse("14.99"));
stock.Add("tape", 40, Amount.Of(0, 80));

foreach (string word in args)
{
    string[] part = word.Split(':');
    try
    {
        if (part[0] == "sell" && part.Length == 3)
            Console.WriteLine($"sold {part[2]} of {part[1]} for {stock.Sell(part[1], int.Parse(part[2]))}");
        else if (part[0] == "add" && part.Length == 4)
            stock.Add(part[1], int.Parse(part[2]), Amount.Parse(part[3]));
        else
            Console.WriteLine($"{word}? (sell:name:count or add:name:count:price)");
    }
    catch (InvalidOperationException e)
    {
        Console.WriteLine("no: " + e.Message);
    }
    catch (FormatException)
    {
        Console.WriteLine($"{word}: that is not a number");
    }
}

Console.Write(Table.Of(stock));
Console.WriteLine($"{stock.Count} kinds, in all {stock.Total}, {Tax.With(stock.Total, 24)} with 24% tax");
Console.WriteLine("counted " + Where.Name);
return stock.Count > 0 ? 0 : 1;
