# C# on LinCPC

`tools/lcs.py` compiles a C# program to a LinCPC executable. It runs on the PC, like the C++ compiler, and what comes out is Z80 code: nothing is interpreted on the CPC and there is no .NET there. The same source file runs on the PC with .NET 10 (`dotnet run file.cs`), and the tests hold the two against each other: what a program writes inside LinCPC must be what .NET writes.

This is the first version. It compiles a real part of C#: classes with inheritance and virtual methods, properties, enums, strings with `$"..."`, arrays, `List<T>`, `StringBuilder`, and it has a garbage collector. A good deal is still missing (section 6), and what allocates memory is not fast (section 5).

```csharp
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
```

```
$ tools/lcs.py sdk/examples/hello.cs -o HELLOCS
HELLOCS: 8151 bytes (code 7677, zeroed 101, 449 relocations, 24 pages of memory)

root@lincpc:/root# cp /media/fd0/hellocs /usr/bin/hellocs; chmod 755 /usr/bin/hellocs
root@lincpc:/root# hellocs Amstrad
Hello, Amstrad, from C#!
1x1 2x2 3x3 4x4 5x5 = 55 in all
```

![C# programs in LinCPC](img/rvm-csharp.png)

(That program and `tests/cs/shop.cs` in Retro Virtual Machine with the M4 and SYMBiFACE II add-ons.)

## 1. Compiling

```
tools/lcs.py prog.cs [-o PROG] [--pages N] [--stack N] [--cpp FILE] [-S]
```

- `--pages N`: the program's private memory in pages of 256 bytes, its heap and its stack. 24 (6K) if nothing is said. All programs that run share 64 pages, so ask for what the program needs, not more.
- `--stack N`: how many bytes of that the heap leaves to the stack (512).
- `--cpp FILE` keeps the C++ that was made of the source, `-S` the assembler too.

The result is an ordinary LinCPC program: copy it to `/usr/bin` and make it executable, as with a C++ program ([SDK.md](SDK.md)). It needs a RAM expansion, as every program of that size does: the smallest C# program is 5K.

**How it works.** `lcs` reads the C# source, checks it by C#'s rules (types, overloads, conversions, what may be assigned to what) and writes C++, which `tools/lcc.py` compiles together with the runtime, `sdk/cs/csrt.cpp`. A mistake in the program is reported by `lcs` with the file and the line; the C++ compiler never sees a wrong program. Only the routines of the runtime that the program uses are compiled into it. A program larger than a bank (15.8K of code) becomes one in several parts by itself.

```
strings.cs(12): error: the value of n is a string, and an int is needed
```

## 2. The language

| | |
|---|---|
| a file | `using` lines (accepted, not needed), `namespace` (accepted), classes and enums, and statements at the top of the file with `args` (they are the `Main` of a class `Program`); or `static void Main()`, `static void Main(string[] args)`, the same with `int` |
| types | `bool` `byte` `char` `short` `ushort` `int` `uint` `string` `object`, classes, enums, `T[]` (and arrays of arrays), `List<T>`, `StringBuilder`; `var`; `T?` for a reference that may be null |
| classes | fields, constants, static members, methods (several of one name), constructors with `: base(...)` and `: this(...)`, one base class, `virtual` `override` `abstract`, `base.Method()`, properties (`{ get; set; }` with a first value, `{ get; }`, `=> value`, written-out `get` and `set`, virtual ones), `static class`, `ToString()` to override, object initializers `new T { X = 1 }` |
| statements | `if` `else`, `while`, `do`, `for`, `foreach` (arrays, lists, strings), `switch` on numbers, characters, enums and strings, `break`, `continue`, `return`, `throw new ...Exception("text")`, declarations with `const` |
| expressions | all operators of C# on numbers, bools and strings, `?:`, `??`, `is`, `is Class name`, `is null`, `as`, casts, `++` `--`, `+=` and the rest, `ref` and `out` (also `out int n` on the spot, and `out _`), `new T[n]`, `new[] { ... }`, `{ ... }` for arrays, `new List<T> { ... }`, `default`, `nameof` |
| strings | `"..."`, `@"..."`, `$"...{value}..."` with a width (`{n,6}`) and the formats `X` and `D` (`{n:X4}`); `+` with anything; `==` compares the characters |

Arguments, the two sides of an operator and the parts of a string are worked out from left to right, as C# promises. (The C++ compiler underneath goes from right to left; `lcs` puts values in variables of its own first wherever that could be seen.)

## 3. Numbers and characters

| C# | bits | |
|---|---|---|
| `int`, `uint` | 32 | as in .NET: `100000 * 70000` gives -1589934592 on both |
| `short`, `ushort` | 16 | |
| `byte` | 8 | |
| `char` | 8 | a character of the CPC, not UTF-16. A source may only hold characters up to code 255 in its strings |
| an enum | 16 | values from -32768 to 32767 |
| `bool` | 8 | |

`long`, `ulong`, `sbyte`, `float`, `double` and `decimal` are not there yet. Arithmetic follows C#: `byte + byte` is an `int`, an `int` and a `uint` together are refused (in .NET they give a `long`), a constant that does not fit is an error, overflow wraps round.

## 4. The library

| | |
|---|---|
| `Console` | `Write`, `WriteLine` (a string, a number, a character, a bool, an enum, an object), `ReadLine` |
| `string` | `Length`, `s[i]`, `Substring`, `IndexOf` (string or character, with a start), `LastIndexOf(char)`, `Contains`, `StartsWith`, `EndsWith`, `ToUpper`, `ToLower`, `Trim`, `TrimStart`, `TrimEnd`, `PadLeft`, `PadRight`, `Replace`, `Split(char)`, `ToCharArray`, `Equals`; `string.Join`, `string.Concat`, `string.IsNullOrEmpty`, `string.CompareOrdinal`, `string.Empty`, `new string(char, n)`, `new string(char[])` |
| numbers | `int.Parse`, `int.TryParse`, `ToString()`, `ToString("X4")`, `CompareTo`, `MaxValue` and `MinValue` of every type |
| `char` | `IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsWhiteSpace`, `IsUpper`, `IsLower`, `ToUpper`, `ToLower` (for the letters a to z) |
| `Math` | `Abs`, `Min`, `Max` |
| `List<T>` | `Add`, `Insert`, `RemoveAt`, `Remove`, `Clear`, `Contains`, `IndexOf`, `ToArray`, `Count`, `list[i]`, `foreach`, `new List<T>(capacity)`, `new List<T> { ... }` |
| `StringBuilder` | `Append` (a string, a character, a number), `AppendLine`, `ToString`, `Length`, `Clear` |
| arrays | `Length`, `a[i]`, `foreach` |
| the rest | `Environment.Exit`, `Environment.NewLine`, `GC.Collect`, `GC.CollectionCount`, `object.ReferenceEquals` |

What a program names and is not here is refused with "is not there (or not yet)".

## 5. Memory, and how fast it is

**The garbage collector.** Every object, array and string a program makes is a block of the program's heap. Nothing is counted while it runs; when the heap is full, the collector marks what can still be reached, from the stack, the static fields and from there through the fields of objects and the elements of arrays, and frees the rest. Blocks do not move. The stack is looked at word by word: whatever looks like a reference counts as one, so a block is sometimes kept longer than needed and never freed too early. A collection of a few hundred objects takes about a tenth of a second. A block has three bytes in front of it; a string is its `Length`, its characters and a 0.

If the collector cannot make room, the program ends as .NET would have it, `Unhandled exception. System.OutOfMemoryException`. A recursion without end ends with `Stack overflow.` instead of running into the system (the C library's function prologue checks it; a C++ program can ask for the same with `stackguard()`, and programs that `cc` builds on the CPC have it always).

**Speed.** An `int` has 32 bits and a Z80 has 8, so arithmetic is the price of being true to C#. Measured in LinCPC, per step:

| | |
|---|---|
| a loop step with an `int` counter and an addition | 0.3 ms |
| the same with `short` | 0.12 ms |
| a multiplication | 0.3 ms |
| a division or `%` | 0.4 ms when both numbers fit in 16 bits, up to 3 ms when they do not |
| `a[i] = ...` (the index is checked) | 0.5 ms |
| `new` of a small object | about 3 ms |
| putting a string together (`"n" + i`) | about 4 ms |

Finding the 303 primes below 2000 by trial division takes 18 seconds; the same loop as a C++ program, with its 16-bit `int`, takes 13. `Fib(20)` the slow way, 21891 calls, takes 8 seconds. Programs that mostly move text and call the system will not notice; programs that calculate will, as they do in C++ on this machine. Use `short` where the numbers are small and it matters.

## 6. What is different from .NET, and what is missing

Different, and it stays:

- `char` has 8 bits; strings are bytes and cannot hold a character with code 0.
- An enum has 16 bits.
- A program that ends with an exception writes .NET's first line (`Unhandled exception. System.FormatException: ...`) without the lines of the stack that follow it, and ends with status 1.
- Strings are compared and ordered by their character codes only (`==`, `string.CompareOrdinal`). `string.Compare` and `CompareTo`, which in .NET go by the rules of a language, are refused rather than answered differently.

Not checked, where .NET would throw:

- Using a reference that is null. The program reads whatever is at address 0 and goes on, or goes wrong.
- Division by zero (by a variable; a constant zero is refused).

Missing still:

- `try`, `catch`, `finally`: an exception always ends the program. Exception classes of your own.
- `long`, `float`, `double`, `decimal`.
- Interfaces, structs, generic classes and methods of your own, delegates and lambdas, LINQ, `async`, tuples, records, pattern matching beyond `is Class name`, `switch` expressions, operators and indexers of your own, nested classes, `partial`, `params`, default values of parameters, local functions, `?.`.
- `object` as a place for a number or a string (boxing).
- `Dictionary`, `Stack`, `Queue`, `HashSet`; `Console.ReadKey`; files; and everything of LinCPC itself that a C++ program reaches through the C library (processes, the network, the terminal).
- A compiler that runs on the CPC.

## 7. Tests

```bash
make test-cs
```

compiles the eleven programs of `tests/cs` (numbers and operators, strings, classes, arrays, lists, a stock list, the order things are worked out in, `ref` and `out` and the other corners, input from the keyboard, a program that makes ten times more garbage than it has memory) and runs each inside LinCPC in the emulator; what it writes must be, line for line, what `dotnet run` writes for the same file on the PC. Five of them run a second time built with `--gc-stress`, where the program collects its garbage before every single allocation and spoils what it frees: a reference the collector did not see would change the output. Then seven programs that end badly (an index out of range, `throw`, a bad number, a bad cast, no memory left, a recursion without end, `Environment.Exit`) with what they must write, and 30 sources that `lcs` must refuse, each with its line and the reason.
