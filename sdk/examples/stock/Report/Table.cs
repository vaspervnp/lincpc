using Stock.Model;

namespace Stock.Report;

/// The list as text. (StringBuilder is in System.Text, which the project file names for all files.)
public static class Table
{
    public static string Of(Inventory stock)
    {
        var text = new StringBuilder();
        foreach (Item item in stock.ByValue())
            text.AppendLine($"{item.Name,-9}{item.Count,4} x {item.Price,6} = {item.Value,7}");
        return text.ToString();
    }
}
