# C# on LinCPC

`tools/lcs.py` compiles a C# program to a LinCPC executable. It runs on the PC, like the C++ compiler, and what comes out is Z80 code: nothing is interpreted on the CPC and there is no .NET there. The same source file runs on the PC with .NET 10 (`dotnet run file.cs`), and the tests hold the two against each other: what a program writes inside LinCPC must be what .NET writes.

It compiles most of the language a program of ordinary size is written in: classes, interfaces, structs, records and tuples, generics, delegates and lambdas, local functions, exceptions, pattern matching, `async`, LINQ, the collections, all of C#'s number types with `decimal`, files, and through `static extern` everything the C library of LinCPC offers. What goes beyond that comes as libraries, which a `using` line brings in (section 5): the network under .NET's names, from `TcpClient` to `HttpClient`, what only LinCPC has, and libraries of one's own, in C# or with a part in C++. What is still missing is in section 9, and what it costs in bytes and milliseconds in section 8: a Z80 with 6K of heap is not where .NET grew up.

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

(Retro Virtual Machine with the M4 and SYMBiFACE II add-ons: `sdk/examples/stock.cs`, the program above; one that counts words in a dictionary, writes them to a file on the SD card with LINQ and reads it back; and `sdk/examples/net.cs`, which fetches a page from a web server on the PC with `TcpClient`, a class of the SDK's network library.)

![The first C# programs in LinCPC](img/rvm-csharp.png)

(`sdk/examples/hello.cs` and `tests/cs/shop.cs`, there too.)

## 1. Compiling

```
tools/lcs.py prog.cs [more.cs ...] [-o PROG] [-L DIR ...] [--pages N] [--stack N] [--unchecked] [--fast] [--cpp FILE] [-S]
tools/lcs.py app.csproj [-o PROG] [-p NAME=VALUE ...] [the same options]
```

- `more.cs`: a program may be several files; all of them are compiled, and one has the statements or the `Main`.
- `app.csproj`: a project file of .NET says which files the program is made of (below). A directory with one in it will do as well, and so will nothing at all, inside such a directory: `cd stock; lcs`.
- `-p NAME=VALUE`: a property for the project file, as with `msbuild`. `-D NAME`: a symbol for `#if`.
- `-L DIR`: a directory with libraries, for the `using` lines that name one (section 5). It may be given several times.
- `--pages N`: the program's private memory in pages of 256 bytes: its constants, its heap and its stack. 24 (6K) if nothing is said, 96 at most. All programs that run share 127 pages (64 on a CPC without a RAM expansion); what does not fit waits in other RAM while its program does not run, and is copied back at each of its turns, so ask for what the program needs, not more. A program with `HttpClient` needs 40 or more (section 5).
- `--stack N`: how many bytes of that the heap leaves to the stack (512).
- `--unchecked` leaves out the tests for null references and division by zero (section 9), for a program that is known to be right and needs the room or the time.
- `--fast` leaves the loops of the program as they were compiled. Without it, code that is repeated is shared everywhere, which makes the program a tenth or so smaller and its loops somewhat slower (section 8).
- `--cpp FILE` keeps the C++ that was made of the source, `-S` the assembler too.

The result is an ordinary LinCPC program: copy it to `/usr/bin` and make it executable, as with a C++ program ([SDK.md](SDK.md)). It needs a RAM expansion, as every program of that size does: the smallest C# program is 3.6K, and one that does something is 9K. A program over 64K comes as two files, `PROG` and `PROG.1`, which belong side by side in the same directory.

**Projects.** A program of some size is a directory of files, and .NET describes it with a project file. `lcs` takes that file as it is, so one project builds with `dotnet` on the PC and with `lcs` for the CPC:

```xml
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net10.0</TargetFramework>
    <ImplicitUsings>enable</ImplicitUsings>
    <AssemblyName>stock</AssemblyName>
    <LinCPCPages>32</LinCPCPages>
  </PropertyGroup>
  <ItemGroup>
    <Using Include="System.Text" />
    <ProjectReference Include="..\money\Money.csproj" />
  </ItemGroup>
</Project>
```

```
$ tools/lcs.py sdk/examples/stock/Stock.csproj
STOCK: 24058 bytes in 2 parts (code 13983 + 7609, data 1624, 109 far call records, 2402 relocations, 32 pages of memory)
```

What `lcs` reads of a project file, the way MSBuild reads it:

| | |
|---|---|
| the files | every `.cs` file under the project's directory, in whatever directories (not `bin`, `obj` and directories whose name begins with a dot). `<Compile Include="..." />` adds files and `<Compile Remove="..." />` leaves some out, with `*`, `?` and `**`; with `<EnableDefaultCompileItems>false` only the included ones count. One of the files has the statements, or a `Main` |
| `OutputType` | `Exe`: a program. Any other project is a library, and `lcs` makes nothing of it by itself |
| `AssemblyName` | the program's name: `stock` becomes `STOCK` (the project file's own name if it is not said; `-o` on the command line wins) |
| `ImplicitUsings` | `enable`: the files see `System`, `System.IO`, `System.Linq` and the others without a `using` line (section 5). Not enabled, they do not, and `Console` wants its `using System;`, as with `dotnet` |
| `<Using Include="X" />` | a `using` line for every file of the project; with `Static="true"` a `using static`, with `Alias="Y"` a `using Y = X;`. `<Using Remove="X" />` takes one of the implicit namespaces away |
| `<ProjectReference Include="..." />` | another project, a library with its own settings: its classes are there for the program, and `lcs` compiles into the program the ones it uses, as with every library. A project may refer to several, and they to others |
| `DefineConstants` | symbols for `#if`. `LINCPC` is always defined by `lcs`, and never by .NET, so a file that both build can say `#if LINCPC` ... `#else` ... `#endif` |
| `LinCPCPages`, `LinCPCStack`, `LinCPCFast`, `LinCPCUnchecked` | what `--pages`, `--stack`, `--fast` and `--unchecked` say on the command line, which wins. MSBuild passes over properties it does not know |
| `Condition="..."` | on a group, a property or an item: `'a' == 'b'`, `'a' != 'b'`, `Exists('file')`, `and`, `or`, `!` and brackets. `$(LinCPC)` is `true` for `lcs` and nothing for MSBuild: `Condition="'$(LinCPC)' == 'true'"` marks what is for the CPC alone, `!=` what is for the PC alone |
| `$(Name)` | a property of the file, of `-p`, or `MSBuildProjectName`, `MSBuildProjectDirectory`, `MSBuildThisFileDirectory`, `Configuration` (`Release` unless `-p Configuration=Debug` says otherwise) |
| `<Import Project="common.props" />` | that file's properties and items, as if they stood there |

Everything else in a project file decides nothing on a CPC and is passed over: the target framework, `Nullable`, the language version, what is packed and published. Two things are refused by name, because they cannot be: `<PackageReference>` and `<Reference>`. There is no NuGet here and no assembly; what a program uses is source, its own, a library's (section 5) or another project's. An old project file, without `Sdk="..."`, has the files it lists. A mistake is reported with the file's place in the project: `Model/Item.cs(4): error: ...`.

`sdk/examples/stock` is such a project, the stock list of the top of this page grown to a program: `Program.cs` with the statements, a class in two files and one more in `Model`, a report in `Report`, and of two files with the same class one for each machine, chosen by a condition (the one for the CPC asks the `LinCPC` library what machine this is). It refers to `sdk/examples/money`, a library project with an `Amount` in whole cents, `Tax`, and a `Ledger` that the program never uses and that is therefore not in it. `dotnet run --project sdk/examples/stock -- sell:tape:5` and `stock sell:tape:5` inside LinCPC write the same list.

**How it works.** `lcs` reads the C# source, checks it by C#'s rules (types, overloads, conversions, what may be assigned to what) and writes C++, which `tools/lcc.py` compiles together with the runtime, `sdk/cs/csrt.cpp` (with `csnum.cpp` for `long` and `double` and `csdec.cpp` for `decimal`). A mistake in the program is reported by `lcs` with the file and the line; the C++ compiler never sees a wrong program. Only the routines of the runtime that the program uses are compiled into it. A program larger than a bank (15.8K of code) becomes one in several parts by itself.

```
strings.cs(12): error: the value of n is a string, and an int is needed
```

The part of .NET's library that is written in C# itself is in `sdk/cs/prelude.cs`: the exceptions, `Dictionary`, `HashSet`, `Stack`, `Queue`, LINQ, the tuples, `File`, `Random` and the rest. `lcs` reads it with every program and compiles of it only the classes the program names, and of those only the methods it calls. A generic class is compiled anew for every set of types it is used with, as a template in C++: `Dictionary<string, int>` and `Dictionary<int, string>` are two classes of 2 to 3K each (two that come out the same, as a `List<Person>` and a `List<string>` do, are kept once).

## 2. The language

| | |
|---|---|
| a file | `using` lines of every kind and namespaces (section 5), types, and statements at the top of the file with `args` (they are the `Main` of a class `Program`; a `return 3;` among them is the program's exit status); or `static void Main()`, `static int Main(string[] args)`, `static async Task Main()` |
| types | `bool` `char` `string` `object`, the numbers of section 3, classes, interfaces, structs, records, enums, delegates, tuples `(int, string name)`, `T[]` (and arrays of arrays), generic types, `T?` (a reference that may be null; `int?` and the like: a number that may be missing); `var` |
| classes | fields, constants, static members and static constructors, methods (several of one name), constructors with `: base(...)` and `: this(...)`, one base class and any number of interfaces, `virtual` `override` `abstract`, `base.Method()`, properties (automatic with a first value, `=> value`, written-out `get` and `set`, virtual ones), indexers `this[...]` with one or more parameters, operators (`+ - * / % == != < > <= >=`, unary `- ! ~ ++ --`, `implicit` and `explicit` conversions), `override` of `ToString`, `Equals` and `GetHashCode`, classes inside classes, `partial`, `static class`, extension methods (`this` in front of the first parameter) |
| generics | classes, interfaces, structs, records, methods and delegates with type parameters; the types of a call are found from its arguments, lambdas included. `where` is accepted and not checked: what a method does with a `T` must work for the types it is used with |
| structs, records, tuples | `struct` with constructors, methods, interfaces: a copy wherever C# makes one; `Equals` and `GetHashCode` by its fields. `record` and `record struct`, also with `(int X, int Y)` behind the name and a base record: the properties, the constructor, `ToString`, `==`, `with { ... }`. Tuples of two to five parts, with names, taken apart with `var (a, b) = ...`, `(a, b) = (b, a)`, `foreach (var (k, v) in ...)` |
| delegates and lambdas | `Func<...>`, `Action<...>`, `Predicate<T>`, `Comparison<T>` and delegate types of one's own; `x => ...`, `(a, b) => { ... }`; the name of a method where a delegate is wanted, `obj.Method` too. A lambda and the method it is written in share the variables it uses, as in C#. Functions inside a method (before or after their use, calling each other, using the method's variables) |
| statements | `if` `else`, `while`, `do`, `for`, `foreach` (arrays, lists, strings, the collections, anything with `GetEnumerator()`), `switch` (numbers, characters, enums, strings, patterns with `when`), `break`, `continue`, `return`, `try` `catch` `when` `finally`, `throw`, `using` (both forms, and `await using`), declarations with `const`, `unchecked { }` |
| expressions | all operators of C# on numbers, bools and strings, `?:`, `??`, `??=`, `?.`, `is`, `as`, casts, `++` `--`, `+=` and the rest, `ref` and `out` (also `out int n` on the spot, and `out _`), named arguments, default values of parameters, `params`, `new T[n]`, `new[] { ... }`, `[a, b, c]`, `new()`, object and collection initializers (`{ X = 1 }`, `{ a, b }`, `{ ["k"] = v }`, `{ { k, v } }`), `default`, `nameof`, `typeof(T)`, `x switch { ... }`, `throw` as an expression, `await` |
| patterns | behind `is`, `case` and in a `switch` expression: a constant, `null`, `< 5` `>= 'a'`, a type, `Type name`, `var x`, `_`, `{ Prop: pattern }`, `not`, `and`, `or` |
| strings | `"..."`, `@"..."`, raw strings (`"""..."""`, of several lines too, and `$"""...{value}..."""`), `$"...{value}..."` with a width (`{n,6}`) and the formats `X`, `D`, `F` and `N` (`{n:X4}`, `{d:F2}`); `+` with anything; `==` compares the characters |
| `async` | accepted, and simple: a method marked `async` runs to its end when it is called, and `await` takes its result. A `Task<T>` is the value itself. There is one thread in a program here, so nothing runs meanwhile |
| `#if` | `#if NAME` ... `#elif` ... `#else` ... `#endif` with `!`, `&&`, `||`, `==`, `!=` and brackets, `#define` and `#undef`. `LINCPC` is defined in every file; a project adds its `DefineConstants`, the command line its `-D NAME`. What is left out is not looked at. `#region`, `#nullable` and `#pragma` are read past |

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
| `Console` | `Write`, `WriteLine` (anything; also with a format: `("{0} of {1}", a, b)`), `ReadLine`, `ReadKey()` and `ReadKey(true)` (with `Key`, `KeyChar`, `Modifiers`; the cursor keys come as `ConsoleKey.UpArrow` ...), `KeyAvailable`, `TreatControlCAsInput`, `Clear`, `SetCursorPosition`, `CursorVisible`, `WindowWidth` and `WindowHeight` (the terminal's: a window is small), `ForegroundColor`, `BackgroundColor` and `ResetColor` with `ConsoleColor`, `Beep`, `Error` and `Out` |
| `string` | `Length`, `s[i]`, `Substring`, `IndexOf` (string or character, with a start), `LastIndexOf(char)`, `Contains`, `StartsWith`, `EndsWith`, `ToUpper`, `ToLower`, `Trim`, `TrimStart`, `TrimEnd`, `PadLeft`, `PadRight`, `Replace`, `Split(char)`, `ToCharArray`, `Equals` (also with `StringComparison`), `CompareTo`; `string.Join` (an array, a list, anything to go through, or values), `Concat`, `Format`, `IsNullOrEmpty`, `IsNullOrWhiteSpace`, `Compare`, `CompareOrdinal`, `Empty`, `new string(char, n)`, `new string(char[])` |
| numbers | `Parse` and `TryParse` of every number type, `ToString()`, `ToString("X4")` and `("F2")`, `CompareTo`, `Equals`, `GetHashCode`, `MaxValue` and `MinValue`, `double.NaN` `IsNaN` `IsInfinity` and their like, `BitConverter.DoubleToInt64Bits` and back |
| `char` | `IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsWhiteSpace`, `IsUpper`, `IsLower`, `ToUpper`, `ToLower` (for the letters a to z) |
| `List<T>` | `Add`, `AddRange`, `Insert`, `InsertRange`, `RemoveAt`, `Remove`, `RemoveAll`, `RemoveRange`, `Clear`, `Contains`, `IndexOf`, `Find`, `FindAll`, `FindIndex`, `FindLast`, `Exists`, `TrueForAll`, `ForEach`, `ConvertAll`, `GetRange`, `Sort()` and `Sort(comparison)`, `Reverse`, `BinarySearch`, `ToArray`, `Count`, `list[i]` |
| `Dictionary<K, V>` | `Add`, `d[key]`, `TryGetValue`, `TryAdd`, `GetValueOrDefault`, `ContainsKey`, `ContainsValue`, `Remove`, `Clear`, `Count`, `Keys`, `Values`, `foreach` over `KeyValuePair<K, V>`. The entries come in the order .NET gives them (as they were added; a removed entry's place is taken by the next one added) |
| `HashSet<T>`, `Stack<T>`, `Queue<T>` | `Add` `Contains` `Remove` `UnionWith` `IntersectWith` `ExceptWith` `IsSubsetOf` `Overlaps`; `Push` `Pop` `Peek` `TryPop` `TryPeek`; `Enqueue` `Dequeue` `Peek` `TryDequeue` `TryPeek`; `Count`, `Clear`, `Contains`, `ToArray`, `foreach` |
| arrays | `Length`, `a[i]`, `foreach`; `Array.Sort` (also with a comparison), `Reverse`, `IndexOf`, `Fill`, `Clear`, `Copy`, `Resize`, `Empty<T>`, `Exists`, `Find`, `FindIndex` |
| LINQ | on arrays, lists, strings, the collections and what LINQ itself gives: `Where`, `Select` (also with the index), `SelectMany`, `OrderBy`, `OrderByDescending`, `ThenBy`, `ThenByDescending`, `Order`, `GroupBy`, `Distinct`, `Union`, `Intersect`, `Except`, `Concat`, `Append`, `Reverse`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `Zip`, `First`, `FirstOrDefault`, `Last`, `LastOrDefault`, `Single`, `SingleOrDefault`, `ElementAt`, `Count`, `Any`, `All`, `Contains`, `Sum`, `Min`, `Max`, `MinBy`, `MaxBy`, `Average`, `Aggregate`, `SequenceEqual`, `ToList`, `ToArray`, `ToDictionary`, `ToHashSet`, `Enumerable.Range`, `Repeat`, `Empty` |
| `StringBuilder` | `Append` (anything), `AppendLine`, `ToString`, `Length`, `Clear` |
| `Encoding` | `Encoding.ASCII`, `Latin1`, `UTF8` and `Default`: `GetBytes(text)`, `GetString(bytes)` and `GetString(bytes, index, count)`, `GetByteCount`. A character is a byte here: ASCII gives `?` for what is above 127, UTF8 the two bytes of the characters from 128 to 255 |
| exceptions | `Exception` with `Message`, `InnerException`, `ToString`, `GetType().Name`; the usual ones (`InvalidOperationException`, `ArgumentException` and its two children, `FormatException`, `IndexOutOfRangeException`, `NullReferenceException`, `DivideByZeroException`, `OverflowException`, `InvalidCastException`, `KeyNotFoundException`, `NotSupportedException`, `NotImplementedException`, `OutOfMemoryException`, `IOException`, `FileNotFoundException`, `DirectoryNotFoundException`, `UnauthorizedAccessException` ...) and classes of one's own that extend them |
| files | `File.ReadAllText`, `ReadAllLines`, `ReadAllBytes`, `WriteAllText`, `WriteAllLines`, `WriteAllBytes`, `AppendAllText`, `AppendAllLines`, `Exists`, `Delete`, `Copy`, `Move`, `OpenText`, `CreateText`, `AppendText`, and `ReadAllTextAsync`, `ReadAllBytesAsync`, `WriteAllTextAsync`, `WriteAllBytesAsync`; `StreamReader` (`ReadLine`, `Read`, `Peek`, `ReadToEnd`, `EndOfStream`, `ReadLineAsync`, `ReadToEndAsync`) and `StreamWriter` (`Write`, `WriteLine`, `WriteAsync`, `WriteLineAsync`), both for `using`, over a file or over a `Stream`; `Directory.Exists`, `CreateDirectory`, `Delete`, `GetFiles`, `GetDirectories`, `GetCurrentDirectory`, `SetCurrentDirectory`; `Path.Combine`, `GetFileName`, `GetExtension`, `GetFileNameWithoutExtension`, `GetDirectoryName`, `GetFullPath`; `FileInfo` with `Length` |
| `FileStream`, `Stream` | A file as bytes with a place in it: `new FileStream(path, mode)` (and with a `FileAccess`, a `FileShare`), `File.OpenRead`, `OpenWrite`, `Create`, `Open`; `FileMode` `CreateNew` `Create` `Open` `OpenOrCreate` `Truncate` `Append`, with .NET's exceptions for what does not go together or is not there. `Read`, `Write` (also with the array alone), `ReadByte`, `WriteByte`, `ReadExactly`, `Seek(offset, SeekOrigin)`, `Position`, `Length`, `CanRead` `CanWrite` `CanSeek`, `Name`, `Flush`, `Close`, `CopyTo(stream)`, and `ReadAsync`, `WriteAsync`, `FlushAsync`, `CopyToAsync`, `await using`. Writing beyond the end fills what lies between with zeros. Files of the RAM file system and of the SD card can be sought in (on the card beyond 64K too); the ones of a floppy disc go from front to back, and `CanSeek` says so. Nothing is held back: what is written is in the file when `Write` returns. `Stream` is what a `FileStream` and a connection (`NetworkStream`, section 5) have in common |
| the system | `Environment.Exit`, `NewLine`, `GetCommandLineArgs`, `CurrentDirectory`, `MachineName`, `UserName`, `ProcessId`, `TickCount`, `GetEnvironmentVariable` (LinCPC has no environment: `"HOME"` and `"USER"` are answered from `/etc/passwd`, the rest is `null`); `DateTime.Now` with its parts and `ToString("yyyy-MM-dd HH:mm:ss")`; `Stopwatch` with `ElapsedMilliseconds` and `Elapsed` (in steps of 20 ms: the clock the system has); `TimeSpan` (`FromMilliseconds`, `FromSeconds`, `FromMinutes`, `FromHours`, `TotalMilliseconds`, `TotalSeconds`, `TotalMinutes`, the parts, `+ - == < >`, `ToString()` as .NET writes it; to the millisecond, 24 days at most); `Thread.Sleep`; `Process.Start(program, arguments)`, `WaitForExit`, `ExitCode`, `Kill`; `GC.Collect`, `GC.CollectionCount` |
| `Random` | `Next()`, `Next(n)`, `Next(a, b)`, `NextDouble()`, `Random.Shared`. `new Random(seed)` gives the numbers .NET gives for that seed (`Next(n)` for n up to a million) |
| `Task` | `Task.FromResult`, `Task.CompletedTask`, `Task.Delay`, `Task.Run`, `Task.WhenAll`, `.Result`, `.Wait()` |
| tokens | `CancellationTokenSource` (`new CancellationTokenSource(milliseconds)` or with a `TimeSpan`, `Cancel`, `CancelAfter`, `Token`, `IsCancellationRequested`), `CancellationToken` (`None`, `IsCancellationRequested`, `CanBeCanceled`, `ThrowIfCancellationRequested`), `OperationCanceledException`, `TaskCanceledException`, `Timeout.Infinite`. With one thread nothing calls `Cancel` while an operation waits; what ends a wait is the time a source was given, which the operations of the network take as the longest they may wait (section 5) |
| `Uri` | `new Uri(text)`, `new Uri(text, UriKind.Relative)`, `new Uri(baseUri, relative)` (`"page"`, `"/top"`, `"../up"`, `"?q=1"`); `Scheme`, `Host`, `Port`, `AbsolutePath`, `Query`, `Fragment`, `PathAndQuery`, `Authority`, `UserInfo`, `AbsoluteUri`, `OriginalString`, `IsDefaultPort`, `IsAbsoluteUri`; `UriFormatException`. The scheme and the host in small letters, the `.` and `..` of a path worked out; nothing is escaped or unescaped |

What a program names and is not here is refused with "is not there (or not yet)". More comes as libraries, which a `using` line brings in (section 5): the network, with `HttpClient`, and what LinCPC has of its own.

**A program that draws its own screen**, a game, say, has what it needs in `Console`. From the first `KeyAvailable` or `ReadKey(true)` on, keys are not echoed and wait to be read, also while the program sleeps or works, so a loop of `while (Console.KeyAvailable) ... Console.ReadKey(true)`, a step of the game and `Thread.Sleep` is all the timing there is; `Console.ReadLine` brings lines and their echo back. CTRL+C ends the program, as in .NET, unless `Console.TreatControlCAsInput = true` makes it a key (`KeyChar` 3, `ConsoleKey.C` with `ConsoleModifiers.Control`), which lets the program tidy up. `SetCursorPosition` puts the cursor anywhere without leaving anything to the collector, `CursorVisible = false` hides it. The screen has one ink and one paper, so colours are kept as they are set and decide one thing: what is written comes out in inverse video where the background is the lighter of the two (`BackgroundColor = ConsoleColor.White; ForegroundColor = ConsoleColor.Black;`), and `ResetColor()` ends it. A blank written that way is a solid block, on the console, in a window and over telnet.

`sdk/examples/snake.cs` is such a program, the snake game ([USAGE.md](USAGE.md), section 18): 330 lines with nothing in them but .NET's `Console`, `File` and `Random`, so the same file is a game on the PC (`dotnet run snake.cs`). On the CPC it is 30K in two parts, starts in four and a half seconds and keeps the game's pace up to its ten steps a second; `snake.cpp` beside it is the same game in C++, 8K.

![The snake game in C#](img/rvm-snake.png)

(`snakecs` in Retro Virtual Machine, a few steps into a game.)

## 5. Namespaces, `using` and libraries

**Namespaces.** A type is in the namespace its file puts it in (`namespace Shop.Models { ... }`, one inside another, or `namespace Shop;` for the whole file), or in none. A file sees it by its plain name where that namespace is in reach: the file says `using Shop.Models;`, or the code is itself in that namespace or in one inside it, or it is one of the namespaces every file of a .NET program sees without a word: `System`, `System.Collections.Generic`, `System.IO`, `System.Linq`, `System.Net.Http`, `System.Threading`, `System.Threading.Tasks` (what `dotnet run file.cs` gives). Anywhere, the name in full works, in a type and in an expression: `System.Text.StringBuilder`, `System.IO.File.Exists(path)`. So `StringBuilder` wants `using System.Text;` and `Stopwatch` wants `using System.Diagnostics;`, as on the PC, and `lcs` says which:

```
prog.cs(3): error: Stopwatch is in the namespace System.Diagnostics: write "using System.Diagnostics;" at the top of the file, or System.Diagnostics.Stopwatch
```

| | |
|---|---|
| `using Name;` | the types of that namespace by their plain names, and its extension methods |
| `global using Name;` | the same, for every file of the program |
| `using static Name.Type;` | the static members of a class or the members of an enum by their names: `using static System.Console;` and then `WriteLine("x")`; `using static System.Math;` and then `Max(a, b)` |
| `using Short = Name.Type;` | another name for a type: a class, a generic one with its types (`Dictionary<string, int>`), a tuple, an array; or for a namespace: `using IO = System.IO;` and then `IO.File.Exists(path)` |

**Libraries.** A `using` line for a namespace that nothing has declared sends `lcs` to look for a library of that name: a file `Name.cs`, or a directory `Name` with `.cs` files in it. It looks beside the file that asks, then in the directories given with `-L`, then among the SDK's own (`sdk/cs/lib`); for `Name.More` it looks for `Name.More.cs` and then for `Name.cs`, which may hold both namespaces. A library is ordinary C#, types in a namespace, and it is compiled as the library that is built in: of its classes the ones the program names, of their methods the ones it calls. It costs what is used of it, and nothing if nothing is.

```csharp
// Shapes.cs: a library
namespace Shapes
{
    public class Circle
    {
        int r;
        public Circle(int r) { this.r = r; }
        public int Area() => 314 * r * r / 100;
    }
}
```

```csharp
// prog.cs: a program that uses it
using Shapes;

Console.WriteLine(new Circle(2).Area());
```

```
$ tools/lcs.py prog.cs                  Shapes.cs is beside it
$ tools/lcs.py prog.cs -L ../mylibs     or in a directory of its own
```

A library may use libraries itself. What those hold the program does not see, unless it has a `using` line for them too. A program can also be several files given to `lcs` one after the other (`tools/lcs.py main.cs orders.cs stock.cs`): those are compiled whole, a `partial` class may be spread over them, and one of them has the statements or the `Main`.

**A library with a part in C++.** An `extern` method (section 6) may name a header instead of `"libc"`, and `lcs` looks for it beside the file that names it. `sdk/examples/Checksums.cs` is such a library: its `Crc16.Of(text)` is a C# face on a function in `checksums.h`, which works in the 16 bits a Z80 is quick with. `sdk/examples/sums.cs` uses it, and times it against the same sum written in C#: 900 characters take 2 seconds one way and 4 the other.

```csharp
namespace Checksums
{
    public static class Crc16
    {
        [DllImport("checksums.h")] static extern ushort crc16(byte[] data, short count, ushort start);

        public static ushort Of(byte[] data) => crc16(data, (short)data.Length, 0);
    }
}
```

**The libraries of the SDK** (`sdk/cs/lib`):

| `using` | |
|---|---|
| `System.Net.Sockets`, `System.Net` | The network, under .NET's names, so that the same program runs on the PC: `TcpClient` (`new TcpClient(host, port)`, `Connect`, `ConnectAsync`, also with a token, `GetStream`, `Connected`, `Available`, `ReceiveTimeout`, `SendTimeout`, `Close`, for `using`), `TcpListener` (`Start`, `Pending`, `AcceptTcpClient`, `AcceptTcpClientAsync`, also with a token, `Stop`), `NetworkStream` (a `Stream`: `Read`, `Write`, `ReadByte`, `WriteByte`, `ReadExactly`, `CopyTo`, `ReadAsync`, `WriteAsync`, `DataAvailable`, `ReadTimeout`, `WriteTimeout`; a `StreamReader` and a `StreamWriter` work over it, so a protocol of lines is `ReadLine` and `WriteLine`), `SocketException` (`Message`, `ErrorCode`, `SocketErrorCode`) and `SocketError`, `IPAddress` (`Parse`, `TryParse`, `Any`, `Loopback`, `GetAddressBytes`), `IPEndPoint`, `Dns.GetHostAddresses` and `GetHostName`, `HttpStatusCode`, and `UdpClient`, which the machine has to refuse (below). With an M4 Board; without one a connection ends in a `SocketException`. `sdk/examples/net.cs` fetches a page with it, `sdk/examples/serve.cs` is a server |
| none for `System.Net.Http`; `System.Net.Http.Headers` | The web. `System.Net.Http` is a namespace every file sees, and `lcs` fetches its library when a file names one of its classes; the classes of the headers want their `using` line. `HttpClient` (`GetAsync`, `GetStringAsync`, `GetByteArrayAsync`, `GetStreamAsync`, `PostAsync`, `PutAsync`, `DeleteAsync`, `SendAsync`, `Send`, `BaseAddress`, `Timeout`, `DefaultRequestHeaders`, each request also with a token, the ones that give an answer also with an `HttpCompletionOption`), `HttpRequestMessage`, `HttpResponseMessage` (`StatusCode`, `IsSuccessStatusCode`, `EnsureSuccessStatusCode`, `ReasonPhrase`, `Headers`, `Content`, `RequestMessage`), `HttpContent` (`ReadAsStringAsync`, `ReadAsByteArrayAsync`, `ReadAsStreamAsync`, `CopyToAsync`, `Headers` with `ContentType` and `ContentLength`) and what a request can carry: `StringContent`, `ByteArrayContent`, `FormUrlEncodedContent`, `StreamContent`; `HttpMethod`, `HttpRequestException` with its `StatusCode`; headers with `Add`, `TryAddWithoutValidation`, `Contains`, `GetValues`, `TryGetValues`, `Remove`, `Clear` and `foreach`, `Host`, `Location`, `MediaTypeHeaderValue`. `sdk/examples/fetch.cs` shows a page or saves it to a file |
| `System.Text.Json`, `System.Text.Json.Nodes`, `System.Text.Json.Serialization`; `System.Net.Http.Json` | JSON ([CSLIB.md](CSLIB.md), section 20): `JsonSerializer` (`Serialize`, `Deserialize<T>`: classes, structs, records, lists, arrays, dictionaries), `JsonDocument` and `JsonElement` to look things up in a text, `JsonNode`, `JsonObject`, `JsonArray`, `JsonValue` to make and change one, `Utf8JsonWriter`, `JsonSerializerOptions`, `JsonException`, `[JsonPropertyName]`, `[JsonIgnore]`; over HTTP `GetFromJsonAsync`, `PostAsJsonAsync`, `PutAsJsonAsync`, `ReadFromJsonAsync`. The compiler writes the code for each class that is read or written, so there is no reflection in it |
| `LinCPC.Graphics` | The whole screen for a game, in Mode 0, 1 or 2 ([GAMES.md](GAMES.md)): `Screen` (`Open(mode)`, `Close()`, `Mode`, `SetInk(pen, colour)`, `SetBorder`, `Wait()` for the next frame, `Shown`, `Scroll`, `At(x, y)`, `Pen`, `Blit`, `BlitMasked`, `Save`, `Fill`, `Copy`, `Text`, `Plot`), `Keyboard` (`Read()`, `IsDown(key)`), `Colour`, `Key`. `sdk/examples/comet.cs` is a game with it; `tools/mksprite.py --cs` makes sprites from a PNG. On the PC only: `csc` on the CPC does not have it |
| `LinCPC.Audio` | Sound from the AY chip ([GAMES.md](GAMES.md), section 5): `Sound` (`Play(channel, notes)`, `Play(channel, notes, from, count)`, `Tone`, `Noise`, `SetNote`, `Pitch(octave, semitone)`, `Period(hz)`, `Busy(channel)`, `Stop()`, `Stop(channels)`, `Close()`, `NoteSize`, `QueueLength`). `Console.Beep()` beeps without it. On the PC only |
| `LinCPC.Desktop` | Windows on the desktop of `startx`, for 1MB machines ([DESKTOP.md](DESKTOP.md)): `Desk` (`Open()`, `Open(pages)`, `Close()`, `Wait()`, `Wait(ticks)`, `Reload()`, `Busy(on)`, `Run(command)`), `Window` (`new Window(title, x, y, width, height)`, `Id`, `Show`, `Close`, `Menu`, `KeysTo`, `Label`, `Button`, `Field`, `List`, `Grid`, `IconAt`, `ScrollBar`, `SetScroll`, `Place`, `SetText`, `ListAdd`, `ListClear`, `GridPut`, `GridCursor`, `GridMark`, `GridScroll`, `GridClear`, `Title`, `StyledGrid`, `GridStyle`, `Drags`), `Picture` (`Clear`, `Dot`, `Line`, `Box`, `Frame`, `Pen`, `Update`), `Dialog` (`Show`, `Input`), `Event` (`Kind`, `Window`, `Control`, `Key`, `Column`, `Text`), `EventKind`, `Scrolling`, `Icon` and `Desk.IconChar`. `sdk/desk/hellocs.cs` (`deskhellocs`) and `sdk/desk/plotcs.cs` use all of it. Not on the PC |
| `LinCPC` | What only this system has: `Machine` (`Name`, `Release`, `MemoryK`, `Banks`, `FreeFilePages`, `Processes`, `HasM4`, `HasSymbiface`, `HasMouse`, `HasClock`, `UptimeSeconds`, `Sync()`), `Network` (`IsUp`, `Address`, `Netmask`, `Gateway`, `NameServer`, `MacAddress`, `HostName`), `Terminal` (`Name`, `Number`, `Columns`, `Rows`, `IsConsole`, `IsWindow`, `Desktop`, `IsNetwork`), `Consoles` (`Current`, `FirstFree`, `Show(n)`), `User` (`Id`, `EffectiveId`, `IsRoot`, `Name`, `NameOf(id)`), `FileStatus` (`Mode`, `Owner`, `Group`, `Size`, `IsDirectory`, `ToString()` as `ls -l` writes it; `SetMode`, `SetOwner`) |

```csharp
using System.IO;
using System.Net.Sockets;
using LinCPC;

using var client = new TcpClient("192.168.1.10", 7);
var line = new StreamWriter(client.GetStream());
line.WriteLine($"{Machine.Name} {Machine.Release} with {Machine.MemoryK}K, on {Terminal.Name}, says hello");
Console.WriteLine(new StreamReader(client.GetStream()).ReadLine());
```

![Libraries in LinCPC](img/rvm-csharp-libs.png)

(Retro Virtual Machine with the M4 and SYMBiFACE II add-ons. `sdk/examples/about.cs` asks the `LinCPC` library; `sdk/examples/net.cs` fetches a page from a web server on the PC with `TcpClient`, by a host's name, and says what went wrong where nothing listens and where the name is unknown; `sdk/examples/sums.cs` works out checksums with `Checksums`, the library with a part in C++, and asks `LinCPC` for a file's permissions and its owner's name.)

**Time limits.** A connection waits for ever unless it is told otherwise, as in .NET. `client.ReceiveTimeout = 5000` (or the stream's `ReadTimeout`) lets a `Read` wait five seconds; then it throws an `IOException` with a `SocketException` inside it whose `SocketErrorCode` is `TimedOut`. The system keeps the limit with the connection, so a `StreamReader` over the stream has it too, and its `ReadLine` throws the same. `SendTimeout` and `WriteTimeout` do it for writing. A connection that is being made takes a token: `await client.ConnectAsync(host, port, source.Token)` with a `new CancellationTokenSource(5000)` throws an `OperationCanceledException` after five seconds; without a token the system gives up after ten, with a `SocketException`. A listener need not wait either: `Pending()` says whether somebody has called, and `AcceptTcpClientAsync(token)` waits as long as the token has; the listener listens on after it, and whoever calls later is served. `stream.ReadAsync(buffer, token)` reads with the token's time for a limit. Limits on reading go in steps of 20 ms, limits on writing in steps of a third of a second.

**The web.** `HttpClient` needs no `using` line, as on the PC:

```csharp
using System.Text;

var client = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };
try
{
    Console.Write(await client.GetStringAsync("http://192.168.1.10/notes.txt"));
    var answer = await client.PostAsync("http://192.168.1.10/api", new StringContent("{\"n\":1}", Encoding.UTF8, "application/json"));
    Console.WriteLine((int)answer.StatusCode + " " + await answer.Content.ReadAsStringAsync());
}
catch (HttpRequestException e) { Console.WriteLine(e.Message); }       // no connection, or a refusal
catch (TaskCanceledException) { Console.WriteLine("too slow"); }        // the Timeout, or a token
```

It follows redirections (301, 302, 303, 307, 308; ten at most), sends the client's `DefaultRequestHeaders` and the request's own, and gives an answer's status, headers and body. The body is read when it is asked for: `ReadAsStringAsync` and `ReadAsByteArrayAsync` bring it into memory, where a few K fit; `ReadAsStreamAsync` and `GetStreamAsync` give the connection itself, and a page of any size goes to a file through 256 bytes of memory (`body.CopyTo(file)`, as `fetch.cs` does: 20000 bytes to the SD card in the trial of section 10). A program with an `HttpClient` is 50K in four parts, and 3.5 to 4K of its private memory are constants: compile it with `--pages 40` or more.

What it cannot do, it says: an `https://` address ends in an `HttpRequestException` (there is no TLS on this machine). Requests go as HTTP/1.1 and the connection is kept from one to the next, one for each client; answers come by their length, in chunks, or until the server closes ([CSLIB.md](CSLIB.md) says when a connection goes).

**UDP.** The M4 Board's firmware knows TCP and names, nothing else, so there are no datagrams on this machine. `UdpClient` is there so that a program that has one compiles; `new UdpClient()` asks the system for a datagram socket and throws the `SocketException` of its refusal: `SocketError.ProtocolNotSupported` with a board, `NetworkDown` without.

![HttpClient in LinCPC](img/rvm-csharp-http.png)

(Retro Virtual Machine again, the commands run from a script, so the screen has what the programs wrote. `sdk/examples/fetch.cs` with `HttpClient`: a page shown, 20000 bytes saved to the SD card, a 404, an `https` address refused. Below it `sdk/examples/net.cs`: a page through `TcpClient`, then a port that never answers and a server that says nothing, each given up after five seconds.)

What they cost, over a program that writes one line (3.6K): `Machine.MemoryK` 2.4K, and with `Terminal.Name` and `User.Name` 8.3K, most of it the strings and the reading of `/etc/passwd` behind a user's name; a `TcpClient` that connects, writes and reads 13.6K: its own classes, the exceptions it can throw and what those need; a `ReceiveTimeout` 2.3K more, and a connection made with a token 2.1K on top of that; an `HttpClient` that gets a page as a string 47K. Where every K counts, `socket`, `connect`, `read` and `write` through `static extern` (section 6) do a connection for 2.5K, with `socktimeout` for its limit. A class of a library that a program only names, in the parameters of a method it never calls, say, costs nothing: no object of it is made, so nothing of it is compiled. The same holds inside a class: a program that sets no time limit has none of the code for limits in it.

**What is different from .NET.** A `SocketException` says what the system said (`Connection refused`), without the address .NET adds behind it. A `TcpListener` has a new socket behind every client it accepted (the M4 Board turns the one that listened into the connection), so a second client that calls before the program is back in `AcceptTcpClient` is refused. With one thread, a token does not interrupt anything: it is the time its source was given that limits a wait, and `Cancel()` counts where the program looks next (`ThrowIfCancellationRequested`, the start of an operation). A time limit can run long: the system looks every ten seconds whether its file system has changed and saves it to the SD card if it has, and while it does the board is busy for some seconds and a wait lasts that much longer. An `HttpClient`'s `Timeout` (100 seconds unless set) is for the connection and for each wait for data, not for the request as a whole. An answer keeps 512 characters of headers, and a header line that does not fit any more is left out. An answer whose body was not read is brought into memory when its client sends the next request, so read a large one, or dispose it, first. Text in a body is read as UTF-8, or as Latin-1 where its `charset` says so; a character here is a byte, so what lies beyond U+00FF becomes a `?`. Of the typed properties of the headers there are `Host`, `Location`, `ContentType` and `ContentLength`; the rest goes by name, with `Add` and `GetValues`. A `StreamReader` and a `StreamWriter` work over a file and over a connection; over a stream class of one's own they do not. The names of the types are still one space: a program and the libraries it uses cannot hold two types of one name, whatever namespaces they are in, and `lcs` names the two files. A library comes in through a `using` line; its full name alone does not find it. `using` lines stand at the top of a file, not inside a namespace. Where two `using static` types have a member of one name `lcs` takes the first, and .NET asks which.

## 6. LinCPC itself: `static extern`

Whatever the C library has ([SDK.md](SDK.md), section 5: processes, pipes, sockets, the terminal, the consoles, system information), a C# program reaches by declaring it:

```csharp
using System.Runtime.InteropServices;

var ends = new short[2];                // int fd[2] in C: where to read, where to write
if (Lin.pipe(ends) == 0)
{
    Lin.write(ends[1], "through a pipe\n", 15);
    var buf = new byte[32];
    short n = Lin.read(ends[0], buf, 32);
    Console.WriteLine($"{n} bytes, the first is {(char)buf[0]}, by process {Lin.getpid()}");
}

static class Lin
{
    [DllImport("libc")] public static extern short pipe(short[] fds);
    [DllImport("libc")] public static extern short write(short fd, string text, short count);
    [DllImport("libc")] public static extern short read(short fd, byte[] buffer, short count);
    [DllImport("libc")] public static extern short getpid();
}
```

The types say how C sees the arguments. A `short` or `ushort` is C's `int` (16 bits here), an `int` or `uint` its `long`, a `byte`, `char` or `bool` its `char`; a `string` is a `char *` to its characters, which end in a 0; an array is a pointer to its elements; `ref short` is an `int *`. A method that gives a `string` gets a copy of the C string that came back. Classes, lists, `long`, `double` and `decimal` cannot be handed to C. `[DllImport("name.h")]` includes that header as well, a header of the SDK or one beside the file that names it (a library with a part in C++: section 5); `EntryPoint = "name"` calls a routine under another name. The library's own classes are built this way: `File`, `Directory` and `Process` in `sdk/cs/prelude.cs` are C# over `open`, `read`, `opendir`, `spawn` and `wait`, and the libraries of the SDK (`sdk/cs/lib`: the network, the system's facts) over `socket`, `connect`, `sysinfo` and their like.

## 7. Exceptions

`try`, `catch` (by class, with a variable, with `when`), `finally`, `throw` and `throw;` work as in C#, across methods and across the parts of a large program; `using` disposes on the way out. What the runtime finds itself is thrown as the exception .NET throws: an index out of range, a null reference, a division by zero, a bad cast, a number that cannot be parsed, a missing key or file, no memory left.

A program that ends with an exception writes .NET's first line (`Unhandled exception. System.FormatException: ...`), then where it was as addresses (`   at 0:0177 0:0d42 ...`), and ends with status 1. `tools/where.py PROG -f file` (or `where` in LinCPC) turns those addresses into the lines of the `.cs` files, through the map `PROG.map` that `lcs` writes beside the program ([SDK.md](SDK.md), section 9). The editor `code` goes to the line by itself. A program that contains no `try` at all is compiled without the machinery for catching, and is the smaller for it.

## 8. Memory, and what things cost

**The garbage collector.** Every object, array and string a program makes is a block of the program's heap. Nothing is counted while it runs; when the heap is full, the collector marks what can still be reached, from the stack, the static fields and from there through the fields of objects and the elements of arrays, and frees the rest. What is free may then lie in pieces between the blocks. If no piece is large enough for what is wanted although the bytes are there, the blocks move together and leave one piece (`cs_compact` in `sdk/cs/csrt.cpp`); `GC.Collect()` does that at once. The stack is looked at word by word, and whatever looks like a reference there counts as one: such a block is sometimes kept longer than needed and never freed too early, and it stays where it is, since a word that may be a number cannot be changed. A collection takes about 1.5 ms for every block that stays, moving one 3 ms: with some hundred objects, half a second to a second. A block has three bytes in front of it; a string is its `Length`, its characters and a 0.

The runtime does not leave to the collector what it knows to be dead: the work arrays of a `double` being written or read (up to 600 bytes for the smallest numbers) and the room a string outgrew while it was put together are freed on the spot. A list, a `StringBuilder` and a string that is being put together grow where they stand when the room behind them is free, without a copy.

If the collector cannot make room, the program ends as .NET would have it, `Unhandled exception. System.OutOfMemoryException` (or the program catches it). A recursion without end ends with `Stack overflow.` instead of running into the system.

**Where the memory goes.** The private memory of `--pages` holds three things: the program's constants (its string literals: 2K to 5K in the larger tests), the stack, and the heap with what is left: 8 to 9K with 48 pages, and 12K more with 96, the most a program may ask for. A program in several parts keeps four more bytes there for every method that is called from another part (1K in a program with `HttpClient`). What is seldom needed is not among the constants: the messages of exceptions, in the runtime, in the library and in what a program itself throws, and the names of the classes stay with the code in its banks and are copied to the heap when one is wanted.

The statements at the top of a file are one method, which lasts as long as the program, and the collector would find in its variables what a block that is long finished left there. So when a block of those statements ends (the body of a loop or of an `if`, a `try`, a pair of braces), `lcs` clears the references it declared, and when a `catch` ends, the exception that was caught. What a program fetched and is done with, an answer from the web, say, can then be collected: put such work in braces, or in a method. A program with many `double` or `decimal` variables in one method has a large stack frame (8 and 16 bytes each), and such numbers on the stack can look like references to the collector and keep garbage alive. If a program runs out of memory with little in it, give it more pages.

**What fits.** A `List<int>` of 200 numbers is 1K in one piece (its room doubles: 4, 8, 16 ...). A `Dictionary<int, int>` keeps five arrays, 14 bytes for every entry it has room for, and room for 4, 8, 16 ... entries: 1.8K from 65 entries on, 3.6K from 129. Collections of a hundred or two hundred entries are what a program here can hold; a thousand of anything is not.

Free memory in pieces is put together when it is needed (above), so what counts is how many bytes are in use, not how they lie: `tests/cs/compact.cs`, which fills its heap with small arrays, gives up every other one and asks for larger ones, runs in 28 pages, and needed 64 while blocks could not move. Moving takes time all the same. What helps: `new List<int>(200)`, which takes the room at once and never copies; collections made once and kept, not made anew in a loop; and no more large things alive at a time than needed. The default `GetHashCode()` of an object is its address, so an object that is a key of a `Dictionary` or in a `HashSet` without a `GetHashCode` of its own stays where it is from then on.

**What is an object.** More than in .NET. A struct is an object that is copied where C# copies the value: `Point b = a;` allocates. So do a number in an `object` or an `int?` (a small box each), a tuple, a `KeyValuePair` in a `foreach` over a dictionary, a lambda that uses variables of its method (and those variables, which move to the heap). All of it is collected, but none of it is free: where speed counts, use classes, plain numbers and `for` loops.

**Size.** Only what a program uses is in it:

| | bytes |
|---|---|
| one `Console.WriteLine("Hello")` | 3600 |
| `sdk/examples/hello.cs`: a class, a `List<T>`, strings put together | 8600 |
| a `Dictionary<string, int>` written and read | 8800 |
| a `List<int>` through `Where`, `Select`, `Sum` and `OrderBy` | 11600 |
| the first `try` of a program | + 3400 |
| `long`: `*` `+` `/` and printing | + 6100 |
| `double`: the same | + 14300, and 25500 with `Parse`, `Math.Sin`, `Sqrt` and `Pow` |
| `decimal`: the same | + 7500, and 12100 with `Parse`, `Math.Round`, `%` and `F2` |
| a `FileStream` written, sought in and read | + 13400 |
| a `TcpClient` that connects, writes and reads; an `HttpClient` that gets a page (section 5) | + 13600; + 50700 |
| `sdk/examples/snake.cs`, a game (section 4) | 30000 |
| the test programs of section 10 | 6K to 91K |

The compilers work for size, because a program lives in banks of 16K and on discs of 178K. Functions that come out the same to the last byte are kept once: a `List<Person>` and a `List<string>` are the same code, and so is much of what LINQ makes of them. A compiled function takes its own arguments off the stack, which saves a byte or more at every call. And lines that stand in many places, the same and one after the other, become a routine that those places call: fetching the four bytes of an `int` variable is 12 bytes in line and 3 as a call. Each such call costs 27 clock cycles, so the runtime's own loops and its arithmetic are left as they are; `--fast` leaves the loops of the program alone as well, and it is then about a tenth larger and its loops a sixth faster. With all of it the test programs are a fifth smaller than without (the ones with collections and LINQ a quarter to two fifths), and several need one or two banks fewer.

**Speed.** An `int` has 32 bits and a Z80 has 8, so arithmetic is the price of being true to C#. Measured in LinCPC, per step:

| | |
|---|---|
| a loop step with an `int` counter and an addition | 0.3 ms |
| the same with `short` | 0.12 ms |
| a multiplication | 0.3 ms |
| a division or `%` | 0.4 ms when both numbers fit in 16 bits, up to 3.5 ms when they do not |
| calling a method; a lambda or a delegate | 0.15 ms; 0.2 ms |
| `a[i] = ...` (the index is checked) | 0.1 ms |
| `new` of a small object | 2.5 ms |
| copying a struct, a number into an `object` and back, making a tuple | about 4 ms each (each is a `new`) |
| putting a string together (`"n" + i`) | 4 to 7 ms |
| `throw` and `catch` | 6 ms |
| `long`: an addition, a multiplication, a division | 1 ms, 5 ms, 20 ms |
| `double`: a multiplication, a division, `Math.Sin` | 8 ms, 20 ms, 0.1 to 0.3 s |
| `decimal`: an addition, a multiplication | 15 ms, 13 to 20 ms |
| `decimal`: a division | 40 ms when it comes out even, 0.3 s when it runs to 28 digits, 1.7 s when the divisor has more than four digits |
| `List<int>`: `Add`, `list[i]`, a step of `foreach` (a loop step each) | 0.6 ms, 0.5 ms, 0.3 ms |
| `Dictionary<int, int>`: an entry added, one looked up | 10 ms (a new one filled with 100 entries: 1 s), 2.5 ms |
| `Dictionary<string, int>`: the same | 12 ms, 5 ms |
| `HashSet<int>.Add` | 9 ms |
| `Random.Next(n)` | 6 ms (14 ms for n above 65535) |
| `list.Sort()`, `Array.Sort` of 200 numbers | 0.6 s, 0.5 s |
| `Array.Sort` of 100 numbers with a comparison; of 60 strings | 1.2 s; 0.9 s |
| `Where`, `Select` and `Sum` over a list of 200 | 0.5 s |
| `OrderBy` over a list of 100 | 1.5 s |
| `Array.Copy`, `Array.Fill`, `Array.Clear` | of `byte`, `char`, `short` or `int` arrays: the checks of the call, then the C library's `memmove` or `memset` (80 bytes in a fraction of a millisecond); of other element types, an element at a time (`a[i] = ...` each) |

With `--fast` a loop step is 0.26 ms; the rest is within a tenth of the above.

These are the times of a method whose variables fit in 128 bytes, which is as far as the Z80 reaches with one instruction. Variables declared after that (behind eight `decimal`s, say, or a few structs) cost about 0.04 ms more each time they are used: with its counter and its sum out there the loop step above takes 0.5 ms, and a call from it 0.15 ms as before. Declare first what the loops use, or give a loop that matters a method of its own.

Most of the collections are C# themselves, compiled like the program, with the help of the runtime where it counts. An element of an array or a `List` is found by a routine of the C library that takes the array in registers and checks the index with 16-bit arithmetic (lcc's `#pragma element`: `__cse4`, `__cslat` and `__csladd` in `libc.asm`), and `List.Add` adds there without a call while the list has room. `Array.Sort` and `List.Sort` of numbers (`int`, `uint`, `short`, `ushort`, `byte`, `char`) are a quicksort of the runtime: numbers that compare equal are the same number, so where they end up among each other does not show. Anything else sorts as .NET does, step for step, so that equal elements end up where .NET puts them. `OrderBy` and `ThenBy` by such numbers merge in C, keeping the order of equal keys as .NET does; the chains of `Dictionary` and `HashSet` with `int` and `string` keys are followed in C with 16-bit numbers. The compiler picks the runtime's way by the type of the elements, so a program pays for only one of the two. `tests/csspeed.py` (`make test-csspeed`) times these against what .NET computes. Before this, sorting 200 numbers took 4.4 s, and an `OrderBy` of 100 5.2 s. What is left in a `Where` or a `Select` is mostly the lambda itself: a `%` and a `/` are 0.4 ms each. A game sorts ten scores without anybody noticing; two hundred records are a matter of a second or two. Where it counts, an array and a loop of one's own are still faster than a dictionary.

**Ints that stay small.** `lcs` follows the `int` variables of every method from their values (`tools/cs/ranges.py`): a counter from 0 below 40, an index from a `byte`, a value of an enum (16 bits here), a remainder `% 12`, a position moved by small steps and kept within a field. Where it proves that a variable never leaves −32768 to 32767, it keeps it in 16 bits, and an expression of such numbers (and of `byte`, `short`, `char`, enums and constants) is worked out in 16 bits too when its result is sure to fit: `+ - *`, `& | ^`, shifts (also by a count in a variable that stays below 16), `/` and `%` of numbers that are not negative, comparisons, conversions. What may not fit is worked out in 32 bits, as before: the numbers are always C#'s. Fields and parameters are not followed (anything may be put in them), so a method that works on a field many times can take it into a variable first, or make it a `short` or a `byte`: `int at = (byte)x;` is a promise the compiler can keep in 16 bits. A cast to 16 bits or fewer is another: `(short)(a + b)`, `(ushort)(x * 3 - y)`, `(byte)(v ^ 0x55)`, `(sbyte)n` are worked out in 16 bits whatever the numbers in them are, because the low 16 bits of `+ - * & | ^ ~`, a negation and a shift to the left come from the low 16 bits of their numbers alone; `/`, `%` and `>>` are not among them. So `short` and `byte` fields and parameters, with such casts where C# asks for one, keep a program in 16 bits where an `int` field cannot (sdk/vrouves counts that way). A loop step whose counter is proven costs 0.12 ms instead of 0.3, and a game's turn (sdk/vrouves) takes about half the time it took. `tests/cs/ranges.cs` is the test, against .NET: numbers that leave 16 bits on the way, loops that grow past 32767, shifts, `/` and `%` near the ends.

**The heap, when it is nearly full.** A new block is looked for from where the last one was found to the end of the heap, and then from its start: before, only the first, so in a heap with little room left nearly every block made started a collection, a tenth of a second each. A search of the whole heap that finds no room for a size is remembered: a block of that size or larger then goes straight to the room at the end of the heap, until a collection frees something. A heap of many blocks is a long search, and a program that makes many larger arrays at once (a game loading a level) would otherwise search it all for each.

Finding the 303 primes below 2000 by trial division takes 16 seconds; the same loop as a C++ program, with its 16-bit `int`, takes about 13. `Fib(20)` the slow way, 21891 calls, takes 8 seconds. Programs that mostly move text and call the system will not notice; programs that calculate will, as they do in C++ on this machine. Use `short` where the numbers are small and it matters, and `float` rather than `double` where seven digits do.

## 9. What is different from .NET, and what is missing

Different, and it stays:

- `char` has 8 bits; strings are bytes and cannot hold a character with code 0.
- An enum has 16 bits.
- One thread: `async` methods run at once, `Task.Delay` waits, there is no `Thread` to start and nothing to `lock`.
- LINQ does its work when it is called and gives a `List<T>` (or what the method's name says); `IEnumerable<T>` as a type means such a list. A program that relies on a query being put off until it is gone through will see the difference; one that just goes through it will not.
- A struct, a tuple, a boxed number are objects of the heap (section 8). They behave as values.
- `string.Compare`, `CompareTo`, `Sort` and `OrderBy` put strings in the order .NET's invariant culture gives the characters of ASCII (punctuation, digits, letters; `a` before `A` before `b`), which is what .NET does on a PC without a language set. The characters above 127 follow by their codes.
- `Stopwatch`, `Environment.TickCount` and every time limit go in steps of 20 ms, the tick of the system's clock.
- The console has two colours. `ForegroundColor` and `BackgroundColor` are kept, and text is in inverse video where the background is the lighter one (section 4). `WindowWidth` and `WindowHeight` are those of the terminal and cannot be set.
- There are no environment variables: `Environment.GetEnvironmentVariable` answers `"HOME"` and `"USER"` from `/etc/passwd` and nothing else.
- A file is written as it is: a `FileStream` holds nothing back, `Flush` has nothing to do, and a second stream on the same file sees what the first wrote. A `FileShare` is accepted and nobody is kept out.
- The network is the M4 Board's: TCP and names. No UDP, no TLS, so no `https` (section 5).
- `GetType()` of a `List<T>` says ``List`1`` without its type.
- A program that ends with an exception writes .NET's first line without the lines of the stack that follow it.

Checked, and it can be turned off: using a null reference and dividing by zero throw as in .NET. `--unchecked` leaves those tests out (5 bytes each).

Missing still:

- Events, and `+=` of delegates: a delegate holds one method.
- `yield` (fill a list and return it), LINQ's query words (`from x in ... select`), `IEnumerable<T>` implemented by a class of one's own as a type to pass around (`foreach` over it works).
- Patterns with positions or lists (`is (1, 2)`, `[first, ..]`), ranges and `^1`, arrays of several dimensions, `goto`, `checked`, `lock`, pointers, `Span`, attributes (read and ignored, but for `DllImport` and those of JSON), reflection, `dynamic`.
- A generic function inside a method, a generic virtual method, methods with a body in an interface, tuples of more than five parts, taking apart a tuple inside a tuple.
- A lambda needs a delegate type to become: `var f = x => x + 1;` is refused.
- For `decimal`: the formats `N` and `C`; for all numbers: formats of a language (`"1.234,50"`).
- Of the network's classes: `Socket` itself, and of `HttpClient` what goes beyond section 5: cookies, proxies, a handler of one's own.
- Of the streams: `BufferedStream`, `SetLength` of a file; `Span` and `Memory` in `Read` and `Write` (arrays are taken).
- Of JSON: comments and trailing commas in the text, converters of one's own, `[JsonConverter]`, names for enums (they are numbers), classes of a hierarchy written by what they really are ([CSLIB.md](CSLIB.md), section 20).
- Namespaces do not keep two types of one name apart, and `extern alias` is not there (section 5).
- Of a project file what MSBuild itself works out: `Directory.Build.props`, targets, its functions (`$([...])`), item lists (`@(...)`), conditions that compare numbers or versions. A project that another one refers to is not a unit of its own here: its `internal` types are in reach of the program. NuGet packages and assemblies cannot be (section 1).
- `lcs` itself on the CPC. It is 7900 lines of Python that hand 10 to 80K of C++ to another compiler, and it stays on the PC. For a C# compiler that runs in LinCPC there is `csc` ([CSC.md](CSC.md)): a smaller C# (16-bit `int`, no `long` or `double`, no exceptions to catch, no generics of your own or lambdas), which it translates into the C++ of `cc` there.

## 9a. The same program on the PC: .NET 10

A program for LinCPC also builds and runs on the PC, compiled by .NET 10 itself, with the LinCPC libraries written again for it (`sdk/cs/pc`, plan item 49):

```bash
tools/pccs.py sdk/vrouves/*.cs -o build/pc/vrouves --data sdk/vrouves/data=/usr/share/vrouves --run
make pc-vrouves                 (the same)
make pc-comet
```

- **`LinCPC.Graphics`**: the screen is a window at twice the CPC's size (Avalonia 11; `LINCPC_SCALE=1` to `4` for another size), its border in the border's colour. The 16K of the screen are kept in the CRTC's order and every routine writes them as the CPC's do (`ulib.asm`'s blits, `libc.asm`'s `gfx_scene` and `gfx_glyphs`, `gfx.h`'s plot and pens), so a program draws the same bytes: `make test-pccs` runs one program on both and compares them. The difference: `Screen.Text`'s font is the ASCII of Press Start 2P (`fonts/`), since the CPC's is in its ROM. The window's keys are the CPC's: the arrows, RETURN, SPACE, ESC, TAB, BACKSPACE (DEL), DELETE (CLR), SHIFT, CTRL, ALT (COPY), the letters and digits, the numeric keypad's 8 2 4 6 and 0 5 for the joystick. On the PC the screen is never lost: `Wait` and `Check` say false. Closing the window ends the program.
- **`LinCPC.Audio`**: the same queues of eight notes and the kernel's tick (the slide, the fade), 50 times a second, played by a small AY of square waves and noise through the system's own sound, with no package (`sdk/cs/pc/AudioOut.cs`): PulseAudio on Linux (WSLg too), winmm's `waveOut` on Windows, AudioToolbox's AudioQueue on macOS. `LINCPC_AUDIO=wav:FILE` writes the samples to a WAV file instead, `none` keeps quiet. Where the sound cannot be opened the notes are timed all the same, in silence.
- **Windows and macOS**: `tools/pccs.py ... --rid win-x64` (or `osx-arm64`, `osx-x64`, `linux-x64`) publishes the program with .NET inside, and its `cpcroot` beside it, into `OUT/RID`: copy that folder to the other machine and start `vrouves.exe` (or `./vrouves`; a copy from elsewhere may need `chmod +x` and, on macOS, `xattr -dr com.apple.quarantine` on the folder, as it is not signed). The program finds the `cpcroot` beside it when the current folder has none. macOS lets only the first thread of a process have windows, so there the program runs on a second thread and the window takes the first (`Boot.cs`, the entry point `pccs` gives every project); on Windows the window's thread is STA, as Win32 wants.
- **`LinCPC`**: the PC's answers (`Machine.Name` is "LinCPC", the memory and processes the PC's own, no M4 Board, no consoles to switch).
- **Files**: an absolute path is under a folder that stands for the CPC's root, `OUT/cpcroot` (`./cpcroot`, else the one beside the program) or `$LINCPC_ROOT`, so `/usr/share/vrouves/stage01.dat` and `$HOME/.vrouves` work as they are; `$HOME` is `/home/<you>` there. The project's `global using` aliases send `File`, `Directory`, `FileStream`, `StreamReader`, `StreamWriter` and `Environment` through `LinCPC.Pc` for that; `System.IO.File` written in full is the PC's own. `--data DIR=/path` copies a program's data into the root, in small letters as `cpk` installs them.
- The rest is .NET's own, as `dotnet run` has it: implicit usings, and everything section 9 says LinCPC leaves out. `LINCPC_PC` is defined, for the odd `#if`.
- For tests: `LINCPC_HEADLESS=1` (no window, the frames as fast as they come), `LINCPC_KEYS="200:47+ 205:47-"` (key 47, SPACE, down at frame 200 and up at 205), `LINCPC_FRAMES=600` (the end, at that frame), `LINCPC_DUMP=file` (the screen's 16K, the mode, the offset and the pens when it ends), `LINCPC_SHOT=file.png:120` (the window as a picture at frame 120).

## 10. Tests

```bash
make test-cs
```

compiles the 28 programs of `tests/cs`, and one that is a project, and runs each inside LinCPC in the emulator; what it writes must be, line for line, what `dotnet run` writes for the same file on the PC:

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
| `extras` | one call of each method of the library that the others leave out: of `List<T>`, the collections, `Array`, LINQ, `string`, `char`, `Encoding`, files and directories |
| `streams` | `FileStream`: every `FileMode`, reading and writing at a place, `Seek` from the three origins and beyond the end, `Position`, `Length`, `CopyTo`, a `StreamReader` and a `StreamWriter` over it, the `File` methods for bytes and streams, the `async` forms, and the messages of what must fail |
| `times` | `TimeSpan` (its parts, arithmetic, how it is written), `CancellationTokenSource` and tokens, `Stopwatch.Elapsed`, `Uri`: its parts, relative addresses against a base, what is not an address |
| `http`, `httpbody` | the classes of `HttpClient` that need no network: methods, requests, headers, the four kinds of body, a body from a file and into one, answers, `EnsureSuccessStatusCode`, a client's settings |
| `stock` | a project: `sdk/examples/stock/Stock.csproj`, five files in three directories with a class in two of them, a `<Using>` item, and the library project `sdk/examples/money` it refers to; `dotnet run --project` gets the same directories. One line is each side's own (a file chosen by a condition), and LinCPC's must say what machine it is |
| `usings` | `using` lines of every kind (`static`, other names for types and for a namespace, `global`), names in full, namespaces inside the file, and two libraries found by their `using` lines, one of which uses the other; .NET gets the same files as a project |

Five of them run a second time built with `--gc-stress`, where the program collects its garbage before every single allocation and spoils what it frees: a reference the collector did not see would change the output. Then 23 programs only LinCPC can be asked: seven that end badly (an index out of range, `throw`, a bad number, a bad cast, no memory left, with and without a `try` in the program, a recursion without end, a file that is not there), `Environment.Exit` and a `return 7;` at the top of the file, one that calls the C library through `static extern`, starts itself as a child process and waits for it, one that reads keys as they are pressed (letters, cursor keys, Enter), clears the screen and writes where it likes on it, one that uses the console as a game does (keys pressed while it sleeps, which must wait and not be echoed, CTRL+C as a key, colours, the cursor, the terminal's size, and a line read afterwards with its echo; the user's name and home), and eight for libraries: the SDK's `LinCPC` (what the system says of itself, a file's permissions changed), a library with a part in C++ (`sdk/examples/Checksums.cs`: its sums against values worked out on the PC), the network library where there is no network (addresses, and the `SocketException` of a connection that cannot be), `HttpClient`'s reading of answers (what a server would send, out of a file: statuses, headers, a body with a length and without, as text, as bytes, as a stream and into a file, an answer that is cut short, the answer to a `HEAD`, a redirection, what is not HTTP, chunks), its requests, whole, with files in the place of the network (the lines of each request as they go out, a redirection to another host and one after a `POST`, bodies of text, of a form and from a file, a request's own headers over the client's, a server that sends it round in circles: eleven requests and no more), `HttpClient` where there is no network (22 requests of every kind fail as they must, a token that was called off, `https` refused), the time limits where there is no network (what is kept, checked and refused, a `NetworkStream` over a file, tokens, a listener, `UdpClient`'s refusal), a program of three files with a class in two parts and a `global using`, and a project built twice that uses what a project file can say beyond the plain case (files listed and left out, an imported file, symbols for `#if`, properties and conditions, `<Using>` items of every kind, a library project with other settings, files under `obj` and in a hidden directory that must be ignored; the second time with `-p` and `-D` on the command line, which pick another file and other symbols). And 53 sources that `lcs` must refuse, each with its line and the reason; thirteen of them are about namespaces: a `using` for nothing, a type without its `using`, a type of a library the program did not ask for, two types of one name. And 24 projects it must refuse, with the file and the reason: a NuGet package, an assembly, a library given as the program, a project that is not there, projects that refer to each other in a circle, a condition and a function it does not read, two project files in a directory and none, a missing `using System;` where the implicit ones are off, statements in a library project, a project file that is not XML or not a project, no source files, a file that is not there, a `<Using>` for nothing, a mistake in a file of a subdirectory (reported with its path), statements in two files, and an `#if` without its end.

The emulator of the tests has no M4 Board, so files on the SD card and the network were tried in Retro Virtual Machine with the M4 and SYMBiFACE II add-ons, by hand: the programs of the three pictures. The file one of them wrote was read on the PC, and the web server on the PC saw the requests of `net`, by address and by name (which goes through the name server). `net.cs`, `serve.cs` and `fetch.cs` were then run on the PC with .NET as they are: `net` and `fetch` wrote the same lines there, and `serve`, the server, gave a client on the PC the same answers from LinCPC as from .NET, two clients one after the other.

`make test-webcs EMU1984=...` runs `tests/webcs/web.cs` with .NET on the PC and with LinCPC in 1984 against one server that speaks HTTP/1.1: the same 23 lines, down to which of seven connections each of some sixty requests went over (kept ones, chunks of 1 byte to 6000, `100 Continue`, a server that closes with a word, without one, and in the middle of a body).

Before that `HttpClient` and the time limits had two programs of their own there, each run in LinCPC and with .NET against one small web server on the PC, and their output compared. The first makes two dozen requests and wrote the same 25 lines on both: pages got as text, as bytes and as a stream, redirections (also to a full address), a 404 and `EnsureSuccessStatusCode`, `POST` with text, a form and JSON, `PUT` of a file through `StreamContent`, `DELETE`, `HEAD`, headers of the client and of a request, a body without a length, one in Latin-1, two answers open at once, 20000 bytes saved to the SD card (the file was the same on the PC), a server that is too slow for the `Timeout` and for a token, a port where nothing listens, a `BaseAddress`. The second: a `ReceiveTimeout` through a `StreamReader`, a `ReadTimeout`, `DataAvailable` and `Available`, `ReadAsync` with a token, a connection with a token to a port that never answers, a listener with `Pending`, an `AcceptTcpClientAsync` that ran out of time and the two callers it served afterwards, and a `FileStream` on the SD card with seeks beyond 64K (the 70004 bytes were checked on the PC). It wrote what .NET wrote but for the line of `UdpClient`, which .NET has. Limits of one, three and half a second were measured as 1.06, 3.06 and 0.54 seconds.

`make test-snake` plays `sdk/examples/snake.cs` and its C++ twin inside LinCPC: the test reads the screen, steers the snake to its food and into itself, and looks at the score, the snake's length and the file the best score is kept in ([SDK.md](SDK.md), section 7). The same `snake.cs` was run with .NET in a pseudo-terminal on the PC: it draws its field, takes the keys and ends as it does on the CPC.

What nothing covers: `Process.Kill`, `Console.Beep`, a file the system refuses for its permissions (`UnauthorizedAccessException`), a `SendTimeout` that runs out (a peer that stops reading), a real M4 Board and a real CPC, and programs near the limits of memory, where the pieces the free memory is in and the collector's habit of keeping what looks referenced decide (section 8).
