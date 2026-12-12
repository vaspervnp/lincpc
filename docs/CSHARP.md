# C# on LinCPC

`tools/lcs.py` compiles a C# program to a LinCPC executable. It runs on the PC, like the C++ compiler, and what comes out is Z80 code: nothing is interpreted on the CPC and there is no .NET there. The same source file runs on the PC with .NET 10 (`dotnet run file.cs`), and the tests hold the two against each other: what a program writes inside LinCPC must be what .NET writes.

It compiles most of the language a program of ordinary size is written in: classes, interfaces, structs, records and tuples, generics, delegates and lambdas, local functions, exceptions, pattern matching, `async`, LINQ, the collections, all of C#'s number types with `decimal`, files, and through `static extern` everything the C library of LinCPC offers. What is still missing is in section 8, and what it costs in bytes and milliseconds in section 7: a Z80 with 6K of heap is not where .NET grew up.

```csharp
using System;
using System.Collections.Generic;
using System.Linq;

var stock = new Dictionary<string, (int count, decimal price)>
{
    ["disc"] = (12, 2.50m), ["joystick"] = (3, 14.99m), ["tape"] = (40, 0.80m),
};
foreach (var (name, item) in stock.OrderByDescending(kv => kv.Value.count * kv.Value.price))
    Console.WriteLine($"{name,-9}{item.count,4} x {item.price,6} = {item.count * item.price,7}");
Console.WriteLine($"in all {stock.Values.Sum(i => i.count * i.price)}");
```

```
$ tools/lcs.py stock.cs -o STOCK

root@lincpc:/root# cp /media/fd0/stock /usr/bin/stock; chmod 755 /usr/bin/stock
root@lincpc:/root# stock
joystick    3 x  14.99 =   44.97
tape       40 x   0.80 =   32.00
disc       12 x   2.50 =   30.00
in all 106.97
```

