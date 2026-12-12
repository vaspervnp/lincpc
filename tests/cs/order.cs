// order.cs - C# works things out from left to right; so must the program lcs makes
class Order
{
    static string log = "";
    static int[] data = new int[4];
    static int n;

    static int F(string name, int v) { log += name; return v; }
    static int[] Arr(string name) { log += name; return data; }
    static Order Me(string name) { log += name; return new Order(); }
    int Add(int a, int b) => a + b;
    static string Flush() { string s = log; log = ""; return s; }

    static void Main()
    {
        int r = F("a", 10) - F("b", 3);
        Console.WriteLine($"{r} {Flush()}");
        r = F("a", 2) * F("b", 3) + F("c", 4) * F("d", 5);
        Console.WriteLine($"{r} {Flush()}");
        bool less = F("a", 1) < F("b", 2);
        Console.WriteLine($"{less} {Flush()}");
        Arr("a")[F("b", 1)] = F("c", 42);
        Console.WriteLine($"{data[1]} {Flush()}");
        r = Me("a").Add(F("b", 1), F("c", 2));
        Console.WriteLine($"{r} {Flush()}");
        n = 5;
        r = n + F("a", n = 7) + n;
        Console.WriteLine($"{r} {Flush()}");
        string s = F("a", 1) + "-" + F("b", 2) + "-" + F("c", 3);
        Console.WriteLine($"{s} {Flush()}");
        int i = 0;
        data[i++] = i++;
        data[i] = data[i - 1] + (i = 3);
        Console.WriteLine($"{data[0]} {data[2]} {data[3]} {i}");
        bool both = F("a", 0) == 1 && F("b", 1) == 1 || F("c", 1) == 1;
        Console.WriteLine($"{both} {Flush()}");
        r = F("a", 1) > 0 ? F("b", 2) : F("c", 3);
        Console.WriteLine($"{r} {Flush()}");
        Arr("a")[F("b", 2)] += F("c", 5);
        Console.WriteLine($"{data[2]} {Flush()}");
    }
}
