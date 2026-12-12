// A small simulation, as a game would have it: a grid, a queue of moves,
// recursion, a seeded random number generator (its numbers are not .NET's:
// only what does not depend on them is written).
using System;
using System.Collections.Generic;

const int W = 12, H = 6;
var grid = new char[H][];
for (int y = 0; y < H; y++)
{
    grid[y] = new char[W];
    for (int x = 0; x < W; x++)
        grid[y][x] = (x == 0 || y == 0 || x == W - 1 || y == H - 1) ? '#' : '.';
}
grid[2][4] = grid[3][4] = grid[3][5] = '#';
int filled = Fill(grid, 1, 1, 'o');
foreach (var row in grid)
    Console.WriteLine(new string(row));
Console.WriteLine($"filled {filled}");
var queue = new List<int> { 1, 2, 3 };
int turns = 0;
while (queue.Count > 0 && turns < 20)
{
    int v = queue[0];
    queue.RemoveAt(0);
    if (v < 6)
    {
        queue.Add(v * 2);
        queue.Add(v + 3);
    }
    turns++;
}
Console.WriteLine($"turns {turns}, left {queue.Count}");
var dice = new Random(42);
int lo = 99, hi = -1;
for (int i = 0; i < 200; i++)
{
    int r = dice.Next(1, 7);
    lo = Math.Min(lo, r);
    hi = Math.Max(hi, r);
}
Console.WriteLine($"dice from {lo} to {hi}");
Console.WriteLine(Fib(20));

static int Fill(char[][] g, int x, int y, char c)
{
    if (g[y][x] != '.')
        return 0;
    g[y][x] = c;
    return 1 + Fill(g, x + 1, y, c) + Fill(g, x - 1, y, c) + Fill(g, x, y + 1, c) + Fill(g, x, y - 1, c);
}

static int Fib(int n) => n < 2 ? n : Fib(n - 1) + Fib(n - 2);
