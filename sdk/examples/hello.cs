// hello.cs - a first C# program for LinCPC
//
//      on the PC:   tools/lcs.py sdk/examples/hello.cs -o HELLOCS
//      on the CPC:  cp /media/fd0/hellocs /usr/bin/hellocs; chmod 755 /usr/bin/hellocs
//                   hellocs Amstrad
//
// The same file runs on the PC with .NET 10: dotnet run hello.cs -- Amstrad
// It shows the statements at the top of a file (no class, no Main), a string
// put together with $"...", a class with a property and a List<T>.
string who = args.Length > 0 ? args[0] : "world";
Console.WriteLine($"Hello, {who}, from C#!");

var squares = new List<Square>();
for (int n = 1; n <= 5; n++)
    squares.Add(new Square(n));
int total = 0;
foreach (var s in squares)
{
    Console.Write($"{s} ");
    total += s.Area;
}
Console.WriteLine($"= {total} in all");

class Square
{
    public int Side { get; }
    public int Area => Side * Side;
    public Square(int side) { Side = side; }
    public override string ToString() => $"{Side}x{Side}";
}
