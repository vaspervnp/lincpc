# LinCPC SDK: programs of your own

The system's commands are part of its image. Besides them LinCPC runs programs from files, and this directory tree is what you write them with, on the PC:

```
tools/lcc.py        a small C++ compiler: source -> LinCPC executable
tools/lcs.py        a C# compiler on top of it (tools/cs, sdk/cs): see CSHARP.md
tools/mklx.py       the same for assembler sources
sdk/include/        headers: stdio.h string.h stdlib.h math.h unistd.h iostream lincpc.h
sdk/lib/            crt0.asm (start-up), libc.asm (the library, in assembler) and
                    libx.asm (long, float and what classes need: C++ programs only)
sdk/examples/       hello.cpp, hello.asm; fm.cpp, a file manager; neofetch.cpp and service.cpp; snake.cpp, a game (section 1);
                    editmd.cpp and editmd.cs, a Markdown editor with a page in Mode 2 (USAGE.md 22);
                    curl.cpp, Linux's curl over plain HTTP (USAGE.md 9);
                    browse.cpp, a web browser for FrogFind (USAGE.md 9);
                    mail.cpp, email: local, and IMAP and SMTP through LinCPC Bridge on a PC (MAIL.md);
                    C# programs, and stock/ with money/, a C# project of several files (CSHARP.md)
sdk/bridge/         bridge.cpp, the command that says which PC LinCPC Bridge runs on, and bridge.h, which tells a
                    program (bridge/README.md)
sdk/cs/             what C# programs are made with: the runtime, the library that is built in,
                    and in sdk/cs/lib the libraries a using line brings in (CSHARP.md 5)
tests/sdk/          the test programs, tests/sdk.py runs them inside LinCPC
sdk/cc/             cc, a C compiler that runs on the CPC itself (section 8)
tools/mksrc.py      puts the sample sources on a disc of their own and in a
                    directory for the M4's SD card (make src; docs/USAGE.md 14)
```

It needs Python 3 and RASM, like the system itself. With a RAM expansion in the CPC you can also do without the PC: `cc`, a package for `cpk`, compiles C inside LinCPC.

## 1. From source to a running program

```bash
tools/lcc.py sdk/examples/hello.cpp -o HELLO
```

```
HELLO: 859 bytes (code 779, zeroed 0, 56 relocations, 4 pages of memory)
```

Put the file where LinCPC can read it — on the M4's SD card, or on a disc with `iDSK disc.dsk -i HELLO -t 2` — and, as root on the CPC:

```
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cp /media/fd0/hello /usr/bin/hello
root@lincpc:/root# chmod 755 /usr/bin/hello
root@lincpc:/root# hello one two
Hello from C++ on LinCPC!
I am process 9 and got 2 arguments
  1: one
  2: two
```

The boot disc already carries this `HELLO`. `/usr/bin` is the third place the shell looks for a command, after `/bin` and `/sbin`; a program anywhere else is started by its path. What is in `/usr/bin` is saved with the rest of the system.

**Who may run what.** Like any program the file needs its `x` bit (`chmod 755`). Beyond that its owner decides:

| the file belongs to | who can start it |
|---|---|
| root | everybody: a program root installed, in `/usr/bin` for example |
| a user | that user, and root |
| anybody, but group or others can write it | only root |

```
cpc@lincpc:/home/cpc$ cp /media/fd0/hello hello
cpc@lincpc:/home/cpc$ ./hello
sh: ./hello: Permission denied              (no x bit yet)
cpc@lincpc:/home/cpc$ chmod 755 hello; ./hello
Hello from C++ on LinCPC!
root@lincpc:/root# chown guest /home/cpc/hello     (now it is guest's: cpc gets Permission denied)
```

So a user runs programs of his own, root hands one to a user with `chown`, and nobody runs a file that others could have changed. Keep in mind what this means on a Z80, which has no memory protection: a program in a file can read and change everything in the machine, whoever starts it. File permissions protect users from each other only as long as they run programs they have reason to trust.

**Where a program must be.** On the RAM file system (`/usr/bin`, `/tmp`, a home directory), not on `/mnt` or `/media/fd0`: copy it first.

`tools/lcc.py` options: `-o name`, `-I dir` (more include directories), `-S` (keep the assembler as `name.s`), `--pages N` (the program's private memory, see below).

**A larger example.** `sdk/examples/fm.cpp` is `fm`, the file manager with two panels that is on the boot disc as `FM` ([USAGE.md](USAGE.md), section 14): 1030 lines, 14.3K as a program.

```bash
tools/lcc.py sdk/examples/fm.cpp -o FM --pages 30
```

**A smaller one.** `sdk/examples/neofetch.cpp` (470 lines, 7K, `NEOFETCH` on the boot disc) draws the machine and tells what the system is. It shows how a program asks the kernel about itself: `sysinfo`, `uptime`, `ioctl` and `netinfo` (section 4), a directory counted with `readdir`, `/etc/passwd` read a line at a time by a small class whose destructor closes the file. It compiles with `cc` on the CPC too.

**A command of the system.** `sdk/examples/service.cpp` (330 lines, 5K, `SERVICE` on the boot disc) is the `service` command: it was part of the system, in assembler, and is this program now. It shows how one program starts another and lets it go: `vtctl(4, 0)` gives up its own terminal, `spawnfd` starts the program with `/dev/null` and a log file as its descriptors and in a process group of its own, `sysinfo(SI_PROC, ...)` reads the process table to find it again, `kill` ends it. It compiles with `cc` on the CPC too, and doing that found a mistake in `cc` (`!a || b` gave 0 when `a` was 0 and the value was passed on; fixed in `cc1.c`, tested in `tests/cc/flow.c`).

**A game.** `sdk/examples/snake.cpp` (530 lines, 8K, `SNAKE` on the games disc, [USAGE.md](USAGE.md), section 18) is the snake game, and shows what a program needs that does not wait for its user. `ttymode(0, 16)` makes the terminal hand over keys as they are pressed, without echo, and makes `read` come back at once when there is none (`TL_NDELAY`); `msleep` is the game's clock, and the keys pressed during it wait in the terminal's queue. The size of the field comes from the terminal (`ioctl(1, TIOCGTTY, 0)` says which one this is, `sysinfo(SI_TERM, ...)` how large: a window is small), the wall and the snake are blanks in inverse video (`ESC [ 7 m`), which a window and a telnet client draw as well as the console, and a square is two characters wide, because a character of the 80 column screen is twice as high as it is wide. The field needs no list of the snake's squares: a square the snake lies on holds the direction in which the snake went on from there, and the tail reads its way from the square it leaves. The best score is a file in the player's home, which the program finds in `/etc/passwd`; it is written when a game ends, not at every bite, because on a machine with an SD card every changed file is followed by a save of the system. It compiles with `cc` on the CPC too (`cc snake.cpp -m 8`: 11.9K), and `sdk/examples/snake.cs` is the same game in C# ([CSHARP.md](CSHARP.md), section 4).

`fm.cpp` is meant to be read. A class `Screen` collects what is written and sends it in pieces, places the cursor and reads keys with the terminal in raw mode (`ttymode`); a class `Frame` draws a border with a title and leaves the inside to a virtual function; `Panel` and `Viewer` extend it, and `App` holds two panels made with `new`. Directories are read with `opendir`, `readdir` and `stat`, programs started with `spawn` and `wait`, and what the system refuses is reported with `strerror_r(errno, ...)`. It keeps to the C++ that `cc` on the CPC knows as well (section 8: no references, no two functions of one name), so the same file compiles there: `cc fm.cpp -m 30`.

Three things in it are for the Z80's sake, and worth copying. Text goes to the output buffer with `memcpy` and `memset`, not a character at a time through a function. The cursor position is written without a division (the Z80 has none: the library's takes about 1400 T-states, and a screen full of positions needed a thousand of them). And a key redraws only what it changes: two rows when the bar moves, not the panel. The terminal itself writes about 4000 characters a second, so a whole screen takes half a second whatever the program does.

