// input.cs - lines from the keyboard
// input: 12
// input: 30
// input: hello world
int a = int.Parse(Console.ReadLine()!);
int b = int.Parse(Console.ReadLine()!);
string line = Console.ReadLine()!;
Console.WriteLine($"{a} + {b} = {a + b}");
Console.WriteLine($"\"{line}\" has {line.Length} characters and {line.Split(' ').Length} words");
