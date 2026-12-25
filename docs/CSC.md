# csc: a C# compiler that runs in LinCPC

`csc` compiles a C# program inside LinCPC, without the PC. It reads C#, writes the program as the C++ that `cc` knows ([SDK.md](SDK.md), section 8), and hands that to `cc`, which makes the program. The editor `code` ([CODE.md](CODE.md)) builds C# projects with it.

`lcs` is the C# compiler on the PC ([CSHARP.md](CSHARP.md)). It knows far more C#: `long` and `double`, exceptions, generics, lambdas, LINQ, a garbage collector, and programs of up to 127K. `csc` takes a smaller C#, described below, and says so when a program goes beyond it. A program that `csc` compiles also compiles with `lcs` and with .NET, and writes the same, as long as its numbers stay within 16 bits.

## Installing

`csc` is a package for `cpk` ([CPK.md](CPK.md)); it needs `cc`, which comes with it. As root:

```
root@lincpc:/root# cpk install csc                  (over the network: cc comes too)
```

or from the discs: `cc` from the code disc, then `csc` from its own disc, `dist/lincpc-csc.dsk`:

```
root@lincpc:/root# cpk -s /media/fd0 install cc     (the code disc)
root@lincpc:/root# umount /media/fd0                  (now the csc disc)
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cpk -s /media/fd0 install csc
csc 1.0 is installed
```

`csc` is 100K in two files (`/usr/bin/csc` and `csc.1`). Its runtime is `/usr/lib/csc.rt`, 23K. It needs a RAM expansion, as `cc` does, and while it works 48 of the 127 pages of process memory that all processes share (then `cc` needs 44): with a shell or two and the editor's helper that leaves some 60, room for HellenDB's 32 as well; with more than that running, the pages of the programs that are not running wait in the pool while it works.

## Using it

```
cpc@lincpc:/home/cpc$ csc hello.cs                   (the program hello in this directory)
hello: 5490 bytes of program, 0 of zeroed memory
cpc@lincpc:/home/cpc$ ./hello
Hello from C#!
```

```
csc file.cs ... [-o program] [-m pages] [-n] [-v]
csc Name.csproj        every .cs file of the project's directory and of the directories in it (but bin and obj)
csc directory          the project in that directory, or its .cs files
csc                    the project of the current directory
```