## 2. The language

The C core and a good part of C++.

| | |
|---|---|
| types | `void`, `char` (8 bits, unsigned), `int` and `short` (16 bits), `long` (32 bits), `float` (32 bits, IEEE 754; `double` is the same), `unsigned`, `bool`, pointers, arrays (also of several dimensions), `struct` / `class`, references (`int &r`), `typedef` and `using Name = type;` |
| functions | prototypes, recursion, `...` for functions like `printf`; several functions with one name, chosen by their arguments; structs as arguments and as results |
| statements | `if` `else`, `while`, `do`, `for`, `switch` `case` `default`, `break`, `continue`, `return`, blocks, declarations anywhere |
| expressions | every C operator: arithmetic, comparisons, `&& \|\| !`, bit operations and shifts, `?:`, `=` and `+=` … `>>=`, `++` `--`, `sizeof`, casts (also written `float(x)`), the comma |
| classes | data members, member functions (written inside the class or as `Name::f`), `this`, constructors (several, with `: Base(args), member(value)` lists), destructors, one base class, virtual functions (also `= 0`), `Base::f()`, `public:` / `private:` / `protected:` (read, not enforced); `new T`, `new T(args)`, `new T[n]`, `delete` |
| operators | `operator+ - * / % == != < > <= >= [] () = += -= … << >> ! ~ ++ --`, as member functions or as functions of their own; `ostream &operator<<(ostream &, const T &)` makes a class printable with `cout` |
| templates | `template <class T>` (or `typename`, or `<int N>`) in front of a function or a class: `biggest(3, 7)`, `biggest<long>(a, b)`, `Stack<int, 8> s;`, `Box<Box<int>>` |
| streams | `cout << a << "text" << endl;` for characters, strings, `int`, `long`, `float`, `bool` and classes with an `operator<<`; `cin >> number;` (`int`, `long`, `float`), `cin >> buffer;` |
| the rest | `//` and `/* */`, escapes in strings and characters (`\n \t \r \a \b \e \\ \' \"`, `\x1B`, octal `\0` to `\377`), `#include`, `#define NAME value`, `#ifdef` `#ifndef` `#else` `#endif`, `enum` (its name is a type), `const int N = 5;` (also `long` and `float`), `true` `false` `nullptr`, `std::` and `using namespace std;` (accepted and ignored) |

Not there: more than one base class; exceptions; namespaces of your own; function pointers; default values for arguments; `static` members and `static` locals; lambdas; the standard containers and `string`; special versions of a template, and member functions of a template class written outside it; references as members; `long long`; macros with parameters; `goto`.

Things that differ from a PC:

- `int` is 16 bits: −32768 to 32767, `unsigned` 0 to 65535. Arithmetic wraps. For more there is `long`, 32 bits. A decimal constant that does not fit an `int` is a `long` (`100000`, or `5L`); `0x8000` to `0xFFFF` are unsigned ints.
- `float` has between six and seven digits, and `double` is the same thing. The four operations round as IEEE 754 says (to the nearest, a half to the even side) and give the same bits as a PC. There are no numbers below 1.2e-38 (they are 0) and no NaN; a division by 0 gives `inf`.
- `long` and `float` arithmetic is done by library routines: they take 24 to 32 steps for a multiplication or a division (a `long` multiplication or division of two numbers that fit in 16 bits is done in 16 steps in the registers, a fifth of the time; leading zero bytes are skipped), and they add to the program: the smallest one that multiplies and prints a `float` is 1.5K, with a `long` 0.6K.
- `cout` prints a `float` the way a PC does (six digits that count, `1e+06` from a million on). `printf` knows `%d %u %x %c %s %%`; when the format is written in the call itself it also takes `%ld %lu %lx`, `%f` and `%.2f`: the compiler splits such a format into the calls it needs. `%f` shows 2^32 and more with an exponent.
- `char` is unsigned. `sizeof(int)` and `sizeof(char *)` are 2, `sizeof(long)` and `sizeof(float)` 4.
- The arguments of a call are evaluated last one first.
- `free` and `delete` do not give memory back (it comes back when the program ends); `delete` does run the destructor.
- Destructors run at `delete` and where the block of a local object ends, also when it is left with `return`, `break` or `continue`. They do not run for globals, for objects without a name and for the elements of arrays.
- A struct that is passed or returned by value is copied byte for byte. A constructor that takes another object (`T(const T &)`) is used for `T a = b;` and `T a(b);`, an `operator=` for assignments.
- A call through a pointer or a reference to an object goes through the object's table of virtual functions (`obj.f()` on a named object does not need to). A class with virtual functions is 2 bytes larger; a class that needs a constructor and has none gets one.
- A member function of a template class that makes no sense for some type is an error only if it is called, as in C++.
- A compiled function starts with `call __enter` and a word (minus the bytes of its locals) and ends with `jp __leave`; one without arguments and locals has neither. Jumps inside a function are written short and made long where they do not reach.

## 3. Memory

A program has two pieces of memory.

- **Its image**: code, constants and global variables, loaded into a run of free pages of one RAM bank (up to 15.8K, and as much as a bank has free in a row — on an unexpanded 6128 that is a few kilobytes).
- **Its private memory**: the stack, which grows down from the top, and the heap of `malloc` / `new`, which grows up from the bottom. `--pages N` sets its size in 256-byte pages; the default is 4 (about 950 bytes), the most 96. All processes together have 64 such pages, 127 on a CPC with a RAM expansion; when the programs that run need more, the pages of those that are not running wait in other RAM meanwhile (docs/ARCHITECTURE.md, section 1), at a cost each time two programs take turns over the same pages.

`malloc` returns `NULL` when the heap would come within 128 bytes of the stack. Deep recursion and large local arrays need more pages; a large table is better made a global, which lives in the image.

### Programs larger than a bank

Only one bank is in the window at a time, so 15.8K is all the code that can be in sight at once. A program that is larger is loaded as up to 8 **parts**, each in a bank of its own, and you do not have to do anything for it: when the functions do not fit in one part, the compiler's linker spreads them over several, in the order of the source, and fills each to the brim. Functions that nothing calls (those of a header the program does not use, say) are left out first.

```
BIG: 41809 bytes in 3 parts (code 15787 + 15705 + 9196, data 869, 111 far call records, 1063 relocations, 8 pages of memory)
```

What changes for such a program:

