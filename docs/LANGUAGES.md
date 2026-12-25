# The languages of LinCPC

LinCPC is programmed in seven ways: C++ with the compiler on the PC, C and C++ with `cc` on the CPC, C# with the compiler on the PC, a smaller C# with `csc` on the CPC, Z80 assembly, the shell's language, and the SQL of HellenDB. This page says what each one gives, where it is compiled and where it runs, what it costs, and where its own documentation is. A table at the end puts them side by side.

What every compiled program has in common:

- It is an LX file ([SDK.md](SDK.md), section 6) that the kernel loads from the RAM file system (`/usr/bin`, a home directory, `/tmp`), not from `/mnt` or `/media/fd0`. It needs its `x` bit, and its owner decides who may start it.
- It is Z80 code: nothing is interpreted, and there is no .NET on the CPC.
- A part of its code is at most 15.8K, the room a RAM bank has in the window. A larger program is loaded as several parts, each in a bank of its own.
- Its stack, heap and (for a program in parts) data are its *private memory*, in pages of 256 bytes. All processes share 64 pages on a plain 6128 and 127 with a RAM expansion; what does not fit waits in other RAM while its program does not run.
- A plain 6128 has about 21K for files and loaded programs together. Anything of size needs a RAM expansion. The network needs an M4 Board, and the desktop 1MB of RAM.

**The project's rule.** New software for LinCPC is written in C++ with the SDK, or in C#: commands, tools, services, examples. Assembly is for the kernel and for the thin part of the C library that makes the kernel's calls, which is what a C++ or C# program stands on. A program that lacks something there gets it added there, as a primitive, and stays in C++ or C#.

## 1. C++ with `tools/lcc.py`, on the PC

`tools/lcc.py` compiles one source file (it `#include`s the rest) into a LinCPC program. It runs on the PC with Python 3 and RASM. It is the compiler the system's own programs are made with: `fm`, `neofetch`, `service`, `more`, HellenDB, `cpk`, the editor `code`, the desktop's programs, `csc` itself.

```cpp
// hello.cpp
#include <iostream>
#include <stdio.h>
#include <unistd.h>
using namespace std;

int main(int argc, char **argv)
{
    cout << "Hello from C++ on LinCPC!" << endl;
    printf("I am process %d\n", getpid());
    return 0;
}
```

```
$ tools/lcc.py hello.cpp -o HELLO
```

(`sdk/examples/hello.cpp`, a little longer, becomes a program of 859 bytes.)

**The language.** The C core and a good part of C++:

- Types: `char` (8 bits, unsigned), `int` and `short` (16 bits), `long` (32 bits), `float` (32 bits, IEEE 754; `double` is the same type), `unsigned`, `bool`, pointers, arrays of several dimensions, `struct`, `enum`, `typedef` and `using Name = type;`.
- Classes with constructors and initializer lists, destructors, one base class, virtual functions (also pure), references, overloaded functions, operators as members or free functions, `new` and `delete`.
- Templates of functions and classes, with type and integer parameters.
- `cout << ...` and `cin >> ...`, and `printf` with `%d %u %x %c %s`; with the format written in the call, also `%ld %lu %lx %f %.2f`.
- The preprocessor without macros of parameters: `#include`, `#define NAME value`, `#ifdef`, `#ifndef`, `#else`, `#endif`. `__LINCPC__` is defined.

**Not there:** several base classes, exceptions (`setjmp` and `longjmp` are in the library), namespaces of your own (`std::` is accepted and ignored), function pointers, default arguments, `static` members and locals, lambdas, the standard containers and `string`, template specialisation, `long long`, macros with parameters, `goto`.

**Things that differ from a PC.** `int` is 16 bits and wraps; `sizeof(int)` and `sizeof(char *)` are 2. `long` and `float` arithmetic is done by library routines, which add 0.6K and 1.5K to the smallest program that uses them. The arguments of a call are evaluated last one first. `free` and `delete` give nothing back before the program ends (`delete` does run the destructor).

**The library** ([SDK.md](SDK.md), section 4; the reference is [LIBC.md](LIBC.md), the system calls behind it [API.md](API.md)):

