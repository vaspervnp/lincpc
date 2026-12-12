// Reading lines: Console.ReadLine until there are no more, int.TryParse, a running total.
// input: 12
// input: apple
// input: -5
// input: 300
// input: 7x
using System;
using System.Collections.Generic;

int total = 0, lines = 0;
var bad = new List<string>();
string? line;
while ((line = Console.ReadLine()) != null)
{
    lines++;
    if (int.TryParse(line, out int n))
        total += n;
    else
        bad.Add(line);
}
Console.WriteLine($"{lines} lines, total {total}");
Console.WriteLine("not numbers: " + string.Join(", ", bad));
