# code: an editor for C++ and C# projects

`code` is a full-screen editor that runs in LinCPC. It opens a project, edits its files, makes new projects, builds them and runs the program, and when the compiler finds a mistake it puts the cursor on that line.

![code in Retro Virtual Machine](img/rvm-code.png)

- C++ projects are compiled on the CPC itself, by `cc`, or on the PC (`tools/lcc.py`, which knows more C++).
- C# projects are compiled in LinCPC by `csc` ([CSC.md](CSC.md)), which knows a smaller C#, or on the PC by `tools/lcs.py`, which knows all of what [CSHARP.md](CSHARP.md) describes.
- To build on the PC, `rbuild` sends the project over the network to `tools/rbuildd.py`, which sends the program back. This needs an M4 Board.

It is written in C++ for the SDK ([SDK.md](SDK.md)): `sdk/code/code.cpp` and the files it includes. It comes with three small helpers, `codemk`, `rbuild` and `where`, and with `cdb`, a debugger.

## Installing

`code` (with `codemk`, `rbuild`, `where` and `cdb`) is the package `code` for `cpk` ([CPK.md](CPK.md)); it brings the package `cc`, the compiler it builds with. `make` (or `make code`) writes the code disc, `dist/lincpc-code.dsk`, which holds both. As root:

```
root@lincpc:/root# cpk install code                  (over the network)
root@lincpc:/root# cpk -s /media/fd0 install code    (or with the code disc in the drive)
2 to install: cc 1.1 code 1.0
```

**Memory.** You need a RAM expansion. The editor takes 32 of the 127 pages of process memory and `cc` takes 44 (before the screen moved to base RAM page 1 there were 64 pages), and the two are still never in memory together: for a build the editor steps aside (see "How a build works" below). The programs take RAM for files too: `cdb` alone is 28K of it. If a large file or a build by `csc` runs short, `rm /usr/bin/cdb` gives that back.

## Starting

```
code                    the project of this directory; if there is none, an empty text
code directory          the project in that directory
code Name.csproj        that project: .csproj or .proj is C#, .cproj is C++
code file               that file, with the project of its directory if there is one
```

## The screen and the keys

- The top line shows the project, the file, a `*` when there are unsaved changes, and the line and column.
- The bottom line shows the main keys, a message, or a question.
- ESC opens a page with every command; a letter there runs it.

| key | |
|---|---|
| cursor keys | move. When the cursor leaves the screen the text follows it: a line at a time at the bottom, half a screen at the top |
| CTRL+A, CTRL+E | start and end of the line |
| CTRL+U, CTRL+D | a screen up, a screen down |
| CTRL+T, CTRL+Z | top and end of the text |
| RETURN | a new line, indented like the line before; four more columns after a `{` |
| `}` | at the start of a line, moves four columns back |
| TAB | blanks up to the next column that 4 divides |
| DEL (BACKSPACE), CLR | delete before the cursor, delete under it. In the indentation, DEL goes back four columns |
| CTRL+X, CTRL+C, CTRL+V | cut the line, copy it (the cursor moves down), paste the lines above the cursor. Several cuts or copies in a row are kept together |
| CTRL+F, CTRL+N | find, find the next (wraps round at the end) |
| CTRL+G | go to a line |
| CTRL+S | save. ESC W: save as |
| CTRL+O | the files of the directory: open one, N makes a file, M a directory, D deletes |
| CTRL+B | build |
| CTRL+R | run, building first if a file has been saved since the last build |
| CTRL+L | what the last build said. RETURN on a line goes to the place it names |
| CTRL+K | the next place the build named |
| CTRL+P | open another project |
| CTRL+Q | quit. With unsaved changes it asks first |
| ESC A, ESC N, ESC V | the arguments Run passes to the program; a new project; the PC that builds |

On a telnet session, PC keys also work: Home, End, Page Up and Page Down. In a window (38 by 10) the bottom line shrinks to `ESC: the menu`.

## Projects

**A new project** (ESC N) is a directory next to the open project, or in the current directory if no project is open. You choose one of four kinds:

| kind | what it creates |
|---|---|
| 1 C++, compiled here by cc | `name/Name.cproj` and `main.cpp` |
| 2 C++, compiled on the PC | the same, with `<Compiler>pc</Compiler>` |
| 3 C#, compiled here by csc | `name/Name.csproj`, a .NET project file (`dotnet run` builds the same directory on a PC) with `<Compiler>csc</Compiler>`, and `Program.cs` |
| 4 C#, compiled on the PC | the same without `<Compiler>`: `lcs` on the PC builds it |

**The C++ project file** has the same form as a .NET one:

```xml
<Project>
  <PropertyGroup>
    <AssemblyName>hello</AssemblyName>      the program's name (default: the project file's name)
    <Main>main.cpp</Main>                   the file given to the compiler; it #includes the rest
    <Compiler>cc</Compiler>                 cc: here on the CPC; pc: tools/lcc.py on the PC
    <LinCPCPages>4</LinCPCPages>            the program's private memory, in 256-byte pages
  </PropertyGroup>
</Project>
```