| | |
|---|---|
| C | `stdio.h`, `string.h`, `stdlib.h`, `math.h` (`fabs`, `sqrt`, `floor`), `setjmp.h`, `iostream` |
| files and directories | `open`, `read`, `write`, `lseek`, `lseekl` (beyond 64K on the SD card), `stat`, `mkdir`, `opendir`, `readdir` ... (`unistd.h`) |
| processes | `spawn`, `spawnfd`, `exec`, `wait`, `kill`, `signal`, `pipe`, `dup2`, `sleep`, `msleep` |
| the terminal | `isatty`, `ttymode` (raw keys, no echo, no waiting), `vtctl` (the consoles), `ioctl`; UTF-8 for the language packs |
| the system | `sysinfo` (machine, memory, boards, terminals, processes), `uptime`, `jiffies`, `gettime`, `netinfo` |
| network (M4 Board) | `socket`, `connect`, `resolve`, `bind`, `listen`, `accept`, `socktimeout`, `sockavail`: TCP only. `http.h` fetches over plain HTTP |
| graphics and sound | `gfx.h`: the whole screen in Mode 0, 1 or 2, sprites, the keyboard matrix, the joystick, the mouse. `snd.h`: notes on the AY's three channels ([GAMES.md](GAMES.md)) |
| the desktop | `desk.h`: windows, buttons, fields, lists, grids, menus, icons, scroll bars ([DESKTOP.md](DESKTOP.md)) |
| debugging | `stacktrace`, `stackguard`, `stackroom`, `ptrace` |
| cryptography | `sdk/crypto`: SHA-256, SHA-512, AES-128 and GHASH, ChaCha20 and Poly1305, X25519, Ed25519 (headers, with their inner loops in the C library) |

Only the functions a program calls are put into it.

**Size and memory.** A program in one part is at most 15.8K of code. A larger one is cut into up to 8 parts by the linker (about 120K; past 64K it is two files, `PROG` and `PROG.1`). A call into another part goes through the kernel and costs about 0.2 ms, against a few microseconds for a plain call. A program in parts keeps its data in private memory, at most about 11K. Private memory is 4 pages unless `--pages N` says more; 96 at most. `#pragma first`, `everypart`, `speed` and `loops` tune where code goes and what is shared ([SDK.md](SDK.md), section 3).

**Debugging.** Every program gets a map, `PROG.map`, with its functions, lines and variables. `where` turns the addresses of a failure into lines; `cdb` sets breakpoints by line and function, steps, shows the backtrace and prints variables with their types ([CODE.md](CODE.md)).

**Where it runs.** Any LinCPC. A small program runs on a plain 6128; most need a RAM expansion. `rbuild` and `tools/rbuildd.py` let the editor `code` on the CPC build with it over the network.

More: [SDK.md](SDK.md), sections 1 to 7 and 9.

## 2. C and C++ with `cc`, on the CPC

`cc` compiles C, and C++ with classes, inside LinCPC: write with `edit` or `code`, compile, run, without a PC. It is the package `cc` (`cpk install cc`, or from the code disc).

```c
/* hello.c */
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    printf("Hello from cc, process %d\n", getpid());
    return 0;
}
```

```
cpc@lincpc:/home/cpc$ cc hello.c                  (the program hello, mode 755, in this directory)
cpc@lincpc:/home/cpc$ ./hello
```

**The language.** A smaller one than `lcc`'s:

- Types: `char` (8 bits, unsigned), `int` and `short` (16 bits), `unsigned`, `bool`, pointers, arrays of one dimension, `enum`, `const int N = 5;`. No `long`, no `float`.
- Functions with any number of arguments; a function that was not declared returns `int`.
- Globals with initial values: numbers, strings, arrays, pointers.
- References (arguments, results, locals, fields) and several functions of one name.
- Classes and structs with fields and member functions, constructors with initializer lists and a destructor, `this`, one base class, `virtual` and `= 0`, `Base::f()`, `new T`, `new T[n]`, `delete`.
- `cout << ...` and `cin >> ...`.
- The preprocessor: `#include`, `#define NAME text`, `#ifdef`, `#ifndef`, `#else`, `#endif`.

**Not there**, besides what `lcc` lacks: `long` and `float`, `union`, arrays of arrays, initial values for local arrays and objects, `#if` and `#undef`; and of C++: objects passed or returned by value, operators, templates, static members. An array of objects gets no constructors. One program may have 16 classes and about 500 names.