- The program takes its name from the first file, or from a project's `<AssemblyName>`.
- `-n` writes the C++ (`/tmp/csc.cpp`) and stops there; `-v` says what it is doing, and when.
- `-m` (or the project's `<LinCPCPages>`) sets the program's memory in pages of 256 bytes. The default is 24.
- A mistake is reported as `file(line): error: text`, the way `lcs` and .NET write it, so the editor can go to the line. `csc` stops at the first mistake.
- Projects are the .NET kind: `dotnet run` builds the same directory on a PC. `code`'s new project of kind 3 ("C#, compiled here by csc") writes `<Compiler>csc</Compiler>` into the `.csproj`. MSBuild ignores that property, and the editor reads it to build with `csc`.

## The C# it knows

| | |
|---|---|
| program | top-level statements (with local functions), or a `static Main` (with or without `string[] args`, returning `void` or `int`); several files; `namespace` (one, or nested: the names stay plain); `using` lines are accepted |
| types | `int` and `short` (both 16 bits here, see below), `char`, `bool`, `byte`, `string`, `var`, classes, interfaces, enums, arrays `T[]` and arrays of arrays, `List<T>`, `Dictionary<K, V>` with `string`, `int`, `char` or enum keys (any value, collections too), `StringBuilder`, `Random` |
| classes | fields (also static, readonly, with first values), constants, constructors (with default values, `: base(...)`, `: this(...)`), methods (static, instance, overloaded, `=>` bodies, `ref` and `out` parameters, default values), properties (`{ get; set; }`, `{ get; private set; }` with a first value, `get`/`set` with bodies, `=> ...`), one base class, `virtual` / `override` / `abstract`, up to three interfaces, static classes, `ToString` (used by `+` and `$"..."`), object initializers `new P { X = 1 }`, `is` (also `x is Circle c`), `as`, casts |
| statements | `if`, `while`, `do`, `for`, `foreach` (arrays, strings, lists, dictionaries with `.Key` and `.Value`), `switch` on numbers, chars, enums and strings, `break`, `continue`, `return`, `const` locals, `throw new SomeException("text")` |
| expressions | every operator of C# on these types; `$"..."` with `{x,5}` and `{x:D3}`, `{x:X4}`, `{x:N0}`; `??`, `??=`; `nameof`; `new()` where the type is clear |
| library | `Console.Write`, `WriteLine` (also with `"{0} {1,5}"` formats), `ReadLine`, `Clear`; `Math.Abs`, `Max`, `Min`, `Sign`, `Clamp`; `string`: `Length`, `[i]`, `Substring`, `IndexOf`, `LastIndexOf`, `Contains`, `StartsWith`, `EndsWith`, `Replace`, `Split(char)`, `Trim`, `TrimStart`, `TrimEnd`, `ToUpper`, `ToLower`, `PadLeft`, `PadRight`, `Insert`, `Remove`, `ToCharArray`, `Equals`, `CompareTo`, `string.Join`, `Concat`, `Format`, `Compare`, `IsNullOrEmpty`, `IsNullOrWhiteSpace`, `Empty`, `new string(c, n)`, `new string(chars)`; `int.Parse`, `int.TryParse`, `MaxValue`, `MinValue`; `char.IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsUpper`, `IsLower`, `IsWhiteSpace`, `IsPunctuation`, `ToUpper`, `ToLower`; `List`: `Add`, `Insert`, `RemoveAt`, `Remove`, `Clear`, `Contains`, `IndexOf`, `Sort` (numbers and strings), `Reverse`, `ToArray`, `AddRange`, `Count`, `[i]`, `new List<T>(collection)`, `{ a, b }`; `Dictionary`: `[k]`, `Add`, `TryAdd`, `ContainsKey`, `Remove`, `TryGetValue`, `Clear`, `Count`, `Keys`, `Values`, `{ ["a"] = 1 }` and `{ { "a", 1 } }`; `Array.Sort`, `Reverse`, `IndexOf`, `Fill`, `Clear`, `Copy`; `StringBuilder`: `Append`, `AppendLine`, `ToString`, `Length`, `Clear`, `[i]`; `Random.Next()` with 0, 1 or 2 arguments; `Environment.Exit`, `NewLine`; `Convert.ToInt32`, `ToChar`, `ToString`; `Thread.Sleep` |

**Not there:**

- `long`, `double`, `float`, `decimal`, `uint` and the other number types.
- `try` / `catch` / `finally`, and exceptions of your own.
- Generics of your own, lambdas, delegates, events, LINQ.
- `struct`, `record`, tuples, `object`, value types that may be null (`int?`), indexers, operators of your own, multi-dimensional arrays (`[,]`), `params`, named arguments, `?.`, `goto`.
- Files, the network, `async`.

`csc` names the thing it does not have, with the file and line, and adds that `lcs` on the PC has it.

## What is different

- **An `int` has 16 bits**: −32768 to 32767. Arithmetic wraps there, `int.MaxValue` is 32767, and a constant that does not fit is an error. `short` is the same type. This is the price of compiling through `cc`, which has no 32-bit numbers. Programs whose numbers stay small write exactly what .NET writes.
- **Characters are bytes**: a string holds the characters 0 to 255. `(char)x` keeps the low 8 bits.
- **Nothing collects garbage.** An object, an array or a string lives as long as the program does. Strings made only to be joined or written are given back at once, so `Console.WriteLine($"{a} and {b}")` makes no string at all. A loop that builds a new string at every turn and keeps it fills the memory: use a `StringBuilder`, or raise `-m`.
- **An exception nobody catches** ends the program as in .NET: the message `Unhandled exception. System.InvalidOperationException: ...` on the error output, and exit status 1, as for programs of `lcs` (.NET on Linux: 134). Then where it was, as addresses (`   at 0:0b90 0:08f4 ...`): `where PROG -f file` turns them into the lines of the `.cs` files, through the map `PROG.map` that `cc` writes beside the program ([SDK.md](SDK.md), section 9), and the editor goes to the line by itself.
- **Runtime checks:**
  - An index outside an array or a list, `null` where an object is needed, a division by zero, a missing key, a bad `int.Parse` and a failed cast each throw the exception .NET throws, with its message.
  - `null` is not checked when a field of an object is read or written directly, so a program that does that reads nonsense.
  - The size of a list is not checked during a `foreach` over it.
- **`Random`** gives other numbers than .NET's, with or without a seed.
- **`string.Compare` and `Sort` of strings** order plain text as .NET does: case is weighed after the letters (`apple`, `Apple`, `banana`). Punctuation is ordered as in ASCII.

## Size and speed

A program that `csc` makes is about 5K for a few lines and 16K for one of 150 lines that uses lists, dictionaries, strings and formats: the C library and the parts of the runtime it uses are in it. Beyond 15.8K `cc` makes several parts of it by itself, each in a RAM bank of its own ([SDK.md](SDK.md), section 8); the program's strings are in its private memory then, for which `cc` adds pages.

Compile times, in the 576K emulator. `csc -v` shows its own stages with the time in fiftieths of a second.

| program | `csc` | `csc` and `cc` together |
|---|---|---|
| `hello.cs` (10 lines) | 7 s (0.5 reading, 0.4 declarations, 0.9 translating, 5.4 copying the runtime it needs) | 34 s |
| `classes.cs` (140 lines, 8 classes and an interface) | (not measured on its own) | 88 s |

Most of the time is `cc`'s: the program it is given carries the parts of the runtime it uses, and `cc` compiles those every time.

## How it works

`csc` is C++ for the SDK (`sdk/csc`, 6000 lines, and the runtime, 1400), built by `tools/lcc.py` into 7 parts with 48 pages of memory, the most a program has: its tables (names, classes, members, the text of the statement being translated) take 10K of it. It runs in two passes over the tokens of the source, which it keeps in `/tmp`:

1. **The declarations.** Every class, interface and enum, and every field, method, property and constructor with its parameters' types. A method's body is skipped; its first token is noted.
2. **The translation.** Every body becomes C++. Each expression's type is known, and decides what it becomes:
   - `a + b` of strings becomes `rt_cat`.
   - `list[i]` becomes `rt_lget`.
   - A virtual call becomes a call of a function that switches on the object's class.

In the C++ every value is an `int`: a number, or the address of a string, an array, a list or an object. So `cc`'s own classes are not needed, and neither are its limits on them:

- An object is a row of words. The first word is the number of its class, and the fields follow, those of the base class first.
- A method is a function with the object as its first argument.
- `is` and casts follow a table of what each class extends.

The runtime, `/usr/lib/csc.rt`, is C for `cc` in sections, one per function or group (`sdk/csc/csrt.c`; `tools/mkcscrt.py` takes out the comments and puts an index of the sections in front). `csc` reads the index until it knows the sections the program uses and those they need, and copies just those. Then `csc` becomes `cc` with `exec`: `cc` reads `/tmp/csc.cpp` and makes the program.

## Tests

```bash
make test-csc           # tests/csc.py --native
```

**Through the PC builds.** Every program of `tests/csc` goes through `csc` and `cc`'s stages, built for the PC, and runs in the headless emulator. What it writes must be what .NET 10 writes for the same file:

- seven programs: classes and interfaces, collections, strings and formats, input, an uncaught exception, a small simulation, hello;
- typed input, and the exception's message and exit status;
- the fourteen programs in `tests/csc/refused`, which `csc` must refuse with the right message and line.

**Inside LinCPC.** `csc` itself, built for LinCPC, is installed from its disc in the emulator with `cc`. It compiles `hello.cs` and `classes.cs` there, and they write what .NET writes.
