// arrays.cs - arrays: of numbers, of strings, of arrays
class Arrays
{
    static void Sort(int[] a)
    {
        for (int i = 1; i < a.Length; i++)
        {
            int v = a[i], j = i - 1;
            while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
            a[j + 1] = v;
        }
    }

    static string Show(int[] a)
    {
        string s = "";
        foreach (int v in a) s += (s == "" ? "" : " ") + v;
        return s;
    }

    static void Main()
    {
        int[] a = { 42, 7, -3, 100000, 0, 19, 7 };
        Sort(a);
        Console.WriteLine(Show(a));
        int[] squares = new int[10];
        for (int i = 0; i < squares.Length; i++) squares[i] = i * i;
        squares[3] += 1000; squares[4]++;
        Console.WriteLine(Show(squares));
        bool[] sieve = new bool[100];
        int primes = 0;
        for (int i = 2; i < 100; i++)
        {
            if (sieve[i]) continue;
            primes++;
            for (int j = i * i; j < 100; j += i) sieve[j] = true;
        }
        Console.WriteLine($"{primes} primes below 100");
        string[] words = new[] { "pear", "apple", "fig" };
        string longest = "";
        foreach (var w in words) if (w.Length > longest.Length) longest = w;
        Console.WriteLine($"{words.Length} words, the longest: {longest}");
        int[][] tri = new int[5][];
        for (int i = 0; i < 5; i++)
        {
            tri[i] = new int[i + 1];
            tri[i][0] = tri[i][i] = 1;
            for (int j = 1; j < i; j++) tri[i][j] = tri[i - 1][j - 1] + tri[i - 1][j];
        }
        Console.WriteLine(Show(tri[4]));
        byte[] bytes = new byte[4];
        bytes[0] = 200; bytes[1] = (byte)(bytes[0] + 100);
        char[] cs = { 'C', 'P', 'C' };
        short[] sh = new short[] { -1, 2 };
        Console.WriteLine($"{bytes[0]} {bytes[1]} {cs[1]} {sh[0] + sh[1]} {cs.Length + sh.Length}");
        string[] none = new string[2];
        Console.WriteLine($"{none[0] == null} {none.Length} {new int[0].Length}");
    }
}