**The library.** All of the C library is in every program `cc` makes (2.1K), with files, processes, the terminal, the system's information and the sockets. Not in it: `gfx.h`, `snd.h`, `desk.h` and `ptrace`. `/usr/include` has short headers: `stdio.h`, `string.h`, `stdlib.h`, `unistd.h` (with `fcntl.h` and `errno.h`) and `iostream`.

**Size and costs.** Up to 15.8K, about 800 lines, a program is one part; a larger one becomes several by itself, up to 64K (`fm.cpp`, 1000 lines: 22.7K in two parts). `cc` itself takes 55K of the file system and, while it works, 44 pages of private memory: it needs a RAM expansion. A program of 130 lines with classes takes about 15 seconds to compile, `fm.cpp` 109.

**Debugging.** `cc` writes a map of functions and lines: `where` and the editor find the line a program failed at, and `cdb` stops and steps by lines. The map has no variables, so `print` finds nothing.

The same source compiles with `lcc` on the PC as long as it keeps to what both know; `fm.cpp`, `neofetch.cpp`, `service.cpp` and `snake.cpp` do. More: [SDK.md](SDK.md), section 8.

## 3. C# with `tools/lcs.py`, on the PC

`tools/lcs.py` compiles C# to a LinCPC program. It checks the source by C#'s rules, writes C++ and has `lcc` compile it with the runtime (`sdk/cs/csrt.cpp`). The same source runs on the PC with .NET 10, and the tests require the two to write the same.

```csharp
// hello.cs
string who = args.Length > 0 ? args[0] : "world";
Console.WriteLine($"Hello, {who}, from C#!");
```

```
$ tools/lcs.py hello.cs -o HELLOCS
$ dotnet run hello.cs              (the same program on the PC)
```

**The language.** Most of what a program of ordinary size is written in ([CSHARP.md](CSHARP.md), section 2):

- Top-level statements or `Main`; namespaces and every kind of `using` line.
- Classes, interfaces, structs, records, enums, delegates, tuples, nullable types; properties, indexers, operators and conversions, extension methods, `partial`, static constructors.
- Generic classes, interfaces, methods and delegates.
- Lambdas and local functions that share their method's variables.
- `try`, `catch` with `when`, `finally`, `throw`, `using`.
- Pattern matching in `is`, `switch` statements and `switch` expressions.
- `async` and `await` (they run at once: a program has one thread).
- `#if` with `LINCPC` defined.

**Numbers.** As in .NET: `int` 32 bits, `long` 64, `short` 16, `byte` 8, `float` and `double` by IEEE 754, `decimal` of 128 bits. `char` is 8 bits (a byte of the CPC, not UTF-16), and an enum is 16 bits.

**Memory.** A garbage collector: mark and sweep over the heap of the program's private memory, with the stack looked at conservatively. Blocks stay where they are until a new one finds no room although enough bytes are free, in pieces; then they move together, all but those that a word on the stack points into. A struct, a tuple and a boxed number are blocks of the heap too.

**The library** that every program sees: `Console` (with keys as pressed, colours as inverse video, the cursor), `string`, `StringBuilder`, `Math`, `List`, `Dictionary`, `HashSet`, `Stack`, `Queue`, LINQ, files and directories, `FileStream`, `Encoding`, `Random`, `DateTime`, `TimeSpan`, `Stopwatch`, `Environment`, `Process`, `Task`, cancellation tokens, `Uri`, and .NET's exceptions. Most of it is C# in `sdk/cs/prelude.cs`, of which a program gets only the classes it names and the methods it calls.

**Libraries by `using`** (`sdk/cs/lib`, or your own, also with a part in C++; [CSLIB.md](CSLIB.md) is the reference):

| `using` | |
|---|---|
| `System.Net.Sockets`, `System.Net` | `TcpClient`, `TcpListener`, `NetworkStream`, `Dns`, time limits (M4 Board; TCP only) |
| `System.Net.Http` (seen without a `using`) | `HttpClient` and its requests and answers: plain `http`, no TLS |
| `LinCPC` | the machine, the network's settings, the terminal, the consoles, users, a file's owner and mode |
| `LinCPC.Graphics`, `LinCPC.Audio` | the whole screen for a game, and the AY chip ([GAMES.md](GAMES.md)) |
| `LinCPC.Desktop` | windows on the desktop of `startx` ([DESKTOP.md](DESKTOP.md)) |

Everything else of the C library is reached with `[DllImport("libc")] static extern`.

