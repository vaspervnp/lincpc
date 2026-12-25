// compact.cs - free memory in pieces is one piece again when it is needed (plan item 215).
// The heap is filled with arrays, every other one is given up, and a larger one is asked for: the
// bytes are there, no piece is large enough, so the collector has to move what stays. All kinds of
// references are held meanwhile: static fields, objects in objects, arrays of arrays, lists,
// dictionaries, closures, boxed numbers, and keys whose hash code is their address.
// pages: 40
#nullable disable
class Node
{
    public int Value;
    public Node Next, Other;
    public byte[] Data;
}

class Key { public int N; }

class Compact
{
    static Node first;
    static string name;
    static int[][] table;
    static Dictionary<Key, string> byKey = new Dictionary<Key, string>();
    static List<Key> keys = new List<Key>();
    static Func<int, int> add;
    static object boxed;

    static byte[] Make(int n, int seed)
    {
        var a = new byte[n];
        for (int i = 0; i < n; i++) a[i] = (byte)(seed + i);
        return a;
    }

    static bool Good(byte[] a, int n, int seed)
    {
        if (a.Length != n) return false;
        for (int i = 0; i < n; i++)
            if (a[i] != (byte)(seed + i)) return false;
        return true;
    }

    static int Fill(int count)
    {
        for (int i = 0; i < count; i++)
        {
            var n = new Node { Value = i, Data = Make(60, i), Next = first };
            n.Other = i % 3 == 0 ? n : first;           // (to itself, or back)
            first = n;
        }
        return count;
    }

    // every other node goes
    static void Thin()
    {
        for (var n = first; n != null; n = n.Next)
        {
            if (n.Next != null) n.Next = n.Next.Next;
            n.Other = n.Next == null ? n : n.Next;
        }
    }

    static string Check()
    {
        int count = 0, sum = 0;
        bool ok = true;
        for (var n = first; n != null; n = n.Next)
        {
            ok &= Good(n.Data, 60, n.Value) && n.Other != null && (n.Next == null ? n.Other == n : n.Other == n.Next);
            count++;
            sum += n.Value;
        }
        int found = 0;
        foreach (var k in keys)
            if (byKey.TryGetValue(k, out var v) && v == "k" + k.N) found++;
        int cells = 0;
        foreach (var row in table) foreach (int c in row) cells += c;
        return $"{count} nodes {sum} {ok}, keys {found}, table {cells}, {name}, {add(1)}, {boxed}";
    }

    static void Big(int size)
    {
        var big = Make(size, 7);
        Console.WriteLine($"{size}: {Good(big, size, 7)}  {Check()}");
    }

    static void Main()
    {
        int captured = 40;
        name = "a name of " + captured;
        add = x => x + captured;
        boxed = captured * 100000L;
        table = new int[4][];
        for (int i = 0; i < 4; i++) table[i] = new int[] { i, i * 10 };
        for (int i = 0; i < 6; i++)
        {
            var k = new Key { N = i };
            keys.Add(k);
            byKey[k] = "k" + i;
        }
        Fill(50);
        Console.WriteLine(Check().Replace("False", "?"));
        Thin();
        var none = new int[0];                          // arrays of nothing, one after the other, and what follows
        var none2 = new string[0];
        Big(1000);
        Console.WriteLine($"{none.Length} {none2.Length}");
        Array.Resize(ref none, 2);
        none[1] = 5;
        Big(1500);
        Console.WriteLine($"{none.Length} {none[0] + none[1]} {none2.Length}");
        Fill(10);
        first = first.Next;
        Thin();
        Big(2000);
        Thin();
        Big(2500);
        captured = 1;
        for (int round = 0; round < 6; round++)         // and again and again, with strings between
        {
            var words = new List<string>();
            for (int i = 0; i < 30; i++) words.Add("word " + i * round);
            for (int i = 0; i < 29; i++) words.RemoveAt(0);
            Big(1200 + 100 * round);
            Console.WriteLine(words[0]);
        }
    }
}
