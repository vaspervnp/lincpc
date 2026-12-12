// The smallest kind of program: top-level statements, a loop, a string.
using System;

Console.WriteLine("Hello from C#!");
int sum = 0;
for (int i = 1; i <= 10; i++)
    sum += i;
Console.WriteLine($"The sum of 1 to 10 is {sum}.");
string name = "LinCPC";
Console.WriteLine("Name: " + name + ", length " + name.Length);
