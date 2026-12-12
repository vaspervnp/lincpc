namespace Money;

public static class Tax
{
    /// The amount with so many percent of tax on it, to the nearest cent.
    public static Amount With(Amount net, int percent) => new Amount(net.Cents + (net.Cents * percent + 50) / 100);
}

/// Nothing uses this class in the stock program: lcs leaves it out of that program altogether.
public class Ledger
{
    readonly System.Collections.Generic.List<Amount> entries = new System.Collections.Generic.List<Amount>();

    public void Book(Amount amount) => entries.Add(amount);

    public Amount Balance()
    {
        Amount sum = Amount.Of(0);
        foreach (Amount entry in entries)
            sum += entry;
        return sum;
    }
}