**Projects.** `lcs app.csproj` takes a .NET project file as MSBuild reads it: every `.cs` file under its directory, `<Compile>`, `<Using>`, `<ProjectReference>` (as libraries), `DefineConstants`, `Condition`s and imports. `<PackageReference>` and `<Reference>` are refused: there is no NuGet and no assembly here. The same project builds with `dotnet`. `tools/pccs.py` builds a program for the PC with the `LinCPC` libraries written again for .NET, a window for the screen and the PC's sound.

**Costs** ([CSHARP.md](CSHARP.md), section 8):

| | |
|---|---|
| size | 3.6K for one `WriteLine`, about 9K for a program that does something; `try` 3.4K, `long` 6K, `double` 14 to 25K, `decimal` 7.5 to 12K, `TcpClient` 13.6K, `HttpClient` 51K more |
| speed | a loop step 0.3 ms (0.12 ms when the counter is proven to fit 16 bits, or is a `short`), a call 0.15 ms, a `new` 2.5 ms, a `double` division 20 ms; the primes below 2000 take 16 seconds, 13 in C++ |
| memory | 24 pages unless `--pages` says more, 96 at most; a heap of 8 to 9K with 48 pages; collections of a hundred or two hundred entries |
| program | up to 8 parts, as for `lcc`. Every C# program needs a RAM expansion |

**Not there** (section 9 there): events, `yield`, LINQ's query words, ranges, arrays of several dimensions, reflection, `dynamic`, `Span`, `MemoryStream`, UDP and TLS. `lcs` itself does not run on the CPC.

**Debugging.** The map names the lines of the `.cs` files. An uncaught exception writes .NET's first line and the addresses that `where` turns into those lines; `cdb` debugs by the `.cs` lines with the C# names of the variables ([CODE.md](CODE.md)).

More: [CSHARP.md](CSHARP.md).

## 4. C# with `csc`, on the CPC

`csc` compiles a smaller C# inside LinCPC. It translates it into the C++ that `cc` knows and hands that to `cc`. It is the package `csc` (`cpk install csc`; `cc` comes with it). A program that `csc` compiles also compiles with `lcs` and with .NET, and writes the same as long as its numbers stay within 16 bits.

```csharp
// hello.cs
Console.WriteLine("Hello from C#!");
```

```
cpc@lincpc:/home/cpc$ csc hello.cs
hello: 5490 bytes of program, 0 of zeroed memory
```

**The language** ([CSC.md](CSC.md)): top-level statements or `Main`, several files, projects; `int` and `short` (both 16 bits), `char`, `bool`, `byte`, `string`; classes with fields, constructors, methods, properties, one base class, `virtual`, `override`, `abstract`, up to three interfaces, static classes; enums, arrays, `List<T>`, `Dictionary<K, V>`, `StringBuilder`, `Random`; `foreach`, `switch` on strings, `$"..."` with widths and formats, `??`, `is` and `as`; `throw new SomeException(...)`.

**Not there:** `long`, `double`, `float`, `decimal`, `uint`; `try` and `catch` (a `throw` ends the program as an uncaught exception does in .NET); generics of your own, lambdas, delegates, LINQ; structs, records, tuples, `object`, `int?`; files, the network, `async`; the libraries of `using` and `DllImport`. Nothing collects garbage: what a program makes stays until it ends. `csc` names what it does not have, and adds that `lcs` has it.

**Costs.** As for `cc`, a program is one part up to 15.8K and several beyond that; about 5K for a few lines and 16K for 150. `csc` is 100K in two files with a runtime of 23K, and takes 48 pages while it works; it needs a RAM expansion. `hello.cs` takes 34 seconds to compile, most of them `cc`'s.

**Debugging.** As for `cc`: a map of lines, which takes `where` and the editor to the `.cs` line a program failed at, and `cdb` by lines without variables.

More: [CSC.md](CSC.md).

## 5. Z80 assembly

The kernel, the system's commands of the image and the C library (`sdk/lib/crt0.asm`, `libc.asm`, `libx.asm`) are Z80 assembly for RASM. A program in assembly is built with `tools/mklx.py`: `crt0.asm` first, then the program, then `libc.asm`, of which only what is used is assembled.

```
; hello.asm:  tools/mklx.py hello.asm -o HELLO
        include "crt0.asm"

_main:  ld hl,text                  ; int main(int argc, char **argv)
        push hl
        call _puts
        pop bc
        ld hl,0
        ret
text:   db "Hello",0

        include "libc.asm"
```

