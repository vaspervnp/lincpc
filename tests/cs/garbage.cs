// garbage.cs - more is thrown away than the memory holds, so it has to come back.
// The program has 16 pages (4K) and makes some 45K of objects, strings and
// arrays: it only gets to its end if the collector frees what nothing uses,
// and the list it keeps must be whole afterwards.
// pages: 16
#nullable disable
class Node
{
    public int Value;
    public Node Next;
    public string Tag;
}

class Garbage
{
    static Node keep;

    static int Sum(Node n)
    {
        int s = 0;
        for (; n != null; n = n.Next) s += n.Value;
        return s;
    }

    static void Main()
    {
        for (int i = 1; i <= 30; i++)
            keep = new Node { Value = i, Next = keep, Tag = "node " + i };
        int made = 0;
        string last = "";
        for (int round = 0; round < 400; round++)
        {
            Node temp = null;
            for (int i = 0; i < 3; i++)
                temp = new Node { Value = round, Next = temp, Tag = "t" + round };
            last = temp.Tag + "/" + temp.Next.Next.Value;
            int[] scratch = new int[8];
            scratch[7] = round;
            made += 5 + scratch[7] - round;
        }
        Console.WriteLine($"{made} things made, the last: {last}");
        Console.WriteLine($"the list is whole: {Sum(keep)} {keep.Tag} {keep.Next.Next.Tag}");
        var words = new List<string>();
        for (int i = 0; i < 40; i++) words.Add("w" + i * i);
        string all = "";
        for (int i = 0; i < 40; i += 8) all += words[i] + " ";
        Console.WriteLine(all + words.Count);
    }
}