**A C# project** is whatever `lcs` accepts ([CSHARP.md](CSHARP.md), section 1). The editor reads only `AssemblyName` from it; `lcs` reads the rest on the PC.

**Without a project**, a `.c` or `.cpp` file is built with `cc`, a `.asm` file with `asm` ([SDK.md](SDK.md), section 5), and a `.cs` file with `csc` if it is installed, else on the PC. The program takes the file's name.

## Building on the PC

On the PC:

```bash
tools/rbuildd.py                    # for an emulator on this PC (127.0.0.1, port 6128)
tools/rbuildd.py --bind 0.0.0.0     # for a real CPC on the network: use only on a network you trust
```

On the CPC, once per user: ESC V in the editor, or `rbuild -s 192.168.1.20` (a host name works too, and `host:port` changes the port). The address is kept in `~/.rbuild`.

`rbuild` can also be used on its own:

```
rbuild [-o program] [project file | source file | directory]
```

1. `rbuild` sends every source file below the project's directory (`.cs .csproj .proj .props .targets .c .cpp .h .hpp .cproj`, three directories deep, skipping `bin` and `obj`).
2. The PC builds in a temporary directory of its own. It refuses any file name that would lead out of that directory, and it only runs the two compilers on the sources.
3. What the compiler said comes back and is printed. If the build worked, the program comes back too, with mode 755, and its map (`PROG.map`, for `where`).

The exit status is 0 when the program was built. A C# build of a small project takes about five seconds in Retro Virtual Machine.

## How a build works

1. The editor saves the file and writes down where it was (`/tmp/code<pid>.s`).
2. It writes the steps of the job (`/tmp/code<pid>.j`): `cc`, `csc` or `rbuild` with its output going to a log, then the program to run, then the way back.
3. It becomes `codemk` with `exec`. `codemk` is 3.5K and runs the steps. CTRL+C stops the compiler or the program, not `codemk`, so the way back stays open.
4. `codemk` becomes `code -r` again. The editor reopens the file at its place and reads the log.

A compiler line names a place as `file:line:` (`cc`, `lcc`) or `file(line)` (`lcs`). The editor opens that file and goes to that line, with the compiler's words on the bottom line. If no line names a place, the bottom line shows the log's first line.

## When the program fails

A program that stops with `Stack overflow.`, or with a C# exception that nobody catches, writes where it was: `   at 0:0084 0:00b1 ...` ([SDK.md](SDK.md), section 9). When you run it from the editor (CTRL+R):

1. `codemk` keeps what the program writes to its error output (`/tmp/code<pid>.r`), and shows it when the program has ended. The error output therefore comes after the program's other output, not mixed in with it.
2. If the program ended with a status other than 0 and wrote an "at" line, `codemk` runs `where` on it. `where` reads the map that the compiler wrote beside the program (`PROG.map`) and writes one line per address into the log: `main.cpp:7: in down`.
3. Back in the editor (RETURN), the cursor is on the first of those lines that is the program's own, with `Stopped at main.cpp:6: in down` at the bottom. For C# that is a line of the `.cs` file. CTRL+L shows the whole list (the functions that called it, in order), and CTRL+K goes from one to the next, as through a compiler's mistakes.

This works for programs built here by `cc` and `csc`, and for those built on the PC: `rbuild` brings the map back with the program.

## Debugging: cdb

**ESC D** builds the project if something changed, as CTRL+R does, and then runs the program under `cdb`, the debugger, in place of the editor. `quit` and RETURN go back. `cdb` also works on its own, on any program that has its map beside it:

```
cpc@lincpc:/home/cpc/demo$ cdb demo
cdb: demo, 1 part, 1 file
(cdb) break work
Breakpoint 1 at demo.cpp:10
(cdb) run
Starting demo
Breakpoint 1, work (n=1, p=0x8bf8) at demo.cpp:10
10          int doubled = n * 2;
(cdb) next
11          counter += doubled + p->x;
(cdb) print *p
(Point) {x = 5, y = 7}
(cdb) bt
#0  work (n=1, p=0x8bf8) at demo.cpp:11
#1  main () at demo.cpp:28
#2  __callmain ()
```

| command | what it does |
|---|---|
| `break FILE:LINE`, `break LINE`, `break FUNCTION` (`b`) | a breakpoint at a line, a line of this file, the first line of a function |
| `run` (`r`), `start` | start the program (again); `start` stops at the first line of `main` |
| `cont` (`c`) | go on |
| `next` (`n`), `step` (`s`) | the next line; `next` over the functions it calls, `step` into them |
| `finish` | to where this function returns |
| `stepi` (`si`) | one instruction |
| `bt`, `frame N`, `up`, `down` | the functions that called this one; look at one of them |
| `print EXPR` (`p`) | a variable: `name`, `name.field`, `p->field`, `a[3]`, `*p` |
| `info locals`, `info break`, `info parts` | the variables here, the breakpoints, where the parts of the program are |
| `delete N` (`d`), `list [LINE \| FUNCTION]` (`l`), `quit` (`q`), `help` | |

An empty line does the last `next`, `step`, `stepi`, `cont` or `list` again. Breakpoints keep their numbers, as in gdb.