![C# programs in LinCPC](img/rvm-csharp-net.png)

(Retro Virtual Machine with the M4 and SYMBiFACE II add-ons: `sdk/examples/stock.cs`, the program above; one that counts words in a dictionary, writes them to a file on the SD card with LINQ and reads it back; and `sdk/examples/net.cs`, which fetches a page from a web server on the PC through `socket` and `connect`.)

![The first C# programs in LinCPC](img/rvm-csharp.png)

(`sdk/examples/hello.cs` and `tests/cs/shop.cs`, there too.)

## 1. Compiling

```
tools/lcs.py prog.cs [-o PROG] [--pages N] [--stack N] [--unchecked] [--cpp FILE] [-S]
```

- `--pages N`: the program's private memory in pages of 256 bytes: its constants, its heap and its stack. 24 (6K) if nothing is said, 48 at most. All programs that run share 64 pages, so ask for what the program needs, not more.
- `--stack N`: how many bytes of that the heap leaves to the stack (512).
- `--unchecked` leaves out the tests for null references and division by zero (section 8), for a program that is known to be right and needs the room or the time.
- `--cpp FILE` keeps the C++ that was made of the source, `-S` the assembler too.

The result is an ordinary LinCPC program: copy it to `/usr/bin` and make it executable, as with a C++ program ([SDK.md](SDK.md)). It needs a RAM expansion, as every program of that size does: the smallest C# program is 3.7K, and one that does something is 10K. A program over 64K comes as two files, `PROG` and `PROG.1`, which belong side by side in the same directory.

**How it works.** `lcs` reads the C# source, checks it by C#'s rules (types, overloads, conversions, what may be assigned to what) and writes C++, which `tools/lcc.py` compiles together with the runtime, `sdk/cs/csrt.cpp` (with `csnum.cpp` for `long` and `double` and `csdec.cpp` for `decimal`). A mistake in the program is reported by `lcs` with the file and the line; the C++ compiler never sees a wrong program. Only the routines of the runtime that the program uses are compiled into it. A program larger than a bank (15.8K of code) becomes one in several parts by itself.

```
strings.cs(12): error: the value of n is a string, and an int is needed
```

The part of .NET's library that is written in C# itself is in `sdk/cs/prelude.cs`: the exceptions, `Dictionary`, `HashSet`, `Stack`, `Queue`, LINQ, the tuples, `File`, `Random` and the rest. `lcs` reads it with every program and compiles of it only the classes the program names, and of those only the methods it calls. A generic class is compiled anew for every set of types it is used with, as a template in C++: `Dictionary<string, int>` and `Dictionary<int, string>` are two classes of about 3K each.

## 2. The language

| | |
|---|---|
| a file | `using` lines and `namespace` (accepted, not needed), types, and statements at the top of the file with `args` (they are the `Main` of a class `Program`; a `return 3;` among them is the program's exit status); or `static void Main()`, `static int Main(string[] args)`, `static async Task Main()` |
| types | `bool` `char` `string` `object`, the numbers of section 3, classes, interfaces, structs, records, enums, delegates, tuples `(int, string name)`, `T[]` (and arrays of arrays), generic types, `T?` (a reference that may be null; `int?` and the like: a number that may be missing); `var` |
| classes | fields, constants, static members and static constructors, methods (several of one name), constructors with `: base(...)` and `: this(...)`, one base class and any number of interfaces, `virtual` `override` `abstract`, `base.Method()`, properties (automatic with a first value, `=> value`, written-out `get` and `set`, virtual ones), indexers `this[...]` with one or more parameters, operators (`+ - * / % == != < > <= >=`, unary `- ! ~ ++ --`, `implicit` and `explicit` conversions), `override` of `ToString`, `Equals` and `GetHashCode`, classes inside classes, `partial`, `static class`, extension methods (`this` in front of the first parameter) |
| generics | classes, interfaces, structs, records, methods and delegates with type parameters; the types of a call are found from its arguments, lambdas included. `where` is accepted and not checked: what a method does with a `T` must work for the types it is used with |
| structs, records, tuples | `struct` with constructors, methods, interfaces: a copy wherever C# makes one; `Equals` and `GetHashCode` by its fields. `record` and `record struct`, also with `(int X, int Y)` behind the name and a base record: the properties, the constructor, `ToString`, `==`, `with { ... }`. Tuples of two to five parts, with names, taken apart with `var (a, b) = ...`, `(a, b) = (b, a)`, `foreach (var (k, v) in ...)` |
| delegates and lambdas | `Func<...>`, `Action<...>`, `Predicate<T>`, `Comparison<T>` and delegate types of one's own; `x => ...`, `(a, b) => { ... }`; the name of a method where a delegate is wanted, `obj.Method` too. A lambda and the method it is written in share the variables it uses, as in C#. Functions inside a method (before or after their use, calling each other, using the method's variables) |
| statements | `if` `else`, `while`, `do`, `for`, `foreach` (arrays, lists, strings, the collections, anything with `GetEnumerator()`), `switch` (numbers, characters, enums, strings, patterns with `when`), `break`, `continue`, `return`, `try` `catch` `when` `finally`, `throw`, `using` (both forms), declarations with `const`, `unchecked { }` |
| expressions | all operators of C# on numbers, bools and strings, `?:`, `??`, `??=`, `?.`, `is`, `as`, casts, `++` `--`, `+=` and the rest, `ref` and `out` (also `out int n` on the spot, and `out _`), named arguments, default values of parameters, `params`, `new T[n]`, `new[] { ... }`, `[a, b, c]`, `new()`, object and collection initializers (`{ X = 1 }`, `{ a, b }`, `{ ["k"] = v }`, `{ { k, v } }`), `default`, `nameof`, `typeof(T)`, `x switch { ... }`, `throw` as an expression, `await` |
| patterns | behind `is`, `case` and in a `switch` expression: a constant, `null`, `< 5` `>= 'a'`, a type, `Type name`, `var x`, `_`, `{ Prop: pattern }`, `not`, `and`, `or` |
| strings | `"..."`, `@"..."`, `$"...{value}..."` with a width (`{n,6}`) and the formats `X`, `D`, `F` and `N` (`{n:X4}`, `{d:F2}`); `+` with anything; `==` compares the characters |
| `async` | accepted, and simple: a method marked `async` runs to its end when it is called, and `await` takes its result. A `Task<T>` is the value itself. There is one thread in a program here, so nothing runs meanwhile |

Arguments, the two sides of an operator and the parts of a string are worked out from left to right, as C# promises. (The C++ compiler underneath goes from right to left; `lcs` puts values in variables of its own first wherever that could be seen.)

## 3. Numbers and characters

| C# | bits | |
|---|---|---|
| `int`, `uint` | 32 | as in .NET: `100000 * 70000` gives -1589934592 on both |
| `short`, `ushort` | 16 | |
| `byte`, `sbyte` | 8 | |
| `long`, `ulong` | 64 | |
| `float` | 32 | IEEE 754, the C++ compiler's own |
| `double` | 64 | IEEE 754, every operation rounded as the standard says; written with the shortest digits that give the same number back, as .NET writes it (`0.1 + 0.2` is `0.30000000000000004`) |
| `decimal` | 128 | 96 bits and a scale, as in .NET: `1.10m` stays `1.10`, `1m / 3m` is `0.3333333333333333333333333333`, `0.1m + 0.2m == 0.3m` |
| `char` | 8 | a character of the CPC, not UTF-16. A source may only hold characters up to code 255 in its strings |
| an enum | 16 | values from -32768 to 32767 |
| `bool` | 8 | |
| `int?`, `decimal?`, `Point?` ... | | a number, an enum or a struct that may be missing: `HasValue`, `Value`, `GetValueOrDefault`, `?? value`, `is int n`, and the operators, which give null when a side is |

Arithmetic follows C#: `byte + byte` is an `int`, an `int` and a `uint` give a `long`, a `decimal` and a `double` together want a cast, a constant that does not fit is an error, overflow wraps round, a `double` cast to an `int` it does not fit in gives the largest one. `Math` has `Abs` `Min` `Max` `Sign` `Sqrt` `Cbrt` `Pow` `Exp` `Log` `Log10` `Log2` `Sin` `Cos` `Tan` `Asin` `Acos` `Atan` `Atan2` `Floor` `Ceiling` `Truncate` `Round` `PI` `E`; `MathF` the same for `float`.

A number, a string or a struct can stand where an `object` is asked for (`object o = 5`, `List<object>`, `Dictionary<string, object>`), and comes back with a cast or a pattern (`(int)o`, `o is string s`, `case double d:`).

## 4. The library

| | |
|---|---|
| `Console` | `Write`, `WriteLine` (anything; also with a format: `("{0} of {1}", a, b)`), `ReadLine`, `ReadKey()` and `ReadKey(true)` (with `Key`, `KeyChar`; the cursor keys come as `ConsoleKey.UpArrow` ...), `KeyAvailable`, `Clear`, `SetCursorPosition`, `Beep`, `Error` and `Out` |
| `string` | `Length`, `s[i]`, `Substring`, `IndexOf` (string or character, with a start), `LastIndexOf(char)`, `Contains`, `StartsWith`, `EndsWith`, `ToUpper`, `ToLower`, `Trim`, `TrimStart`, `TrimEnd`, `PadLeft`, `PadRight`, `Replace`, `Split(char)`, `ToCharArray`, `Equals` (also with `StringComparison`), `CompareTo`; `string.Join` (an array, a list, anything to go through, or values), `Concat`, `Format`, `IsNullOrEmpty`, `IsNullOrWhiteSpace`, `Compare`, `CompareOrdinal`, `Empty`, `new string(char, n)`, `new string(char[])` |
| numbers | `Parse` and `TryParse` of every number type, `ToString()`, `ToString("X4")` and `("F2")`, `CompareTo`, `Equals`, `GetHashCode`, `MaxValue` and `MinValue`, `double.NaN` `IsNaN` `IsInfinity` and their like, `BitConverter.DoubleToInt64Bits` and back |
| `char` | `IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsWhiteSpace`, `IsUpper`, `IsLower`, `ToUpper`, `ToLower` (for the letters a to z) |
| `List<T>` | `Add`, `AddRange`, `Insert`, `InsertRange`, `RemoveAt`, `Remove`, `RemoveAll`, `RemoveRange`, `Clear`, `Contains`, `IndexOf`, `Find`, `FindAll`, `FindIndex`, `FindLast`, `Exists`, `TrueForAll`, `ForEach`, `ConvertAll`, `GetRange`, `Sort()` and `Sort(comparison)`, `Reverse`, `BinarySearch`, `ToArray`, `Count`, `list[i]` |
| `Dictionary<K, V>` | `Add`, `d[key]`, `TryGetValue`, `TryAdd`, `GetValueOrDefault`, `ContainsKey`, `ContainsValue`, `Remove`, `Clear`, `Count`, `Keys`, `Values`, `foreach` over `KeyValuePair<K, V>`. The entries come in the order .NET gives them (as they were added; a removed entry's place is taken by the next one added) |
| `HashSet<T>`, `Stack<T>`, `Queue<T>` | `Add` `Contains` `Remove` `UnionWith` `IntersectWith` `ExceptWith` `IsSubsetOf` `Overlaps`; `Push` `Pop` `Peek` `TryPop` `TryPeek`; `Enqueue` `Dequeue` `Peek` `TryDequeue` `TryPeek`; `Count`, `Clear`, `Contains`, `ToArray`, `foreach` |
| arrays | `Length`, `a[i]`, `foreach`; `Array.Sort` (also with a comparison), `Reverse`, `IndexOf`, `Fill`, `Copy`, `Resize`, `Empty<T>`, `Exists`, `Find`, `FindIndex` |
| LINQ | on arrays, lists, strings, the collections and what LINQ itself gives: `Where`, `Select` (also with the index), `SelectMany`, `OrderBy`, `OrderByDescending`, `ThenBy`, `ThenByDescending`, `Order`, `GroupBy`, `Distinct`, `Union`, `Intersect`, `Except`, `Concat`, `Append`, `Reverse`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `Zip`, `First`, `FirstOrDefault`, `Last`, `LastOrDefault`, `Single`, `SingleOrDefault`, `ElementAt`, `Count`, `Any`, `All`, `Contains`, `Sum`, `Min`, `Max`, `MinBy`, `MaxBy`, `Average`, `Aggregate`, `SequenceEqual`, `ToList`, `ToArray`, `ToDictionary`, `ToHashSet`, `Enumerable.Range`, `Repeat`, `Empty` |
| `StringBuilder` | `Append` (anything), `AppendLine`, `ToString`, `Length`, `Clear` |
| exceptions | `Exception` with `Message`, `InnerException`, `ToString`, `GetType().Name`; the usual ones (`InvalidOperationException`, `ArgumentException` and its two children, `FormatException`, `IndexOutOfRangeException`, `NullReferenceException`, `DivideByZeroException`, `OverflowException`, `InvalidCastException`, `KeyNotFoundException`, `NotSupportedException`, `NotImplementedException`, `OutOfMemoryException`, `IOException`, `FileNotFoundException`, `DirectoryNotFoundException`, `UnauthorizedAccessException` ...) and classes of one's own that extend them |
| files | `File.ReadAllText`, `ReadAllLines`, `WriteAllText`, `WriteAllLines`, `AppendAllText`, `AppendAllLines`, `Exists`, `Delete`, `Copy`, `Move`, `OpenText`, `CreateText`, `AppendText`; `StreamReader` (`ReadLine`, `Read`, `Peek`, `ReadToEnd`, `EndOfStream`) and `StreamWriter` (`Write`, `WriteLine`), both for `using`; `Directory.Exists`, `CreateDirectory`, `Delete`, `GetFiles`, `GetDirectories`, `GetCurrentDirectory`, `SetCurrentDirectory`; `Path.Combine`, `GetFileName`, `GetExtension`, `GetFileNameWithoutExtension`, `GetDirectoryName`, `GetFullPath`; `FileInfo` with `Length` |
| the system | `Environment.Exit`, `NewLine`, `GetCommandLineArgs`, `CurrentDirectory`, `MachineName`, `ProcessId`, `TickCount`; `DateTime.Now` with its parts and `ToString("yyyy-MM-dd HH:mm:ss")`; `Stopwatch` (in steps of a second: the clock the system has); `Thread.Sleep`; `Process.Start(program, arguments)`, `WaitForExit`, `ExitCode`, `Kill`; `GC.Collect`, `GC.CollectionCount` |
| `Random` | `Next()`, `Next(n)`, `Next(a, b)`, `NextDouble()`, `Random.Shared`. `new Random(seed)` gives the numbers .NET gives for that seed (`Next(n)` for n up to a million) |
| `Task` | `Task.FromResult`, `Task.CompletedTask`, `Task.Delay`, `Task.Run`, `Task.WhenAll`, `.Result`, `.Wait()` |

What a program names and is not here is refused with "is not there (or not yet)".

## 5. LinCPC itself: `static extern`

Whatever the C library has ([SDK.md](SDK.md), section 5: processes, pipes, sockets, the terminal, the consoles, system information), a C# program reaches by declaring it:

```csharp
using System.Runtime.InteropServices;

short fd = Lin.socket(1);
byte[] host = { 192, 168, 1, 10 };
if (fd >= 0 && Lin.connect(fd, host, 80) == 0)
{
    string ask = "GET / HTTP/1.0\r\n\r\n";
    Lin.write(fd, ask, (short)ask.Length);
    var buf = new byte[128];
    short n = Lin.read(fd, buf, 128);
    Console.WriteLine($"{n} bytes, the first is {(char)buf[0]}");
    Lin.close(fd);
}

static class Lin
{
    [DllImport("libc")] public static extern short socket(short type);
    [DllImport("libc")] public static extern short connect(short fd, byte[] address, short port);
    [DllImport("libc")] public static extern short write(short fd, string text, short count);
    [DllImport("libc")] public static extern short read(short fd, byte[] buffer, short count);
    [DllImport("libc")] public static extern short close(short fd);
}
```

The types say how C sees the arguments. A `short` or `ushort` is C's `int` (16 bits here), an `int` or `uint` its `long`, a `byte`, `char` or `bool` its `char`; a `string` is a `char *` to its characters, which end in a 0; an array is a pointer to its elements; `ref short` is an `int *`. A method that gives a `string` gets a copy of the C string that came back. Classes, lists, `long`, `double` and `decimal` cannot be handed to C. `[DllImport("name.h")]` includes that header of the SDK (or one beside the program) as well; `EntryPoint = "name"` calls a routine under another name. The library's own classes are built this way: `File`, `Directory` and `Process` in `sdk/cs/prelude.cs` are C# over `open`, `read`, `opendir`, `spawn` and `wait`. `sdk/examples/net.cs` is the program above made whole: it reads the answer to its end and shows the first and the last line.

## 6. Exceptions

`try`, `catch` (by class, with a variable, with `when`), `finally`, `throw` and `throw;` work as in C#, across methods and across the parts of a large program; `using` disposes on the way out. What the runtime finds itself is thrown as the exception .NET throws: an index out of range, a null reference, a division by zero, a bad cast, a number that cannot be parsed, a missing key or file, no memory left.

A program that ends with an exception writes .NET's first line (`Unhandled exception. System.FormatException: ...`) without the lines of the stack that follow it, and ends with status 1. A program that contains no `try` at all is compiled without the machinery for catching, and is the smaller for it.

## 7. Memory, and what things cost

**The garbage collector.** Every object, array and string a program makes is a block of the program's heap. Nothing is counted while it runs; when the heap is full, the collector marks what can still be reached, from the stack, the static fields and from there through the fields of objects and the elements of arrays, and frees the rest. Blocks do not move. The stack is looked at byte by byte: whatever looks like a reference counts as one, so a block is sometimes kept longer than needed and never freed too early. A collection of a few hundred objects takes about a tenth of a second. A block has three bytes in front of it; a string is its `Length`, its characters and a 0.

The runtime does not leave to the collector what it knows to be dead: the work arrays of a `double` being written or read (up to 600 bytes for the smallest numbers) and the room a string outgrew while it was put together are freed on the spot. A list, a `StringBuilder` and a string that is being put together grow where they stand when the room behind them is free, without a copy.

If the collector cannot make room, the program ends as .NET would have it, `Unhandled exception. System.OutOfMemoryException` (or the program catches it). A recursion without end ends with `Stack overflow.` instead of running into the system.

**Where the memory goes.** The private memory of `--pages` holds three things: the program's constants (its string literals: 2K to 5K in the larger tests), the stack, and the heap with what is left: 8 to 9K at the most, with 48 pages. A program with many `double` or `decimal` variables in one method has a large stack frame (8 and 16 bytes each), and such numbers on the stack can look like references to the collector and keep garbage alive. If a program runs out of memory with little in it, give it more pages.

**What fits.** A `List<int>` of 200 numbers is 1K in one piece (its room doubles: 4, 8, 16 ...). A `Dictionary<int, int>` keeps five arrays, 14 bytes for every entry it has room for, and room for 4, 8, 16 ... entries: 1.8K from 65 entries on, 3.6K from 129. Collections of a hundred or two hundred entries are what a program here can hold; a thousand of anything is not.

Because blocks do not move, free memory can be in pieces. A program that keeps several arrays of some hundred bytes and makes new ones can find no piece large enough though bytes enough are free: in one trial 4.6K of 9K were free, in seven pieces, and a list that asked for 1K ended the program with `OutOfMemoryException`. What helps: `new List<int>(200)`, which takes the room at once and never copies; collections made once and kept, not made anew in a loop; and no more large things alive at a time than needed.

**What is an object.** More than in .NET. A struct is an object that is copied where C# copies the value: `Point b = a;` allocates. So do a number in an `object` or an `int?` (a small box each), a tuple, a `KeyValuePair` in a `foreach` over a dictionary, a lambda that uses variables of its method (and those variables, which move to the heap). All of it is collected, but none of it is free: where speed counts, use classes, plain numbers and `for` loops.

**Size.** Only what a program uses is in it:

| | bytes |
|---|---|
| one `Console.WriteLine("Hello")` | 3700 |
| `sdk/examples/hello.cs`: a class, a `List<T>`, strings put together | 9500 |
| a `Dictionary<string, int>` written and read | 10100 |
| a `List<int>` through `Where`, `Select`, `Sum` and `OrderBy` | 13900 |
| the first `try` of a program | + 3900 |
| `long`: `*` `+` `/` and printing | + 6600 |
| `double`: the same | + 16700, and 29000 with `Parse`, `Math.Sin`, `Sqrt` and `Pow` |
| `decimal`: the same | + 8300, and 13500 with `Parse`, `Math.Round`, `%` and `F2` |
| the test programs of section 9 | 6K to 83K |

**Speed.** An `int` has 32 bits and a Z80 has 8, so arithmetic is the price of being true to C#. Measured in LinCPC, per step:

| | |
|---|---|
| a loop step with an `int` counter and an addition | 0.3 ms |
| the same with `short` | 0.12 ms |
| a multiplication | 0.3 ms |
| a division or `%` | 0.4 ms when both numbers fit in 16 bits, up to 3 ms when they do not |
| calling a method; a lambda or a delegate | 0.2 ms; 0.5 ms |
| `a[i] = ...` (the index is checked) | 0.5 ms |
| `new` of a small object | about 3 ms |
| copying a struct, a number into an `object` and back, making a tuple | about 4 ms each (each is a `new`) |
| putting a string together (`"n" + i`) | 4 to 7 ms |
| `throw` and `catch` | 6 ms |
| `long`: an addition, a multiplication, a division | 1.5 ms, 5 ms, 20 ms |
| `double`: a multiplication, a division, `Math.Sin` | 8 ms, 20 ms, 0.1 to 0.3 s |
| `decimal`: an addition, a multiplication | 15 ms, 13 to 20 ms |
| `decimal`: a division | 40 ms when it comes out even, 0.3 s when it runs to 28 digits, 1.7 s when the divisor has more than four digits |
| `List<int>`: `Add`, `list[i]`, a step of `foreach` | 0.9 ms, 0.9 ms, 0.4 ms |
| `Dictionary<int, int>`: an entry added, one looked up | 20 ms (a new one filled with 100 entries: 2 s), 5 ms |
| `Dictionary<string, int>`: the same | 30 ms, 9 ms |
| `HashSet<int>.Add` | 19 ms |
| `Random.Next(n)` | 8 ms (17 ms for n above 65535) |
| `list.Sort()` of 200 numbers | 6 s |
| `Where`, `Select` and `Sum` over a list of 200 | 0.7 s |
| `OrderBy` over a list of 100 | 7 s |

The collections are C# themselves, compiled like the program, and pay 0.5 ms for every array element they touch: a sort of 200 numbers touches some thousands. A game sorts ten scores without anybody noticing; two hundred records are a matter of seconds. Where it counts, an array and a loop of one's own are several times faster than a dictionary.

Finding the 303 primes below 2000 by trial division takes 18 seconds; the same loop as a C++ program, with its 16-bit `int`, takes 13. `Fib(20)` the slow way, 21891 calls, takes 8 seconds. Programs that mostly move text and call the system will not notice; programs that calculate will, as they do in C++ on this machine. Use `short` where the numbers are small and it matters, and `float` rather than `double` where seven digits do.

## 8. What is different from .NET, and what is missing

Different, and it stays:

- `char` has 8 bits; strings are bytes and cannot hold a character with code 0.
- An enum has 16 bits.
- One thread: `async` methods run at once, `Task.Delay` waits, there is no `Thread` to start and nothing to `lock`.
- LINQ does its work when it is called and gives a `List<T>` (or what the method's name says); `IEnumerable<T>` as a type means such a list. A program that relies on a query being put off until it is gone through will see the difference; one that just goes through it will not.
- A struct, a tuple, a boxed number are objects of the heap (section 7). They behave as values.
- `string.Compare`, `CompareTo`, `Sort` and `OrderBy` put strings in the order .NET's invariant culture gives the characters of ASCII (punctuation, digits, letters; `a` before `A` before `b`), which is what .NET does on a PC without a language set. The characters above 127 follow by their codes.
- `Stopwatch` and `Environment.TickCount` go in steps of a second.
- `GetType()` of a `List<T>` says ``List`1`` without its type.
- A program that ends with an exception writes .NET's first line without the lines of the stack that follow it.

Checked, and it can be turned off: using a null reference and dividing by zero throw as in .NET. `--unchecked` leaves those tests out (5 bytes each).

Missing still:

- Events, and `+=` of delegates: a delegate holds one method.
- `yield` (fill a list and return it), LINQ's query words (`from x in ... select`), `IEnumerable<T>` implemented by a class of one's own as a type to pass around (`foreach` over it works).
- Patterns with positions or lists (`is (1, 2)`, `[first, ..]`), ranges and `^1`, arrays of several dimensions, `goto`, `checked`, `lock`, pointers, `Span`, attributes (read and ignored, `DllImport` apart), reflection, `dynamic`.
- A generic function inside a method, a generic virtual method, methods with a body in an interface, tuples of more than five parts, taking apart a tuple inside a tuple.
- A lambda needs a delegate type to become: `var f = x => x + 1;` is refused.
- For `decimal`: the formats `N` and `C`; for all numbers: formats of a language (`"1.234,50"`).
- Classes for the network (`TcpClient` ...): use `socket`, `connect`, `read` and `write` through `static extern` (section 5).
- A compiler that runs on the CPC. `lcs` is 7900 lines of Python that hand 10 to 80K of C++ to another compiler; the CPC's own `cc` compiles C in three passes that barely fit. It stays on the PC.

## 9. Tests

```bash
make test-cs
```

compiles the 24 programs of `tests/cs` and runs each inside LinCPC in the emulator; what it writes must be, line for line, what `dotnet run` writes for the same file on the PC:

| | |
|---|---|
| `basics` `strings` `classes` `arrays` `lists` `shop` `order` `more` `input` `garbage` `hello` | numbers and operators, strings, classes, arrays, lists, a stock list, the order things are worked out in, `ref` and `out` and the other corners, input from the keyboard, ten times more garbage than memory |
| `errors` | `try` `catch` `finally`, filters, exception classes, what the runtime throws, `using`, interfaces |
| `longs` `doubles` `maths` `decimals` | `long` `ulong` `sbyte`, division by large numbers; `double` and `float` with the bits of 400 results; `Math`; `decimal`: scales, rounding, division, conversions, parsing; in each, the order the two sides of an operator are worked out in |
| `funcs` | lambdas and the variables they share, functions inside methods, method names as delegates, generic classes and methods, default, named and `params` arguments, extension methods |
| `colls` `linq` | `Dictionary` (with removals: the order of its entries), `HashSet`, `Stack`, `Queue`, `List<T>`'s methods, sorting; LINQ with `OrderBy`, `ThenBy`, `GroupBy`, formats |
| `misc` | patterns, `switch` expressions, `?.` `??=`, operators and conversions, indexers, `Equals` and `GetHashCode` as keys, static constructors, nested and partial classes, `new()`, `[a, b]`, `async` |
| `boxes` `values` | numbers and strings as objects, `int?`; structs (who sees whose changes), tuples, records |
| `files` | files, directories, readers and writers, the messages of their exceptions, `Random` with seeds, `DateTime`, the program's arguments |
| `extras` | one call of each method of the library that the others leave out: of `List<T>`, the collections, `Array`, LINQ, `string`, `char`, files and directories |

Five of them run a second time built with `--gc-stress`, where the program collects its garbage before every single allocation and spoils what it frees: a reference the collector did not see would change the output. Then twelve programs only LinCPC can be asked: seven that end badly (an index out of range, `throw`, a bad number, a bad cast, no memory left, with and without a `try` in the program, a recursion without end, a file that is not there), `Environment.Exit` and a `return 7;` at the top of the file, one that calls the C library through `static extern`, starts itself as a child process and waits for it, and one that reads keys as they are pressed (letters, cursor keys, Enter), clears the screen and writes where it likes on it. And 40 sources that `lcs` must refuse, each with its line and the reason.

The emulator of the tests has no M4 Board, so files on the SD card and sockets were tried in Retro Virtual Machine with the M4 and SYMBiFACE II add-ons, by hand: the three programs of the picture at the top. The file one of them wrote was read on the PC, and the web server on the PC saw the request of the other.

What nothing covers: `Process.Kill`, `Console.Beep`, a file the system refuses for its permissions (`UnauthorizedAccessException`), a real CPC, and programs near the limits of memory, where the pieces the free memory is in and the collector's habit of keeping what looks referenced decide (section 7).