**What it provides.** Everything: the kernel is reached with `SYS NR_...` (`rst #08` and the call's number), and the C library's functions are called with C's conventions (arguments pushed last one first, the result in HL, IX and IY kept). The kernel's numbers (system calls, open flags, signals, error numbers, the layout of a process's memory) are in `sdk/include/lincpc.inc`, which `tools/mksdk.py` writes from `src/defs.asm`; [API.md](API.md) describes the calls and [ARCHITECTURE.md](ARCHITECTURE.md) the register conventions. No address inside the kernel is part of the interface.

**Limits.** A program is assembled twice to find what to relocate, so it may only use whole 16-bit addresses of its labels (no `ld a,label >> 8`). One larger than a bank must mark its routines and data with `;;unit`, `;;data` and `;;bss` lines for the linker. `mklx.py` writes no map: `where` and `cdb` cannot read such a program. It runs on the PC only.

**When to use it.** For a primitive of the kernel or of the C library that a C++ or C# program needs and cannot do itself, or does too slowly: the inner loops of the graphics (`gfx_blit`, `gfx_scene`), of the cryptography (`sha256_blka`, `aes128_blka`) and of C#'s arrays (`__cse4`) are such. They are reached from C++ through a header, and from C# through `DllImport` or a library. New programs are C++ or C#, not assembly.

More: [SDK.md](SDK.md), section 5; [ARCHITECTURE.md](ARCHITECTURE.md).

## 6. The shell's language

`sh` is part of the system (`src/u1/sh.asm`), so it runs on every CPC, with no expansion, and from ROM. It reads commands at the prompt, runs scripts with `sh file` and `. file`, runs `/etc/profile` and `~/.profile` for a login shell (`sh -l`), and runs `/etc/rc`, as root, at boot.

```sh
# hello: sh hello
echo "Hello, $USER, on $TTY"
for f in /etc/p*; do
  if test -f $f; then echo "$f is a file"; fi
done
```

**What it has:**

- Pipes (`a | b`, four commands at most), redirection (`< file`, `> file`, `>> file`), `&` for the background, `;`, `&&` and `||`, `#` comments.
- Single and double quotes; `$NAME`, `$?`, `$$` and `~`.
- `*` and `?` in the last part of a path.
- Variables: `NAME=value`, `export`, `unset`, `env` and `set` to list them. Every shell sets `HOME`, `USER`, `UID`, `GID`, `SHELL`, `PATH`, `TTY` and `DESKTOP` when it starts.
- In scripts: `if ... then ... elif ... else ... fi`, `while` and `until` with `do ... done`, `for NAME in WORDS`, `break`, `continue`, nested eight deep. A keyword starts a line or follows a `;`.
- `test` and `[ ... ]`: `-e`, `-f`, `-d` for files, `-z` and `-n` for text, `=` and `!=`, `-eq -ne -lt -le -gt -ge` for whole numbers from -32768 to 32767, and `!`.
- Job control: `jobs`, `fg`, `bg`, CTRL+C and CTRL+Z on the foreground job; four jobs per shell.
- Builtins: `cd`, `exit`, `logout`, `umask`, `history`, `true`, `false`.

**Not there:** arithmetic (`$((...))`; count with files or with the words of a `for`), `if` and loops at the prompt (scripts only), functions, `case`, command substitution, here documents, `2>` and other redirections of a descriptor by number, `a & b` on one line. Wildcards give names in directory order, not sorted. Programs get one argument string, so variables are not passed to them: there is no environment, and `export` is the same as setting a variable. A loop goes back in its file, so a script with loops cannot run from a floppy disc. Lines are short (98 characters at the prompt), and all of a shell's variables share about 200 bytes.

More: [USAGE.md](USAGE.md), section 6.

## 7. SQL, in HellenDB

HellenDB speaks a part of MariaDB's SQL, at the keyboard (`hellendb`), as a service on port 3306 for the `mysql` and `mariadb` clients and MySQL Workbench, and in a window of the desktop (HellenDB Workbench). It is the package `hellendb` and needs a RAM expansion.

```
root@lincpc:/root# hellendb -t -e "SELECT 6128 AS model, VERSION()"
root@lincpc:/root# hellendb
HellenDB [(none)]> CREATE DATABASE shop;
HellenDB [(none)]> USE shop;
HellenDB [shop]> CREATE TABLE items (id INT PRIMARY KEY AUTO_INCREMENT, name VARCHAR(20), n INT);
HellenDB [shop]> INSERT INTO items (name, n) VALUES ('disc', 12), ('tape', 40);
HellenDB [shop]> SELECT name, n FROM items WHERE n > 20 ORDER BY name;
```

**What it accepts:** `CREATE`, `DROP` and `USE` of databases; `CREATE TABLE` with `INT` (32 bits), `VARCHAR(n)` and `CHAR(n)`, `NOT NULL`, `PRIMARY KEY`, `UNIQUE`, `AUTO_INCREMENT`; `INSERT`, `UPDATE`, `DELETE`; `SELECT` with a join of two tables, `WHERE`, `GROUP BY`, `ORDER BY`, `LIMIT`, `COUNT`, `SUM`, `MIN`, `MAX`, `LIKE`, `IN`, `BETWEEN`, `IS NULL`; `SHOW` and `DESCRIBE`; users and passwords. Errors carry MariaDB's numbers.

**Not there:** decimal numbers and `/`, `AVG`, `DISTINCT`, `HAVING`, `LEFT JOIN`, subqueries, `ALTER TABLE`, indexes, transactions, dates, string functions other than `LENGTH`. A table is at most 16 columns and 64K; a statement 640 characters.

More: [HELLENDB.md](HELLENDB.md).

## 8. Side by side

| | C++, `lcc` | C/C++, `cc` | C#, `lcs` | C#, `csc` | Z80 assembly | shell | SQL |
|---|---|---|---|---|---|---|---|
| compiled where | PC | CPC | PC | CPC | PC (RASM) | interpreted on the CPC | interpreted by HellenDB on the CPC |
| `int` | 16 bits | 16 bits | 32 bits | 16 bits | registers of 8 and 16 bits | `test` compares 16-bit numbers | `INT` of 32 bits |
| 32 and 64-bit integers | `long` (32) | no | `long` (64), `ulong` | no | by hand | no | no |
| floating point | `float` (32 bits; `double` = `float`) | no | `float`, `double`, `decimal` | no | by hand | no | no |
| classes | yes, one base class | yes, one base class | yes, with interfaces, structs, records | yes, one base, three interfaces | no | no | no |
| templates or generics | templates | no | generics | `List` and `Dictionary` only | no | no | no |
| exceptions | no (`setjmp`, `longjmp`) | no | yes | `throw` ends the program | no | no | errors with MariaDB's numbers |
| lambdas | no | no | yes | no | no | no | no |
| garbage collector | no (`delete` gives nothing back) | no | yes | no | no | no | no |
| files | yes | yes | yes | no | yes | redirection | tables in `/var/lib/hellendb` |
| network (M4 Board) | sockets, `http.h` | sockets | `TcpClient`, `HttpClient` | no | yes | the commands (`wget`, `nc`) | as a server on port 3306 |
| graphics and sound | `gfx.h`, `snd.h` | no | `LinCPC.Graphics`, `LinCPC.Audio` | no | yes | no | no |
| desktop windows | `desk.h` | no | `LinCPC.Desktop` | no | yes | no | HellenDB Workbench |
| debugger `cdb` | lines and variables | lines | `.cs` lines and variables | `.cs` lines | no (no map) | no | no |
| `where` after a failure | yes | yes | yes | yes | no | no | no |
| largest program | 8 parts, about 120K | 8 parts, 64K | 8 parts, about 120K | 8 parts, 64K | 8 parts | — | 64K a table |
| needs a RAM expansion | for anything of size | yes, to compile | yes | yes | for anything of size | no | yes |

## See also

- [SDK.md](SDK.md): the C++ compiler, memory, the executable file, `cc`, maps and `ptrace`.
- [LIBC.md](LIBC.md): the C and C++ library, function by function.
- [API.md](API.md): the system's calls.
- [CSHARP.md](CSHARP.md) and [CSLIB.md](CSLIB.md): C# on the PC, and its classes.
- [CSC.md](CSC.md): C# on the CPC.
- [CODE.md](CODE.md): the editor, builds on the PC with `rbuild`, and the debugger `cdb`.
- [GAMES.md](GAMES.md) and [DESKTOP.md](DESKTOP.md): the screen, sound and windows from C++ and C#.
- [HELLENDB.md](HELLENDB.md): the database and its SQL.
