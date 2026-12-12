// long output
// pages: 48
#nullable disable
using System;
using System.Collections.Generic;
using System.Linq;

decimal price = 19.99m;
decimal qty = 3;
decimal total = price * qty;
decimal tax = total * 0.24m;
Console.WriteLine($"{price} {qty} {total} {tax} {total + tax} {Math.Round(total + tax, 2)} {total - 60} {-price}");
Console.WriteLine($"{1.10m} {1.10m + 2.2m} {1.10m * 2.0m} {0.1m + 0.2m} {0.1m + 0.2m == 0.3m} {1.0m == 1.00m} {1.5m - 1.5m} {0.00m} {100m}");
Console.WriteLine($"{1m / 3m} {2m / 3m} {10m / 4m} {1.00m / 2m} {6.0m / 2m} {100m / 3m} {1m / 8m} {7.00m / 7m} {1.5m / 0.5m} {10m / 0.001m}");
Console.WriteLine($"{22m / 7m} {1m / 7m * 7m} {0.1m / 0.3m} {123456789.123456789m / 1000m} {5m / 2m} {-7m / 2m} {1m / 1000000m}");
Console.WriteLine($"{7m % 3m} {7.5m % 2m} {-7.5m % 2m} {10m % 0.3m} {1.25m % 0.5m} {100m % 7.5m}");
Console.WriteLine($"{79228162514264337593543950335m} {decimal.MaxValue - 1} {0.0000000000000000000000000001m} {12345678901234567890.12345678m * 10}");
Console.WriteLine($"{1.23456789m * 9.87654321m} {123456789012345.678m * 987654.321m} {0.000001m * 0.000001m} {33.333333333333333333333333333m * 3}");
Console.WriteLine($"{price > total} {price < total} {price >= 19.99m} {price != 19.990m} {price.CompareTo(20m)} {Math.Max(price, tax)} {Math.Min(price, tax)} {Math.Abs(-price)}");
Console.WriteLine($"{Math.Round(2.5m)} {Math.Round(3.5m)} {Math.Round(-2.5m)} {Math.Round(2.345m, 2)} {Math.Round(2.355m, 2)} {Math.Floor(2.7m)} {Math.Floor(-2.7m)} {Math.Ceiling(2.1m)} {Math.Ceiling(-2.1m)} {Math.Truncate(-2.9m)} {decimal.Round(1.005m, 2)}");
Console.WriteLine($"{price:F1} {price:F3} {2.345m:F2} {2.335m:F2} {-0.005m:F2} {1234.5m:F0} {total.ToString("F2")} {0.5m:F0} {1.5m:F0}");
int whole = (int)price;
long big = (long)123456789012.9m;
double d = (double)price;
float f = (float)0.1m;
decimal fromInt = 42;
decimal fromLong = 5000000000L;
decimal fromDouble = (decimal)0.1;
decimal fromDouble2 = (decimal)(1.0 / 3);
decimal fromFloat = (decimal)0.1f;
Console.WriteLine($"{whole} {big} {d} {f} {fromInt} {fromLong} {fromDouble} {fromDouble2} {fromFloat} {(decimal)1e20} {(decimal)123456789.123456789} {(int)-2.9m} {(uint)7.9m}");
Console.WriteLine($"{decimal.Parse("12.50")} {decimal.Parse(" -0.007 ")} {decimal.Parse("1,234.5")} {decimal.TryParse("abc", out decimal bad)} {bad} {decimal.TryParse("3.14159", out var pi)} {pi} {decimal.Parse("00012")}");
decimal sum = 0;
for (int i = 0; i < 10; i++)
    sum += 0.1m;
decimal acc = 1;
for (int i = 1; i <= 20; i++)
    acc *= i;
decimal x = 1.5m;
x++;
x += 0.25m;
x -= 1;
x *= 2;
x /= 4;
Console.WriteLine($"{sum} {sum == 1} {acc} {x} {x--} {--x}");
var prices = new List<decimal> { 9.99m, 0.5m, 120m, 15.25m };
decimal[] arr = { 1.5m, 2.5m, 3.5m };
arr[1] += 10;
var byName = new Dictionary<string, decimal> { ["rent"] = 950.00m, ["food"] = 312.45m };
byName["food"] += 10.05m;
Console.WriteLine($"{prices.Sum()} {prices.Max()} {prices.Min()} {prices.OrderBy(p => p).First()} {arr[1]} {arr.Sum()} {byName["food"]} {byName.Values.Sum()} {prices.Where(p => p > 5).Count()}");
object o = 2.50m;
decimal? none = null;
decimal? some = 4.5m;
Console.WriteLine($"{o} {o is decimal} {(decimal)o + 1} {none ?? -1} {some ?? -1} {some + 1} {some > 4} {o.Equals(2.5m)} {2.50m.GetHashCode() == 2.5m.GetHashCode()}");
const decimal Rate = 0.07m;
Console.WriteLine($"{Money.Interest(1000m, Rate, 3)} {Money.Vat} {Money.Split(100m, 3)} {new Account(250.75m).Deposit(49.25m).Balance}");
try
{
    decimal zero = 0;
    Console.WriteLine(1 / zero);
}
catch (DivideByZeroException e)
{
    Console.WriteLine(e.Message);
}
try
{
    decimal huge = decimal.MaxValue;
    Console.WriteLine(huge * 2);
}
catch (OverflowException e)
{
    Console.WriteLine(e.Message);
}
try
{
    decimal wide = 5000000000m;
    Console.WriteLine((int)wide);
}
catch (OverflowException e)
{
    Console.WriteLine(e.Message);
}

// the two sides of an operator, left to right
decimal pot = 100m;
decimal Draw(decimal part) { pot -= part; return pot; }
Console.WriteLine($"{Draw(10m) - Draw(20m) * 2} {Draw(1.5m) / Draw(0.5m)} {Draw(3m) > Draw(4m)} {pot}");

static class Money
{
    public const decimal Vat = 0.24m;

    public static decimal Interest(decimal amount, decimal rate, int years)
    {
        for (int i = 0; i < years; i++)
            amount += amount * rate;
        return Math.Round(amount, 2);
    }

    public static decimal Split(decimal amount, int ways) => amount / ways;
}

class Account
{
    public decimal Balance { get; private set; }
    public Account(decimal start) { Balance = start; }
    public Account Deposit(decimal amount)
    {
        Balance += amount;
        return this;
    }
}