**What it knows of a program** comes from its map ([SDK.md](SDK.md), section 9): the functions and lines, and from `tools/lcc.py` and `tools/lcs.py` also the variables, their types and the fields of structs and classes. A C# program is debugged by the lines of its `.cs` files, and its locals have their C# names: an `int` shows as a `long` of 32 bits, a `string` as its text, an object as its fields. The maps of `cc` and `csc` have no variables: `cdb` stops and steps in those programs by their lines, and `print` finds nothing. `next` and `step` stop only at lines of the program's own files, not in the C# runtime or in the C++ that `lcs` writes.

**How it works.** `cdb` starts the program stopped and traced, through the kernel's `ptrace` ([SDK.md](SDK.md), section 10). A breakpoint is the byte `RST #30`, put into the program's code while it runs and taken out whenever it stops, so the code is as it should be while you look at it. `next` puts one at every line of the function and where it returns to, and goes on until one of them is reached in the same call (a recursion stops only at a breakpoint of yours); `step` adds the first line of every function; `stepi` puts one where the instruction may go on, which `cdb` works out from the Z80's instruction set. `cdb` itself takes 24 pages of process memory: with the editor's helper and a C# program of 24 pages, there is room.

**What it cannot do.** It cannot stop a program that runs: CTRL+C ends the program, not `cdb`. It does not change variables, and `print` takes names, fields, indexes and `*`, not arithmetic. A program that waits for input reads it from the same terminal. `info locals` shows a variable from the line where it is declared on, also before it has a value.

## How the text is kept

A source file can be larger than the editor's memory, so the text is not held in memory:

- **Blocks.** The text is a row of blocks of up to 1K, each holding whole lines. A table records each block's length, its number of lines, and where it is.
- **Where blocks live.** A block is in a base file in `/tmp` (the file as it was read), or in a work file (63 slots of 1K), or, for a new block, only in memory.
- **Memory.** Three blocks are in memory at a time.
- **Changes.** Typing changes one block. A full block is split at a line end. When the table is full, neighbouring blocks that fit together are joined. When the work file is nearly full, the whole text is written out as a new base file.
- **Moving.** Finding a line walks the table from where the last walk ended, so moving line by line costs nothing.
- **Limits.** A text holds up to 64K: a LinCPC file holds 65535 bytes. A line holds 255 characters.

When a file is read:

- A carriage return is dropped.
- A tab becomes blanks to the next column that 4 divides.
- A longer line is broken, and the editor says so.

`tests/code/fuzz.cpp` runs this text store, built for Linux, through 300,000 random changes per seed and compares it with a plain list of strings.

**Speed on the CPC:**

- Reading a 15K source takes about 5 seconds, a 40K file about 8.
- A typed character or a cursor key draws only what changed. LinCPC's terminal cannot insert or delete a line, so a new line or a deleted one redraws the screen below it.
- A search through 400 lines takes about 3 seconds.

## Tests

```bash
make test-code          # tests/code.py: on the PC, then in the headless emulator (576K)
```

**On the PC:**

- `tests/code/fuzz.cpp` is run with three seeds.
- The editor, built with g++ for Linux, is driven through a pseudo-terminal (`tests/code/term.py`, a small screen that understands the escape sequences of LinCPC's terminal). The checks cover typing and indentation; the keys that move, cut, copy and paste; find and go to a line; save and save as; the question about unsaved changes; the file list; the command page; the four kinds of new project; and a window of 38 by 10.
- `tools/rbuildd.py` is given C# and C++ projects, a broken file, and requests it must refuse.

**In the emulator:**

- The programs are installed from their disc.
- `snake.cpp` (527 lines) and a 40K file of 800 lines are opened, moved through, searched, changed and saved. Both are compared byte for byte on the PC.
- A new C++ project is built with `cc` and run with arguments.
- A mistake is added: the editor lands on its line with `cc`'s message, and CTRL+L shows the log.
- The project's program is replaced by one that recurses for ever: CTRL+R ends in `Stack overflow.` and an "at" line, RETURN puts the cursor on the first line of the recursing function, and CTRL+L shows the line that calls it.
- A C# project is built with no PC set: the editor says so.
- `rbuild -w` writes its request to a file. That request goes to `rbuildd` on the PC, the answer goes back on the disc, and `rbuild -a` takes it: the program built on the PC runs in LinCPC.
- ESC D runs the program of the project under `cdb`: a breakpoint at a function, `run`, `next`, `bt`, `quit`, and RETURN back in the editor. (`cdb` comes from a disc of its own there: the test fills the code disc and the RAM with 80K of its own files.)
- `csc` is installed from its disc, and a new C# project of kind 3 is built and run by CTRL+R: `csc` and `cc` inside LinCPC. A mistake added to it takes the cursor to its line with `csc`'s message.

```bash
make test-cdb           # tests/cdb.py: sessions of cdb on a C++ program in one part and in three, and on a C# one
```

The headless emulator has no network. The real network path was tried in Retro Virtual Machine with the M4 add-on and `rbuildd` on the host: a C# project and a C++ project on the PC were each built (about 5 seconds) and run, and a C# mistake took the cursor to its line.
