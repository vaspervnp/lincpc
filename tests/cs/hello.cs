// hello.cs - the shortest C# program: statements with no class around them
Console.WriteLine("Hello from C# on the CPC!");
string name = args.Length > 0 ? args[0] : "nobody";
Console.WriteLine($"{args.Length} arguments, the first: {name}");