- **Its data is in private memory.** Global variables, the tables of virtual functions and most strings must be where every part sees them, and that is not a bank. So `--pages` has to cover the data as well as the stack and the heap (the linker says how many it takes if there are too few), and the data of one program cannot pass about 11K. Part 0 carries the data's first values behind its code and copies them when the program starts.
- **Strings stay in the bank where they can.** Private memory is the scarce thing (all processes share 64 pages, 127 with a RAM expansion, and what does not fit is copied in and out), and a program's messages can be kilobytes. A string that is written in a call to a library function which uses it and keeps nothing of it (`printf`, `puts`, `strcpy`, `strcat`, `strcmp`, `strlen`, `memcpy`, `open`, `stat`, `mkdir`, `write` and the like) is put behind the function that calls, in its bank: the library function is a copy in the same part and sees it. A string that is stored, returned, or handed to a function of your own goes to private memory as before, because that function may be in another part.
- **`#pragma everypart name ...`** extends that to functions of your own: every part that calls one of the named functions gets its own copy of it, as of the library's, and a string written in a call to it stays in the bank. That is for the small function that takes a text, uses it at once and returns, like the one that reports an error. Such a function must not keep the pointer and must not pass it on to a function that is not `everypart` or the library's. HellenDB names five (`sdk/hellendb/hdb.h`) and has 6.7K of data where it had 10.9K. The pragma means nothing to `g++`, so put it in `#ifdef __LINCPC__`.
- **`#pragma first name ...`** puts the named functions (`name*` for all that start so) at the front of part 0, before the rest in the order of the source. A call into another part goes through the kernel and costs about 0.2 ms, against a few microseconds for a plain call, so what a game runs every frame and for every object belongs together, and part 0 is where the library's own routines are too. vrouves2 names the functions of a wave (`sdk/vrouves2/vrouves2.cpp`): 10% more pictures a second. The pragma means nothing to `g++`: put it in `#ifdef __LINCPC__`.
- **`#pragma part name ...`** names the functions that begin a new part. Without it the linker fills the parts in the order of the source, and counts as if each needed all of the library's routines that the program uses: some 2K of every part stay empty, and when a function grows the ones after it move to the next part, where calls that were plain go through the kernel. With it the parts hold what the source says, up to 15,872 bytes each with the library's routines they use; one that comes out larger is an error that says by how much. `sdk/desk/desk.cpp` has it; the `P` and `f` lines of a program's `.map` say which part holds what.
- **`#pragma behind function array`** puts a global array, with values or without, behind the code of that function, in its bank, where private memory was (it comes to private memory otherwise, and that is scarce). Only functions of the same part see it, so it goes with `#pragma part`; the array is declared before the function, counts to the 15,872 bytes of the part and to the program's file. `sdk/play/playay.cpp` keeps a module of 10K so, and its routines in assembler, and lives in 3K of private memory.
- **`#pragma last function array`** puts it at the very end of that function's part, behind the library's routines: it starts as zeros, and the program's file does not hold them. Not in part 0. `sdk/sb/sbrun.cpp` has such rooms, which the SuperBASIC compiler fills in the file.
- **`#pragma new name`** makes `new Class` take its memory from the function `name(size)` of the program instead of `malloc`. The C# runtime uses it for its garbage collector (`sdk/cs/csrt.cpp`); a C++ program can use it for a pool of its own.
- **`#pragma evenlocals`** gives every local variable an even place in its frame. The C# runtime wants it: its collector looks for references on the stack word by word.
- **`#pragma nonzero name other`** makes a call `name(x)` a test done on the spot: the value of `x` itself, and a call of `other()` first if it is zero. `name` is declared as a function of one argument (16 or 32 bits) and never defined. The C# runtime checks references for null and divisors for zero this way: 5 bytes a test, and no call unless the value is zero.
- **`#pragma element name routine [function]`** makes a call `name(p, i)` (a pointer and a `long`) a call of an assembly routine that takes `p` in BC and `i` in DEHL, without pushing anything; `name(p)` puts `p` in HL. `name` is declared and never defined; the routine is the library's, and returns in HL. If the routine calls a C function (an error report, a slow path), name it third: in a program of several parts the linker then sees that a part which calls the routine needs that function. The C# runtime finds array and list elements this way (`__cse4`: 0.1 ms where a C function took 0.4).
- **What the compiler does for size.** Functions that come out the same to the last byte are kept once (templates make such: a list of this and a list of that). A function without variables of its own starts with `call __enter0`. A variable is counted up where it stands (`inc (ix-4)`), a constant is stored a byte at a time, a `long` is tested against 0 by its bytes. And lines that are repeated in many places, the same and one after the other (the four bytes of a `long` variable fetched, a field of `this` fetched, an argument pushed), become a routine that those places call, 3 bytes for 12: outside loops only, where the 27 clock cycles of the call are not felt. `--small` does it inside loops too, for the smallest program; `--fast` not at all. Every part of a large program has its own copies of these routines. A source can take functions out of this where time counts: `#pragma speed name ...` leaves the named functions as they were compiled, `#pragma loops name ...` their loops (`name*` for all that start so). The C# runtime names its collector and its arithmetic that way.
- **A call into another part costs more.** It goes through the kernel, which changes the bank and changes it back on return: about 800 clock cycles there and back, a fifth of a millisecond, against 27 for a plain call and return. Calls inside a part are as they were. A function is never divided, and functions that follow each other in the source usually end up together.
- **Every part has its own copy of the library functions it calls**, so the parts together are somewhat larger than the same program would be in one piece.
- **Calls between parts nest 64 deep** by default; `--far-stack N` changes it (3 bytes of private memory each). A program that goes deeper ends with `far call stack overflow`.
- **A program of more than 64K is two files.** A file of LinCPC holds 65535 bytes. What does not fit goes, in whole parts, into a second file with `.1` behind the name (`PROG` and `PROG.1`; HellenDB, at 67K, is two), and the loader looks for it beside the first: install both in the same directory, both executable. Eight parts are 127K at most.

`--split N` makes parts even of a small program, a new one whenever the functions of one would pass N bytes. That is how the tests run every test program in parts.

**`--keep`: a program that is started again and again.** Loading takes time: every byte of the file is copied twice and every address in it is set, 1.7 s for a program of 64K. A program built with `--keep` says in its file that the system may keep its code in memory when it ends and start it from there the next time (base 0.9.7, with a RAM expansion; an older system, and a plain 6128, load it as any other program). `sb` is built so: the SuperBASIC editor's Check and Run start it every time.

