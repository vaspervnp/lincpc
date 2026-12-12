using System;

namespace Money;

/// An amount of money in whole cents: nothing to round, and cheap on a small machine.
public class Amount
{
    public int Cents { get; }

    public Amount(int cents)
    {
        Cents = cents;
    }

    public static Amount Of(int units, int cents = 0) => new Amount(units * 100 + cents);

    /// "12.50", "12.5", "12"
    public static Amount Parse(string text)
    {
        int dot = text.IndexOf('.');
        if (dot < 0)
            return Of(int.Parse(text));
        string cents = text.Substring(dot + 1);
        if (cents.Length == 0 || cents.Length > 2)
            throw new FormatException("an amount has one or two digits behind its point");
        return Of(int.Parse(text.Substring(0, dot)), int.Parse(cents) * (cents.Length == 1 ? 10 : 1));
    }

    public static Amount operator +(Amount a, Amount b) => new Amount(a.Cents + b.Cents);
    public static Amount operator *(Amount a, int times) => new Amount(a.Cents * times);

    public override string ToString() => Cents / 100 + "." + (Cents % 100).ToString("D2");
}