- **What the program promises: it never writes into its code.** It is built in parts, however small, so its variables are in its private memory, which every start makes anew from the first values that part 0 carries. What is left in the banks is code and what was written as constants: a string that stays in the bank, a table. A program that changes one of those (`char *s = "abc"; s[0] = 'x';`) would find it changed at its next start, and must not be built with `--keep`.
- **The library's own variables in the code** (the scratch of the arithmetic on `long`, the buffer a number is printed from, the lists of the sprites and the scroll, and so on: they are not in private memory, which is scarce) are found by the linker and listed in the file, and the system fills them with zeroes before it uses the kept code again. The code is then, byte for byte, what a load from the file would make of it; `make test-keep` works that out from `sb`'s file and compares. In assembly of your own, write such a variable as `ds n,LX_V` (as `sdk/lib/libc.asm` does): the linker assembles the program once more with `LX_V` 255 and takes every byte that differs for a variable. 25 such places at most, of up to 128 bytes each (longer ones are listed in pieces).
- **Which copy is kept**: that of the last such program that ended, one at a time. It is the same program the next time if its path is the same and its file is (the inode in the RAM file system, or what the SD card's board says of the file: size, time, owner, mode); a file written again is loaded. A file of the RAM file system that is started in the very two seconds in which it was written is not kept that time, so that a file written again always shows.
- **What it costs.** The pages count as free (`free`, the desktop) and go to the first thing that needs them: when the pool has no page, or no run of pages in one bank, the kept code is given up before anything fails. One file only: a program of more than 64K is not kept. A program that a debugger has written into is not kept either.

## 4. The library

Everything is declared in `sdk/include`. A kernel call that fails returns −1 and leaves the reason in `errno` (numbers in `lincpc.h`: `ENOENT`, `EACCES`, …). Only the functions a program calls are put into it.

**stdio.h**

| | |
|---|---|
| `int printf(const char *format, ...)` | `%d %u %x %c %s %%`; with the format written in the call also `%ld %lu %lx %f %.2f` |
| `int puts(const char *s)` | the string and a newline |
| `int putchar(int c)` | |
| `int getchar(void)` | a character, or `EOF` |
| `int getline(char *buf, int size)` | a line without its newline; its length, or `EOF` |

**string.h** — `strlen strcpy strcat strcmp strchr memcpy memmove memcmp memset`, and `strerror_r(errno, buf, 40)`: the system's text for an error number

**stdlib.h** — `exit malloc free atoi itoa abs rand srand`, and for `long` and `float`: `atol atof labs`; `div64(a, b, r)` divides two numbers of 64 bits, each kept as four words with the lowest first: `a` becomes the quotient and `r` gets the remainder (the compiler has no such type; the C# runtime keeps its `long` this way)

**math.h** — `fabs sqrt floor` (float)

**setjmp.h** — `setjmp(b.w)` and `longjmp(b.w, value)` with a `struct jmp_buf b`: `setjmp` returns 0, and returns once more, with the value (1 to 255), when `longjmp` is called from a function further down the stack. It works across the parts of a large program too (the calls between parts made since are forgotten). The variables of the function that called `setjmp` are in memory, not in registers, so what they hold at the `longjmp` is what the function finds. The C# runtime builds `try` and `throw` on it; destructors of the functions that are left do not run.

**unistd.h** — the kernel

| | |
|---|---|
| files | `open(path, flags, mode)` `close` `read` `write` `lseek(fd, position)` (from the start; a file of the RAM file system or of the SD card) and `lseekl(fd, position)` with a `long`, for a file of the SD card beyond 64K; `dup2` `pipe(int fd[2])` |
| names | `unlink` `rename` `mkdir` `rmdir` `chdir` `getcwd(buf, 48)` `chmod` `chown(path, uid, gid)` `stat(path, struct stat *)` `sync` |
| directories | `opendir(path)` gives a descriptor, `readdir(fd, name)` the next name (1) or the end (0) |
| processes | `getpid` `getuid` `geteuid` `stackguard()` (from then on a function that finds no room for its variables between stack and heap ends the program with `Stack overflow.`, where a recursion without end would otherwise run into the heap and then into the system; the check is in the prologue every compiled function begins with, and costs 60 clock cycles a call) `spawn(path, args)` `spawnfd(path, args, fds)` (the same with three of this process's descriptors as the program's 0, 1 and 2, and a process group of its own if asked) `exec(path, args)` `wait(int *status)` `kill(pid, sig)` `signal(sig, ignore)` (1: this process ignores the signal, as `signal(SIGINT, 1)` for CTRL+C; a program it starts does not) `sleep(seconds)` `msleep(ms)` |
| clock | `gettime(struct lc_time *)` |
| terminals | `isatty(fd)` `ttymode(fd, flags)` — `COOKED`, or `TL_` bits for raw input; `vtctl(operation, argument)`: the consoles (which one shows, switch to one), and 4: this process lets go of its terminal, so that what it starts has none | The terminals take UTF-8: write the bytes as they are; a character beyond ASCII shows when a language pack has it (USAGE.md section 21), and keys of a pack's layout arrive as its UTF-8 bytes. `lang_sys(op, p, de, bc)` is the system call behind `lang` (root: 0 pages for the language module, 1 bytes into them, 2 on, 3 off).
| the system | `sysinfo(what, which, buf)` copies one of the kernel's answers into 64 bytes: `SI_UNAME` (four texts), `SI_MEM` (RAM, pages for files and how many are free, banks, processes), `SI_HW` (the boards), `SI_TERM` (a terminal: columns, rows, desktop), `SI_PROC` (a process, as `ps` shows it); `uptime(&seconds)` gives the minutes since boot and `jiffies()` the fiftieths of a second, as a `long`; `ioctl(fd, request, arg)` with the `TIOC` numbers (`TIOCGTTY`: which terminal a descriptor is); `netinfo(buf)` the board's address, netmask, gateway. The layouts are in `unistd.h` |
| network | `socket(SOCK_STREAM)` gives a descriptor for `read`, `write` and `close`; `connect(fd, address, port)` with the address as 4 bytes; `resolve(name, address)` asks the name server for the 4 bytes of a host; `bind(fd, port)` `listen(fd)` `accept(fd)` for a server; `socktimeout(fd, ticks)` sets how long `connect`, `accept` and `read` may wait on a socket, `ioctl(fd, SIOCSWTIMEO, n)` how long `write` may, and `sockavail(fd)` says how many bytes wait to be read. TCP only: a socket of another kind (`socket(2)`, datagrams) fails with `EPROTO`, because the board's firmware has no UDP. With an M4 Board only; see below |
| a database | `sdk/hellendb/asksql.h` (a header of this repository, not of the library): `db_start(words)` has `hellendb` beside the program, `db_ask(statement)`, `db_line(buffer, size)` the lines of the answer, `db_stop()` |
| the screen, for games | `gfx.h`: `gfx_open(mode)` takes the whole screen in Mode 0, 1 or 2 for the program in the foreground of the console on the screen, `gfx_close()` gives it back; `gfx_inks`, `gfx_wait` (the next frame), `gfx_keys` (the keyboard matrix), `gfx_press` (the keys pressed since the last call, however short), `gfx_mouse` (the SYMBiFACE II's mouse: its counts and buttons since the last call), `gfx_scroll`, `gfx_state`; drawing with `gfx_blit`, `gfx_blitm` (through a mask), `gfx_save`, `gfx_fill`, `gfx_copy`, `gfx_text`, `gfx_plot`; `gfx_at(x, y)` is a place on the screen. Not in `cc`'s library. All of it in [GAMES.md](GAMES.md) |
| windows on the desktop | `desk.h`: `desk_open`, `win_new(title, x, y, w, h)`, `ctl_label`, `ctl_button`, `ctl_field`, `ctl_list` (`list_add`, `list_clear`), `ctl_text`, `win_show`, `win_close`, `desk_event` (a click, a line typed, a line chosen, a key, a close, the desktop ending), `desk_reload`, `desk_close`: the desktop draws, the program describes. Not in `cc`'s library. [DESKTOP.md](DESKTOP.md) |
| sound | `snd.h`: notes queued on the AY's three channels and played in the background, `snd_play`, `snd_tone`, `snd_noise`, `snd_busy`, `snd_stop`, `snd_close`; `snd_note` fills a note (period, noise, volume, fade, frames, slide), `snd_pitch(octave, semitone)` gives the scale. Not in `cc`'s library. [GAMES.md](GAMES.md), section 5 |
| memory | `stackroom()`: the bytes the stack may still grow; `setbrk(p)`: a program with a heap of its own says where it ends, for `malloc` and `stackguard` |

`struct stat` has `st_mode` (`S_IFMT` cuts out the kind: `S_IFDIR`, `S_IFREG` …; the rest are the permission bits), `st_uid`, `st_gid`, `st_size` (and `st_sizehi` for what a file of the SD card has above 64K), `st_time` and `st_date` (FAT style: `hour << 11 | minute << 5 | second / 2` and `(year - 1980) << 9 | month << 5 | day`; 0 on a file system that keeps no dates, like a CP/M disc), `st_nlink` and `st_fs`.

**A server** waits with `accept`, which on the M4 Board turns the listening socket itself into the connection and returns the same descriptor: make a new socket for every client, and try `bind` again for a few seconds after a client has gone, because the board frees the port a moment later. `read` waits for bytes (at most 128 a call) and returns 0 when the other side has closed. The board has four sockets for the whole system.

**Time limits.** A socket waits for ever, except that `connect` gives up after ten seconds. `socktimeout(fd, ticks)` changes that for the one socket: `connect`, `accept` and `read` then wait `ticks` fiftieths of a second at the longest and fail with `ETIMEDOUT` (1: they do not wait at all; 0: for ever again). The kernel keeps the number with the socket, so it holds for whoever reads it, a child process included. An `accept` that ran out of time has not lost its place: the board goes on listening, and the next `accept` on that socket takes the client that called in between. `ioctl(fd, SIOCSWTIMEO, n)` limits `write` to `n` times 0.32 seconds (255 at most), for a peer that has stopped reading. The limits count the time the process waits for the board; while the system saves its file system to the SD card the board is busy, and a wait lasts those seconds longer. `sdk/hellendb/pf_lincpc.cpp` has all of it in thirty lines; `service` (USAGE.md, section 15) starts such a program without a terminal.

**Nothing checks the stack.** It grows down towards the heap and the data, and a function that calls itself too deep writes over them. `stackroom()` says how far it still is: a function that recurses on what a user typed should ask first (`if (stackroom() < 200) ...`).

`open` flags: `O_RDONLY`, `O_WRONLY`, `O_RDWR`, with `O_CREAT`, `O_TRUNC`, `O_APPEND`. A program's arguments arrive as one string that the start-up code splits at blanks (quotes keep a part together): `main(int argc, char **argv)`, with up to 11 arguments.

## 5. In assembler

```
        include "crt0.asm"          ; first

_main:  ld hl,text                  ; int main(int argc, char **argv)
        push hl
        call _puts
        pop bc
        ld hl,0
        ret
text:   db "Hello",0

        include "libc.asm"          ; last
```

```bash
tools/mklx.py hello.asm -o HELLO
```

The conventions are the compiler's: arguments are pushed last one first, the result is in HL (DE and HL for a `long` or a `float`), a function keeps IX and IY, the C name `f` is the label `_f`. Who takes the arguments off the stack depends on who is called. The functions of the library, which are assembler, and functions with `...` leave them there, and the caller removes them, as above. A function the compiler has compiled removes its own on the way out (`jp __leave2` for two words of them, in place of `jp __leave`): it has many callers, and each is a byte or more shorter for it. `main` is the exception, since the start-up code calls it. Assembler that calls a compiled function must therefore not pop what it pushed, and a function written in assembler that compiled code calls is declared in a header and not defined in the source, which is how the compiler tells the two apart. The kernel is reached with `SYS NR_...` (`rst #08`, then the call number) and its register conventions are in `docs/ARCHITECTURE.md`; no address inside the kernel is part of the interface.

A program is assembled twice at different addresses to find what must be relocated, so it may only use whole 16-bit addresses of its own labels: no `ld a,label >> 8`.

An assembler program larger than a bank has to tell the linker what it may move: `;;unit` lines in front of its routines, `;;data` and `;;bss` in front of its data. The comment at the top of `tools/mklx.py` describes them; the compiler's output (`lcc.py -S`) is an example.

### asm: the assembler on the CPC

The package `asm` (plan item 251; `cpk install asm`, it needs a RAM expansion) has an assembler that runs in LinCPC:

```
cpc@lincpc:/home/cpc$ asm hello.asm
hello: 2257 bytes of program, 183 addresses in it
cpc@lincpc:/home/cpc$ ./hello
```

| | |
|---|---|
| `asm FILE.asm` | a program of LinCPC, `FILE`. The library is the one that `cc` puts in front of its programs (`/usr/lib/libc.lib`, in the package `cc`): `include "crt0.asm"` first and `include "libc.asm"` last, as above |
| | without them a program begins at its label `start` and calls the kernel itself: `sdk/examples/bars.asm` (`/usr/src/bars.asm`), 129 bytes that draw sixteen bars |
| `-b`, `-a` | the bytes alone, from `org` on, in `FILE.bin`; the same with the header of AMSDOS, to run on the CPC without LinCPC: `cpcrun /mnt/GAME.BIN` |
| `-o NAME`, `-p PAGES` | the file's name; the program's private memory (4; or `lx_pages equ 9` in the source) |
| `-l`, `-s`, `-g` | a listing (`.lst`), the labels (`.sym`), the map (`.map`) for `cdb` and `where`: section 9 |
| `-I DIR`, `-D NAME=N` | one more place for included files (three at most); a label |

**What it reads** is RASM's language as far as the sources here use it: labels with or without `:`, local ones (`.loop`) that belong to the last label before them, `@loop` inside a macro or a repeat; several statements on a line with `:` between; `org equ = db dw ds str align include incbin if ifdef ifndef ifused else elseif endif macro mend repeat rend assert`; numbers as `#FF`, `0xFF`, `0FFh`, `%1010`, `'a'`, and `$`; the signs of C, which bind as in C but for the comparisons, all of one rank as in RASM; `hi()` and `lo()`; the instructions of the Z80 that Zilog did not write down (`ixh`, `sll`, `out (c),0`). Small and capital letters are the same.

**What is different.** A sum has 16 bits and no sign: `1-2 < 3` is not so. What `if`, `ds`, `repeat` and `org` look at must be known where they stand. There are no colours, no banks and no crunchers of RASM's. Half an address of a program cannot be moved and is a mistake, as in `mklx`.

**How much and how fast.** It reads the source twice, 25 to 30 ms a line in all: a source of 900 lines takes half a minute. There is room for about 600 labels of one's own. A program has to fit in a bank (15,872 bytes); larger ones, in parts, are made on the PC. `make test-asm` holds it against RASM: each instruction, the system's own sources, and a thousand programs made at random.

## 6. The executable file

```
+0   "LX", 2     magic and version
+3   pages       pages of private memory (2-96)
+4   parts       how many parts the code is in (1-8)
+5   cut         0, or the number of parts in this file: the rest are in "<name>.1"
+6   entry       start, as an offset into part 0
+8   far         offset in part 0 of the far call records
+10  nfar        how many of them
+12  4 bytes     0
+16  the parts, one after the other; each is
       size      bytes of code and data that follow
       bss       bytes of zeroed memory behind them
       nrel      length of the first relocation table
       ndrel     length of the second
     then the bytes, assembled for address 0, and the two tables
```

The second file of a program of more than 64K holds the parts that are left, one after the other, with no header of its own. It must be in the same directory and pass the same test as the first: executable, and owned by root or by whoever starts it.

The kernel loads every part into free pages of a RAM bank of its own and starts the program in part 0 with HL = its argument string and IY = its private memory. A `RET` from the start-up code, or `exit`, ends it and frees the pages.

The first table of a part names the 16-bit words that hold addresses inside the part: the address it was loaded at is added to them. The second names the words that hold addresses in private memory: the address in IY is added to those (the kernel knows where the process's memory will be before it loads the program). A table has one byte per word, the distance from the end of the word before it; 255 means "255 further, and no word yet".

A program in one part, which is nearly every program, has one part, no second table and no far call records, and keeps its data in the part.

In a program of several parts, the first four bytes of private memory are the pointer and the limit of the *far stack*, and a call into another part is a call to a *far call record* in private memory: `RST #20`, the address of the routine, the bank it is in. In the file a record holds the routine's offset and the number of its part; the loader fills in the rest. `RST #20` puts the caller's return address and bank on the far stack, maps the routine's bank and runs it with the stack as the caller left it, so arguments are found where they always are; when the routine returns, the caller's bank comes back. All registers pass through both ways. `longjmp` leaves such calls without returning through them: it hands the far stack pointer that `setjmp` saw to `RST #28`, which forgets the calls made since and puts the bank of the function that called `setjmp` back.

Version 1 of the format, which the compiler on the CPC writes for programs in one part (section 8), is still loaded: one part, described by the header itself (`+4` size, `+6` entry, `+8` number of relocations, `+10` bss), and a table of 16-bit offsets.

## 7. Tests

```bash
make test-sdk
```

compiles `tests/sdk/*.cpp`, puts them on a copy of the disc, runs each inside LinCPC in the headless emulator and compares what it prints with the same source compiled by the PC's `g++` (programs that use LinCPC's own calls carry their expected lines in `// expect:` comments). There are eleven: the C core, classes, kernel calls, input, `long`, `float` (one of them compares the bits of 400 results with the PC's), references and overloading, inheritance and virtual functions, templates. Some are larger than a plain 6128 can load, so the tests run in the emulator with the RAM expansion (`tools/cpcemu576.sh`).

```bash
make test-parts
```

runs the same eleven built with `--split`, each cut into as many parts as it has functions for (up to 7 here), so that calls, virtual calls, constructors and destructors cross from bank to bank and all data is in private memory; and one more program, written by the test itself, that is too large for a bank: 120 functions, 41K, which the linker divides into three parts.

The same run builds that program once more with `--file-max 30000`, so that it is two files, and checks that it does not start without the second and runs with it.

```bash
make test-neofetch
```

installs `neofetch` from the boot disc and looks at what it writes on the console, into a file, as another user and in a window, with its numbers checked against `ls` and `free`; then `cc`'s stages compile the source and the result must write the same.

```bash
make test-service
```

installs `service` from the boot disc and has it list, start, find again (after a logout too), restart and stop `/bin/sleep` as a service, start one that cannot stay and one that is not there, refuse an ordinary user and write `/etc/svctab` anew; then the program `cc`'s stages make of the source goes through the same and must say the same.

```bash
make test-fm
```

puts `fm`, the file manager of section 1, through its keys: once the program on the boot disc, once what `cc` (section 8, its stages built on the PC) makes of the same source.

```bash
make test-snake
```

plays the snake game of section 1, the C++ one and the C# one. The test looks at the screen as a player does (`tools/cpctest.py` can now say which cells are inverse video: the wall and the snake), finds a way to the food that touches neither, and presses the cursor keys: four pieces eaten are 40 points, eleven squares and speed 2; a pause; three turns that bring the head back onto its own neck; another game, left alone until it hits the wall; the best score in the player's home, found there by the other program; a start speed, one that does not exist, no terminal, another user with a best score of his own, a window with its smaller field. Then the C++ game again as `cc`'s stages compile it.

## 8. cc: the compiler on the CPC

`cc` compiles a C program, or a C++ program with classes, inside LinCPC: write it with `edit`, compile, run. It is the package `cc` ([CPK.md](CPK.md)), on the network and on the code disc. As root:

```
root@lincpc:/root# cpk install cc                   (or, with the code disc in: cpk -s /media/fd0 install cc)
cc 1.1 is installed
```

Then any user can compile:

```
cpc@lincpc:/home/cpc$ edit p.c
cpc@lincpc:/home/cpc$ cc p.c
p: 1759 bytes of program, 0 of zeroed memory
cpc@lincpc:/home/cpc$ ./p alpha beta
```

`cc file.c [-o program] [-m pages]`: without `-o` the program gets the source's name without its extension, in the current directory, with mode 755. `-m` is the program's private memory in pages, as `--pages` in section 3 (default 4, at most 96). A mistake is reported as `file:line: message` (a function that exists nowhere: by its name, when the program is linked) and the exit status is 1.

**What it needs.** The installed files take 46K of the RAM file system. While it works, its largest stage needs two runs of free pages in two RAM banks (14K and 11K) and 11K of process memory, 44 of the 127 pages that all processes share with a RAM expansion: with a shell or two running that fits, and with much else the pages of the other programs wait in the pool while it runs. A 6128 by itself has about 20K free, so this is for machines with a RAM expansion; it was tested with 512K (576K in all). A program of 130 lines with classes takes about 15 seconds.

**The language** is the C core with classes and a few more things of C++:

| | |
|---|---|
| types | `void`, `char` (8 bits, unsigned), `int` and `short` (16 bits), `unsigned`, `bool`, pointers, arrays of one dimension |
| functions | recursion, any number of arguments; a function that was not declared returns `int`, so the headers only declare the ones that return a pointer; references as arguments, results and locals (`void swap(int &a, int &b)`, `int &at(int i)`, `Point &p = *q;`), also `const`, to which a value may be given; several functions of one name, told apart by what they take |
| statements | `if` `else`, `while`, `do`, `for`, `switch` `case` `default`, `break`, `continue`, `return`, blocks, declarations anywhere (also in `for (int i = 0; ...)`) |
| expressions | every C operator, as in section 2 |
| data | globals with initial values: numbers, strings, arrays, pointers to strings and to other globals; `enum`; `const int N = 5;` |
| classes | `class` and `struct` with fields (also arrays, and objects of other classes) and member functions, written inside the class or outside as `void Name::f() { }`; a constructor with `: field(value), ...` and a destructor; `this`; `public:` `private:` `protected:`; objects as globals, locals, in arrays and from `new Name(arguments)`; `object = object`; `a.b`, `p->b`; a class that extends another (`class D : public B`), `Base::f()`, `virtual` functions and `= 0`; several constructors and several member functions of one name; fields that are references, given their variable by `: field(variable)` |
| from C++ | `//`, `bool` `true` `false`, `new T[n]`, `new T`, `delete`, `cout << a << "text" << endl;`, `cin >> number;`, `cin >> buffer;`, `std::` and `using namespace std;` |
| preprocessor | `#include "file"` and `<file>` (from `/usr/include`), `#define NAME text`, `#ifdef` `#ifndef` `#else` `#endif`; `__LINCPC__` is defined |

Not there, besides what section 2 lists: `union`; arrays of arrays; initial values for local arrays and for objects (`Point p = {1, 2}`); `#if` and `#undef`; references outside functions; and of classes: objects as arguments or results of functions (pass a reference or a pointer), operators, templates, static members, more than one base class, default values for arguments. For those there is the compiler on the PC.

How classes behave where it is not obvious:

- A destructor runs when the block of a local object ends, also when it is left with `return`, `break` or `continue`, and at `delete`. The destructors of objects outside functions do not run when the program ends, and such an object, if it has a constructor, must be declared before `main()`.
- A function written inside a class may use members that are declared further down, as in C++.
- `private` and `protected` are read and not checked.
- An array of objects is not given constructors: a class with a constructor or with virtual functions cannot be the element of an array or a field of another class. Use pointers and `new` there.
- **Which of several functions** a call means is decided as in C++ for the usual cases: the one whose parameters are what the arguments are, then the one that needs the smaller changes (`char` and `bool` to `int`, then other numbers, a class to the one it extends, any pointer to `void *`); two that are as good are an error. `const` in front of a pointer does not tell two functions apart, `char` and `unsigned char` are one type, and so are `int` and `short`. Such a call is read twice, once for the types of its arguments, so calls inside the arguments of calls inside the arguments take `cc` longer. In a file named `.c`, `int f();` says nothing about what `f` takes, as in C.
- In one program: 40 functions that have the name of another, 12 parameters for one function, some 80 different lists of parameters; 16 classes, 112 members in all, 48 virtual functions counted once per class that has them, 20 functions with their code inside one class, 8 objects with constructors outside functions.

- The arguments of a call are evaluated first one first (the PC compiler: last one first). Do not depend on either.
- A character constant has type `char`, as in C++: `cout << 'x'` prints x.
- In sight at one place: 48 local variables, 64 `case`s of the switches that are open, 64 initial values for an array of pointers; strings of 255 characters; includes 4 deep. How many names a program and its headers may have depends on memory: about 500, after which `cc` says `out of memory: too many names`.
- A function may have the name of a struct, as `stat()` beside `struct stat`.
- `/usr/include` has `stdio.h`, `string.h`, `stdlib.h`, `unistd.h` (with `fcntl.h` and `errno.h`: the `O_` flags, `errno`, `struct stat`) and `iostream`. They are kept short on purpose: every name costs memory and time. The kernel's other numbers are in `sdk/include/lincpc.h` on the PC.
- Every program carries the whole C library, 2.1K: the smallest program is about 2.4K.
- **A program that is larger than a bank** (15.8K of code, data and zeroed memory) becomes one in several parts by itself, as `lcc` makes them (section 3): the functions in the order of the source, each part filled to the brim, up to 8 parts and 64K in the file. Its data and its strings then lie in private memory, and `cc` adds the pages for them to those of `-m`, which stay the stack and the heap. `cc` says what came out: `fm: 22656 bytes in 2 parts, 2634 of data, 15 pages of memory`. A call into another part costs 0.2 ms: keep functions that call each other often side by side in the source. A single function must fit in a part.

**How it works.** Three programs that hand over with `exec`:

| | | |
|---|---|---|
| `cc` | `sdk/cc/cc0.c` | reads the source, obeys the `#` lines, drops comments: tokens to `/tmp/cc.t`. Every name becomes a number, the names go to `/tmp/cc.n` |
| `cc1` | `sdk/cc/cc1.c` | the parser. One pass, no tree: each part of an expression leaves behind where its value is, and code is written as late as possible, so constants and plain variables cost nothing until they are needed. It writes code for a stack machine whose top is HL to `/tmp/cc.i`. A member function is a function that gets the object's address as its first argument; a class with virtual functions has a table of their addresses. Only the code of functions written inside a class is not read in order: it is skipped until the class is complete |
| `cc2` | `sdk/cc/cc2.c` | has the Z80 code of every operation in a table, and writes the LX file: the library, the code, the data, the relocation table. It reads the intermediate code six times instead of keeping anything in memory; for a program in several parts four times, and the tables of addresses wait in `/tmp/cc.r` meanwhile |

The library is not linked function by function: `tools/mklib.py` assembles `crt0.asm` and all of `libc.asm` once into `LIBC.LIB` (`/usr/lib/libc.lib`), with a table of its names and the place where the address of `main` goes, and `cc2` puts that in front of the program. `LIBCP.LIB` (`mklib.py --parts`) is the same library for a program in several parts: its variables are in private memory, and every part has a copy of the code. In front of the program's data `cc2` puts a far call record for each of its functions; a call into another part, and an entry in a table of virtual functions, is the address of that record.

The three stages are C that the compiler of section 1 translates. `cc1` is 25K of code, more than a bank holds: it is a program in two parts (section 3), and the first thing that needed one. The same sources compile with `gcc`, which is how they are tested:

```bash
make test-cc            # stages built on the PC; the programs they produce run in LinCPC
make test-cc-native     # cc itself, installed from the disc, compiling inside LinCPC
```

(`make test-fm` adds a program of real size: the file manager.) Both compare the output of `tests/cc/*.c` with `g++`'s: eleven programs, three of them with classes (fields and member functions, constructors and destructors, a linked list, a table of objects that is sorted, a class that extends another, virtual functions). They use a copy of the headless emulator with a 512K RAM expansion, which `tools/cpcemu576.sh` builds from the one in `~/cpcemu`.

## 9. When a program fails: the map, stacktrace and where

Every compiler of the SDK writes a **map** beside the program: `PROG.map`, a short text that says where each function starts and where the code of each line of the source begins. `tools/lcc.py`, `tools/lcs.py`, `cc` and `csc` all write it. The map is not needed to run the program. Leave it on the PC, or copy it beside the program when you want to look up addresses on the CPC.

A program that fails writes where it was on its error output, after the message:

```
cpc@lincpc:/home/cpc$ ./t
Stack overflow.
   at 0:0084 0:00b1 0:00b1 0:00b1
```

Each pair is a **part** of the program and an **offset** into it, in hexadecimal. The first pair is the function that was running. The pairs after it are where each caller resumes, going back toward `main`. `where` turns them into lines:

```
cpc@lincpc:/home/cpc$ where t 0:0084 0:00b1
t.cpp:7: in depth
t.cpp:10: in depth
```

```bash
tools/where.py T 0:0084 0:00b1          # the same on the PC
tools/where.py T -f log.txt             # the addresses of every "at" line in a file (-: the input)
```

`where` comes with the editor ([CODE.md](CODE.md)). It reads `PROG.map`, or `/usr/bin/PROG.map` for a program in `/usr/bin`. A line of a file that is not part of the program (the C# runtime, the C++ that `csc` writes to `/tmp`) is written as `in rt_throw, /tmp/csc.cpp line 120`. That keeps the program's own lines the first `file:line:` the editor finds.

**What writes an "at" line:**

| | |
|---|---|
| `Stack overflow.` | a program that called `stackguard()` (a program of `cc`, and every C# program, always) |
| an exception of C# that nobody catches | after `Unhandled exception. ...`, for programs of `lcs` and of `csc` |
| `stacktrace()` | (unistd.h) anywhere in a program: where it is called from, and the callers; the program goes on |

**What the trace cannot see.** It follows the chain of frames that IX links (section 5). Every function has a frame while the program has a map: `lcc` leaves the frame out of a function that has neither arguments nor variables of its own only with `--no-map`, and then the trace does not see where that function was called. A trace shows at most 16 functions. A program that runs into memory that is not its own, or into the system, does not get to write anything: there is no memory protection on a Z80.

**C#.** `lcs` and `csc` write `#line` into the C++ they make, so the map names the lines of the `.cs` files. `#line N "file"` and `#line 0` (back to the file's own lines) work in the C++ of `lcc` and `cc` too.

**The map, in detail** (`tools/lcc.py`, `write_map`):

```
LXMAP 1
F t.cpp                 a file of the program (S name: a file from elsewhere)
P 0                     part 0
f 007F depth            a function starts at offset 007F
l 0084 0 7              the code of line 7 of file 0 starts at 0084
e 0375                  the end of the part
R 000C                  (a program in parts) where the records of its parts are (section 10)
```

The rows need not be in order: `cc` writes the functions after the lines. `tools/lcc.py` (and so `tools/lcs.py`) writes the variables too, for the debugger `cdb` ([CODE.md](CODE.md), "Debugging: cdb"):

```
g 0:0327 counter int    a global in the code of part 0 (a program in one part)
g D:008B counter int    a global in private memory, from IY (a program in parts)
s Point 4               a struct or class and its size, then its fields:
m 2 y int               at offset 2, y, an int
v +4 9 n int            after the f line of its function: an argument at IX+4, declared at line 9
v -2 10 doubled int     a variable at IX-2, from line 10
```

A type is written as C++ writes it: `int`, `unsigned int`, `char*`, `int[10]`, `Point`, `Point*`, `int&`. The maps of `cc` and `csc` have no variables.

**What it costs.** The line marks cost nothing, because they are labels and labels take no room. Where they split repeated code that `--small` would otherwise have shared, a program grows a little: `csc` (100K) grew by 168 bytes. A function without arguments or variables gets a frame for the trace, 5 bytes and a little time each: `csc` grew by another 90 bytes, the C# programs of the tests by 0.1 to 0.3%. `--no-map` leaves both out. A program in parts carries 4 bytes more per part, a record of where that part was loaded. The trace itself is about 100 bytes of the library. It writes through the buffer of `cout`, so a program that uses neither `cout` nor `printf` carries that buffer's 100 bytes too. Every program that `cc` makes carries the whole library, which grew by 109 bytes. That leaves `fm.cpp`, the largest example, 12 bytes under `cc`'s limit of 15,872.

## 10. The kernel's part of a debugger: ptrace

A Z80 has no breakpoints and no single step of its own, so a debugger gets them from the kernel (`src/k1/trace.asm`), with a RAM expansion: a plain 6128 keeps the pages of that code for its memory, and `ptrace` answers `ENOSYS` there (a debugger needs cc anyway, which needs the expansion). The C library gives it one call, from unistd.h:

```c
int ptrace(int request, int pid, unsigned addr, int data);     /* the PT_ numbers of lincpc.h */
```

**Getting a program to trace.** `spawnfd` with 2 in its fourth byte (3: and a process group of its own) starts a program traced by the caller and stopped before its first instruction. `PT_ATTACH` traces a process that runs already and stops it: one that the caller may signal (root: any), never init or itself, and not a program that runs setuid, unless the caller is root. A process has one tracer at a time; a second gets `EBUSY`.

**A breakpoint** is the byte `0xF7`, `RST #30`, that the debugger writes over the first byte of an instruction with `PT_POKE`. When a traced program gets there, the kernel saves its registers as for a task switch, puts its PC back on that byte, stops it (`SIGTRAP`) and wakes the tracer. To go on, the debugger writes the old byte back and calls `PT_CONT`; to keep the breakpoint, it first lets the instruction run with a breakpoint behind it (a single step is the debugger's work: one breakpoint after the instruction, and one where it may jump). A program that nobody traces and that gets to `0xF7` ends with `SIGTRAP` (status 133).

| request | what it does | answer |
|---|---|---|
| `PT_ATTACH` | trace `pid`, which stops (`SIGSTOP`) | 0 |
| `PT_DETACH` | let it go on, untraced | 0 |
| `PT_CONT` | let a stopped one go on | 0 |
| `PT_STATUS` | is it stopped? | 0 running; 1 stopped in its own code, 2 stopped inside a system call; + 256 × the signal |
| `PT_WAIT` | `PT_STATUS` once it has stopped (it sleeps till then) | the same; -1 with `ESRCH` when it ended |
| `PT_PEEK` | the byte at `addr`; for code, `data` is its bank | 0 to 255, or -1 |
| `PT_POKE` | `data` = the byte + 256 × the bank (code) | 0 |
| `PT_GETREGS` | its registers into the `struct regs` at `addr` | 0; `EBUSY` while it is inside a system call |
| `PT_SETREGS` | its registers from `addr` (not SP, not the bank) | 0 |

`struct regs` (unistd.h) is AF, BC, DE, HL, IX, IY, AF', BC', DE', HL', PC, SP and the bank that was in the window. Only the tracer gets anything but `PT_ATTACH` (`EPERM`), and only a stopped process `PT_PEEK`, `PT_POKE` and the registers (`EBUSY`).

**What it may touch.** `PT_PEEK` and `PT_POKE` reach two kinds of memory and nothing else (`EINVAL`): the program's private memory (#8000 and up: its data, its heap and its stack), and its code, named by an address in the window (#4000-#7EFF) and the bank, only in pages that the loader gave this program. The code of the programs of `/bin` is shared and cannot be changed.

**Where a function is.** The map (section 9) says where each function starts, as an offset into its part. Part 0 is loaded at the address the PC has when the program starts (crt0 is at offset 0). A program in parts has its other parts elsewhere, often in other banks. The loader writes where each went into a record of 4 bytes: `RST #20`, 0, the high byte of the address the part was loaded at, its bank. The records are in the program's private memory, at the offset that the map's `R` line names from IY (IY points at private memory all the time). They are there once crt0 has copied the data, so a debugger first stops the program at `__callmain` (part 0), then reads them with `PT_PEEK`. Two parts can share a bank, at pages of their own.

**When one of them ends.** When the tracer ends, what it traced goes on, untraced: a breakpoint left behind then ends that program with `SIGTRAP`. When a traced program ends, its tracer is woken, and `PT_WAIT` answers `ESRCH`; the parent learns the exit status with `wait` as usual.

**Not in the programs of cc.** `cc` puts the whole library into every program, and there is no room for `ptrace` there: a debugger is built with `tools/lcc.py`.

`make test-trace` (`tests/trace.py`) has a small debugger in C++ do all of this inside LinCPC: a program in one part and one in two, a breakpoint left behind, an attach, and what must be refused.

`cdb` (`sdk/code/cdb.cpp`, with the editor: [CODE.md](CODE.md)) is the debugger built on this: breakpoints by line and function, `next`, `step`, `finish`, a backtrace and the variables, by the map.
